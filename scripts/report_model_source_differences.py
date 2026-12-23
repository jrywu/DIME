"""List what UD Chinese-GSD adds to the language model, and how the associated phrases change.

Purpose: count the words, pairs and scores that come from GSD, and compare the first ten associated phrases.
Use: first run build_model_source_variants.py. Then run python scripts/report_model_source_differences.py [--examples].
  --examples   print sentences that change between A and B. This needs the output of evaluate_model_sources.py.
"""
from collections import Counter, defaultdict
from math import log10
import json
import sqlite3
import sys

import build_phrase_db as base
from build_model_source_variants import RUN, WORK, digest, fetch, gsd, han, sentences
from compare_phrase_frequency import load_naer


def rows(name):
    db = sqlite3.connect((WORK / f"model-{name}.db").as_uri() + "?mode=ro", uri=True)
    result = {(c, w): s for c, w, s in db.execute("SELECT context,word,basescore FROM ngram")}
    db.close()
    return result


def kind(context):
    return {"": "words", "@": "readings", "~": "extra character pairs"}.get(context[:1], "word pairs")


def contribution(a, b, lexicon):
    counts, pairs, neighbors = {}, {}, {}
    both = list(sentences("A", False)(lexicon))
    size = len(list(sentences("B", False)(lexicon)))
    for name, part in (("MozTW", both[:size]), ("GSD", both[size:])):
        counts[name] = Counter(w for words in part for w in words if base.HAN.fullmatch(w))
        pairs[name] = Counter((x, y) for words in part for x, y in zip(words, words[1:])
                              if base.HAN.fullmatch(x) and base.HAN.fullmatch(y))
        neighbors[name] = Counter()
        for words in part:
            base.count_neighbors(words, neighbors[name])
        characters = sum(len(han("".join(words))) for words in part)
        print(name, "characters", characters, "words", counts[name].total(), "different", len(counts[name]),
              "pairs", pairs[name].total(), "different", len(pairs[name]),
              "character pairs", neighbors[name].total(), "different", len(neighbors[name]))
    new = [w for w in counts["GSD"] if w not in lexicon and w not in counts["MozTW"]]
    print("words only in GSD", len(new), "count", sum(counts["GSD"][w] for w in new),
          sorted(new, key=lambda w: (-counts["GSD"][w], w))[:30])
    only = [p for p in pairs["GSD"] if p not in pairs["MozTW"]]
    print("pairs only in GSD", len(only), "count", sum(pairs["GSD"][p] for p in only),
          "one time", sum(pairs["GSD"][p] == 1 for p in only), "three or more", sum(pairs["GSD"][p] >= 3 for p in only))
    print("in both", len(pairs["GSD"].keys() & pairs["MozTW"].keys()),
          sorted(((pairs["GSD"][p], *p) for p in only), reverse=True)[:30])
    print("character pairs only in GSD", len(neighbors["GSD"].keys() - neighbors["MozTW"].keys()))
    for group in ("words", "word pairs", "extra character pairs", "readings"):
        x = {k: v for k, v in a.items() if kind(k[0]) == group}
        y = {k: v for k, v in b.items() if kind(k[0]) == group}
        shared = x.keys() & y.keys()
        print(group, "A", len(x), "B", len(y), "only A", len(x.keys() - y.keys()), "only B", len(y.keys() - x.keys()),
              "other score", sum(abs(x[k] - y[k]) > 1e-12 for k in shared))


def associated(models, lexicon):
    frequency = Counter()
    for word, score in lexicon.items():
        for char in word:
            frequency[char] += 10 ** score
    top = [c for c, _ in sorted(frequency.items(), key=lambda x: (-x[1], x[0]))[:2000]]
    lists = {}
    for name, data in models.items():
        words, following = defaultdict(list), defaultdict(list)
        for (context, word), score in data.items():
            if not context and len(word) > 1:
                words[word[0]].append((-score, word))
            elif len(context) == 1 and context not in "@~":
                following[context].append((-score, word))
        lists[name] = {"completion": {c: [w for _, w in sorted(words[c])[:10]] for c in top},
                       "next word": {c: [w for _, w in sorted(following[c])[:10]] for c in top}}
    for other in list(models)[1:]:
        for view in ("completion", "next word"):
            x, y = lists["A"][view], lists[other][view]
            lost = [len(set(x[c]) - set(y[c])) for c in top]
            places = sum(len(x[c]) for c in top)
            print(f"A-{other}", view, "places", places, "replaced", sum(lost), f"{100 * sum(lost) / places:.2f}%",
                  "characters with a changed set", sum(set(x[c]) != set(y[c]) for c in top),
                  "changed set or order", sum(x[c] != y[c] for c in top),
                  "changed first item", sum(x[c][:1] != y[c][:1] for c in top),
                  "five or more replaced", sum(n >= 5 for n in lost), "average items", places / 2000,
                  "in", other, sum(len(y[c]) for c in top) / 2000)
            changed = [c for c in top if set(x[c]) != set(y[c])]
            print("  ", [(c, "-" + " ".join(set(x[c]) - set(y[c])), "+" + " ".join(set(y[c]) - set(x[c]))) for c in changed[:6]])


def examples():
    outputs = json.loads((WORK / "phonetic-outputs.json").read_text("utf-8"))
    for better in (False, True):
        found = {}
        for text in ("moztw-held", "news", "tatoeba", "gsd-test"):
            for (truth, a), (_, b) in zip(outputs[text + "/A"], outputs[text + "/B"]):
                for t, x, y in zip(truth.split("|"), a.split("|"), b.split("|")):
                    good, bad = (y, x) if better else (x, y)
                    if good == t != bad and 3 <= len(t) <= 14:
                        found[t] = (text, x, y)
        print("better" if better else "worse", Counter(v[0] for v in found.values()))
        # The hash order prevents a choice by hand.
        for t in sorted(found, key=digest)[:60]:
            print(f"  {found[t][0]:11}{t}  A {found[t][1]}  B {found[t][2]}")


if __name__ == "__main__":
    if "--examples" in sys.argv:
        examples()
    else:
        lexicon = {w: log10(v[0] / 1e6) for w, v in load_naer().items() if v[0] > 0 and base.HAN.fullmatch(w)}
        models = {name: rows(name) for name in "ABCD"}
        contribution(models["A"], models["B"], lexicon)
        associated(models, lexicon)
