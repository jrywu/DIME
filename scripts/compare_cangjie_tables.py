# Purpose: compare the table cj (倉頡三代) of two lime.db files, and write a report in Markdown.
#   The script stops with the exit code 1 if a present row, a first candidate, or the other content of the file changed.
# Use: python scripts/compare_cangjie_tables.py <old lime.db> <new lime.db> [--report <file>]
import argparse
import contextlib
import fnmatch
import random
import sqlite3
import sys
from pathlib import Path

from select_cangjie_codes import first_candidates, in_big5


def read(path):
    with contextlib.closing(sqlite3.connect(f'{path.resolve().as_uri()}?mode=ro', uri=True)) as db:
        rows = db.execute('SELECT _id,code,code3r,word,related,score,basescore FROM cj ORDER BY _id').fetchall()
        others = {}
        for table in ('ngram', 'related', 'keyboard', 'metadata'):
            others[table] = db.execute(f'SELECT * FROM {table} ORDER BY 1,2').fetchall()
        others['im'] = db.execute("SELECT * FROM im WHERE title NOT IN ('version','source','amount') ORDER BY _id").fetchall()
        return rows, others


def lists(rows, key):
    """The words for each code, or the codes for each word, in the supplied order: basescore, and then _id."""
    result = {}
    for row in sorted(rows, key=lambda row: (-row[6], row[0])):
        result.setdefault(row[key], []).append(row[4 - key])
    return result


def patterns(codes, amount=400):
    """Patterns with * and ? from the codes, always the same ones."""
    source = random.Random(1)
    result = {f'*{letter}' for letter in 'abcdefghijklmnopqrstuvwxyz'} | {f'?{letter}' for letter in 'abcdefghijklmnopqrstuvwxyz'}
    for code in source.sample(sorted(codes), amount):
        place = source.randrange(len(code))
        result.add(code[:place] + source.choice('*?') + code[place + 1:])
    return sorted(pattern for pattern in result if pattern.strip('*?'))


def compare(old, new):
    """Return the numbers for the report and a list of faults."""
    faults = []
    if new[:len(old)] != old:
        faults.append('a present row has another place or another value')
    added = new[len(old):]
    before, after = lists(old, 1), lists(new, 1)
    first = [code for code in before if after.get(code, [None])[0] != before[code][0]]
    moved = [code for code in before if after.get(code, [])[:len(before[code])] != before[code]]
    codes_before, codes_after = lists(old, 3), lists(new, 3)
    reverse = [word for word in codes_before if codes_after.get(word, [])[:len(codes_before[word])] != codes_before[word]]
    preview = []
    for keep in (lambda word: True, in_big5):
        one, two = (first_candidates([(row[1], row[3], row[6]) for row in rows if keep(row[3])]) for rows in (old, new))
        preview += [code for code in one if one[code][1] != two[code][1]]
    wild = []
    ranked = [sorted(rows, key=lambda row: (-row[6], row[0])) for rows in (old, new)]
    for pattern in patterns(before):
        one, two = (next((row[3] for row in rows if fnmatch.fnmatchcase(row[1], pattern)), None) for rows in ranked)
        if one is not None and one != two:
            wild.append(pattern)
    for name, found in (('first candidate of a code', first), ('order of the present candidates', moved),
                        ('first codes in the reverse lookup', reverse), ('first candidate in the live list', preview),
                        ('first candidate of a pattern', wild)):
        if found:
            faults.append(f'{name}: {len(found)} changes, for example {found[:5]}')
    numbers = {
        'Rows before': len(old), 'Rows after': len(new), 'Added rows': len(added),
        'Codes before': len(before), 'Codes after': len(after), 'New codes': len(after.keys() - before.keys()),
        'New codes that start with z': sum(code[0] == 'z' for code in after.keys() - before.keys()),
        'Codes with a changed first candidate': len(first),
        'Codes with a longer list': sum(len(after[code]) > len(before[code]) for code in before),
        'New characters and symbols': len(codes_after.keys() - codes_before.keys()),
        'Characters with more codes': sum(len(codes_after[word]) > len(codes_before[word]) for word in codes_before),
        'Incomplete codes with another first candidate in the live list': len(preview),
        'Patterns with `*` or `?`, checked': len(patterns(before)),
        'Patterns with another first candidate': len(wild),
    }
    return numbers, faults


def main():
    parser = argparse.ArgumentParser(description='Compare the table cj of two lime.db files.')
    parser.add_argument('old', type=Path)
    parser.add_argument('new', type=Path)
    parser.add_argument('--report', type=Path)
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    (old, old_others), (new, new_others) = read(args.old), read(args.new)
    numbers, faults = compare(old, new)
    faults += [f'the table {name} is different' for name in old_others if old_others[name] != new_others[name]]
    lines = ['| Comparison of `cj` | Number |', '|---|---:|', *(f'| {name} | {number:,} |' for name, number in numbers.items())]
    print('\n'.join(lines + faults))
    if args.report:
        args.report.write_bytes(('\n'.join(['# Comparison of the 倉頡 table', '', *lines]) + '\n').encode('utf-8-sig'))
    sys.exit(1 if faults else 0)


if __name__ == '__main__':
    main()
