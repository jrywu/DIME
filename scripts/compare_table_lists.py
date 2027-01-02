# Purpose: compare the lists of 行列 and 注音 with the lists of an earlier version of DIME.
#   The earlier version reads the .cin files. The current version reads lime.db, and the .cin files if it cannot read lime.db.
# Use: python -X utf8 scripts/compare_table_lists.py [--baseline 875678f] [--quick] [--part 25] [--only <text>] [--sources personal,installed,file,damaged]
#        [--database installer/lime.db] [--work <folder>] [--keep] [--before-only]
#   --quick         Take a part of the inputs. Without it, the inputs are all codes, wildcard forms, and characters.
#   --part N        Take each Nth input of a file with more than 2000 inputs. The earlier version reads a complete file for each code, so all inputs need hours.
#   --only          Run only the tests with this text in the name.
#   --sources       personal: lime.db of the user. installed: lime.db of the installation. file: no lime.db.
#                   damaged: the two databases are not databases. The last two must give the same lists from the .cin files.
#   --work, --keep  Use this folder for the two clients, and keep it. A later run does not build a client that is there.
#                   Remove the folder `after` when the code changes.
#   --before-only   Only write the lists of the earlier version.
# The script needs Visual Studio and Rust. No client makes a window, and each one has a temporary profile.
# The lists of the earlier version stay in txt/TestResults/table-lists-<commit>-<hash of the inputs>.
# A reverse lookup of a symbol can be different: Windows compares some symbols as equal, for example Τ and τ, and the search in
# a file uses this comparison. lime.db finds only the same symbol. The characters U+FA00 to U+FAFF and U+F907 with U+F908 have the same problem.
# The script counts these lines, but they are no error.
# A line has the input, the number of candidates, a hash of the list, and the first candidates.
import argparse
import concurrent.futures
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import zipfile
from pathlib import Path

from check_table_order import build

ROOT = Path(__file__).resolve().parent.parent
SHARDS = 12
ARRAY_FILES = ('Array', 'Array40', 'Array-Ext-B', 'Array-Ext-CD', 'Array-Ext-EF', 'Array-Phrase', 'Array-shortcode', 'Array-special')
OTHER_FILES = ('bpmf-ext', 'bpmf-punctuations', 'TCFreq', 'TCSC')


def test(name, mode, scope, inputs, custom=0, smart=0, frequency=0, four=0, own=()):
    return {'name': name, 'arguments': [mode, scope, custom, smart, frequency, four], 'inputs': inputs, 'custom': custom, 'own': own}


OWN = ('Array', 'Array-Ext-B', 'Array-Phrase', 'Array-shortcode', 'Array-special')
TESTS = [
    test('array-all', 'array', 3, 'array'),
    test('array-all-wildcards', 'array', 3, 'array-wildcards'),
    test('array-all-words', 'array', 3, 'words'),
    test('array-all-frequency', 'array', 3, 'array', frequency=1),
    test('array-custom-first', 'array', 3, 'array', custom=1),
    test('array-custom-last', 'array', 3, 'array', custom=2),
    test('array-own', 'array', 3, 'array', own=OWN),
    test('array-own-main', 'array', 1, 'array', own=OWN[:1]),
    test('array-own-extension', 'array', 1, 'array', own=OWN[1:2]),
    test('array-a', 'array', 0, 'array'),
    test('array-ab', 'array', 1, 'array'),
    test('array-abcd', 'array', 2, 'array'),
    test('array-big5', 'array', 5, 'array'),
    test('array-big5-custom', 'array', 5, 'array', custom=1),
    test('array-big5-four', 'array', 5, 'array', four=1),
    test('array-big5-own', 'array', 5, 'array', own=OWN[:1]),
    *(test(f'array-{name}-compatibility', 'array', scope, 'compatibility') for name, scope in (('all', 3), ('big5', 5), ('40', 4))),
    test('array40', 'array', 4, 'array40'),
    test('array40-wildcards', 'array', 4, 'array40-wildcards'),
    test('array40-words', 'array', 4, 'words'),
    test('array40-four', 'array', 4, 'array40', four=1),
    test('array40-frequency', 'array', 4, 'array40-wildcards', frequency=1),
    test('array40-custom', 'array', 4, 'array40', custom=1),
    test('array40-own', 'array', 4, 'array40', own=('Array40',)),
    *(test(f'phonetic-{name}{end}', 'phonetic', scope, inputs) for scope, name in enumerate(('traditional', 'han', 'all'))
      for end, inputs in (('', 'phonetic'), ('-wildcards', 'phonetic-wildcards'), ('-words', 'words'), ('-compatibility', 'compatibility'))),
    *(test(f'phonetic-{name}-smart', 'phonetic', scope, 'phonetic', smart=1) for scope, name in enumerate(('traditional', 'han', 'all'))),
    test('phonetic-frequency', 'phonetic', 2, 'phonetic', frequency=1),
    test('phonetic-custom-first', 'phonetic', 2, 'phonetic', custom=1),
    test('phonetic-custom-last', 'phonetic', 0, 'phonetic', custom=2),
    test('phonetic-own', 'phonetic', 0, 'phonetic', own=('Phone',)),
]


def client(work, name, commit):
    """Build the client of a version one time. An empty commit is the working tree."""
    program = work / name / 'table_parity.exe'
    if program.exists():
        return program
    root, number = ROOT, None
    if commit:
        root = work / f'tree-{name}'
        subprocess.run(['git', '-C', str(ROOT), 'worktree', 'add', '--detach', str(root), commit], check=True, capture_output=True)
        core = subprocess.run(['git', '-C', str(ROOT), 'ls-tree', commit, 'src/rust'], check=True, capture_output=True, text=True).stdout.split()[2]
        archive = work / f'core-{name}.zip'
        subprocess.run(['git', '-C', str(ROOT / 'src/rust'), 'archive', '--format=zip', '-o', str(archive), core], check=True)
        with zipfile.ZipFile(archive) as file:
            file.extractall(root / 'src/rust')
        # The copy has no .git, so the number of its commit comes from the submodule.
        number = subprocess.run(['git', '-C', str(ROOT / 'src/rust'), 'rev-list', '--count', core], check=True, capture_output=True,
                                text=True).stdout.strip()
    try:
        build(work / name, root, 'table_parity', number)
    finally:
        if commit:
            subprocess.run(['git', '-C', str(ROOT), 'worktree', 'remove', '--force', str(root)], check=True)
    return program


def is_symbol(line):
    """The line is a reverse lookup of one character that is not Han, or that Windows compares as a symbol or as two rows."""
    text = line.decode('utf-8', 'replace').split(' = ')[0]
    return len(text) == 3 and text.startswith('R:') and not re.match('[〇㐀-鿿豈-句契-刺𠀀-𿿿]', text[2])


def programs(folder, database, tables):
    """The Program Files folder of a version. tables is the folder of the 行列 files."""
    dime = folder / 'DIME'
    (dime / tables).mkdir(parents=True, exist_ok=True)
    for name in ARRAY_FILES:
        shutil.copy2(ROOT / f'installer/{name}.cin', dime / tables)
    for name in OTHER_FILES:
        shutil.copy2(ROOT / f'installer/{name}.cin', dime)
    text = Path(os.environ['SystemDrive'] + '/Program Files/Windows NT/TableTextService')
    shutil.copytree(text, folder / 'Windows NT/TableTextService', dirs_exist_ok=True, ignore=lambda _, names: [n for n in names if not n.endswith('.txt')])
    if database:
        shutil.copy2(database, dime / 'lime.db')
    return folder


def profile(folder, inputs, item, source, database):
    """Each part has its own files, because a version can write copies there. All parts read the same database."""
    local = folder / 'Local/DIME'
    local.mkdir(parents=True)
    for shard in range(SHARDS):
        roaming = folder / f'{shard}/AppData/Roaming/DIME'
        roaming.mkdir(parents=True)
        if item['custom']:
            mode, scope = item['arguments'][:2]
            custom = 'PHONETIC-CUSTOM' if mode == 'phonetic' else 'ARRAY40-CUSTOM' if scope == 4 else 'ARRAY-CUSTOM'
            shutil.copyfile(inputs / f'{custom}.cin', roaming / f'{custom.replace("40", "")}.cin')
        if item['arguments'][4]:
            # DIME uses this file only if the user changed it. The new line changes no list. An earlier DIME copied the file without a change.
            own = '\r\n# own\r\n' if item['arguments'][4] == 1 else ''
            (roaming / 'TCFreq.cin').write_bytes((ROOT / 'installer/TCFreq.cin').read_bytes() + own.encode('utf-16-le'))
        for name in item['own']:
            # The date is later than the date of the supplied file.
            shutil.copyfile(inputs / 'own' / f'{name}.cin', roaming / f'{name}.cin')
    if source == 'personal':
        shutil.copyfile(database, local / 'lime.db')
    elif source == 'damaged':
        (local / 'lime.db').write_bytes(b'This is not a database. ' * 4000)
    elif source:
        # A profile with only Phrase.db does not get a copy of the installed database.
        (local / 'Phrase.db').write_bytes(b'')
    return folder


def run(program, item, shard, inputs, root, installed, output, full=False):
    user = root / str(shard)
    environment = dict(os.environ, USERPROFILE=str(user), APPDATA=str(user / 'AppData/Roaming'), LOCALAPPDATA=str(root / 'Local'),
                       ProgramW6432=str(installed), ProgramFiles=str(installed))
    command = [str(program), *map(str, item['arguments']), str(inputs), str(output)] + (['full'] if full else [])
    done = subprocess.run(command, env=environment, capture_output=True, text=True, creationflags=subprocess.CREATE_NO_WINDOW)
    if done.returncode:
        raise SystemExit(f'{item["name"]}, part {shard}: exit code {done.returncode} {done.stdout} {done.stderr}')
    return int(done.stdout.split('lists=')[1].split()[0])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--baseline', default='875678f')
    parser.add_argument('--quick', action='store_true')
    parser.add_argument('--part', type=int, default=1)
    parser.add_argument('--only', default='')
    parser.add_argument('--sources', default='personal,installed,file,damaged')
    parser.add_argument('--database', type=Path, default=ROOT / 'installer/lime.db')
    parser.add_argument('--work', type=Path)
    parser.add_argument('--keep', action='store_true')
    parser.add_argument('--before-only', action='store_true')
    args = parser.parse_args()
    work = (args.work or Path(tempfile.mkdtemp(prefix='dime_tables_'))).resolve()
    work.mkdir(parents=True, exist_ok=True)
    tests = [item for item in TESTS if args.only in item['name']]
    failed = lists = 0
    try:
        inputs = work / 'inputs'
        shutil.rmtree(inputs, ignore_errors=True)
        subprocess.run([sys.executable, '-X', 'utf8', str(ROOT / 'scripts/make_table_inputs.py'), str(ROOT / 'installer'), str(inputs)]
                       + (['--quick'] if args.quick else []), check=True)
        digest = hashlib.sha256((ROOT / 'src/tests/RustParity/table_parity.cpp').read_bytes())
        for path in sorted(inputs.rglob('*.*')):
            digest.update(path.read_bytes())
        cache = ROOT / 'txt/TestResults' / f'table-lists-{args.baseline}-{digest.hexdigest()[:12]}{f"-part{args.part}" if args.part > 1 else ""}'
        cache.mkdir(parents=True, exist_ok=True)
        for path in list(inputs.glob('*.txt')):
            lines = path.read_text('utf-8').splitlines()
            lines = lines[::args.part] if len(lines) > 2000 else lines
            for shard in range(SHARDS):
                (inputs / f'{path.stem}.{shard}').write_text('\n'.join(lines[shard::SHARDS]) + '\n', encoding='utf-8', newline='\n')
        with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 4) - 3)) as pool:
            def all_parts(program, item, installed, source, folder):
                root = profile(Path(tempfile.mkdtemp(prefix='profile_', dir=work)), inputs, item, source, args.database)
                jobs = [pool.submit(run, program, item, shard, inputs / f'{item["inputs"]}.{shard}', root, installed,
                                    folder / f'{item["name"]}.{shard}.new') for shard in range(SHARDS)]
                total = sum(job.result() for job in jobs)
                shutil.rmtree(root, ignore_errors=True)
                for shard in range(SHARDS):
                    (folder / f'{item["name"]}.{shard}.new').replace(folder / f'{item["name"]}.{shard}')
                return total

            missing = [item for item in tests if not all((cache / f'{item["name"]}.{shard}').exists() for shard in range(SHARDS))]
            if missing:
                before = client(work, 'before', args.baseline)
                installed = programs(work / 'programs-before', None, '.')
                for item in missing:
                    start = time.time()
                    print(f'before {item["name"]}: {all_parts(before, item, installed, None, cache):,} lists, {time.time() - start:.0f} s', flush=True)
            if args.before_only:
                return
            after = client(work, 'after', '')
            for source in args.sources.split(','):
                database = args.database if source in ('personal', 'installed') else None
                installed = programs(work / f'programs-{source}', database, 'Tables')
                if source == 'damaged':
                    (installed / 'DIME/lime.db').write_bytes(b'This is not a database. ' * 4000)
                folder = work / f'lists-{source}'
                folder.mkdir(exist_ok=True)
                for item in tests:
                    start = time.time()
                    total = all_parts(after, item, installed, source, folder)
                    different, symbols, shown = 0, 0, []
                    for shard in range(SHARDS):
                        old = (cache / f'{item["name"]}.{shard}').read_bytes().split(b'\n')
                        new = (folder / f'{item["name"]}.{shard}').read_bytes().split(b'\n')
                        if len(old) != len(new):
                            raise SystemExit(f'{item["name"]}: another number of lines')
                        wrong = [pair for pair in zip(old, new) if pair[0] != pair[1]]
                        if source in ('personal', 'installed'):
                            symbols += sum(is_symbol(pair[0]) for pair in wrong)
                            wrong = [pair for pair in wrong if not is_symbol(pair[0])]
                        different += len(wrong)
                        shown += wrong[:2]
                    lists += total
                    failed += different
                    print(f'{source} {item["name"]}: {total:,} lists, {different:,} different, '
                          + (f'{symbols:,} symbols, ' if symbols else '') + f'{time.time() - start:.0f} s', flush=True)
                    for old, new in shown[:4]:
                        print(f'  before {old.decode("utf-8", "replace")}\n  after  {new.decode("utf-8", "replace")}')
        print(f'{lists:,} lists, {failed:,} different')
    finally:
        if not args.keep and not args.work:
            shutil.rmtree(work, ignore_errors=True)
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
