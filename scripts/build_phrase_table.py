"""Build installer/Phrase.cin from the DIME 2.0 language model.

Purpose: make the shared association list from ngram rows with an empty context.
Use: python scripts/build_phrase_table.py [--database installer/lime.db]
     python scripts/build_phrase_table.py --database <read-only database> --output <file>
     Add --min-basescore <value> to exclude lower-scoring words. Add --check to compare bytes.
"""
from __future__ import annotations

import argparse
import hashlib
import math
import sqlite3
import sys
import unicodedata
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "installer" / "Phrase.cin"


def valid_word(word: str) -> tuple[bool, str]:
    if len(word) < 2:
        return False, "one-character word"
    first = word[0]
    if ord(first) > 0xFFFF or first in "%#" or first.isspace():
        return False, "unsupported first character"
    for char in word:
        category = unicodedata.category(char)
        if char in "\t\r\n" or category in {"Cc", "Cs", "Zl", "Zp"}:
            return False, "word cannot be held in a CIN row"
    return True, ""


def read_rows(database: Path):
    uri = database.resolve().as_uri() + "?mode=ro"
    connection = sqlite3.connect(uri, uri=True)
    try:
        connection.execute("PRAGMA query_only=ON")
        yield from connection.execute(
            "SELECT word, basescore FROM ngram WHERE context = '' ORDER BY word COLLATE BINARY"
        )
    finally:
        connection.close()


def render(rows, min_basescore: float | None = None, database_sha256: str = "") -> tuple[bytes, dict[str, int]]:
    groups: dict[str, dict[str, float]] = defaultdict(dict)
    counts = {"one-character word": 0, "unsupported first character": 0,
              "word cannot be held in a CIN row": 0, "below score limit": 0,
              "duplicate word": 0, "included": 0}
    for word, raw_score in rows:
        if not isinstance(word, str) or not word:
            counts["word cannot be held in a CIN row"] += 1
            continue
        ok, reason = valid_word(word)
        if not ok:
            counts[reason] += 1
            continue
        try:
            score = float(raw_score)
        except (TypeError, ValueError):
            counts["word cannot be held in a CIN row"] += 1
            continue
        if not math.isfinite(score):
            counts["word cannot be held in a CIN row"] += 1
            continue
        if min_basescore is not None and score < min_basescore:
            counts["below score limit"] += 1
            continue
        initial = word[0]
        previous = groups[initial].get(word)
        if previous is not None:
            counts["duplicate word"] += 1
            if score <= previous:
                continue
        groups[initial][word] = score
    lines = [
        "# Association table. scripts/build_phrase_table.py made this file from the DIME 2.0 language model.",
        "# Source: language model ngram rows with an empty context.",
        f"# Model: DIME 2.0 language model snapshot; database SHA-256: {database_sha256}.",
        f"# Minimum basescore: {min_basescore if min_basescore is not None else 'none'}.",
        "%chardef begin",
    ]
    for initial in sorted(groups):
        ordered = sorted(groups[initial].items(), key=lambda item: (-item[1], item[0]))
        counts["included"] += len(ordered)
        lines.extend(f"{initial}\t{word[1:]}" for word, _score in ordered)
    lines.append("%chardef end")
    data = "\r\n".join(lines).encode("utf-16-le")
    return b"\xff\xfe" + data + b"\r\x00\n\x00", counts


def main() -> int:
    parser = argparse.ArgumentParser(description="Build the DIME association table from ngram data.")
    parser.add_argument("--database", type=Path, default=ROOT / "installer" / "lime.db")
    parser.add_argument("--output", type=Path, default=OUTPUT)
    parser.add_argument("--min-basescore", type=float, default=-5.5)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    database_sha256 = hashlib.sha256(args.database.read_bytes()).hexdigest()
    data, counts = render(read_rows(args.database), args.min_basescore, database_sha256)
    if args.check:
        if not args.output.exists() or args.output.read_bytes() != data:
            raise SystemExit(f"{args.output} does not match the database.")
    else:
        args.output.write_bytes(data)
    print(f"{counts['included']} rows; " + "; ".join(f"{name}: {counts[name]}" for name in counts if name != "included"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
