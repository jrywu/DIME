"""Build installer/TCFreq.cin, the scores of the characters, from the language model of DIME.

Purpose: DIME sorts the candidates of a search with * or ? with the scores that lime-core calculates from lime.db. If DIME
cannot read lime.db, it reads this file. The file has the same scores, so both ways give the same order.

Use: python scripts/build_tcfreq_table.py [--database installer/lime.db]            write the file
     python scripts/build_tcfreq_table.py [--database installer/lime.db] --check    check the file against the database
     --compare <file>    also compare the characters with another file, for example with the file of an earlier version

The rules R1, R2, and R3 are in src/rust/scripts/build_hanconvert_text.py, and a test of lime-core compares them with the function
that DIME calls. The scores are whole numbers. The most common character is first, and equal scores are in the order of
Unicode. The format is UTF-16 LE with a byte order mark, CRLF, and a tab between the character and its score. The same model
always gives the same bytes. After a change of the file, commit it and run scripts/list_supplied_table_hashes.py.
"""
import argparse
import re
import sys
from pathlib import Path

sys.dont_write_bytecode = True
ROOT = Path(__file__).resolve().parent.parent
TABLE = ROOT / "installer" / "TCFreq.cin"
sys.path.insert(0, str(ROOT / "src" / "rust" / "scripts"))
import build_han_table
import build_hanconvert_text

# DIME ignores the lines with #.
HEAD = """\
# The scores of the characters. scripts/build_tcfreq_table.py made this file from the language model of DIME.
# DIME 智慧選字詞庫, CC BY 4.0, https://creativecommons.org/licenses/by/4.0/ See Phrase-LICENSE.txt for its sources.
# The data was changed: the probabilities of the words were added for each character and converted to whole numbers.
"""


def content(known, rest):
    rows = sorted((known | rest).items(), key=lambda row: (-row[1], row[0]))
    lines = [*HEAD.splitlines(), "%chardef begin", *(f"{character}\t{score}" for character, score in rows), "%chardef end"]
    return b"\xff\xfe" + "".join(f"{line}\r\n" for line in lines).encode("utf-16-le")


def read(path):
    """The characters and the scores of a file, in their order."""
    return {character: int(score) for character, score in re.findall(r"^([^\s%#]+)\t(\d+)\r?$", path.read_text("utf-16"), re.MULTILINE)}


def main():
    parser = argparse.ArgumentParser(description="Build installer/TCFreq.cin from the language model of DIME.")
    parser.add_argument("--database", type=Path, default=ROOT / "installer" / "lime.db")
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--compare", type=Path)
    args = parser.parse_args()
    known, rest = build_hanconvert_text.character_scores(build_hanconvert_text.read_model(args.database), build_han_table.read_table())
    data = content(known, rest)
    if args.check and TABLE.read_bytes() != data:
        raise SystemExit("installer/TCFreq.cin does not have the scores of the database.")
    other = read(args.compare) if args.compare else None
    if not args.check:
        TABLE.write_bytes(data)
    if read(TABLE) != known | rest:
        raise SystemExit("The script cannot read its own file.")
    print(f"{len(known) + len(rest):,} characters: {len(known):,} from the model, {len(rest):,} through the other form of 繁簡")
    if other is not None:
        missing = [character for character in other if character not in known and character not in rest]
        print(f"{args.compare.name}: {len(other):,} characters, {len(missing):,} of them are not in the new file")
        print("The most common of them:", *(f"{character} {other[character]}" for character in missing[:20]))


if __name__ == "__main__":
    main()
