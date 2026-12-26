"""Select the options of build_phrase_db.py, and test the new model against the shipped model.

Purpose: the selection uses only development texts. The test uses the texts of evaluate_model_sources.py.
Use: python scripts/evaluate_release_model.py --develop   compare options on the development texts
     python scripts/evaluate_release_model.py --lists     compare the associated phrases, the lost words and Google Trends
     python scripts/evaluate_release_model.py --test      compare the models A, F and W. Results go to txt/language-model-own-words-results.json
The fixed test texts are in build/model-tests. First use --build. Model A with held-out MozTW text needs
"python scripts/build_model_source_variants.py A-held" one time.

Development texts: one of five parts of MozTW (the model is built again without it), the agencies trade, ncc and drnh, and
the development part of Tatoeba. No model uses these agencies, and no test text is in this list.
"""
from concurrent.futures import ProcessPoolExecutor
from math import log10
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
import argparse
import json
import re
import sys

import build_phrase_db as builder
import evaluate_model_sources as old
from model_sources import ROOT, articles, digest, han, moztw, news, parse, read, tatoeba

TESTS = ROOT / "build/model-tests"
AGENCIES = {"trade": ["PageTitle", "PageContent"], "ncc": ["title", "description"], "drnh": ["標題", "內容"]}


def fold(line):
    return digest(han(line)) % 5


def held(line):
    return fold(line) == 0


def held_dev(line):
    return fold(line) in (0, 1)


def limited(rows, size):
    total, result = 0, []
    for group, s in rows:
        if all(old.big5(c) for c in han(s)) and total < size:
            total += len(han(s))
            result.append((str(group), s))
    return result


def development_texts(size):
    tests = old.load_texts(20000)
    used = {han(s) for rows in tests.values() for _, s in rows}
    lines = moztw()
    train = {han(line) for line in lines if not held_dev(line)}
    texts = {"moztw-dev": [(line, s) for line in sorted((x for x in lines if fold(x) == 1), key=digest)
                           if han(line) not in train for s in old.split_sentences(line)]}
    sources = [parse((TESTS / n).read_bytes(), f) for n, f in AGENCIES.items()]
    texts["news-dev"] = [((k, i), s) for i in range(100) for k, source in enumerate(sources) if i < len(source)
                         for s in old.split_sentences(source[i])[:12]]
    # The model can use Tatoeba. The parts of model_sources.tatoeba have no sentence in common.
    texts["tatoeba-dev"] = [(r, s) for r in tatoeba("develop") for s in old.split_sentences(r)]
    return {n: limited([(g, s) for g, s in rows if han(s) not in used], size) for n, rows in texts.items()}


class Rows(old.Model):
    """The same as Model, but from rows in memory."""
    def __init__(self, rows):
        self.base, self.sounds, self.pairs = {}, old.defaultdict(dict), old.defaultdict(dict)
        self.mass, self.heads, self.extra = old.defaultdict(float), old.defaultdict(list), {}
        for (context, word), score in rows.items():
            if context.startswith("@"):
                self.sounds[context[1:]][word] = score
            elif context.startswith("~"):
                self.extra[context[1:], word] = score + 1
            elif context:
                self.pairs[word][context] = score
                self.mass[context] += 10 ** score
            else:
                self.base[word] = score
                if len(word) > 1:
                    self.heads[word[:2]].append(word)
        self.discount(1)


def convert(model, method, rows):
    table, codes = old.read_table(method)
    keys = old.readings(table, codes) if method == "phonetic" else lambda run: [next(iter(codes[c])) for c in run]
    result = []
    for group, s in rows:
        runs = old.RUN.findall(s)
        if all(codes.get(c) for run in runs for c in run):
            result.append((group, runs, [old.decode(model, method, table, codes, keys(run)) for run in runs]))
    return result


def correct(result):
    return sum(a == b for _, runs, out in result for x, y in zip(runs, out) for a, b in zip(x, y))


COLLECTED = {}


def collected(options, skip):
    """Read and divide the texts only one time in each process."""
    key = options["limit"], options["once"], skip.__name__
    if key not in COLLECTED:
        COLLECTED[key] = builder.collect(builder.base_words(), options, skip)
    return COLLECTED[key]


def file_size(rows):
    with TemporaryDirectory() as folder, redirect_stdout(StringIO()):
        path = Path(folder) / "size.db"
        builder.write(rows, path)
        return path.stat().st_size


def develop(task):
    name, changes, texts = task
    options = {**builder.OPTIONS, **changes}
    rows = old_rows() if name == "A" else builder.model_rows(options, held_dev, collected(options, held_dev))
    model = Rows(rows)
    line = [name, file_size(rows)]
    results = [convert(model, method, t) for method in ("phonetic", "dayi2") for t in texts.values()]
    return line + list(map(correct, results)), results


# A is the model before the government news (commit 5081d7b). N has only MozTW and the news (commit cd11bdf).
# P is N without the scores of phrases. T is N and Tatoeba. F is T with less weight for the news. W is F with
# scripts/own_words.txt. J is F with the joined scores of phrases (--joined). The models S and E had five stories, which we do not use now. Commit 10d35b2 made them.
# The "-held" models do not contain the MozTW lines of the test.
BEFORE = {"tatoeba": 0, "weight": 1, "single": 1}
KINDS = {"N": BEFORE, "P": {**BEFORE, "phrases": None}, "T": {"weight": 1}, "F": {}, "W": {"own": True}, "J": {"joined": 0}}
VARIANTS = {name + end: (changes, bool(end)) for name, changes in KINDS.items() for end in ("", "-held")}


def never(line):
    return False


def make(name):
    changes, without = VARIANTS[name]
    skip = held if without else never
    options = {**builder.OPTIONS, **changes}
    builder.write(builder.model_rows(options, skip, collected(options, skip)), TESTS / f"model-{name}.db")


def test(size, last="W", output_file="language-model-own-words-results.json"):
    from evaluate_next_words import apart
    texts = apart(old.load_texts(size), "tatoeba")
    # A test sentence of six or more characters must not occur in the training texts.
    training = "|".join("|".join(old.RUN.findall(a)) for n in news() for a in articles(n))
    for name, rows in texts.items():
        same = [s for _, s in rows if len(han(s)) >= 6 and all(r in training for r in old.RUN.findall(s))]
        texts[name] = [(g, s) for g, s in rows if s not in set(same)]
        print(name, "sentences", len(rows), "removed because the news has them", len(same))
    with ProcessPoolExecutor(12) as pool:
        for name, result in pool.map(old.check, "AF" + last):
            print(name, {split: r[:4] for split, r in result.items()})
        tasks = [(k + ("-held" if t == "moztw-held" else ""), m, t, rows)
                 for m in old.METHODS for t, rows in texts.items() for k in "AF" + last]
        done = {(n[0], m, t): r for n, m, t, r in pool.map(old.measure, tasks)}
    saved = []
    for m in old.METHODS:
        for t in texts:
            for k in "AF" + last:
                r = done[k, m, t]
                truth, output = [["".join(x[i]) for x in r] for i in (1, 2)]
                row = dict(method=m, text=t, model=k, characters=sum(map(len, truth)), correct=correct(r), sentences=len(r),
                           whole=sum(x == y for x, y in zip(truth, output)), from_a=old.compare(done["A", m, t], r),
                           from_f=old.compare(done["F", m, t], r))
                saved.append(row)
                print(f"{m:9}{t:11}{k}{row['characters']:7}{len(r):6}  char {100 * row['correct'] / row['characters']:6.2f}"
                      f"  sentence {100 * row['whole'] / len(r):6.2f}"
                      "  from A {:+.2f}+-{:.2f} {:+.2f}+-{:.2f}".format(*row["from_a"])
                      + "  from F {:+.2f}+-{:.2f} {:+.2f}+-{:.2f}".format(*row["from_f"]), flush=True)
    (ROOT / "txt" / output_file).write_text(json.dumps(saved, indent=1) + "\n", "utf-8")


def lists():
    from compare_phrase_frequency import TERMS
    from report_model_source_differences import associated
    from urllib.request import urlopen
    import html
    models = {"A": old_rows()}
    for name in "NF":
        models[name] = {(c, w): s for c, w, s in database(TESTS / f"model-{name}.db")}
    lexicon = {w: log10(v[0] / 1e6) for w, v in builder.load_naer(read("naer")).items()
               if v[0] > 0 and builder.HAN.fullmatch(w)}
    associated(models, lexicon)
    words = {n: {w for c, w in rows if not c} for n, rows in models.items()}
    texts = {n: "|".join("|".join(old.RUN.findall(a)) for a in (moztw() if n == "moztw" else articles(n)))
             for n in ["moztw", *news()]}
    samples = {"terms": set(TERMS)}
    for year in (2025, 2026):
        raw = urlopen(f"https://trends.withgoogle.com/year-in-search/{year}/tw/", timeout=60).read().decode()
        found = {html.unescape(w) for w in re.findall(r'data-searchterms="([^"]+)"', raw)}
        samples[year] = {w for w in found if re.fullmatch("[\u3400-\u4dbf\u4e00-\u9fff]{2,4}", w)}
    for name, sample in samples.items():
        print(name, len(sample), {n: len(sample & w) for n, w in words.items()},
              "only A", sorted(sample & words["A"] - words["F"]), "only F", sorted(sample & words["F"] - words["A"]))
        print("  missing: count in the permitted texts / sources",
              {w: f"{sum(t.count(w) for t in texts.values())}/{sum(w in t for t in texts.values())}"
               for w in sorted(sample - words["F"])})


def names():
    """Look for names of persons in the new model.

    The list comes from the contact lines and from the titles in all texts.
    The output has only counts, and no names.
    """
    surname = "[" + "".join(sorted(builder.SURNAMES)) + "]"
    sign = re.compile(r"聯絡|連絡|電話|分機|傳真|[Ee]-?mail|信箱|撰稿|供稿|攝影|發稿|\d{2,4}-\d{3,4}")
    contact, title = set(), set()
    for source in news():
        for article in articles(source):
            for line in (line for line in article.splitlines() if sign.search(line) and len(han(line)) < 80):
                contact.update(re.findall(rf"(?:人|者|窗口|長|員|師|士|正)[\s:：、]*({surname}[\u4e00-\u9fff]{{2}})(?![\u4e00-\u9fff])", line))
        title |= builder.find_names(articles(source)).keys()
    rows = {(c, w) for c, w, _ in database(TESTS / "model-F.db")}
    before = old_rows()
    own = "|".join("|".join(old.RUN.findall(line)) for line in moztw())
    base = {w for w, v in builder.load_naer(read("naer")).items() if v[0] > 0}
    for label, group in (("contact lines", contact), ("titles", title - contact)):
        group = {n for n in group if len(n) == 3 and n not in base and not builder.COMMON & set(n[1:])}
        word = {n for n in group if ("", n) in rows}
        # A pair of the surname and the full given name shows the name. So does the full chain of characters.
        pair = {n for n in group if (n[0], n[1:]) in rows}
        chain = {n for n in group if {(n[0], n[1]), ("~" + n[0], n[1])} & rows and {(n[1], n[2]), ("~" + n[1], n[2])} & rows}
        print(label, "names", len(group), "as a word", len(word), "of these in model A", len({n for n in word if ("", n) in before}),
              "as a pair", len(pair), "as a chain", len(chain), "the chain is in MozTW", len({n for n in chain if n[:2] in own and n[1:] in own}))
    single = {(c, w) for c, w in rows if c in builder.SURNAMES and c not in builder.COMMON and c and c + w not in own}
    print("pairs that start with a surname and are not in MozTW", len(single))


def database(path):
    import sqlite3
    return sqlite3.connect(path.as_uri() + "?mode=ro", uri=True).execute("SELECT context,word,basescore FROM ngram")


def old_rows():
    return {(c, w): s for c, w, s in database(TESTS / "model-A.db")}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--develop", nargs="*", metavar="JSON")
    parser.add_argument("--build", nargs="*", metavar="NAME", help="make the models for --test and --lists (F, F-held, W and W-held)")
    parser.add_argument("--test", action="store_true")
    parser.add_argument("--joined", action="store_true", help="--test compares J, and not W")
    parser.add_argument("--lists", action="store_true")
    parser.add_argument("--names", action="store_true", help="count names of persons in the new model")
    parser.add_argument("--size", type=int, default=12000, help="characters of each text (--test uses 20000 or more)")
    args = parser.parse_args()
    if args.build is not None:
        with ProcessPoolExecutor(4) as pool:
            list(pool.map(make, args.build or ["F", "F-held", "W", "W-held"]))
    if args.test:
        test(max(args.size, 20000), *(("J", "language-model-joined-results.json") if args.joined else ()))
    if args.lists:
        lists()
    if args.names:
        names()
    if args.develop is not None:
        texts = development_texts(args.size)
        print({n: (len(r), sum(len(han(s)) for _, s in r)) for n, r in texts.items()})
        tasks = [(t, json.loads(t) if t != "A" else {}, texts) for t in args.develop or ["{}"]]
        with ProcessPoolExecutor(8) as pool:
            first = None
            for line, results in pool.map(develop, tasks):
                first = first or results
                # The change from the first model in the list, with the 95 percent range of chance, in points.
                change = ["{:+.2f}+-{:.2f}".format(*old.compare(x, y)[:2]) for x, y in zip(first, results)]
                print(*line, sum(line[2:5]), sum(line[5:]), *change, flush=True)
