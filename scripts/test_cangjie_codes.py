# Purpose: test the additional codes of the table cj: the selection, the build step, the comparison, and the supplied files.
#   The tests need no window, no network, and no installed DIME.
# Use: python scripts/test_cangjie_codes.py
import contextlib
import hashlib
import sqlite3
import tempfile
import unittest
import unittest.mock
from pathlib import Path

import build_lime_db as seed
import compare_cangjie_tables as comparison
import list_removed_cangjie_codes as removal
import select_cangjie_codes as selection

# code, word, basescore
ROWS = [('a', '日', 90), ('a', '曰', 5), ('ab', '明', 80), ('jqa', '𣋀', 0), ('xi', '、', 0)]
FREE = {'one': [('za', '※'), ('za', '\u3000'), ('jq', '车'), ('a', '㕬'), ('xi', '丶')], 'two': [('a', '㕬')],
        'marks': [('.', '。'), (',', '，'), (',', '、'), ('(', '【'), ('(', '（')]}


def choose(pairs):
    selected, others = selection.select({'group': pairs}, FREE, {row[:2] for row in ROWS})
    return selected, [row[3] for row in others]


class Selection(unittest.TestCase):
    def test_free_pair_comes_from_the_first_source(self):
        self.assertEqual(choose([('a', '㕬')]), ([('a', '㕬', 'one')], []))

    def test_pair_without_a_free_source_stays_out(self):
        self.assertEqual(choose([('a', '晿')]), ([], [selection.NO_SOURCE]))

    def test_excluded_source_keeps_its_name(self):
        # The last source has the pair too, but it is not the origin.
        sources = {'old edition': [('a', '晿')], 'last': [('a', '晿'), ('a', '晽')]}
        pairs = {'group': [('a', '晿'), ('a', '晽')]}
        self.assertEqual(selection.select(pairs, sources, set(), ('old edition',)),
                         ([('a', '晽', 'last')], [('group', 'a', '晿', selection.OUT)]))
        self.assertEqual({row[2] for row in selection.select(pairs, sources, set())[0]}, {'old edition', 'last'})

    def test_punctuation_keys_come_last_in_the_order_of_the_source(self):
        rows, reasons = choose([(',', '、'), ('za', '※'), (',', '，'), ('.', '。'), ('jq', '车')])
        self.assertEqual([row[:2] for row in rows], [('jq', '车'), ('za', '※'), (',', '，'), (',', '、'), ('.', '。')])
        self.assertEqual(reasons, [])
        self.assertEqual([row[1] for row in choose([('(', '【'), ('(', '（')])[0]], ['（', '【'])

    def test_effect_on_a_list_is_no_reason(self):
        # The search keeps an added row behind the other rows.
        self.assertEqual(choose([('jq', '车'), ('xi', '丶')]), ([('jq', '车', 'one'), ('xi', '丶', 'one')], []))
        self.assertEqual(selection.first_candidates([('jqa', '𣋀', 0), ('jq', '车', -1)])['jq'], ('jqa', '𣋀'))

    def test_symbols_keep_the_order_of_the_source(self):
        self.assertEqual([row[1] for row in choose([('za', '\u3000'), ('za', '※')])[0]], ['※', '\u3000'])

    def test_present_pair_is_an_error(self):
        with self.assertRaises(SystemExit):
            choose([('ab', '明')])

    def test_list_of_lime(self):
        text = '== A common / x (2)\nzxaa \u3000\t! ！\n\n== B / y (1)\na 日\n'
        self.assertEqual(selection.read_pairs(text), {'A common / x': [('zxaa', '\u3000'), ('!', '！')], 'B / y': [('a', '日')]})
        with self.assertRaises(SystemExit):
            selection.read_pairs('== A (2)\na 日\n')

    def test_formats_of_the_sources(self):
        self.assertEqual(selection.cangjie3_plus('key=a\n[DATA]\na      日\nzxaa   \u3000\n'), [('a', '日'), ('zxaa', '\u3000')])
        self.assertEqual(selection.cangjie5('日\ta\n簰\thlnj\t[x]\n'), [('a', '日'), ('hlnj', '簰')])
        line = '们 們 1 0 0 0 0 0 0 0 0 ols,olis olis NA 0'
        self.assertEqual(selection.libcangjie(f'# x\n{line}\n', 12), [('ols', '们'), ('olis', '们')])
        self.assertEqual(selection.libcangjie(line, 13), [('olis', '们')])
        self.assertEqual(selection.libcangjie(line, 14), [])
        self.assertEqual(selection.libcangjie('， ， 1 0 0 0 0 0 0 0 0 zxab zxab , 0', 14), [(',', '，')])
        self.assertEqual(selection.libcangjie('# # 1 0 0 0 0 0 0 0 0 NA NA # 0', 14), [])
        self.assertEqual(selection.cns('1-4421\tA\n1-0000\tB\n', ['1-4421\t4E00\n']), [('a', '一')])
        self.assertEqual(selection.lime('@version@|x\na|日\nzzap||\nx|難|5|0\n'), [('@version@', 'x'), ('a', '日'), ('zzap', '|'), ('x', '難')])
        self.assertEqual(selection.cin('#a 月\n%chardef begin\na 日\n%chardef end\nb 月\n'), [('a', '日')])
        self.assertEqual(selection.unihan('U+94FC\tkCangjie\tCDT\nU+94FC\tkFenn\t1\n'), [('cdt', '铼')])


class BuildStep(unittest.TestCase):
    CONTENT = 'code\tcode3r\tword\trelated\tscore\tbasescore\na\t\t日\t\t0\t90\n'.encode()

    def test_rows_come_last_with_the_lowest_value(self):
        self.assertEqual(seed.add_codes(self.CONTENT, [('a', '㕬')]), self.CONTENT + 'a\t\t㕬\t\t0\t-1\n'.encode())
        self.assertEqual(seed.add_codes(self.CONTENT, []), self.CONTENT)

    def test_repeated_pair_is_an_error(self):
        with self.assertRaises(SystemExit):
            seed.add_codes(self.CONTENT, [('b', '月'), ('b', '月')])

    def test_pair_of_the_table_has_only_the_added_row(self):
        content = self.CONTENT + 'za\t\t※\t\t0\t7\nza\t\t〈\t\t0\t0\n'.encode()
        self.assertEqual(seed.add_codes(content, [('a', '㕬'), ('za', '〈'), ('za', '※')]),
                         self.CONTENT + 'a\t\t㕬\t\t0\t-1\nza\t\t〈\t\t0\t-1\nza\t\t※\t\t0\t-1\n'.encode())

    def test_file_format(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'more.tsv'
            path.write_text('code\tword\tsource\nzxaa\t\u3000\tx\n!\t！\tx\n~\t～\tx\n', 'utf-8-sig')
            self.assertEqual(seed.read_more_codes(path), [('zxaa', '\u3000'), ('!', '！'), ('~', '～')])
            for line in ('!!\t！\tx', 'A\t日\tx', '1\t日\tx', 'abcdef\t日\tx', 'a\t日月\tx', 'a\t日'):
                path.write_text(f'code\tword\tsource\n{line}\n', 'utf-8-sig')
                with self.assertRaises(SystemExit):
                    seed.read_more_codes(path)

    def test_version_amount_and_source_change(self):
        im = 'code\ttitle\tdesc\ncj\tversion\tv\ncj\tsource\ts\ncj\tamount\t1\ncj5\tamount\t7\n'
        with tempfile.TemporaryDirectory() as name:
            folder = Path(name)
            results = []
            for more in ([], [('a', '㕬')]):
                (folder / 'cj.tsv').write_bytes(self.CONTENT)
                (folder / 'im.tsv').write_text(im, 'utf-8')
                (folder / 'values.tsv').write_bytes(self.CONTENT)
                seed.take_values(folder, folder / 'values.tsv', more)
                results.append((folder / 'im.tsv').read_text('utf-8').split('\n'))
            digest = hashlib.sha256((folder / 'cj.tsv').read_bytes()).hexdigest()[:8]
        self.assertEqual(results[0][3:5], ['cj\tamount\t1', 'cj5\tamount\t7'])
        self.assertEqual(results[1][1], f'cj\tversion\tv-{digest}')
        self.assertEqual(results[1][3:5], ['cj\tamount\t2', 'cj5\tamount\t7'])
        self.assertNotEqual(results[0][1], results[1][1])
        self.assertNotIn('Unicode', results[0][2])
        self.assertIn('Unicode License V3', results[1][2])


class Comparison(unittest.TestCase):
    ROWS = [(number, code, None, word, None, 0, base) for number, (code, word, base) in enumerate(ROWS, 1)]

    def faults(self, *added):
        rows = [(len(self.ROWS) + number, code, None, word, None, 0, base) for number, (code, word, base) in enumerate(added, 1)]
        with unittest.mock.patch.object(comparison, 'patterns', lambda codes: ['*b', 'j*']):
            return comparison.compare(self.ROWS, self.ROWS + rows)

    def test_row_at_the_end(self):
        numbers, faults = self.faults(('a', '㕬', -1), ('za', '※', -1), ('jq', '车', -1), ('q', '曰', -1), ('!', '日', -1))
        self.assertEqual(faults, [])
        self.assertEqual((numbers['Added rows'], numbers['Codes with a longer list'], numbers['New codes']), (5, 1, 4))
        self.assertEqual(numbers['Characters with more codes'], 1)

    def test_changes_are_faults(self):
        for text, row in (('its sign', ('a', '㕬', 0)), ('first candidate of a code', ('a', '㕬', 91)),
                          ('order of the present candidates', ('a', '㕬', 6)), ('first candidate in the live list', ('jq', '车', 0)),
                          ('place of a present candidate in the live list', ('aa', '㕬', 0)),
                          ('reverse lookup', ('q', '曰', 7)), ('pattern', ('qb', '㕬', 81))):
            with self.subTest(text):
                self.assertIn(text, '\n'.join(self.faults(row)[1]))


class SuppliedFiles(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pairs = seed.read_more_codes(seed.MORE_CODES)
        path = seed.ROOT / 'installer' / 'lime.db'
        with contextlib.closing(sqlite3.connect(f'{path.as_uri()}?mode=ro', uri=True)) as db:
            cls.rows = db.execute('SELECT code,word,score,basescore FROM cj ORDER BY _id').fetchall()
            cls.info = dict(db.execute("SELECT title,desc FROM im WHERE code='cj'"))

    def test_seed_has_the_codes_at_the_end(self):
        self.assertEqual(self.rows[-len(self.pairs):], [(code, word, 0, -1) for code, word in self.pairs])
        self.assertEqual(sum(row[3] < 0 for row in self.rows), len(self.pairs))
        self.assertEqual(int(self.info['amount']), len(self.rows))

    def test_list_of_the_rows_for_lime(self):
        content = ''.join(f'{code}\t{word}\t{base}\n' for code, word, _, base in self.rows).encode()
        path = seed.ROOT / 'Tables' / 'cangjie-common-table.tsv'
        self.assertEqual(path.read_bytes().replace(b'\r\n', b'\n'), content)
        document = (seed.ROOT / 'docs' / 'CANGJIE_COMMON_TABLE.md').read_text('utf-8-sig')
        self.assertIn(hashlib.sha256(content).hexdigest(), document)

    def test_lists_of_the_other_tables_for_lime(self):
        document = (seed.ROOT / 'docs' / 'CANGJIE_COMMON_TABLE.md').read_text('utf-8-sig')
        path = seed.ROOT / 'installer' / 'lime.db'
        for table in ('array', 'phonetic'):
            with contextlib.closing(sqlite3.connect(f'{path.as_uri()}?mode=ro', uri=True)) as db:
                rows = db.execute(f'SELECT code,word,basescore FROM {table} ORDER BY _id').fetchall()
            content = ''.join(f'{code}\t{word}\t{base}\n' for code, word, base in rows).encode()
            self.assertEqual((seed.ROOT / 'Tables' / f'{table}-common-table.tsv').read_bytes().replace(b'\r\n', b'\n'), content)
            self.assertIn(hashlib.sha256(content).hexdigest(), document)

    def test_list_of_the_removed_codes(self):
        table = [(code, word, base) for code, word, _, base in self.rows]
        rows = removal.removed(removal.read(removal.LEFT_OUT)[1:], table)
        self.assertEqual(removal.read(removal.OUTPUT), [removal.COLUMNS, *rows])
        self.assertEqual(len({row[0] for row in rows}), 269)

    def test_removed_character_needs_another_code(self):
        pair = ('group', 'x', '晿', selection.OUT)
        for table in ([('a', '日', 0)], [('a', '晿', 0), ('x', '晿', 0)]):
            with self.assertRaises(SystemExit):
                removal.removed([pair], table)

    def test_no_pair_is_there_two_times(self):
        self.assertEqual(len({row[:2] for row in self.rows}), len(self.rows))

    def test_version_follows_the_content(self):
        lines = [f'{code}\t\t{word}\t\t{score}\t{base}\n' for code, word, score, base in self.rows]
        content = ('code\tcode3r\tword\trelated\tscore\tbasescore\n' + ''.join(lines)).encode()
        self.assertTrue(self.info['version'].startswith('lime-core-cj-'))
        self.assertTrue(self.info['version'].endswith('-' + hashlib.sha256(content).hexdigest()[:8]))

    def test_order_of_the_rows_is_the_order_of_basescore(self):
        # LIME sorts by score, basescore, and _id. So the rows of a code must be there in the order of basescore.
        tables = set()
        path = seed.ROOT / 'installer' / 'lime.db'
        with contextlib.closing(sqlite3.connect(f'{path.as_uri()}?mode=ro', uri=True)) as db:
            for table, in db.execute("SELECT name FROM sqlite_master WHERE type='table' AND sql NOT LIKE '%VIRTUAL%'").fetchall():
                if {'code', 'basescore'} <= {column[1] for column in db.execute(f'PRAGMA table_info([{table}])')}:
                    last, wrong = {}, set()
                    for code, base in db.execute(f'SELECT code,coalesce(basescore,0) FROM [{table}] ORDER BY _id'):
                        if base > last.get(code, base):
                            wrong.add(code)
                        last[code] = base
                    self.assertEqual(sorted(wrong)[:5], [], table)
                    if last:
                        tables.add(table)
        self.assertEqual(tables, {'array', 'array40', 'cj', 'phonetic'})

    def test_each_source_has_its_notice(self):
        notice = (seed.ROOT / 'installer' / 'Phrase-LICENSE.txt').read_text('utf-8-sig')
        names = {line.split('\t')[2].split(' ')[0] for line in seed.MORE_CODES.read_text('utf-8-sig').split('\n')[1:-1]}
        self.assertEqual(names, {'Cangjie3-Plus', 'libcangjie', 'Cangjie5', 'Unihan', 'CNS11643', 'LIME'})
        for text in (*names, 'UNICODE LICENSE V3', '倉頡五代補完計劃（修訂）', '倉頡三代補完計劃（修訂）', 'Public Domain',
                     '數位發展部 2026 CNS11643中文標準交換碼全字庫', '沒有授權文字'):
            self.assertTrue(text in notice, text)


if __name__ == '__main__':
    unittest.main()
