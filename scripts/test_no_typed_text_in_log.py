# Purpose: stop a diagnostic log that contains typed text, a key, a candidate or the text of a document.
# Use: python scripts/test_no_typed_text_in_log.py
#   A build with DiagnosticLogging=true writes each debugPrint call to debug.txt. The user can send this file to us.
#   The test reads each call in src/. A call can contain a string only if ALLOWED_STRINGS names the expression.
#   It can never contain a character (%c), and never a name of FORBIDDEN. A call in a comment has the same rules.
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FORBIDDEN = re.compile(r'\b(wParam|lParam|codeIn|uCode|p?wch|ch|c|VirtualKey|Printable|CandIndex|rangeText|key|value)\b(?!\.length\(\))|_keystrokeBuffer\.Get\(\)(?!\.)')
# File names, names of fonts and input methods, and fixed words. All of them come from the program or from the settings.
ALLOWED_STRINGS = {
    '_pwszINIFileName', 'pFileName', 'pathToLoad', 'wszProgramFiles', 'cmdLine', 'bstrDescription', 'pSelkey', 'pEndkey', 'step',
    'lf.lfFaceName', 'cf.szFaceName', 'cfNew.szFaceName', 'cfRead.szFaceName', 'cfPre.szFaceName',
}
FIXED_WORDS = re.compile(r'^[^"]*\?\s*L"[^"]*"\s*:\s*L"[^"]*"$')


def calls(text):
    """Give the line and the arguments of each debugPrint call."""
    for match in re.finditer(r'\bdebugPrint\s*\(', text):
        place, depth, quoted, arguments, start = match.end(), 1, False, [], match.end()
        while depth and place < len(text):
            sign = text[place]
            if quoted:
                if sign == '\\':
                    place += 1
                elif sign == '"':
                    quoted = False
            elif sign == '"':
                quoted = True
            elif sign in '([{':
                depth += 1
            elif sign in ')]}':
                depth -= 1
            if not quoted and (depth == 0 or (depth == 1 and sign == ',')):
                arguments.append(text[start:place].strip())
                start = place + 1
            place += 1
        yield text.count('\n', 0, match.start()) + 1, arguments


def faults(arguments):
    if not arguments or not arguments[0].startswith('L"'):
        return []                                       # The declaration of the function.
    result = []
    kinds = [kind for kind in re.findall(r'%[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z|I64|w)?([a-zA-Z%])', arguments[0]) if kind != '%']
    if len(kinds) != len(arguments) - 1:
        result.append(f'{len(kinds)} formats for {len(arguments) - 1} values')
    for kind, value in zip(kinds, arguments[1:]):
        if kind in 'cC':
            result.append(f'a character: {value}')
        elif kind in 'sS' and value not in ALLOWED_STRINGS and not FIXED_WORDS.match(value):
            result.append(f'a string without permission: {value}')
        elif FORBIDDEN.search(value) and not FIXED_WORDS.match(value):
            result.append(f'typed text or a key: {value}')
    return result


class LogTest(unittest.TestCase):
    def test_the_rules_find_typed_text(self):
        for call in ('debugPrint(L"%s", rangeText)', 'debugPrint(L"%c", x)', 'debugPrint(L"vk=0x%02X", (UINT)wParam)',
                     'debugPrint(L"%d:%s", i, item->_ItemString.Get())', 'debugPrint(L"%x", wch)', 'debugPrint(L"%d", *_keystrokeBuffer.Get())'):
            self.assertTrue(any(faults(arguments) for _, arguments in calls(call)), call)
        for call in ('debugPrint(L"a, b = %d", (int)text.GetLength())', 'debugPrint(L"%s is %s", pFileName, ok ? L"valid" : L"not valid")'):
            self.assertFalse(any(faults(arguments) for _, arguments in calls(call)), call)

    def test_no_call_has_typed_text(self):
        found, count = [], 0
        for path in sorted((ROOT / 'src').rglob('*')):
            if path.suffix not in ('.cpp', '.h') or {'rust', 'tests'} & set(path.relative_to(ROOT / 'src').parts):
                continue
            for line, arguments in calls(path.read_text(encoding='utf-8-sig', errors='replace')):
                count += 1
                found += [f'{path.relative_to(ROOT).as_posix()}:{line}: {fault}' for fault in faults(arguments)]
        self.assertGreater(count, 100)
        self.assertEqual([], found, '\n' + '\n'.join(found))


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    unittest.main()
