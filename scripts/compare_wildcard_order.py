# Purpose: compare the order of the candidates for the wildcards * and ? with the TCFreq.cin of DIME 1.3 and with the scores of the model.
#   It prints the table of docs/WILDCARD_ORDER_COMPARISON.md. DIME does not use this script.
# Use: python scripts/compare_wildcard_order.py [--database installer/lime.db]
# The score of a character is the sum of 10^basescore over all words in `ngram` that contain it.
# 行列 and 注音 come from lime.db. 大易 comes from the file of Windows, which DIME also reads.
# The search and the order are the rules of CollectWordForWildcard and SortListItemByWordFrequency in
# src/TableDictionaryEngine.cpp: each word one time, and the larger number first. A word with more than one character comes
# after the common characters in both orders. The script stops if equal numbers decide the first candidates, because the
# merge sort of DIME 1.3 does not keep the order of equal numbers.
import argparse
import collections
import contextlib
import os
import re
import sqlite3
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DAYI = Path(os.environ.get('ProgramFiles', r'C:\Program Files')) / 'Windows NT' / 'TableTextService' / 'TableTextServiceDaYi.txt'
FIRST = 9
# Typical searches: the user forgot one key, or knows only the first keys. In 注音, both wildcards mean one symbol.
SEARCHES = [
    ('行列30', 'array', ['a*', 'g*', 'v*', 's*', 'a?', '?v', 'n?', 'aa*']),
    ('大易', 'dayi', ['a*', 'k*', 'e*', '1?', '?e', 'f?']),
    ('注音', 'phonetic', ['a8?', '5?4', '?/', '?p6', 'ru?', '2?']),
]


def table(db, name):
    """The rows (code, word) in the order of the table, and the names of the keys."""
    if name == 'dayi':
        text = DAYI.read_text('utf-16')
        part = lambda title: re.findall(r'^"([^"]+)"="([^"]*)"', text.split(f'[{title}]')[1].split('\n[')[0], re.M)
        return part('Text'), dict(part('Radical'))
    rows = db.execute(f'SELECT code,word FROM [{name}] ORDER BY basescore DESC,_id').fetchall()
    info = dict(db.execute('SELECT title,desc FROM im WHERE code=?', (name,)))
    return rows, dict(zip(info['imkeys'], info['imkeynames'].split('|')))


def old_scores():
    # The commit that added the file. The present file has the scores of the model.
    data = subprocess.run(['git', '-C', str(ROOT), 'show', '6745e18:installer/TCFreq.cin'], capture_output=True, check=True).stdout
    rows = re.findall(r'^(\S+)\t(\d+)', data.decode('utf-16'), re.M)
    times = collections.Counter(word for word, _ in rows)
    # DIME uses 0 for a character with two rows.
    return {word: int(count) for word, count in rows if times[word] == 1}


def model_scores(db):
    result = collections.defaultdict(float)
    for word, score in db.execute("SELECT word,basescore FROM ngram WHERE context='' AND basescore IS NOT NULL"):
        for character in word:
            result[character] += 10 ** score
    # DIME has 32 bits for the number. A character of the model never gets 0.
    return {character: min(max(round(score * 1e9), 1), 2 ** 31 - 1) for character, score in result.items()}


def find(rows, method, search):
    patterns = [search]
    # The wildcard for the tone in 注音 also finds the first tone, which has no key. A final or a middle vowel is before it.
    if method == 'phonetic' and search[-1] == '?' and search[-2] in 'ujm890-/ol.;,ip':
        patterns.append(search[:-1])
    match = re.compile('|'.join(''.join({'*': '.*', '?': '.'}.get(c, re.escape(c)) for c in p) for p in patterns)).fullmatch
    return list(dict.fromkeys(word for code, word in rows if match(code.lower())))


def order(words, scores):
    number = {word: scores.get(word, 0) if len(word) == 1 else len(word.encode('utf-16-le')) // 2 for word in words}
    result = sorted(words, key=lambda word: -number[word])
    if any(number[a] == number[b] for a, b in zip(result[:FIRST], result[1:])):
        raise SystemExit(f'Equal numbers in {result[:FIRST + 1]}. Select another search.')
    return result


def main():
    parser = argparse.ArgumentParser(description='Compare the order of wildcard candidates.')
    parser.add_argument('--database', type=Path, default=ROOT / 'installer' / 'lime.db')
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    with contextlib.closing(sqlite3.connect(f'{args.database.resolve().as_uri()}?mode=ro', uri=True)) as db:
        old, new = old_scores(), model_scores(db)
        lines = ['| 輸入法 | 按鍵 | 字根 | 候選字數 | 現在（TCFreq） | 改用詞庫分數 | 前 9 字相同 |', '|---|---|---|---:|---|---|---:|']
        for title, method, searches in SEARCHES:
            rows, names = table(db, method)
            for search in searches:
                words = find(rows, method, search)
                before, after = (order(words, scores)[:FIRST] for scores in (old, new))
                keys = ' '.join('？' if c == '?' else '＊' if c == '*' else names.get(c, names.get(c.upper(), c)) for c in search)
                same = '順序也相同' if before == after else f'{len(set(before) & set(after))}'
                lines.append(f'| {title} | `{search}` | {keys} | {len(words):,} | {"".join(before)} | {"".join(after)} | {same} |')
    print('\n'.join(lines))


if __name__ == '__main__':
    main()
