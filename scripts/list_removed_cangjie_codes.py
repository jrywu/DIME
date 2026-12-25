# Purpose: list the 倉頡 codes of CNS11643 edition 94.2 that LIME 6 has and the common table does not have, with the codes that
#   work for each character now. The script stops if a character has no code, or if the table still has an old code.
#   docs/CANGJIE_COMMON_TABLE.md explains why these codes are not in the table.
# Use: python scripts/list_removed_cangjie_codes.py
#   It reads txt/cangjie-codes-not-selected.tsv and Tables/cangjie-common-table.tsv, and writes
#   txt/cangjie-removed-cns-94.2-codes.tsv with the columns character, old_code, codes_now and others_at_old_code.
#   codes_now has the codes in the order of the table, with a space between them. others_at_old_code has the characters that the
#   old code still finds.
import sys

from build_lime_db import ROOT
from select_cangjie_codes import OUT

LEFT_OUT = ROOT / 'txt' / 'cangjie-codes-not-selected.tsv'
TABLE = ROOT / 'Tables' / 'cangjie-common-table.tsv'
OUTPUT = ROOT / 'txt' / 'cangjie-removed-cns-94.2-codes.tsv'
COLUMNS = ('character', 'old_code', 'codes_now', 'others_at_old_code')


def removed(left_out, table):
    """left_out: rows (group, code, word, reason). table: rows (code, word, basescore). Return the rows of the list."""
    codes, words = {}, {}
    for code, word, _ in table:
        codes.setdefault(word, []).append(code)
        words.setdefault(code, []).append(word)
    result = []
    for _, code, word, reason in left_out:
        if reason != OUT:
            continue
        if not codes.get(word):
            raise SystemExit(f'{word} has no code in the table')
        if code in codes[word]:
            raise SystemExit(f'the table still has {code} {word}')
        result.append((word, code, ' '.join(codes[word]), ''.join(words.get(code, []))))
    return result


def read(path):
    return [tuple(line.split('\t')) for line in path.read_text('utf-8-sig').splitlines()]


def main():
    sys.stdout.reconfigure(encoding='utf-8')
    rows = removed(read(LEFT_OUT)[1:], read(TABLE))
    lines = ['\t'.join(row) for row in (COLUMNS, *rows)]
    OUTPUT.write_bytes(('\n'.join(lines) + '\n').encode('utf-8-sig'))
    print(f'pairs: {len(rows)}, characters: {len({row[0] for row in rows})}, old codes: {len({row[1] for row in rows})}')
    print(f'old codes that still find another character: {len({row[1] for row in rows if row[3]})}')


if __name__ == '__main__':
    main()
