"""Compare the selection cores before and after the deduction for rare readings, for example 拖地 and 他的.

Purpose: measure the words typed alone, the neutral texts, the phrase menu, and the methods that must not change.
Use: python scripts/measure_rare_readings.py --work FOLDER --before CLIENT [CLIENT] --after CLIENT [CLIENT] [--only PART]
     PART is a method (phonetic, dayi, dayi2, array) or "words". Parts can run at the same time after the first run.
     A client is src/tests/RustParity/readings_client.cpp, compiled as in scripts/test_rust_model.ps1, for the C++
     core or for the Rust core. All clients of one side must give the same results.
     FOLDER gets the key files and the results. build/model-tests must have model-F.db and model-F-held.db,
     see scripts/evaluate_release_model.py. For a new test set of keys, delete FOLDER.
"""
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from math import log10
from pathlib import Path
import argparse
import json
import subprocess

import evaluate_model_sources as old
from evaluate_next_words import apart

PARTS = 4
TESTED = {"tj/6 fu/4": "重慶", "up m,4": "音樂", "up6 c;6": "銀行", "aj4 2u4": "目的", "n4 2k7": "似的", "w8 2k7": "他的",
          "wji 2u4": "拖地", "u4 j4": "義務", "g4 m/4": "適用", "g6 ru04": "實踐", "d04 2k7": "看得"}


def write(path, lines):
    path.write_text("\n".join(lines) + "\n", "utf-8", newline="\n")


def prepare(work, size):
    texts = apart(old.load_texts(size), "tatoeba")
    texts = {t: rows for t, rows in texts.items() if not t.startswith("gsd")}
    for method in old.METHODS:
        table, codes = old.read_table(method)
        shares = {c: {k: v / sum(r.values()) for k, v in r.items()} for c, r in codes.items() if r}
        score = lambda c, k: repr(log10(shares[c][k])) if method == "phonetic" else ""
        write(work / f"table-{method}.tsv", [f"{k}\t{' '.join(cs)}\t{' '.join(score(c, k) for c in cs)}" for k, cs in table.items()])
        convert = old.readings(table, codes) if method == "phonetic" else lambda run: [next(iter(codes[c])) for c in run]
        for text, rows in texts.items():
            wanted = [run for _, s in rows for run in old.RUN.findall(s) if all(codes.get(c) for run in old.RUN.findall(s) for c in run)]
            write(work / f"wanted-{method}-{text}.txt", wanted)
            write(work / f"keys-{method}-{text}.txt", [" ".join(convert(run)) for run in wanted])
        if method == "phonetic":
            words = sorted(k for k in old.Model("F").sounds if " " in k and all(x in table for x in k.split()))
            write(work / "keys-phonetic-words.txt", words)
            write(work / "keys-phonetic-tested.txt", TESTED)
            write(work / "wanted-phonetic-tested.txt", TESTED.values())
    write(work / "ready.txt", sorted(texts))


def convert(work, client, method, text, menu):
    name = f"{method}-{text}"
    lines = (work / f"keys-{name}.txt").read_text("utf-8").splitlines()
    base = old.WORK / ("model-F-held.db" if text == "moztw-held" else "model-F.db")

    def run(part):
        keys, out = work / f"part-{client.stem}-{name}-{part}.txt", work / f"out-{client.stem}-{name}-{part}.txt"
        write(keys, lines[part::PARTS])
        options = {"phonetic": ["phonetic"], "dayi2": ["two-key"]}.get(method, []) + (["menu"] if menu else [])
        subprocess.run([client, base, work / f"table-{method}.tsv", keys, out, *options], check=True, capture_output=True)
        return out.read_text("utf-8").splitlines()
    result = [None] * len(lines)
    with ThreadPoolExecutor(PARTS) as pool:
        for part, rows in enumerate(pool.map(run, range(PARTS))):
            result[part::PARTS] = rows
    return result


def both(work, args, method, text, menu=False):
    answer = []
    for clients in (args.before, args.after):
        if method == "dayi2":  # The C++ core does not have the two-key mode.
            clients = [c for c in clients if "rust" in c.stem]
        with ThreadPoolExecutor(len(clients)) as pool:
            results = list(pool.map(lambda c: convert(work, c, method, text, menu), clients))
        # The two cores may differ in the last digit of a score.
        plain = [[[f.split(" ")[0] for f in row.split("\t")] for row in r] for r in results]
        assert all(p == plain[0] for p in plain), f"{method} {text}: the cores differ"
        answer.append(plain[0])
    return answer


def place(items, word):
    """The place of the word in the phrases of its length. A word that is not in the menu gets the last place."""
    items = [w for w in items if len(w) == len(word)]
    return items.index(word) if word in items else len(items)


def right(wanted, rows):
    return sum(a == b for x, y in zip(wanted, rows) for a, b in zip(x, y[0]))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--before", type=Path, nargs="+", required=True)
    parser.add_argument("--after", type=Path, nargs="+", required=True)
    parser.add_argument("--size", type=int, default=40000)
    parser.add_argument("--only", choices=[*old.METHODS, "words"])
    args = parser.parse_args()
    work = args.work
    if not (work / "ready.txt").exists():
        work.mkdir(parents=True, exist_ok=True)
        prepare(work, args.size)
    texts, report = (work / "ready.txt").read_text().split(), {}
    for method in old.METHODS:
        for text in texts if args.only in (None, method) else ():
            before, after = both(work, args, method, text, menu=True)
            wanted = (work / f"wanted-{method}-{text}.txt").read_text("utf-8").splitlines()
            total = sum(map(len, wanted))
            a, b = right(wanted, before), right(wanted, after)
            menus = sum(x[1:] != y[1:] for x, y in zip(before, after))
            places = [(w, s, t, x[0], y[0]) for w, x, y in zip(wanted, before, after) for w, s, t in zip(w, x[0], y[0]) if s != t]
            # The phrases of the text that end with the last character.
            orders = [(place(x[1:], w[-n:]), place(y[1:], w[-n:])) for w, x, y in zip(wanted, before, after)
                      for n in range(2, len(w) + 1) if w[-n:] in x[1:]]
            row = dict(characters=total, before=round(100 * a / total, 3), after=round(100 * b / total, 3), changed=len(places),
                       better=sum(w == t for w, s, t, *_ in places), worse=sum(w == s for w, s, t, *_ in places), menus=menus,
                       phrases=len(orders), higher=sum(b < a for a, b in orders), lower=sum(b > a for a, b in orders),
                       first_before=sum(not a for a, _ in orders), first_after=sum(not b for _, b in orders))
            report[f"{method} {text}"] = row
            print(method, text, row, flush=True)
            write(work / f"changed-{method}-{text}.txt", [f"{w}\t{x[0]}\t{y[0]}" for w, x, y in zip(wanted, before, after) if x[0] != y[0]])
    if args.only in (None, "words"):
        words(work, args, report)
    (work / f"report-{args.only or 'all'}.json").write_text(json.dumps(report, ensure_ascii=False, indent=1) + "\n", "utf-8", newline="\n")


def words(work, args, report):
    model, keys = old.Model("F"), (work / "keys-phonetic-words.txt").read_text().splitlines()
    before, after = both(work, args, "phonetic", "words", menu=True)
    count, moved, lost = defaultdict(int), [], []
    for k, x, y in zip(keys, before, after):
        used = {w: max(s + 0.75, model.base.get(w, -99)) for w, s in model.sounds[k].items()}
        best = max(used, key=used.get)
        score = model.base.get(best, -7.5)
        size = len(k.split())
        first = [next((w for w in m[1:] if len(w) == size), "") for m in (x, y)]
        for limit in (-5, -6, -99):
            if score >= limit:
                count[limit, "words"] += 1
                count[limit, "wrong before"] += x[0] not in model.sounds[k]
                count[limit, "wrong after"] += y[0] not in model.sounds[k]
                count[limit, "menu: first is not listed, before"] += first[0] not in model.sounds[k]
                count[limit, "menu: first is not listed, after"] += first[1] not in model.sounds[k]
                count[limit, "menu: first is not the text, before"] += first[0] != x[0]
                count[limit, "menu: first is not the text, after"] += first[1] != y[0]
                count[limit, "menu: other order"] += x[1:] != y[1:]
                a, b = place(x[1:], best), place(y[1:], best)
                count[limit, "menu: listed word is first, before"] += not a
                count[limit, "menu: listed word is first, after"] += not b
                count[limit, "menu: listed word is higher"] += b < a
                count[limit, "menu: listed word is lower"] += b > a
        assert set(x[1:]) == set(y[1:]), k
        if x[0] in model.sounds[k] and y[0] not in model.sounds[k]:
            lost.append((round(score, 2), k, x[0], y[0]))
        if first[0] in model.sounds[k] and first[1] not in model.sounds[k]:
            moved.append((round(score, 2), k, *first, y[0]))
    for limit in (-5, -6, -99):
        report[f"words {limit}"] = {name: n for (l, name), n in count.items() if l == limit}
        print("words with a score of", limit, "or more:", report[f"words {limit}"])
    report["words lost"], report["menu lost"] = sorted(lost, reverse=True), sorted(moved, reverse=True)
    before, after = both(work, args, "phonetic", "tested", menu=True)
    report["tested"] = [dict(keys=k, word=w, before=x, after=y) for (k, w), x, y in zip(TESTED.items(), before, after)]
    for name in ("words lost", "menu lost", "tested"):
        print(name, len(report[name]), *report[name][:40], sep="\n  ")


if __name__ == "__main__":
    main()
