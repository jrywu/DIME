"""Measure the next-word lists: how often is the next text in the first 1, 5 or 10 items of the list?

Purpose: compare the lists of the old model, the present model and the options of build_phrase_db.py.
Use: python scripts/evaluate_next_words.py [--develop '<JSON options>' ...]    the development texts, for the selection
     python scripts/evaluate_next_words.py --test                              the test texts, one time after the selection
     python scripts/evaluate_next_words.py --mix NAME                          lists of a model file with other rules of order
A name with no "{" is the file build/model-tests/model-NAME.db. First make the files, see scripts/evaluate_release_model.py.

"character": the list after each character of the text. "word": the list after each word of two or more characters.
An item is correct if the text continues with it. A position with no list is not correct.
"""
from concurrent.futures import ProcessPoolExecutor
from collections import defaultdict
from math import sqrt
import argparse
import json
import re

import build_phrase_db as builder
import evaluate_model_sources as old
import evaluate_release_model as release
from model_sources import RUN, han, tatoeba

FIRST = (1, 5, 10)


def positions(rows):
    """Return kind -> [(group, context, following text)]."""
    base, result = builder.base_words(), {"character": [], "word": []}
    for group, sentence in rows:
        for run in RUN.findall(sentence):
            result["character"] += [(group, run[i - 1], run[i:i + 8]) for i in range(1, len(run))]
            end = 0
            for word in builder.segment(run, base):
                end += len(word)
                if len(word) > 1 and end < len(run):
                    result["word"].append((group, word, run[end:end + 8]))
    return result


def pair_lists(rows):
    lists = defaultdict(list)
    for (context, word), score in rows.items():
        if context and context[0] not in "@~":
            lists[context].append((-score, word))
    return {context: [w for _, w in sorted(items)[:10]] for context, items in lists.items()}


def mixed_lists(rows, weight, root, completion=True):
    """Put the ends of longer words and the next words into one list, as the related table of LIME does."""
    lists, mass = defaultdict(lambda: defaultdict(float)), defaultdict(float)
    for (context, word), score in rows.items():
        if context == "":
            for i in range(1, len(word) + 1):
                mass[word[:i]] += 10 ** score
    for (context, word), score in rows.items():
        if context == "" and completion:
            for i in range(1, len(word)):
                item = lists[word[:i]]
                item[word[i:]] = max(item[word[i:]], 10 ** score / mass[word[:i]])
        elif context and context[0] not in "@~":
            lists[context][word] = max(lists[context][word], weight * 10 ** score)
    return {c: sorted(items, key=lambda w: (-items[w] * (sqrt(len(w)) if root else 1), w))[:10] for c, items in lists.items()}


def windows_lists():
    """The list that DIME shows now, if there is no Phrase.cin: the section [Phrase] of Windows. It has only characters."""
    section = old.WINDOWS_DAYI.read_text("utf-16").split("[Phrase]")[1].split("\n[")[0]
    lists = defaultdict(list)
    for line in section.splitlines():
        first, *items = re.findall(r'"([^"]*)"', line) or [""]
        lists[first] += items
    return {context: list(dict.fromkeys(items))[:10] for context, items in lists.items()}


def hits(lists, rows):
    """Return (group, hit in the first 1, 5, 10) for each position."""
    result = []
    for group, context, text in rows:
        place = next((i for i, w in enumerate(lists.get(context, ())) if text.startswith(w)), 99)
        result.append((group, *(place < n for n in FIRST)))
    return result


def summary(first, second):
    parts = []
    for k in range(1, 4):
        groups = defaultdict(lambda: [0, 0])
        for a, b in zip(first, second, strict=True):
            groups[a[0]][0] += b[k] - a[k]
            groups[a[0]][1] += 1
        total = len(second)
        change = sum(d for d, _ in groups.values()) / total
        error = sqrt(sum((d - change * n) ** 2 for d, n in groups.values())) / total
        parts.append(f"{100 * sum(r[k] for r in second) / total:6.2f} ({100 * change:+.2f}+-{196 * error:.2f})")
    return " ".join(parts)


def load(name, held):
    if name.startswith("{"):
        options = {**builder.OPTIONS, **json.loads(name)}
        return builder.model_rows(options, held, release.collected(options, held))
    return {(c, w): s for c, w, s in release.database(release.TESTS / f"model-{name}.db")}


def task(job):
    name, texts, held = job
    lists = pair_lists(load(name, held))
    return name, {(t, kind): hits(lists, rows) for t, kinds in texts.items() for kind, rows in kinds.items()}


def show(results):
    first = None
    for name, result in results:
        first = first or result
        for key, rows in result.items():
            print(f"{name[:70]:40} {key[0]:12} {key[1]:10} {len(rows):6} {summary(first[key], rows)}", flush=True)


def test_texts(size=20000):
    texts = apart(old.load_texts(size), "tatoeba")
    return {t: texts[t] for t in ("news", "moztw-held", "tatoeba")}


def apart(texts, name):
    """Remove the sentences of Tatoeba that are almost the same as a sentence of the model."""
    seen = "|".join(han(line) for line in tatoeba())
    return {**texts, name: [(g, s) for g, s in texts[name] if not near(han(s), seen)]}


def near(text, seen):
    # More than half of the sentence is one piece of a sentence of the model.
    n = max(4, len(text) // 2 + 1)
    return any(text[i:i + n] in seen for i in range(max(1, len(text) - n + 1)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--develop", nargs="*", metavar="JSON", default=[])
    parser.add_argument("--test", nargs="*", metavar="NAME")
    parser.add_argument("--mix", metavar="NAME")
    args = parser.parse_args()
    if args.test is not None:
        texts = {t: positions(rows) for t, rows in test_texts().items()}
        names = args.test or ["A", "N"]
        with ProcessPoolExecutor(6) as pool:
            for t, kinds in texts.items():
                jobs = [(n + ("-held" if t == "moztw-held" else ""), {t: kinds}, None) for n in names]
                show(pool.map(task, jobs))
    else:
        texts = {t: positions(rows) for t, rows in apart(release.development_texts(20000), "tatoeba-dev").items()}
        if args.mix:
            rows = load(args.mix, release.held_dev)
            lists = {"pairs": pair_lists(rows), "pairs, root": mixed_lists(rows, 1, True, False),
                     "Windows": windows_lists()}
            for weight in (0.1, 0.3, 1):
                for root in (False, True):
                    lists[f"mixed {weight}{', root' if root else ''}"] = mixed_lists(rows, weight, root)
            show((n, {(t, k): hits(l, r) for t, kinds in texts.items() for k, r in kinds.items()}) for n, l in lists.items())
        else:
            jobs = [(n, texts, release.held_dev) for n in args.develop]
            with ProcessPoolExecutor(8) as pool:
                show(pool.map(task, jobs))
