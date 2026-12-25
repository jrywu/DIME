# Purpose: stop a build script with a filter that nobody named or read. docs/BUILD_FILTERS.md of lime-core has the rule.
# Use: python scripts/test_build_filters.py            run the test
#      python scripts/test_build_filters.py --accept   write the present state into txt/build_filters.tsv, after a person read the change
#      python scripts/test_build_filters.py --release  also stop if the documents still have an open point (DECISION or RELEASE)
#   A build script names each filter in a comment at the end of a line, for example: # FILTER M-01
#   txt/build_filters.tsv has the SHA-256 and the filters of each script. If a script changes, the test fails. Then read the change.
#   A new filter needs a name in the script and an entry in both documents. After that, use --accept.
#   The test cannot understand the code. It only makes sure that a person reads each change.
#   The test finds the scripts by their names and by their imports. A data file with a list needs a line in the file by hand.
#   The first line of the list says which entries of the documents belong here. An entry has the same text in a comment SCRIPT.
#   The same file is in lime-core, as tests/test_build_filters.py. Here, it reads the documents from the submodule src/rust, or from the folder in LIME_CORE.
import hashlib
import os
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPTS = ROOT / 'scripts'
LIST = ROOT / 'txt' / 'build_filters.tsv'
PLACE = '# Place: '
HEAD = 'file\tSHA-256\tfilters'
BUILDER = re.compile(r'(add|build|pack|select)_\w+\.py')
MARK = re.compile(r'# FILTER ((?:[A-Z]-\d\d)(?:, [A-Z]-\d\d)*)$', re.M)
ENTRY = re.compile(r'^#### ([A-Z]-\d\d) ', re.M)
CORES = (os.environ.get('LIME_CORE'), ROOT, ROOT / 'src' / 'rust')
DOCUMENTS = next((names for core in CORES if core
                  for names in [[Path(core, 'docs', name) for name in ('BUILD_FILTERS.md', 'BUILD_FILTERS_EN.md')]]
                  if all(name.exists() for name in names)), None)


def text(path):
    return path.read_text('utf-8-sig').replace('\r\n', '\n')


def digest(path):
    """The SHA-256 does not depend on the line ends of the working copy or on a byte order mark."""
    return hashlib.sha256(path.read_bytes().removeprefix(b'\xef\xbb\xbf').replace(b'\r\n', b'\n')).hexdigest()


def scripts():
    """The build scripts, and the files in the same folder that they import."""
    found, waiting = set(), [path for path in SCRIPTS.glob('*.py') if BUILDER.fullmatch(path.name)]
    while waiting:
        path = waiting.pop()
        if path not in found:
            found.add(path)
            names = re.findall(r'^\s*(?:from|import) +([\w, ]+)', text(path), re.M)
            waiting += [SCRIPTS / f'{word}.py' for name in names for word in re.findall(r'\w+', name) if (SCRIPTS / f'{word}.py').exists()]
    return {path.relative_to(ROOT).as_posix() for path in found}


def marks(name):
    return ', '.join(sorted({mark for line in MARK.findall(text(ROOT / name)) for mark in line.split(', ')}))


def read_list():
    place, head, *lines = text(LIST).splitlines()
    if head != HEAD or not place.startswith(PLACE):
        raise ValueError(f'{LIST.name} has other columns')
    return {name: (value, filters) for name, value, filters in (line.split('\t') for line in lines)}


def places():
    return set(text(LIST).splitlines()[0].removeprefix(PLACE).split('; '))


def accept():
    names = scripts() | {name for name in read_list() if (ROOT / name).exists()}
    lines = [text(LIST).splitlines()[0], HEAD, *(f'{name}\t{digest(ROOT / name)}\t{marks(name)}' for name in sorted(names))]
    LIST.write_text('\n'.join(lines) + '\n', 'utf-8-sig', newline='\n')
    print(f'{LIST.relative_to(ROOT).as_posix()}: {len(names)} files')


class BuildFilters(unittest.TestCase):
    def test_a_person_read_each_script(self):
        known = read_list()
        self.assertEqual(sorted(scripts() - known.keys()), [], 'new build scripts: read them and use --accept')
        self.assertEqual([name for name in known if not (ROOT / name).exists()], [], 'these files are missing')
        self.assertEqual([name for name, (value, _) in known.items() if digest(ROOT / name) != value], [],
                         'these files changed: read the change, look for a filter, and use --accept')
        self.assertEqual({name: marks(name) for name in known}, {name: filters for name, (_, filters) in known.items()})

    def test_each_mark_has_the_right_form(self):
        wrong = [f'{name}: {line.strip()}' for name in sorted(scripts()) for line in text(ROOT / name).splitlines()
                 if 'FILTER ' in line and not MARK.search(line)]
        self.assertEqual(wrong, [])

    @unittest.skipUnless(DOCUMENTS, 'the documents of lime-core are not here. Give the folder of lime-core in LIME_CORE.')
    def test_the_documents_have_each_filter(self):
        entries = [ENTRY.findall(text(path)) for path in DOCUMENTS]
        self.assertEqual(entries[0], entries[1], 'the two languages have other entries')
        self.assertEqual(len(entries[0]), len(set(entries[0])), 'an entry occurs two times')
        used = {mark for name in scripts() for mark in marks(name).split(', ') if mark}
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
        accept()
    else:
        unittest.main(argv=[word for word in sys.argv if word != '--release'])
