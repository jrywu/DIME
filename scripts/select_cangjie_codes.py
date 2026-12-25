# Purpose: select the additional codes of the table cj (倉頡三代) from a list of LIME, and write them into
#   Tables/cangjie-more-codes.tsv. scripts/build_lime_db.py puts these rows behind all other rows of cj, with the
#   basescore -1. This value is the sign of an added row.
# Use: python scripts/select_cangjie_codes.py --pairs <file> --libcangjie <table.txt> --unihan <Unihan.zip>
#        --cns <folder> --lime <folder> [--seed installer/lime.db] [--output <file>] [--report <file>]
#   --pairs      The list of LIME: groups with a line "== <group> (<number>)", and then "<code> <word>" with tabs between
#   --libcangjie data/table.txt of libcangjie 1.4.0
#   --unihan     https://www.unicode.org/Public/18.0.0/ucd/Unihan.zip
#   --cns        The folder with Properties.zip and MapingTables.zip of 全字庫, from https://data.gov.tw/dataset/5961
#   --lime       A Git repository of LIME (https://github.com/lime-ime/limeime) with its history
#   --seed       A lime.db without the additional codes. The script stops if it already has one of them.
#   --report     Also write each pair that is not selected, with the reason
# The script reads Cangjie3-Plus and Cangjie5 from the commit TABLES of lime-core (scripts/build_lime_db.py).
# The first source with a pair supplies it. The sources with a free license come first. The last one is the old 倉頡 table of
# LIME, which has no license text. The owner left out the pairs that are only in the edition 94.2 of CNS11643. docs/CANGJIE_COMMON_TABLE.md explains the sources and rules.
import argparse
import contextlib
import hashlib
import io
import re
import sqlite3
import subprocess
import sys
import zipfile
from pathlib import Path

from build_lime_db import MORE_COLUMNS, MORE_CODES, ROOT, TABLES, git

SHA256 = {
    'libcangjie': 'a8921c7ece9e1445b4f19aa514b0b0c7545a8d53201d17ad4ab6e1e416f133f7',
    'unihan': '4c93ea9c1f636451729a840978f1667a53886af37ba854fdcce109721c63d43e',
    'cns': '64d547f774d0967d58a45d4b5a17deebccd10a6b41689ad9449468f477586305',
}
# LIME shows these marks before the other marks of the same key.
FIRST_MARKS = '（）｛｝『』「」'
NO_SOURCE = 'no source'
OUT = 'only in the older edition 94.2 of CNS11643'
# Files in the history of LIME
LIME_TABLE = 'cce963c6a:cj_CJK.lime'
OLD_CNS = '19c16e78b:cangjie.cin'
OLD_EDITION = 'CNS11643 94.2 cangjie.cin'


def checked(path, name):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != SHA256[name]:
        raise SystemExit(f'{path} does not have the expected SHA-256 value')
    return data


def read_pairs(text):
    """The groups of the list. The full-width space U+3000 is also a word, so do not strip the text."""
    groups = {}
    for match in re.finditer(r'^== (.+) \((\d+)\)\n(.*)$', text, re.M):
        pairs = []
        for field in match[3].split('\t'):
            code, word = field.split(' ', 1)
            pairs.append((code, word))
        if len(pairs) != int(match[2]) or len(set(pairs)) != len(pairs):
            raise SystemExit(f'{match[1]}: {len(pairs)} pairs, but the list says {match[2]}')
        groups[match[1]] = pairs
    return groups


def cangjie3_plus(text):
    return [(m[1], m[2]) for m in re.finditer(r'^([a-z]{1,5}) +(.)$', text.split('[DATA]\n', 1)[1], re.M)]


def cangjie5(text):
    return [(m[2], m[1]) for m in re.finditer(r'^(.)\t([a-z]{1,5})(?:\t.*)?$', text, re.M)]


def libcangjie(text, column):
    """Column 12 has the codes of version 3, column 13 has the codes of version 5, and column 14 has the short code. The short
    code can be the comma, so it is one code."""
    rows = [line.split(' ') for line in text.splitlines() if line and not line.startswith('# ')]
    return [(code, row[0]) for row in rows if len(row) >= 14
            for code in ([row[13]] if column == 14 else row[column - 1].split(',')) if code != 'NA']


def unihan(text):
    return [(code.lower(), chr(int(m[1], 16))) for m in re.finditer(r'^U\+([0-9A-F]+)\tkCangjie\t(.+)$', text, re.M)
            for code in m[2].split()]


def cns(codes, maps):
    """codes: CNS_cangjie.txt, with a CNS number and a code in each line. maps: the lines "CNS number, Unicode number"."""
    words = {line.split('\t')[0]: chr(int(line.split('\t')[1], 16)) for text in maps for line in text.splitlines() if '\t' in line}
    rows = [line.split('\t') for line in codes.splitlines()]
    return [(row[1].lower(), words[row[0]]) for row in rows if len(row) > 1 and row[0] in words]


def lime(text):
    """The lines "code|word" with more fields. The word can be the sign | too."""
    return [(m[1].lower(), m[2]) for m in re.finditer(r'^([^|\n]+)\|(\||[^|\n]+)(?:\|.*)?$', text, re.M)]


def cin(text):
    text = text.split('%chardef begin', 1)[1].split('%chardef end', 1)[0]
    return [(m[1].lower(), m[2]) for m in re.finditer(r'^(\S+)[ \t]+(\S+)', text, re.M)]


def in_big5(word):
    """The characters that DIME can show with the setting for Big5."""
    try:
        return bool(word.encode('cp950'))
    except UnicodeEncodeError:
        return False


def first_candidates(rows):
    """The first candidate for each start of a code, in the order of the live list: the added rows last, code, basescore,
    place."""
    first = {}
    for code, word, _ in sorted(rows, key=lambda row: (row[2] < 0, row[0], -row[2])):
        for size in range(1, len(code) + 1):
            first.setdefault(code[:size], (code, word))
    return first


def order(pair):
    code, word = pair
    compatibility = 0xF900 <= ord(word) <= 0xFAFF
    return code, not in_big5(word), compatibility, not 0x4E00 <= ord(word) <= 0x9FFF, ord(word)


def select(groups, sources, present, excluded=()):  # FILTER C-04
    """present: the pairs (code, word) of the table. excluded: the names of the sources that must not supply a pair.
    Return the selected rows (code, word, source) and the pairs with a reason (group, code, word, reason)."""
    places = {name: set(pairs) for name, pairs in sources.items()}
    selected, others = {}, []
    for group, pairs in groups.items():
        for code, word in pairs:
            if (code, word) in present:
                raise SystemExit(f'the table already has {code} {word}')
            source = next((name for name, found in places.items() if (code, word) in found), None)
            if source in excluded:
                others.append((group, code, word, OUT))
            elif source:
                selected[code, word] = source
            else:
                others.append((group, code, word, NO_SOURCE))
    # The symbols keep the order of their source. The other rows are sorted by code, and then the common characters come first.
    # The punctuation keys come last. The marks of one key keep the order of their source, after the marks in FIRST_MARKS.
    symbols = list(dict.fromkeys(pair for pairs in sources.values() for pair in pairs if pair in selected and pair[0][0] == 'z'))
    marks = [pair for pairs in sources.values() for pair in pairs if pair in selected and not pair[0].isalpha()]
    marks = sorted(dict.fromkeys(marks), key=lambda pair: (pair[0], pair[1] not in FIRST_MARKS))
    rest = sorted(selected.keys() - set(symbols) - set(marks), key=order)
    return [(*pair, selected[pair]) for pair in rest + symbols + marks], others


def main():
    parser = argparse.ArgumentParser(description='Select the additional codes of the table cj.')
    parser.add_argument('--pairs', type=Path, required=True)
    parser.add_argument('--libcangjie', type=Path, required=True)
    parser.add_argument('--unihan', type=Path, required=True)
    parser.add_argument('--cns', type=Path, required=True)
    parser.add_argument('--lime', type=Path, required=True)
    parser.add_argument('--seed', type=Path, default=ROOT / 'installer' / 'lime.db')
    parser.add_argument('--output', type=Path, default=MORE_CODES)
    parser.add_argument('--report', type=Path)
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    table = checked(args.libcangjie, 'libcangjie').decode('utf-8')
    with zipfile.ZipFile(io.BytesIO(checked(args.unihan, 'unihan'))) as archive:
        readings = archive.read('Unihan_DictionaryLikeData.txt').decode('utf-8')

    with zipfile.ZipFile(args.cns / 'Properties.zip') as archive:
        codes = archive.read('CNS_cangjie.txt')
    if hashlib.sha256(codes).hexdigest() != SHA256['cns']:
        raise SystemExit('CNS_cangjie.txt does not have the expected SHA-256 value')
    with zipfile.ZipFile(args.cns / 'MapingTables.zip') as archive:
        maps = [archive.read(name).decode('utf-8-sig') for name in archive.namelist() if 'CNS2UNICODE' in name]

    def history(name):
        show = subprocess.run(['git', '-C', str(args.lime), 'show', name], check=True, capture_output=True)
        return show.stdout.decode('utf-8-sig').replace('\r\n', '\n')

    def core(name):
        return git('show', f'{TABLES}:data/{name}').decode('utf-8').replace('\r\n', '\n')

    # The first source that has a pair supplies it.
    sources = {
        'Cangjie3-Plus 41ff4f3 cj3.txt': cangjie3_plus(core('cangjie3-plus/cj3.txt')),
        'libcangjie 1.4.0 data/table.txt, version 3': libcangjie(table, 12),
        'libcangjie 1.4.0 data/table.txt, version 5': libcangjie(table, 13),
        'Cangjie5 c9b64e7 Cangjie5_TC.txt': cangjie5(core('cangjie5/Cangjie5_TC.txt')),
        'Unihan 18.0.0 kCangjie': unihan(readings),
        'libcangjie 1.4.0 data/table.txt, short code': [pair for pair in libcangjie(table, 14) if not pair[0].isalpha()],
        'CNS11643 20260805 CNS_cangjie.txt': cns(codes.decode('utf-8-sig'), maps),
        # The table of LIME also has the pairs of this edition, so this source comes before it.
        OLD_EDITION: cin(history(OLD_CNS)),
        'LIME cce963c6a cj_CJK.lime, no license text': lime(history(LIME_TABLE)),
    }
    with contextlib.closing(sqlite3.connect(f'{args.seed.resolve().as_uri()}?mode=ro', uri=True)) as db:
        present = set(db.execute('SELECT code,word FROM cj'))
    selected, others = select(read_pairs(args.pairs.read_text('utf-8-sig')), sources, present, (OLD_EDITION,))
    lines = ['\t'.join(MORE_COLUMNS), *('\t'.join(row) for row in selected)]
    args.output.write_bytes(('\n'.join(lines) + '\n').encode('utf-8-sig'))
    if args.report:
        lines = ['group\tcode\tword\treason', *('\t'.join(row) for row in others)]
        args.report.write_bytes(('\n'.join(lines) + '\n').encode('utf-8-sig'))
    print(f'selected: {len(selected)}')
    for name in sources:
        print(f'  {name}: {sum(source == name for *_, source in selected)}')
    print(f'not selected: {len(others)}')


if __name__ == '__main__':
    main()
