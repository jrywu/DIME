# Purpose: check the order of the candidates for the wildcards * and ?, and measure its time.
# Use: python -X utf8 scripts/check_wildcard_order.py [--work <folder>] [--keep] [--part 200] [--database installer/lime.db] [--time-only]
#   --work, --keep  Use this folder for table_parity.exe, and keep it. A later run does not build the program again.
#                   Remove the folder `after` when the code changes.
#   --part N        Take each Nth wildcard form of the codes. 1 takes all forms and needs a long time.
#   --time-only     Only measure.
# The check: the program writes each list two times, in the order of the table and in the order of the model. The script sorts
# the first list with the rules of src/rust/scripts/build_hanconvert_text.py and compares it with the second list. It does this
# again without the installed lime.db. Then DIME reads the installed TCFreq.cin, and the rules are the same.
# The time: the first and the following searches of a new process, for a* in 行列 and ru? in 注音, with TCFreq.cin and with the
# model. Run it alone, because other programs change the times.
# The script needs Visual Studio, Rust, and Python with SQLite. No program makes a window, and each one has a temporary profile.
import argparse
import concurrent.futures
import os
import shutil
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

from compare_table_lists import ROOT, SHARDS, client, profile, programs, run, test

sys.path.insert(0, str(ROOT / 'src/rust/scripts'))
import build_han_table
import build_hanconvert_text

# 行列30 without the extensions B to J, because their characters come after the sorted ones. Then 行列40, and all characters of 注音.
LISTS = [('array', 0, 'array-wildcards'), ('array', 4, 'array40-wildcards'), ('phonetic', 2, 'phonetic-wildcards')]
RUNS = 9


def ranks(database):
    """The key of each character for the sort. A text with several characters has the score 1, and an unknown one has 0."""
    words = build_hanconvert_text.read_model(database)
    known, rest = build_hanconvert_text.character_scores(words, build_han_table.read_table())
    scores = known | rest
    return lambda word: scores.get(word, 0) if len(word) < 2 else 1


def lists(path):
    """The words of each list, with the code of each word."""
    result = []
    for line in path.read_text('utf-8').splitlines():
        text = line.rsplit(' #', 1)[0].split(' ')
        result.append((text[:2], [tuple(item.rsplit(':', 1)) for item in text[2:]]))
    return result


def check(pool, program, inputs, installed, work, database, source):
    """source is the part that gives the scores, for the output of this script."""
    rank = ranks(database)
    different = total = candidates = 0
    for mode, scope, name in LISTS:
        output = {}
        for frequency in (0, 2):
            item = test(f'{installed.name}-{mode}-{scope}-{frequency}', mode, scope, name, frequency=frequency)
            root = profile(work / f'profile-{item["name"]}', inputs, item, 'personal', database)
            jobs = [pool.submit(run, program, item, shard, inputs / f'{name}.{shard}', root, installed,
                                work / f'{item["name"]}.{shard}', True) for shard in range(SHARDS)]
            for job in jobs:
                job.result()
            output[frequency] = [row for shard in range(SHARDS) for row in lists(work / f'{item["name"]}.{shard}')]
        moved = 0
        for (key, table), (other, model) in zip(output[0], output[2], strict=True):
            # Equal items keep their order, also with reverse=True.
            wanted = sorted(table, key=lambda item: rank(item[0]), reverse=True)
            # The list during typing (+) keeps the order of the table. Only 行列30 has the same list as after Space.
            if key[1] == '+' and (mode, scope) != ('array', 0):
                wanted = table
            total += 1
            candidates += len(table)
            moved += wanted != table
            if key != other or wanted != model:
                different += 1
                if different < 6:
                    print(f'{mode} {scope} {key}\n  wanted {wanted[:12]}\n  found  {model[:12]}')
        print(f'{source}, {mode} {scope}: {len(output[0]):,} lists, the order of {moved:,} changes', flush=True)
        if not moved:
            raise SystemExit('No list changed its order, so this check shows nothing.')
    print(f'{source}: {total:,} lists with {candidates:,} candidates, {different:,} with a wrong order')
    return different


def measure(program, inputs, installed, work, database):
    print('| 輸入 | 順序 | 第一次（毫秒） | 之後（毫秒） |\n|---|---|---:|---:|')
    for mode, scope, search, title in (('array', 0, 'a*', '行列 `a*`'), ('phonetic', 2, 'T:ru?', '注音 `ru?`')):
        # The engine and the tables are ready after the first two inputs. They have no wildcard.
        path = inputs / 'time.txt'
        path.write_text('\n'.join(['a', 'ru', *[search] * 12]) + '\n', encoding='utf-8', newline='\n')
        for frequency, name in ((0, '碼表'), (1, 'TCFreq'), (2, '詞庫分數')):
            item = test(f'time-{mode}-{frequency}', mode, scope, 'time', frequency=frequency)
            root = profile(work / f'profile-{item["name"]}', inputs, item, 'personal', database)
            first, later = [], []
            for _ in range(RUNS):
                output = work / 'time.out'
                environment = dict(os.environ, USERPROFILE=str(root / '0'), APPDATA=str(root / '0/AppData/Roaming'),
                                   LOCALAPPDATA=str(root / 'Local'), ProgramW6432=str(installed), ProgramFiles=str(installed))
                subprocess.run([str(program), *map(str, item['arguments']), str(path), str(output), 'time'], env=environment,
                               check=True, capture_output=True, creationflags=subprocess.CREATE_NO_WINDOW)
                # Each input has two lists. The time is before the key.
                times = [float(line.split(' ms ')[0]) for line in output.read_text('utf-8').splitlines() if f' ms {search} ' in line]
                first.append(times[0])
                later += times[2::2]
            print(f'| {title} | {name} | {statistics.median(first):.1f}（最多 {max(first):.1f}） | {statistics.median(later):.1f}（最多 {max(later):.1f}） |', flush=True)


def main():
    parser = argparse.ArgumentParser(description='Check the order of wildcard candidates and measure its time.')
    parser.add_argument('--work', type=Path)
    parser.add_argument('--keep', action='store_true')
    parser.add_argument('--part', type=int, default=200)
    parser.add_argument('--database', type=Path, default=ROOT / 'installer/lime.db')
    parser.add_argument('--time-only', action='store_true')
    args = parser.parse_args()
    keep = args.keep or args.work
    folder = (args.work or Path(tempfile.mkdtemp(prefix='dime_order_'))).resolve()
    folder.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix='run_', dir=folder))
    try:
        program = client(folder, 'after', '')
        inputs = work / 'inputs'
        subprocess.run([sys.executable, '-X', 'utf8', str(ROOT / 'scripts/make_table_inputs.py'), str(ROOT / 'installer'), str(inputs)],
                       check=True, capture_output=True)
        for _, _, name in LISTS:
            lines = (inputs / f'{name}.txt').read_text('utf-8').splitlines()
            # 注音 has fewer forms, so it takes more of them.
            lines = lines[::max(1, min(args.part, len(lines) // 400))]
            for shard in range(SHARDS):
                (inputs / f'{name}.{shard}').write_text('\n'.join(lines[shard::SHARDS]) + '\n', encoding='utf-8', newline='\n')
        installed = programs(work / 'programs', args.database, 'Tables')
        different = 0
        if not args.time_only:
            with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 4) // 2)) as pool:
                different = check(pool, program, inputs, installed, work, args.database, 'lime.db')
                without = programs(work / 'programs-without-database', None, 'Tables')
                different += check(pool, program, inputs, without, work, args.database, 'TCFreq.cin')
        measure(program, inputs, installed, work, args.database)
    finally:
        shutil.rmtree(work, ignore_errors=True)
        if not keep:
            shutil.rmtree(folder, ignore_errors=True)
    if different:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
