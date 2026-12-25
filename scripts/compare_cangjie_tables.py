# Purpose: compare the table cj (倉頡三代) of two lime.db files, and write a report in Markdown.
#   The script stops with the exit code 1 if a present row, a first candidate, or the other content of the file changed.
# Use: python scripts/compare_cangjie_tables.py <old lime.db> <new lime.db> [--report <file>] [--rows <file>]
#   --rows  Write all rows of the new table: code, word, and basescore, in the order of _id. LIME compares its table with it.
#           The SHA-256 value of this file is the third column of the list in docs/CANGJIE_COMMON_TABLE.md.
import argparse
import contextlib
import fnmatch
import random
import sqlite3
import sys
from pathlib import Path

from select_cangjie_codes import in_big5


def read(path):
    with contextlib.closing(sqlite3.connect(f'{path.resolve().as_uri()}?mode=ro', uri=True)) as db:
        rows = db.execute('SELECT _id,code,code3r,word,related,score,basescore FROM cj ORDER BY _id').fetchall()
        others = {}
        for table in ('ngram', 'related', 'keyboard', 'metadata'):
            others[table] = db.execute(f'SELECT * FROM {table} ORDER BY 1,2').fetchall()
        others['im'] = db.execute("SELECT * FROM im WHERE title NOT IN ('version','source','amount') ORDER BY _id").fetchall()
        return rows, others


def row_list(rows):
    return ''.join(f'{row[1]}\t{row[3]}\t{row[6]}\n' for row in rows).encode('utf-8')


def lists(rows, key):
    """The words for each code, or the codes for each word, in the supplied order: basescore, and then _id."""
    result = {}
    for row in sorted(rows, key=lambda row: (-row[6], row[0])):
        result.setdefault(row[key], []).append(row[4 - key])
    return result


def reverse_codes(rows):
    """The codes for each word in the reverse lookup. A code with a punctuation key is there only if the word has no other code."""
    result = {}
    for word, codes in lists(rows, 3).items():
        result[word] = [code for code in codes if code.isalpha()] or codes
    return result


def live_lists(rows):
    """The words for each incomplete code. The live list has the order: the added rows last, code, basescore, _id. DIME shows
    a word only one time."""
    result = {}
    for _, code, _, word, _, _, base in sorted(rows, key=lambda row: (row[6] < 0, row[1], -row[6], row[0])):
        for size in range(1, len(code) + 1):
            result.setdefault(code[:size], {})[word] = None
    return {code: list(words) for code, words in result.items()}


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
    if any(row[6] >= 0 for row in added):
        faults.append('an added row does not have its sign, a basescore below 0')
    before, after = lists(old, 1), lists(new, 1)
    first = [code for code in before if after.get(code, [None])[0] != before[code][0]]
    moved = [code for code in before if after.get(code, [])[:len(before[code])] != before[code]]
    codes_before, codes_after = reverse_codes(old), reverse_codes(new)
    reverse = [word for word in codes_before if codes_after.get(word, [])[:len(codes_before[word])] != codes_before[word]]
    preview, places, checked = [], [], 0
    for keep in (lambda word: True, in_big5):
        one, two = (live_lists([row for row in rows if keep(row[3])]) for rows in (old, new))
        preview += [code for code in one if one[code][0] != two[code][0]]
        checked = max(checked, len(one))
        places += [code for code in one if two[code][:len(one[code])] != one[code]]
    wild = []
    ranked = [sorted(rows, key=lambda row: (-row[6], row[0])) for rows in (old, new)]
    for pattern in patterns(before):
        one, two = (next((row[3] for row in rows if fnmatch.fnmatchcase(row[1], pattern)), None) for rows in ranked)
        if one is not None and one != two:
            wild.append(pattern)
    for name, found in (('first candidate of a code', first), ('order of the present candidates', moved),
                        ('first codes in the reverse lookup', reverse), ('first candidate in the live list', preview),
                        ('place of a present candidate in the live list', places), ('first candidate of a pattern', wild)):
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
        'Incomplete codes, checked': checked,
        'Incomplete codes with another first candidate in the live list': len(preview),
        'Incomplete codes with another place of a present candidate': len(places),
        'Patterns with `*` or `?`, checked': len(patterns(before)),
        'Patterns with another first candidate': len(wild),
    }
    return numbers, faults


def main():
    parser = argparse.ArgumentParser(description='Compare the table cj of two lime.db files.')
    parser.add_argument('old', type=Path)
    parser.add_argument('new', type=Path)
    parser.add_argument('--report', type=Path)
    parser.add_argument('--rows', type=Path)
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    (old, old_others), (new, new_others) = read(args.old), read(args.new)
    numbers, faults = compare(old, new)
    faults += [f'the table {name} is different' for name in old_others if old_others[name] != new_others[name]]
    lines = ['| Comparison of `cj` | Number |', '|---|---:|', *(f'| {name} | {number:,} |' for name, number in numbers.items())]
    print('\n'.join(lines + faults))
    if args.report:
        args.report.write_bytes(('\n'.join(['# Comparison of the 倉頡 table', '', *lines]) + '\n').encode('utf-8-sig'))
    if args.rows:
        args.rows.write_bytes(row_list(new))
    sys.exit(1 if faults else 0)


if __name__ == '__main__':
    main()
