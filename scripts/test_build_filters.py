# Purpose: stop a build script with a filter that nobody named or read. docs/BUILD_FILTERS.md of lime-core has the rule.
# Use: python tests/test_build_filters.py            run the test
#      python tests/test_build_filters.py --release  also stop if the documents still have an open point (DECISION or RELEASE)
#      python tests/test_build_filters.py --accept [<file>=<reason>]...
#   --accept writes the present state into txt/build_filters.tsv. Use it after a person read the change.
#   A build script names each filter in a comment at the end of a line, for example: # FILTER M-01
#   A new filter needs a name in the script and an entry in both documents. --accept refuses a name without an entry.
#   If a file changed and has no new name, --accept also needs a reason, for example: scripts/build_x.py="only the output text changed"
#   The test looks at each .py file under scripts/, also in subfolders, and at each data file that a build script names.
#   A script that makes no supplied data has the mark "-" in place of the SHA-256. Give the reason as "<file>=-<reason>".
#   The test cannot understand the code. It only makes sure that a person reads each change and writes down the result.
#   The first line of the list says which entries of the documents belong here. An entry has the same text in a comment SCRIPT.
#   The same file is in DIME, as scripts/test_build_filters.py. There, it reads the documents from the submodule src/rust, or from the folder in LIME_CORE.
import hashlib
import os
import re
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIST = ROOT / 'txt' / 'build_filters.tsv'
PLACE = '# Place: '
HEAD = 'file\tSHA-256\tfilters\treason'
NO_DATA = '-'
MARK = re.compile(r'# FILTER ((?:[A-Z]-\d\d)(?:, [A-Z]-\d\d)*)$', re.M)
ENTRY = re.compile(r'^#### ([A-Z]-\d\d) ', re.M)
DATA_FILE = re.compile(r'''['"/]([\w.-]+\.(?:bin|cin|csv|json|occ|sql|tsv|txt))\b''', re.I)
CORES = (os.environ.get('LIME_CORE'), ROOT, ROOT / 'src' / 'rust')
DOCUMENTS = next((names for core in CORES if core
                  for names in [[Path(core, 'docs', name) for name in ('BUILD_FILTERS.md', 'BUILD_FILTERS_EN.md')]]
                  if all(name.exists() for name in names)), None)


def text(path):
    return path.read_text('utf-8-sig').replace('\r\n', '\n')


def digest(path):
    """The SHA-256 does not depend on the line ends of the working copy or on a byte order mark."""
    return hashlib.sha256(path.read_bytes().removeprefix(b'\xef\xbb\xbf').replace(b'\r\n', b'\n')).hexdigest()


def tracked():
    """The files of the repository, and the new files that Git does not ignore."""
    output = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '-z', '-c', '-o', '--exclude-standard'], check=True, capture_output=True).stdout
    return {name for name in output.decode().split('\0') if name and (ROOT / name).is_file()}


def scripts(files):
    return {name for name in files if name.startswith('scripts/') and name.endswith('.py') and Path(name).name != Path(__file__).name}


def imports(name):
    """The other scripts that a script imports from its folder."""
    words = {word for line in re.findall(r'^\s*(?:from|import) +([\w, ]+)', text(ROOT / name), re.M) for word in re.findall(r'\w+', line)}
    return {f'{Path(name).parent.as_posix()}/{word}.py' for word in words if (ROOT / name).with_name(f'{word}.py').exists()}


def data_files(name, files):
    """The files of the repository with a name that occurs in the script. An output of the script is also in the result."""
    names = {found.lower() for found in DATA_FILE.findall(text(ROOT / name))}
    return {file for file in files if Path(file).name.lower() in names and ROOT / file != LIST}


def marks(name):
    return ', '.join(sorted({mark for line in MARK.findall(text(ROOT / name)) for mark in line.split(', ')})) if name.endswith('.py') else ''


def read_list():
    place, head, *lines = text(LIST).splitlines()
    if head != HEAD or not place.startswith(PLACE):
        raise ValueError(f'{LIST.name} has other columns')
    return {name: tuple(rest) for name, *rest in (line.split('\t') for line in lines)}


def places():
    return set(text(LIST).splitlines()[0].removeprefix(PLACE).split('; '))


def builders(known):
    return {name for name, (value, _, _) in known.items() if name.endswith('.py') and value not in ('', NO_DATA)}


def missing(known, files):
    """The files that need a line in the list."""
    needed = scripts(files)
    for name in builders(known) & files:
        needed |= imports(name) | data_files(name, files)
    return needed - known.keys()


def documented():
    return set(ENTRY.findall(text(DOCUMENTS[0])))


def accept(words):
    reasons = dict(word.replace('\\', '/').split('=', 1) for word in words)
    known, files, problems = read_list(), tracked(), []
    lines = {name: line for name, line in known.items() if name in files}
    waiting = missing(lines, files) | set(lines) | reasons.keys() & files
    while waiting:
        name = waiting.pop()
        value, old, reason = lines.get(name, ('', '', ''))
        given = reasons.pop(name, None)
        if given is not None and given.startswith('-'):
            if marks(name):
                problems.append(f'{name}: a script with a filter needs its SHA-256')
            lines[name] = NO_DATA, '', given[1:]
        elif value != NO_DATA or given:
            new = marks(name)
            changed = digest(ROOT / name) != value
            if changed and not given and not set(new.split(', ')) - set(old.split(', ')) - {''}:
                problems.append(f'{name}: the file is new or changed, and it has no new name of a filter. Give a reason.')
            lines[name] = digest(ROOT / name), new, given or reason
        if not lines[name][1] and not lines[name][2]:
            problems.append(f'{name}: no filter and no reason')
        waiting |= missing(lines, files)
        lines.update({name: ('', '', '') for name in waiting if name not in lines})
    names = {mark for _, filters, _ in lines.values() for mark in filters.split(', ') if mark}
    if not DOCUMENTS:
        problems.append('the documents are not here. Give the folder of lime-core in LIME_CORE.')
    elif names - documented():
        problems.append(f'the documents do not have these filters: {sorted(names - documented())}')
    problems += [f'{name}: this file is not in the list' for name in reasons]
    if problems:
        raise SystemExit('\n'.join(sorted(set(problems))))
    content = [text(LIST).splitlines()[0], HEAD, *('\t'.join((name, *lines[name])) for name in sorted(lines))]
    LIST.write_text('\n'.join(content) + '\n', 'utf-8-sig', newline='\n')
    print(f'{LIST.relative_to(ROOT).as_posix()}: {len(lines)} files')


class BuildFilters(unittest.TestCase):
    def test_a_person_read_each_file(self):
        known, files = read_list(), tracked()
        self.assertEqual(sorted(missing(known, files)), [], 'new files: read them and use --accept')
        self.assertEqual(sorted(known.keys() - files), [], 'these files are missing')
        self.assertEqual([name for name, (value, _, _) in known.items() if value != NO_DATA and digest(ROOT / name) != value], [],
                         'these files changed: read the change, look for a filter, and use --accept')
        self.assertEqual({name: marks(name) for name in known}, {name: filters for name, (_, filters, _) in known.items()})
        self.assertEqual([name for name, (_, filters, reason) in known.items() if not filters and not reason], [], 'these files have no filter and no reason')

    def test_a_build_script_uses_only_build_scripts(self):
        known = read_list()
        wrong = {(name, other) for name in builders(known) for other in imports(name) if known.get(other, (NO_DATA,))[0] == NO_DATA}
        self.assertEqual(wrong, set())

    def test_each_mark_has_the_right_form(self):
        wrong = [f'{name}: {line.strip()}' for name in sorted(scripts(tracked())) for line in text(ROOT / name).splitlines()
                 if 'FILTER ' in line and not MARK.search(line)]
        self.assertEqual(wrong, [])

    @unittest.skipUnless(DOCUMENTS, 'the documents of lime-core are not here. Give the folder of lime-core in LIME_CORE.')
    def test_the_documents_have_each_filter(self):
        entries = [ENTRY.findall(text(path)) for path in DOCUMENTS]
        self.assertEqual(entries[0], entries[1], 'the two languages have other entries')
        self.assertEqual(len(entries[0]), len(set(entries[0])), 'an entry occurs two times')
        used = {mark for name in scripts(tracked()) for mark in marks(name).split(', ') if mark}
        self.assertEqual(sorted(used - set(entries[0])), [], 'the documents do not have these filters')
        # The scripts are in several repositories and branches. So each entry says where its script is.
        where = {name: re.findall(r'<!-- SCRIPT (.+?) -->', part)
                     for path in DOCUMENTS[:1] for name, part in zip(entries[0], re.split(r'^#### ', text(path), flags=re.M)[1:])}
        self.assertEqual([name for name, place in where.items() if len(place) != 1], [], 'an entry needs one comment SCRIPT')
        here = {name for name, place in where.items() if place[0] in places()}
        self.assertEqual(sorted(here - used), [], 'no script has the comment FILTER for these entries')

    @unittest.skipUnless('--release' in sys.argv, 'only for a release')
    def test_the_documents_are_ready_for_a_release(self):
        self.assertTrue(DOCUMENTS, 'the documents are not here')
        found = [f'{path.name}: {line}' for path in DOCUMENTS for line in re.findall(r'<!-- (?:DECISION|RELEASE).*?-->', text(path))]
        self.assertEqual(found, [])


if __name__ == '__main__':
    if '--accept' in sys.argv:
        accept([word for word in sys.argv[1:] if word != '--accept'])
    else:
        unittest.main(argv=[word for word in sys.argv if word != '--release'])
