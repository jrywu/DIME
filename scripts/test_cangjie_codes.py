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
import select_cangjie_codes as selection

# code, word, basescore
ROWS = [('a', '日', 90), ('a', '曰', 5), ('ab', '明', 80), ('jqa', '𣋀', 0), ('xi', '、', 0)]
FREE = {'one': [('za', '※'), ('za', '\u3000'), ('jq', '车'), ('a', '㕬'), ('xi', '丶'), ('jqb', '輸')], 'two': [('a', '㕬')]}


def choose(pairs, rows=ROWS, known=frozenset('日明丶')):
    selected, others = selection.select({'group': pairs}, FREE, rows, known)
    return selected, [row[3] for row in others]


class Selection(unittest.TestCase):
    def test_free_pair_comes_from_the_first_source(self):
        self.assertEqual(choose([('a', '㕬')]), ([('a', '㕬', 'one')], []))

    def test_pair_without_a_free_source_stays_out(self):
        self.assertEqual(choose([('a', '晿')]), ([], [selection.NO_LICENSE]))

    def test_punctuation_keys_stay_out(self):
        self.assertEqual(choose([('!', '！'), ("'", '、')]), ([], [selection.PUNCTUATION] * 2))

    def test_live_list_keeps_its_first_candidate(self):
        # 车 with the code jq would come before the code jqa, but 輸 with the code jqb comes after it.
        self.assertEqual(choose([('jq', '车'), ('jqb', '輸')]), ([('jqb', '輸', 'one')], [selection.PREVIEW]))

    def test_live_list_with_big5_characters_also_keeps_it(self):
        rows = [('hla', '㐀', 0), ('hlc', '欣', 9)]
        selected, others = selection.select({'group': [('hlb', '日')]}, {'one': [('hlb', '日')]}, rows, set())
        self.assertEqual((selected, others[0][3]), ([], selection.PREVIEW))

    def test_sentence_keeps_its_candidate(self):
        self.assertEqual(choose([('xi', '丶')]), ([], [selection.SENTENCE]))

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
        self.assertEqual(selection.unihan('U+94FC\tkCangjie\tCDT\nU+94FC\tkFenn\t1\n'), [('cdt', '铼')])


class BuildStep(unittest.TestCase):
    CONTENT = 'code\tcode3r\tword\trelated\tscore\tbasescore\na\t\t日\t\t0\t90\n'.encode()

    def test_rows_come_last_with_the_lowest_value(self):
        self.assertEqual(seed.add_codes(self.CONTENT, [('a', '㕬')]), self.CONTENT + 'a\t\t㕬\t\t0\t0\n'.encode())
        self.assertEqual(seed.add_codes(self.CONTENT, []), self.CONTENT)

    def test_repeated_pair_is_an_error(self):
        for pairs in ([('a', '日')], [('b', '月'), ('b', '月')]):
            with self.assertRaises(SystemExit):
                seed.add_codes(self.CONTENT, pairs)

    def test_file_format(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'more.tsv'
            path.write_text('code\tword\tsource\nzxaa\t\u3000\tx\n', 'utf-8-sig')
            self.assertEqual(seed.read_more_codes(path), [('zxaa', '\u3000')])
            for line in ('!\t！\tx', 'abcdef\t日\tx', 'a\t日月\tx', 'a\t日'):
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
        numbers, faults = self.faults(('a', '㕬', 0), ('za', '※', 0))
        self.assertEqual(faults, [])
        self.assertEqual((numbers['Added rows'], numbers['Codes with a longer list'], numbers['New codes']), (2, 1, 1))

    def test_changes_are_faults(self):
        self.assertIn('first candidate of a code', self.faults(('a', '㕬', 91))[1][0])
        self.assertIn('order of the present candidates', self.faults(('a', '㕬', 6))[1][0])
        self.assertIn('live list', self.faults(('jq', '车', 0))[1][0])
        self.assertIn('reverse lookup', self.faults(('q', '曰', 7))[1][0])
        self.assertIn('pattern', self.faults(('qb', '㕬', 81))[1][0])


class SuppliedFiles(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pairs = seed.read_more_codes(seed.MORE_CODES)
        path = seed.ROOT / 'installer' / 'lime.db'
        with contextlib.closing(sqlite3.connect(f'{path.as_uri()}?mode=ro', uri=True)) as db:
            cls.rows = db.execute('SELECT code,word,score,basescore FROM cj ORDER BY _id').fetchall()
            cls.info = dict(db.execute("SELECT title,desc FROM im WHERE code='cj'"))

    def test_seed_has_the_codes_at_the_end(self):
        self.assertEqual(self.rows[-len(self.pairs):], [(code, word, 0, 0) for code, word in self.pairs])
        self.assertEqual(int(self.info['amount']), len(self.rows))

    def test_no_pair_is_there_two_times(self):
        self.assertEqual(len({row[:2] for row in self.rows}), len(self.rows))

    def test_version_follows_the_content(self):
        lines = [f'{code}\t\t{word}\t\t{score}\t{base}\n' for code, word, score, base in self.rows]
        content = ('code\tcode3r\tword\trelated\tscore\tbasescore\n' + ''.join(lines)).encode()
        self.assertTrue(self.info['version'].startswith('lime-core-cj-'))
        self.assertTrue(self.info['version'].endswith('-' + hashlib.sha256(content).hexdigest()[:8]))

    def test_each_source_has_its_notice(self):
        notice = (seed.ROOT / 'installer' / 'Phrase-LICENSE.txt').read_text('utf-8-sig')
        names = {line.split('\t')[2].split(' ')[0] for line in seed.MORE_CODES.read_text('utf-8-sig').split('\n')[1:-1]}
        self.assertEqual(names, {'Cangjie3-Plus', 'libcangjie', 'Cangjie5', 'Unihan'})
        for text in (*names, 'UNICODE LICENSE V3', '倉頡五代補完計劃（修訂）', '倉頡三代補完計劃（修訂）', 'Public Domain'):
            self.assertTrue(text in notice, text)


if __name__ == '__main__':
    unittest.main()
