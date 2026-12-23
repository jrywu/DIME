"""Check the joined scores of phrases (build_phrase_db.py --joined) in the model J against the model F.

Purpose: show the places of phrases in the word lists, the words that 注音 converts differently when the user types them
alone, the accuracy of the text directly after a changed phrase, and the hits of the associated phrases.
Use: first run python scripts/evaluate_release_model.py --build F F-held J J-held
     then python scripts/evaluate_joined_phrases.py            all checks
          python scripts/evaluate_joined_phrases.py --places   only the places and the 100 largest changes
The conversion test of all texts is python scripts/evaluate_release_model.py --test --joined --size 40000.
"""
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor
from math import sqrt
import sys

import evaluate_model_sources as old
import evaluate_release_model as release
from evaluate_next_words import apart, hits, positions, summary

NAMED = "不是 他的 還有 都會 很好 你好 就是 部長 委員 那麼 表示 不少 是不 的人 的問題 我不 天都 日至".split()


def load(name):
    return {(c, w): s for c, w, s in release.database(release.TESTS / f"model-{name}.db")}


def places(first, second):
    """Print the score and the place: in all words of two or more characters, and in those with the same first character."""
    def order(rows):
        result, count, heads = {}, 0, defaultdict(int)
        for word in sorted((w for c, w in rows if not c and len(w) > 1), key=lambda w: (-rows["", w], w)):
            count += 1
            heads[word[0]] += 1
            result[word] = f"{count:,}", heads[word[0]]
        return result
    before, after = order(first), order(second)
    for word in NAMED:
        if word in before:
            print(f"{word} {first['', word]:.2f} > {second['', word]:.2f}  all {before[word][0]} > {after[word][0]}"
                  f"  same first character {before[word][1]} > {after[word][1]}")
        else:
            print(word, "is not a row")
    changed = sorted((w for w in before if first["", w] != second["", w]), key=lambda w: (first["", w] - second["", w], w))
    print("changed", len(changed))
    print("  ".join(f"{w} {first['', w]:.1f}>{second['', w]:.1f}" for w in changed[:100]))
    top = lambda place: {w for w in place if int(place[w][0].replace(",", "")) <= 500}
    print("new in the first 500:", " ".join(sorted(top(after) - top(before), key=lambda w: -second["", w])))


def associated(*models):
    """Print how often the text continues with one of the first 1, 5 or 10 associated phrases of the last character."""
    texts = apart(old.load_texts(40000), "tatoeba")
    lists = {}
    for name in models:
        rows, items = load(name), defaultdict(list)
        for context, word in rows:
            if not context and len(word) > 1:
                items[word[0]].append((-rows["", word], word))
        lists[name] = {head: [w[1:] for _, w in sorted(found)[:10]] for head, found in items.items()}
    for text in ("news", "moztw-held", "tatoeba"):
        places = positions(texts[text])["character"]
        before, after = (hits(lists[n + ("-held" if text == "moztw-held" else "")], places) for n in "FJ")
        print(f"associated phrases {text:11}{len(places):7}  F {summary(before, before)}  J {summary(before, after)}")


def alone(task):
    name, keys = task
    table, codes = old.read_table("phonetic")
    model = old.Model(name)
    return [old.decode(model, "phonetic", table, codes, k.split()) for k in keys]


def words(pool, rows):
    table, _ = old.read_table("phonetic")
    listed = defaultdict(set)
    for context, word in rows:
        if context[:1] == "@" and 2 <= len(word) <= 4 and all(k in table for k in context[1:].lower().split()):
            listed[context[1:].lower()].add(word)
    keys = sorted(listed)
    parts = [keys[i::12] for i in range(12)]
    first, second = ([w for part in pool.map(alone, [(name, p) for p in parts]) for w in part] for name in "FJ")
    keys = [k for part in parts for k in part]
    print("key sequences", len(keys), "result is a listed word: F", sum(w in listed[k] for k, w in zip(keys, first)),
          "J", sum(w in listed[k] for k, w in zip(keys, second)))
    for k, a, b in zip(keys, first, second):
        if a != b:
            print(" ", k, a, ">", b, "| listed:", " ".join(sorted(listed[k])))


def measure(task):
    return old.measure(task)[3]


def following(pool, changed, size=40000):
    texts = apart(old.load_texts(size), "tatoeba")
    jobs = [(name + ("-held" if t == "moztw-held" else ""), method, t, rows[i::4]) for method in old.METHODS
            for t, rows in texts.items() if not t.startswith("gsd") for name in "FJ" for i in range(4)]
    done = defaultdict(list)
    for (name, method, *_), result in zip(jobs, pool.map(measure, jobs)):
        done[name[0], method] += result
    for method in old.METHODS:
        groups, right, found = defaultdict(lambda: [0, 0]), [0, 0], [0, 0, 0]
        for (group, runs, first), (_, _, second) in zip(done["F", method], done["J", method], strict=True):
            for text, a, b in zip(runs, first, second):
                near = set()
                for i in range(len(text)):
                    for j in range(i + 2, min(len(text), i + 4) + 1):
                        if text[i:j] in changed:
                            near |= set(range(j, min(len(text), j + 4)))
                            found = [found[0] + 1, found[1] + (a[i:j] == text[i:j]), found[2] + (b[i:j] == text[i:j])]
                for n in near:
                    hits = a[n] == text[n], b[n] == text[n]
                    right = [right[0] + hits[0], right[1] + hits[1]]
                    groups[group][0] += hits[1] - hits[0]
                    groups[group][1] += 1
        total = sum(n for _, n in groups.values())
        change = (right[1] - right[0]) / total
        error = sqrt(sum((d - change * n) ** 2 for d, n in groups.values())) / total
        print(f"{method:9} changed phrases in the text {found[0]}, correct F {found[1]} J {found[2]} | next 4 characters {total},"
              f" correct F {right[0]} J {right[1]}, change {100 * change:+.3f}+-{196 * error:.3f}")


if __name__ == "__main__":
    first, second = load("F"), load("J")
    places(first, second)
    associated("F", "J", "F-held", "J-held")
    if "--places" not in sys.argv:
        with ProcessPoolExecutor(12) as pool:
            words(pool, first)
            following(pool, {w for c, w in first if not c and first[c, w] != second[c, w]})
