# Purpose: check that DIME shows the characters of each code in the order of its table. The tables are the .cin files in
#   installer/, the Dayi table of Windows, and the supplied order of 倉頡.
# Use: python -X utf8 scripts/check_table_order.py --build <folder>
#        This step needs Visual Studio and Rust. It writes table_order.exe with the Rust core, for x64.
#      python -X utf8 scripts/check_table_order.py --run <folder> [--installer installer] [--cangjie <cj.tsv>]
#        This step also works in a VM. Use the output of scripts/build_cangjie_tables.py in lime-core for --cangjie.
#        This file has the order of the table before it had values from the language model.
# Each code runs with the candidate list and with 智慧選字. The profile is temporary. A character counts at its first place.
# The check fails for two characters in the wrong order, and for a character of the table that is missing.
# An additional character, such as a character of the shortcut rows of 大易, is only counted. The exit code is 1 for a failure.
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import xml.etree.ElementTree as tree
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lime_build_header import write_header

ROOT = Path(__file__).resolve().parent.parent
LIBRARIES = ('user32 gdi32 advapi32 shell32 ole32 oleaut32 uuid comdlg32 comctl32 shlwapi ntdll userenv ws2_32 dbghelp '
             'synchronization')


def build(folder, root=ROOT, client='table_order', number=None):
    """Build a client of src/tests/RustParity. The root can be the folder of another version of DIME.
    number is the commit number of lime-core for a copy without .git."""
    folder.mkdir(parents=True, exist_ok=True)
    folder = folder.resolve()
    names = [node.get('Include') for node in tree.parse(root / 'src/tests/DIMETests.vcxproj').iter() if node.tag.endswith('ClCompile')]
    sources = [root / 'src' / name[2:].lstrip('\\') for name in names if name and name.startswith('..\\')]
    sources.append(ROOT / f'src/tests/RustParity/{client}.cpp')
    write_header(root / 'src/rust', number)
    subprocess.run(['rustc', '--edition', '2024', '--crate-name', 'lime_core', '--crate-type', 'staticlib', '--target',
                    'x86_64-pc-windows-msvc', '-C', 'opt-level=3', '-C', 'target-feature=+crt-static',
                    str(root / 'src/rust/src/lib.rs'), '-o', str(folder / 'lime_core.lib')], check=True)
    options = ['/nologo /O2 /MT /MP4 /std:c++17 /EHsc /utf-8 /W3 /DUNICODE /D_UNICODE /DNDEBUG /DDIME_UNIT_TESTING /DLIME_UNIT_TESTING',
               '/DDIME_RUST_STORE /DDIME_RUST_SELECTION /DDIME_RUST_SESSION /DDIME_TWO_CODE', f'/I"{root / "src"}"',
               *(f'"{source}"' for source in sources), f'/Fo"{folder}\\\\"', f'/Fe"{folder}\\{client}.exe"', '/link /SUBSYSTEM:CONSOLE',
               f'"{folder}\\lime_core.lib"', ' '.join(f'{name}.lib' for name in LIBRARIES.split())]
    (folder / 'build.rsp').write_text('\n'.join(options), 'utf-8-sig')
    finder = Path(os.environ['ProgramFiles(x86)']) / 'Microsoft Visual Studio/Installer/vswhere.exe'
    studio = subprocess.run([str(finder), '-latest', '-products', '*', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
                             '-property', 'installationPath'], check=True, capture_output=True, text=True).stdout.strip()
    command = folder / 'build.cmd'
    command.write_text(f'@call "{studio}\\Common7\\Tools\\VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64 || exit /b 1\n'
                       f'@cl @"{folder}\\build.rsp"\n')
    environment = {name: value for name, value in os.environ.items() if name.lower() != 'nodefaultcurrentdirectoryinexepath'}
    subprocess.run([str(command)], check=True, env=environment, cwd=folder)


def rows(path):
    """The rows of a .cin file or of the Dayi file of Windows, in the order of the file."""
    data = path.read_bytes()
    text = data.decode('utf-16' if data[:2] in (b'\xff\xfe', b'\xfe\xff') else 'utf-8-sig')
    if '%chardef begin' in text:
        text = text.split('%chardef begin', 1)[1].split('%chardef end', 1)[0]
        lines = (re.match(r'\s*(".*?(?<!\\)"|\S+)\s+(".*"|\S.*?)\s*$', line) for line in text.splitlines())
        plain = lambda value: re.sub(r'\\(["\\])', r'\1', value[1:-1]) if value[0] == '"' and len(value) > 1 else value
        return [(plain(match[1]), plain(match[2])) for match in lines if match]
    text = re.split(r'(?m)^\[Text\]\s*$', text, maxsplit=1)[1].split('\n[', 1)[0]
    return [(match[1], match[2]) for match in re.finditer(r'(?m)^"([^"\n]+)"="([^"\n]+)"', text)]


def group(parts):
    codes = {}
    for code, word in parts:
        words = codes.setdefault(code.lower(), [])
        if word not in words:
            words.append(word)
    return codes


def check(folder, installer, cangjie):
    system = Path(os.environ['SystemDrive'] + '/Program Files/Windows NT/TableTextService')
    windows = system / 'TableTextServiceDaYi.txt'
    read = lambda *names: [row for name in names for row in rows(installer / name)]
    tables = {'array': read('Array.cin', 'Array-Ext-B.cin', 'Array-Ext-CD.cin', 'Array-Ext-EF.cin'), 'array40': read('Array40.cin'),
              'phrase': read('Array-Phrase.cin'), 'shortcode': [row for row in read('Array-shortcode.cin') if len(row[0]) < 3],
              'phonetic': read('bpmf-ext.cin')}
    if windows.exists():
        tables['dayi'] = rows(windows)
    if cangjie:
        lines = [line.split('\t') for line in cangjie.read_text('utf-8-sig').splitlines()]
        code, word, value = (lines[0].index(name) for name in ('code', 'word', 'basescore'))
        tables['cangjie'] = [(line[code], line[word]) for line in sorted(lines[1:], key=lambda line: -int(line[value] or 0))]
    failed = 0
    with tempfile.TemporaryDirectory(prefix='dime-order-') as name:
        root = Path(name)
        shutil.copytree(installer, root / 'programs/DIME', ignore=lambda _, names: [n for n in names if not n.endswith(('.cin', 'lime.db'))])
        # 行列 opens the table of Windows as its phrase table before it loads the other tables of 行列.
        (root / 'programs/Windows NT/TableTextService').mkdir(parents=True)
        for table in system.glob('TableTextService*.txt'):
            shutil.copy(table, root / 'programs/Windows NT/TableTextService')
        jobs = []
        for table, content in tables.items():
            expected = group(content)
            (root / f'{table}.txt').write_bytes('\n'.join(expected).encode() + b'\n')
            for preselect in (0, 2):
                profile = root / f'{table}{preselect}'
                for part in ('AppData/Roaming/DIME', 'AppData/Local/DIME'):
                    (profile / part).mkdir(parents=True)
                # 倉頡 reads the personal database in the list, and it uses the supplied order for 智慧選字.
                shutil.copy(installer / 'lime.db', profile / 'AppData/Local/DIME')
                environment = os.environ | {'USERPROFILE': str(profile), 'APPDATA': str(profile / 'AppData/Roaming'),
                                            'LOCALAPPDATA': str(profile / 'AppData/Local'), 'ProgramW6432': str(root / 'programs'),
                                            'ProgramFiles': str(root / 'programs')}
                output = root / f'{table}{preselect}.txt'
                while sum(job[3].poll() is None for job in jobs) >= 4:
                    time.sleep(0.1)
                process = subprocess.Popen([str(folder / 'table_order.exe'), table, str(preselect), str(root / f'{table}.txt'), str(output)],
                                           env=environment, cwd=root)
                jobs.append((table, preselect, expected, process, output))
        for table, preselect, expected, process, output in jobs:
            code = process.wait()
            lists = {}
            if not code:
                for line in output.read_bytes().decode().splitlines():
                    parts = line.split('\t')
                    lists[parts[0]] = list(dict.fromkeys(parts[1:]))
            wrong, missing, more = [], [], 0
            for key, words in expected.items():
                shown = lists.get(key, [])
                if [word for word in shown if word in words] != [word for word in words if word in shown]:
                    wrong.append((key, words, shown))
                if not set(words) <= set(shown):
                    missing.append((key, [word for word in words if word not in shown]))
                more += any(word not in words for word in shown)
            many = sum(len(words) > 1 for words in expected.values())
            print(f'{table}, preselect {preselect}: exit {code}, codes {len(expected)}, with two or more {many}, '
                  f'wrong order {len(wrong)}, missing {len(missing)}, with more characters {more}')
            for item in wrong[:3] + missing[:3]:
                print('   ', *(ascii(part)[:200] for part in item))
            failed += bool(code or wrong or missing)
    return failed


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--build', type=Path)
    parser.add_argument('--run', type=Path)
    parser.add_argument('--installer', type=Path, default=ROOT / 'installer')
    parser.add_argument('--cangjie', type=Path)
    options = parser.parse_args()
    if not options.build and not options.run:
        parser.error('give --build or --run')
    if options.build:
        build(options.build)
    raise SystemExit(1 if options.run and check(options.run.resolve(), options.installer.resolve(), options.cangjie) else 0)


if __name__ == '__main__':
    main()
