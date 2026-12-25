"""Build installer/TCSC.cin, the 繁簡 table of DIME, from the table of lime-core.

Purpose: lime-core has the maintained 繁簡 table. Its data is from OpenCC 1.4.2, with 87 corrections, 69 of
them for 繁 to 簡. This script writes the same rows in the format that DIME reads: UTF-16 LE with a byte order mark, CRLF, and
a tab between the two characters.

Use: python scripts/build_tcsc_table.py <folder of a lime-core repository> <commit>    write the file
     python scripts/build_tcsc_table.py <folder of a lime-core repository>             check the file against its commit and
                                                                                       against the present commit of the folder

The submodule src/rust can stay at another commit. The file names its commit in the second line. The same commit always
gives the same bytes. After a change of the file, commit it and run scripts/list_supplied_table_hashes.py. Then run the
tests ConversionTable* of DIMETests.

DIME calls lime_han_convert_utf16. It reads this file only if that function gives an error, or in a build without lime-core. The
file has all rows of lime-core, so both ways give the same result for each character.
"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
TABLE = ROOT / "installer" / "TCSC.cin"
# DIME ignores the lines with #.
HEAD = """\
# The 繁簡 table of DIME. scripts/build_tcsc_table.py made this file from lime-core.
# lime-core commit: {commit}
# Data: Open Chinese Convert (OpenCC) 1.4.2, https://github.com/BYVoid/OpenCC
# Copyright 2010-2026 Carbo Kuo and contributors. Apache License, Version 2.0, see OpenCC-LICENSE.txt.
# The data was changed: one character to one character, some rows left out, some rows corrected.
"""


def git(folder, *arguments):
    return subprocess.run(["git", "-C", folder, *arguments], capture_output=True, check=True).stdout.decode("utf-8-sig")


def rows(folder, commit):
    source = git(folder, "show", f"{commit}:src/han/table.rs")
    part = source.split("pub static TO_SIMPLIFIED: [(char, char); ")[1]
    count, part = part.split("]", 1)
    found = re.findall(r"^    \('(.)', '(.)'\),$", part.split("];")[0], re.MULTILINE)
    if len(found) != int(count) or len(dict(found)) != len(found):
        raise SystemExit("The script cannot read the table of lime-core.")
    return found


def main():
    if len(sys.argv) not in (2, 3):
        raise SystemExit(__doc__)
    folder = sys.argv[1]
    if len(sys.argv) == 3:
        commit = git(folder, "rev-parse", "--verify", sys.argv[2] + "^{commit}").strip()
    else:
        commit = re.search("lime-core commit: ([0-9a-f]{40})", TABLE.read_text("utf-16"))[1]
    found = rows(folder, commit)
    lines = [*HEAD.format(commit=commit).splitlines(), "%chardef begin", *(f"{a}\t{b}" for a, b in found), "%chardef end"]
    data = b"\xff\xfe" + "".join(f"{line}\r\n" for line in lines).encode("utf-16-le")
    if len(sys.argv) == 3:
        TABLE.write_bytes(data)
    elif TABLE.read_bytes() != data:
        raise SystemExit("installer/TCSC.cin is not the table of its commit.")
    elif rows(folder, "HEAD") != found:
        raise SystemExit("The present lime-core has another table than installer/TCSC.cin.")
    print(f"{len(found)} rows")


if __name__ == "__main__":
    main()
