"""Compare language models from different sources with the conversion rules of DIME.

Purpose: measure the accuracy with and without UD Chinese-GSD, for four input methods and several texts.
Use: first run build_model_source_variants.py. Then run python scripts/evaluate_model_sources.py [options].
  --check      repeat the documented test of evaluate_phonetic.py (4,752 and 4,412 correct characters)
  --tune       compare the reading bonus and the pair discount on held-out MozTW text, without GSD
  --size N     number of Chinese characters of each text (default 20000)
The results go to txt/language-model-without-gsd-results.json. The converted text goes to build/model-tests for the examples.
Dayi needs TableTextServiceDaYi.txt of Windows. The script only reads it.
"""
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor
from math import log10, sqrt
from pathlib import Path
import argparse
import bz2
import json
import os
import re
import sqlite3

from build_model_source_variants import RUN, WORK, articles, digest, fetch, gsd, han, held_out, moztw
from build_phrase_db import ROOT

TATOEBA = "https://downloads.tatoeba.org/exports/per_language/cmn/cmn_sentences_detailed.tsv.bz2"
MAPPINGS = "https://raw.githubusercontent.com/openvanilla/McBopomofo/154a5537b6e2/Source/Data/BPMFMappings.txt"
WINDOWS_DAYI = Path(os.environ.get("ProgramW6432", r"C:\Program Files")) / "Windows NT/TableTextService/TableTextServiceDaYi.txt"
METHODS = ("phonetic", "dayi", "dayi2", "array")


def big5(char):
    return len(char) == 1 and RUN.fullmatch(char) and char.encode("cp950", "ignore")


def read_table(method):
    """Return the candidates of each code, and the codes of each character in table order."""
    if method == "phonetic":
        text = (ROOT / "installer/bpmf-ext.cin").read_text("utf-16").split("%chardef begin")[-1]
        rows = re.findall(r'^"([^"]+)"\s+"(.)"', text, re.M)
    elif method == "array":
        text = (ROOT / "installer/Array.cin").read_text("utf-16").split("%chardef begin")[-1].split("%chardef end")[0]
        rows = re.findall(r'^"?([^"\s]+)"?\s+"?(.)"?\s*$', text, re.M)
    else:
        text = WINDOWS_DAYI.read_text("utf-16").split("\n[Text]")[1].split("\n[")[0]
        rows = re.findall(r'^"(.+?)"="(.+?)"\s*$', text, re.M)
    table, codes = defaultdict(list), defaultdict(dict)
    for code, char in rows:
        code = code.lower()
        if method == "dayi2" and len(code) > 2:
            code = code[0] + code[-1]
        if big5(char) and code not in codes[char]:
            table[code].append(char)
            codes[char][code] = 1 / len(table[code])
    return table, codes


class Model:
    def __init__(self, name):
        self.base, self.sounds, self.pairs = {}, defaultdict(dict), defaultdict(dict)
        self.mass, self.heads, self.extra = defaultdict(float), defaultdict(list), {}
        db = sqlite3.connect((WORK / f"model-{name}.db").as_uri() + "?mode=ro", uri=True)
        for context, word, score in db.execute("SELECT context,word,basescore FROM ngram"):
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
        db.close()
        self.discount(1)

    def discount(self, value):
        for (a, b), score in self.extra.items():
            if value is None:
                self.pairs[b].pop(a, None)
            else:
                self.pairs[b][a] = score - value


def decode(model, method, table, codes, keys, bonus=0.75, phrase=None, link=None):
    """Convert one run of keys. The rules are the same as in Graph of src/SmartSelection.h.

    phrase(word, keys) can give another score for a phrase of the empty context. None removes the phrase.
    link(word, keys) can give a deduction for a pair, if no reading row has the word for these keys.
    """
    phonetic = method == "phonetic"
    scores, fallback, evidence, partial = [{}], [(0, "")], [False], []
    lists = [table[k] for k in keys]
    sets = [set(x) for x in lists]
    for i, key in enumerate(keys):
        layer = {}
        for char in lists[i]:
            value = model.base.get(char, -10)
            if phonetic and char in model.base:
                ranks = codes[char]
                value += log10(ranks[key] / sum(ranks.values()))
            layer[char] = value
        found = method == "dayi2"
        longer = [(w, n + 1) for w, n in partial if w[n] in sets[i]]
        if i:
            for a in lists[i - 1]:
                for b in lists[i]:
                    longer += [(w, 2) for w in model.heads.get(a + b, ())]
        partial, listed = [], set()
        for word, n in longer:
            if len(word) == n:
                value = phrase(word, keys[i + 1 - n:i + 1]) if phrase else model.base[word]
                if value is not None:
                    layer[word] = value
                    found = True
            else:
                partial.append((word, n))
        if phonetic:
            for start in range(max(0, i - 7), i):
                for word, score in model.sounds.get(" ".join(keys[start:i + 1]), {}).items():
                    if all(c in sets[start + n] for n, c in enumerate(word)):
                        layer[word] = max(layer.get(word, -100), score + bonus)
                        listed.add(word)
                        found = True
        current = {}
        for word, score in layer.items():
            start = i + 1 - len(word)
            prior, prev = fallback[start]
            top, linked = prior + score, False
            if start:
                pairs, history = model.pairs.get(word, {}), scores[start]
                cost = link(word, keys[start:i + 1]) if link and word not in listed else 0
                small, other = (pairs, history) if len(pairs) < len(history) else (history, pairs)
                for left in small:
                    if left in other:
                        found = True
                        value = history[left][0] + pairs[left] + cost
                        if value > top:
                            top, prev, linked = value, left, True
            current[word] = top, prev, linked
        scores.append(current)
        evidence.append(found)
        fallback.append(max((v[0] + log10(max(.001, 1 - model.mass.get(w, 0))), w) for w, v in current.items()))
    i = len(keys)
    word = max(scores[i], key=lambda w: scores[i][w][0])
    result, linked = "", False
    while i:
        result = (word if linked or evidence[i] else lists[i - 1][0]) + result
        _, prev, linked = scores[i][word]
        i -= len(word)
        word = prev
    return result


def readings(table, codes):
    """Return a function that gives a reading for each character. The longest listed word decides."""
    text = (ROOT / "installer/bpmf-ext.cin").read_text("utf-16").split("%keyname end")[0]
    names = {v: k for k, v in re.findall(r'^"([^"]+)"\s+"(.)"', text, re.M)}
    words = {}
    for line in fetch("mappings", MAPPINGS, "ce9336fa2a7ecc76").decode("utf-8-sig").splitlines():
        word, *sounds = line.split() or [""]
        if len(word) > 1 and len(word) == len(sounds) and all(c in names for s in sounds for c in s):
            keys = ["".join(names[c] for c in s).lower() for s in sounds]
            if all(k in codes.get(c, ()) for c, k in zip(word, keys)):
                words.setdefault(word, keys)
    first = {c: max(r, key=r.get) for c, r in codes.items() if r}

    def convert(run):
        keys, i = [], 0
        while i < len(run):
            size = next((n for n in range(min(8, len(run) - i), 1, -1) if run[i:i + n] in words), 1)
            keys += words[run[i:i + size]] if size > 1 else [first[run[i]]]
            i += size
        return keys
    return convert


def split_sentences(text):
    return [s for s in re.split(r"[。！？；!?;\n\r]+", text) if len(han(s)) >= 2]


def load_texts(size):
    """Return name -> [(group, sentence)]. Sentences of one group are not independent."""
    train = {han(line) for line in moztw() if not held_out(line)}
    everything = train | {han(line) for line in moztw()}
    texts = {}
    for split in ("dev", "test"):
        lines = re.findall(r"^# text = (.*)$", gsd(split), re.M)
        texts["gsd-" + split] = [(i, s) for i, line in enumerate(lines) for s in split_sentences(line)]
    seen, rows = set(), []
    for line in sorted(filter(held_out, moztw()), key=digest):
        if han(line) not in train | seen:
            seen.add(han(line))
            rows += [(line, s) for s in split_sentences(line)]
    texts["moztw-held"] = rows
    # Take the agencies in turn. No model uses these agencies.
    sources = [articles(n) for n in ("sinica", "mofa", "ey", "mac")]
    texts["news"] = [((k, i), s) for i in range(400) for k, source in enumerate(sources) if i < len(source)
                     for s in split_sentences(source[i])[:8] if han(s) not in everything]
    changed = dict(re.findall(r'^"?(.)"?\s+"?(.)"?\s*$', (ROOT / "installer/TCSC.cin").read_text("utf-16"), re.M))
    rows = {line.split("\t")[2] for line in bz2.decompress(fetch("tatoeba", TATOEBA)).decode().splitlines()}
    texts["tatoeba"] = [(r, s) for r in sorted(rows, key=digest) if han(r) not in everything
                        and any(changed.get(c, c) != c for c in r) for s in split_sentences(r)]
    result = {}
    for name, rows in texts.items():
        total, result[name] = 0, []
        for group, s in rows:
            if all(big5(c) for c in han(s)) and total < size:
                total += len(han(s))
                result[name].append((str(group), s))
    return result


def fragments(text, codes):
    """Yield the runs of the documented test: characters with one reading, three or more in sequence."""
    for sentence in re.findall(r"^# text = (.*)$", text, re.M):
        part = ""
        for ch in sentence + " ":
            if "\u4e00" <= ch <= "\u9fff" and len(codes.get(ch, ())) == 1:
                part += ch
            else:
                if len(part) >= 3:
                    yield part
                part = ""


def check(name):
    table, codes = read_table("phonetic")
    model = Model(name)
    result = {}
    for split in ("dev", "test"):
        parts = list(fragments(gsd(split), codes))
        hits = [sum(a == b for a, b in zip(p, decode(model, "phonetic", table, codes, [next(iter(codes[c])) for c in p])))
                for p in parts]
        result[split] = [sum(hits), sum(map(len, parts)), sum(h == len(p) for h, p in zip(hits, parts)), len(parts), hits]
    return name, result


def tune(task):
    name, bonus, discount, size = task
    table, codes = read_table("phonetic")
    convert, model = readings(table, codes), Model(name)
    model.discount(discount)
    hits = total = 0
    for _, s in load_texts(size)["moztw-held"]:
        for run in RUN.findall(s):
            if all(c in codes for c in run):
                hits += sum(a == b for a, b in zip(run, decode(model, "phonetic", table, codes, convert(run), bonus)))
                total += len(run)
    return bonus, discount, hits, total


def measure(task):
    name, method, text, rows = task
    table, codes = read_table(method)
    convert = readings(table, codes) if method == "phonetic" else lambda run: [next(iter(codes[c])) for c in run]
    model, result = Model(name), []
    for group, s in rows:
        runs = RUN.findall(s)
        if all(codes.get(c) for run in runs for c in run):
            output = [decode(model, method, table, codes, convert(run)) for run in runs]
            result.append((group, runs, output))
    return name, method, text, result


def compare(first, second):
    """Return the change of the character and sentence accuracy in points, with the 95 percent range of chance."""
    answer = []
    for kind in ("characters", "sentences"):
        groups = defaultdict(lambda: [0, 0])
        for (g, runs, a), (_, _, b) in zip(first, second, strict=True):
            truth, a, b = "".join(runs), "".join(a), "".join(b)
            if kind == "characters":
                groups[g][0] += sum(x == t for x, t in zip(b, truth)) - sum(x == t for x, t in zip(a, truth))
                groups[g][1] += len(truth)
            else:
                groups[g][0] += (b == truth) - (a == truth)
                groups[g][1] += 1
        total = sum(n for _, n in groups.values())
        change = sum(d for d, _ in groups.values()) / total
        error = sqrt(sum((d - change * n) ** 2 for d, n in groups.values())) / total
        answer += [100 * change, 196 * error]
    return answer


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--tune", action="store_true")
    parser.add_argument("--size", type=int, default=20000)
    args = parser.parse_args()
    fetch("mappings", MAPPINGS, "ce9336fa2a7ecc76")
    with ProcessPoolExecutor(8) as pool:
        if args.check:
            known = {}
            for name, r in pool.map(check, "ABCD"):
                known[name] = r
                for split in r:
                    hits, total, full, parts, each = r[split]
                    diff = [b - a for a, b in zip(known["A"][split][4], each)]
                    mean = sum(diff) / len(diff)
                    error = 1.96 * sqrt(sum((d - mean) ** 2 for d in diff))
                    print(name, split, f"{hits}/{total}", f"{full}/{parts}", f"change {sum(diff)} +- {error:.0f}")
            return
        if args.tune:
            grid = [("B-held", b, d, args.size) for b in (.25, .75, 1.25) for d in (None, .5, 1, 2)]
            for r in pool.map(tune, grid):
                print(*r, flush=True)
            return
        texts = load_texts(args.size)
        tasks = [(k + ("-held" if t == "moztw-held" else ""), m, t, rows)
                 for m in METHODS for t, rows in texts.items() for k in "ABCD"]
        done = {(n[0], m, t): r for n, m, t, r in pool.map(measure, tasks)}
    saved = []
    for m in METHODS:
        for t in texts:
            for k in "ABCD":
                r = done[k, m, t]
                truth = ["".join(x[1]) for x in r]
                output = ["".join(x[2]) for x in r]
                chars = sum(map(len, truth))
                hits = sum(a == b for x, y in zip(truth, output) for a, b in zip(x, y))
                full = sum(x == y for x, y in zip(truth, output))
                row = dict(method=m, text=t, model=k, characters=chars, correct=hits, sentences=len(r), whole=full,
                           from_a=compare(done["A", m, t], r), from_b=compare(done["B", m, t], r))
                saved.append(row)
                print(f"{m:9}{t:11}{k} {chars:6}{len(r):6}  char {100*hits/chars:6.2f}  sentence {100*full/len(r):6.2f}"
                      "  from A {:+.2f}+-{:.2f} {:+.2f}+-{:.2f}".format(*row["from_a"])
                      + "  from B {:+.2f}+-{:.2f} {:+.2f}+-{:.2f}".format(*row["from_b"]), flush=True)
    folder = ROOT / "txt"
    folder.mkdir(exist_ok=True)
    (folder / "language-model-without-gsd-results.json").write_text(json.dumps(saved, indent=1) + "\n", "utf-8")
    outputs = {f"{t}/{k}": [["|".join(x[1]), "|".join(x[2])] for x in done[k, "phonetic", t]] for t in texts for k in "AB"}
    (WORK / "phonetic-outputs.json").write_text(json.dumps(outputs, ensure_ascii=False), "utf-8")


if __name__ == "__main__":
    main()
