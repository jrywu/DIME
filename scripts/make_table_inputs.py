# Purpose: write the inputs of scripts/compare_table_lists.py for 行列 and 注音.
# Use: python scripts/make_table_inputs.py <folder with the .cin files> <output folder> [--quick]
# Output (UTF-8, one input on each line; src/tests/RustParity/table_parity.cpp explains the letters before a colon):
#   array.txt, array40.txt, phonetic.txt              each code, each start of a code, symbols, 特別碼, phrases, a sample of wildcards
#   array-wildcards.txt, array40-wildcards.txt, phonetic-wildcards.txt
#                       each form of a code with one "?", or with one "*" for one or more keys. --quick takes each 20th form
#   words.txt           a reverse lookup for each character of the basic plane and of the tables, and other text
#   compatibility.txt   a reverse lookup for each compatibility character of Han
#   *-CUSTOM.cin        own tables that repeat and extend the supplied tables
#   own/*.cin           own files for the names of the supplied tables
import sys
from pathlib import Path

from add_input_tables import read


def forms(codes):
    found = set()
    for code in codes:
        size = len(code)
        found |= {code[:i] + '?' + code[i + 1:] for i in range(size)}
        found |= {code[:i] + '*' + code[j:] for i in range(size) for j in range(i + 1, size + 1)}
    return sorted(form for form in found if form.strip('*?'))


def starts(codes):
    return {code[:size] for code in codes for size in range(1, len(code) + 1)}


def cased(lines):
    """The engine accepts lowercase and uppercase letters. Use the two forms."""
    return [line.upper() if i % 5 == 0 else line for i, line in enumerate(sorted(lines))]


def table(path, rows, heading=(), names=()):
    quote = lambda text: '"' + text.replace('\\', '\\\\').replace('"', '\\"') + '"'
    lines = ['%gen_inp', *heading]
    if names:
        lines += ['%keyname begin', *(f'{quote(key)}\t{quote(name)}' for key, name in names), '%keyname end']
    lines += ['%chardef begin', *(f'{quote(code)}\t{quote(word)}' for code, word in rows), '%chardef end', '']
    path.parent.mkdir(exist_ok=True)
    path.write_bytes(('\ufeff' + '\r\n'.join(lines)).encode('utf-16-le'))


def main():
    source, output, quick = Path(sys.argv[1]), Path(sys.argv[2]), '--quick' in sys.argv
    output.mkdir(parents=True, exist_ok=True)
    step = 20 if quick else 1

    def write(name, lines):
        (output / f'{name}.txt').write_text('\n'.join(lines) + '\n', encoding='utf-8', newline='\n')
        print(f'{name}: {len(lines):,}')

    cin = {name: read(source / f'{name}.cin') for name in (
        'Array', 'Array40', 'Array-Ext-B', 'Array-Ext-CD', 'Array-Ext-EF', 'Array-Phrase', 'Array-shortcode', 'Array-special',
        'bpmf-ext', 'bpmf-punctuations')}
    codes = {name: {code for code, _ in rows} for name, (rows, _, _) in cin.items()}
    odd = {'zzzz', '***', '?*', '*?', 'a**b', 'a?*', '=', '"', '\\', '%', '#', '[', '-', '1', "'", 'a b', '11111111'}
    symbols = {f'w{n}' for n in range(10)} | {f'hg{n}' for n in range(10)}

    keys = codes['Array'] | codes['Array-Ext-B'] | codes['Array-Ext-CD'] | codes['Array-Ext-EF']
    patterns = forms(keys)
    write('array-wildcards', cased(patterns[::step]))
    special = [*(f'S:{code}' for code in cased(starts(codes['Array-special']) | {'zz', 'a'})),
               *(f'V:{word}' for word in sorted({word for _, word in cin['Array-special'][0]} | {'一', '龜', '𠀀', '台灣'}))]
    phrases = cased(starts(codes['Array-Phrase']) | {'zzzz'}) + cased(forms(codes['Array-Phrase'])[::97 * step])
    write('array', cased(starts(keys) | starts(codes['Array-shortcode']) | symbols | odd | set(patterns[::41 * step])) + special
          + [f'Q:{code}' for code in phrases])

    patterns = forms(codes['Array40'])
    write('array40-wildcards', cased(patterns[::step]))
    symbols = {first + second for first in 'h8' for second in "'[]-="}
    write('array40', cased(starts(codes['Array40']) | symbols | odd | set(patterns[::41 * step])))

    patterns = forms(codes['bpmf-ext'])
    write('phonetic-wildcards', cased(patterns[::step]))
    # A person types a syllable, and * or ? for a sign that is not known. A code without a tone also finds the first tone.
    typed = starts(codes['bpmf-ext'])
    typed |= {code.rstrip('3467 ') + end for code in codes['bpmf-ext'] for end in ('?', '*', ' ', '')}
    typed |= set(patterns[::11])
    marks = {chr(code) for code in range(0x21, 0x7f)} | {f'\\{word}' for word in ('a', 'ab', 'zz', '1', 'a*')}
    write('phonetic', cased(starts(codes['bpmf-ext']) | odd | marks | set(patterns[::41 * step]))
          + [f'T:{code}' for code in cased(code for code in typed if code)])

    characters = [chr(code) for code in range(0x20, 0x10000) if not 0xd800 <= code < 0xe000]
    if quick:
        characters = characters[::20]
    words = {word for rows, _, _ in cin.values() for _, word in rows if len(word) > 1 or ord(word[0]) > 0xffff}
    other = ['一*', '*一', '一丁', '一 ', '?一', 'ab', '\U0001f600']
    write('words', [f'R:{word}' for word in characters + sorted(words)[::step] + other])

    write('compatibility', [f'R:{chr(code)}' for part in (range(0xf900, 0xfb00), range(0x2f800, 0x2fa20)) for code in part])

    for name, main_table, extra in (('ARRAY-CUSTOM', 'Array', 'Array-Phrase'), ('ARRAY40-CUSTOM', 'Array40', 'Array40'),
                                    ('PHONETIC-CUSTOM', 'bpmf-ext', 'bpmf-ext')):
        rows = [row for i, row in enumerate(cin[main_table][0]) if i % 97 == 0]
        rows += [(code, '自訂詞') for code, _ in cin[main_table][0][::83]] + [(code + 'z', '自') for code, _ in cin[main_table][0][::89]]
        rows += cin[extra][0][::101] + [('a', '甲'), ('ab', '甲乙'), ('zz', '丙')]
        table(output / f'{name}.cin', rows)
    for name in ('Array', 'Array40', 'Array-Ext-B', 'Array-Phrase', 'Array-shortcode', 'Array-special'):
        rows, _, names = cin[name]
        table(output / 'own' / f'{name}.cin', [*rows[::3], ('a', '自'), ('zz', '己')], names=names)
    rows, _, names = cin['bpmf-ext']
    table(output / 'own' / 'Phone.cin', [*rows[::3], ('1', '自')], names=names)


if __name__ == '__main__':
    main()
