"""Compare corrections for phrases that match a rare reading in 注音, for example the keys of 拖地 give 他的.

Purpose: count the words that lose their first place, and measure the accuracy for each solution.
Use: python scripts/evaluate_rare_readings.py [--model F] [--words] [--texts] [--size 40000]
     --words types each listed word alone, --texts converts the neutral test texts. Without both, the script does both.
Make the models first, see scripts/evaluate_release_model.py. A is the trial of DIME 38de728, F is the present model.

Solutions:
  now       the present engine
  rows      a phrase needs a reading row (@)
  rows-any  a phrase needs a reading row, if the word has one for other keys
  data      no change of the engine: the best listed word gets a reading row above each phrase that is not listed
  phrase    a phrase of the empty context gets the reading shares of its characters
  both      the same, and a pair gets the shares of its second word (the proposal, txt/lime-core-phrase-readings.patch)
  shares    the present engine with the reading shares of LIME, from the phrases of the model
  both+     the solution "both" with the shares of LIME
"""
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor
from math import log10
import argparse

import evaluate_model_sources as old
from evaluate_next_words import apart

SOLUTIONS = ["now", "rows", "rows-any", "data", "phrase", "both", "shares", "both+"]
SINGLE = dict(的="2k7", 個="ek4", 了="xk7", 一="u", 不="1j4")
TABLE, CODES = old.read_table("phonetic")
MODELS = {}


def ranks():
    """The shares of DIME: the place of the character in the list of each reading."""
    return {c: {k: v / sum(r.values()) for k, v in r.items()} for c, r in CODES.items() if r}


def lime_shares(model):
    """The method of LIME: phrases with a known reading give the shares. Each other reading gets 1/1000 or more."""
    phrases, shares = defaultdict(list), ranks()
    for keys, words in model.sounds.items():
        keys = keys.split()
        for word in words:
            if len(word) == len(keys) > 1 and all(k in CODES.get(c, ()) for c, k in zip(word, keys)):
                phrases[word].append(keys)
    for _ in range(6):
        found = defaultdict(lambda: defaultdict(float))
        for word, readings in phrases.items():
            parts = []
            for keys in readings:
                part = 1.0
                for c, k in zip(word, keys):
                    part *= shares[c][k]
                parts.append(part)
            for keys, part in zip(readings, parts):
                for c, k in zip(word, keys):
                    found[c][k] += 10 ** model.base.get(word, -7.5) * part / sum(parts)
        for c, r in found.items():
            shares[c] = {k: max(r.get(k, 0) / sum(r.values()), 0.001) for k in shares[c]}
    for c, key in SINGLE.items():
        shares[c] = {k: 1 if k == key else 0.001 for k in shares[c]}
    return {c: {k: v / sum(r.values()) for k, v in r.items()} for c, r in shares.items()}


def raise_rows(model):
    for keys, words in model.sounds.items():
        parts = keys.split()
        if len(parts) < 2 or any(k not in TABLE for k in parts):
            continue
        used = {w: max(s + 0.75, model.base.get(w, -99)) for w, s in words.items()}
        best, choices = max(used, key=used.get), [set(TABLE[k]) for k in parts]
        top = max((model.base[w] for a in choices[0] for b in choices[1] for w in model.heads.get(a + b, ())
                   if len(w) == len(parts) and w not in words and all(c in s for c, s in zip(w, choices))), default=-99)
        if top >= used[best]:
            words[best] = top + 0.01 - 0.75


def prepare(name, solution):
    if (name, solution) not in MODELS:
        model = old.Model(name)
        if solution == "data":
            raise_rows(model)
        shares = lime_shares(model) if solution in ("shares", "both+") else ranks()
        cost = lambda word, keys: sum(log10(shares[c][k]) for c, k in zip(word, keys))
        listed = {w for words in model.sounds.values() for w in words} if solution == "rows-any" else ()
        phrase = {"rows": lambda word, keys: None,
                  "rows-any": lambda word, keys: None if word in listed else model.base[word]}.get(solution)
        if solution in ("phrase", "both", "both+"):
            phrase = lambda word, keys: model.base[word] + cost(word, keys)
        MODELS[name, solution] = model, defaultdict(dict, shares), phrase, cost if solution in ("both", "both+") else None
    return MODELS[name, solution]


def convert(name, solution, keys):
    model, shares, phrase, link = prepare(name, solution)
    return old.decode(model, "phonetic", TABLE, shares, keys, phrase=phrase, link=link)


def type_words(task):
    name, solution, keys = task
    return [convert(name, solution, k.split()) for k in keys]


def type_texts(task):
    name, solution, plain, rows = task
    read, result = old.readings(TABLE, CODES), []
    for group, sentence in rows:
        runs = old.RUN.findall(sentence)
        if all(CODES.get(c) for run in runs for c in run):
            keys = [[SINGLE[c] if plain and c in "一不" else k for c, k in zip(run, read(run))] for run in runs]
            result.append((group, runs, [convert(name, solution, k) for k in keys]))
    return result


def words(pool, name):
    model, shares = old.Model(name), ranks()
    parts = [[k for k in sorted(model.sounds) if " " in k and all(x in TABLE for x in k.split())][i::7] for i in range(7)]
    jobs = {s: [pool.submit(type_words, (name, s, p)) for p in parts] for s in SOLUTIONS}
    done = {s: [w for job in found for w in job.result()] for s, found in jobs.items()}
    keys = [k for p in parts for k in p]
    best = []
    for k in keys:
        used = {w: max(s + 0.75, model.base.get(w, -99)) for w, s in model.sounds[k].items()}
        word = max(used, key=used.get)
        best.append((model.base.get(word, -7.5), word))
    for solution, result in done.items():
        wrong = [score for k, w, (score, _) in zip(keys, result, best) if w not in model.sounds[k]]
        print(name, f"{solution:9} result is not a listed word: score >= -5 {sum(s >= -5 for s in wrong)}, >= -6 {sum(s >= -6 for s in wrong)}, all {len(wrong)}")
    lost = [(score, word, w, new) for k, w, new, (score, word) in zip(keys, done["now"], done["both"], best)
            if w not in model.sounds[k] and w in model.base and any(
                shares[c][key] < max(shares[c].values()) for c, key in zip(w, k.split()))]
    for limit in (-5, -6, -9):
        some = [x for x in lost if x[0] >= limit]
        print(name, f"score >= {limit}: words {sum(s >= limit for s, _ in best)}, lost to a phrase with a rare reading {len(some)}, correct with \"both\" {sum(x[1] == x[3] for x in some)}")
    print("; ".join(f"{word} > {w}" + ("" if new == word else f" (both: {new})") for _, word, w, new in sorted(lost, reverse=True)[:30]))


def texts(pool, name, size):
    rows = {t: r for t, r in apart(old.load_texts(size), "tatoeba").items() if not t.startswith("gsd")}
    jobs = {(s, plain, t): [pool.submit(type_texts, (name + ("-held" if t == "moztw-held" else ""), s, plain, r[i::3])) for i in range(3)]
            for s in SOLUTIONS for plain in (False, True) for t, r in rows.items()}
    done = {key: [x for job in found for x in job.result()] for key, found in jobs.items()}
    for (solution, plain, t), result in done.items():
        total = sum(len(run) for _, runs, _ in result for run in runs)
        right = sum(a == b for _, runs, out in result for x, y in zip(runs, out) for a, b in zip(x, y))
        change = old.compare(done["now", plain, t], result)
        print(name, f"{solution:9} {'plain 一不' if plain else 'word list'} {t:11} {100 * right / total:.2f}"
              "  characters {:+.3f}+-{:.3f}  sentences {:+.2f}+-{:.2f}".format(*change), flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--model", default="F")
    parser.add_argument("--words", action="store_true")
    parser.add_argument("--texts", action="store_true")
    parser.add_argument("--size", type=int, default=40000)
    args = parser.parse_args()
    with ProcessPoolExecutor(14) as workers:
        if args.words or not args.texts:
            words(workers, args.model)
        if args.texts or not args.words:
            texts(workers, args.model, args.size)
