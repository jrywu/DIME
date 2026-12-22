"""Write the SHA-256 values of all supplied tables in the git history to a C++ header.

Purpose: DIME copies its supplied tables into the user folder. A backup must not contain
these copies, also when an earlier release supplied them. DIMESettings compares the hash of
each table in the user folder with this list. The header contains hashes only.

Use: run this script from the repository after a change of a table in installer/.
    python scripts/list_supplied_table_hashes.py          write the header
    python scripts/list_supplied_table_hashes.py --check  fail if the header is not current

Git can store a text file with LF and check it out with CRLF. Thus the list has both forms.
"""
import hashlib
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HEADER = ROOT / "src" / "DIMESettings" / "SuppliedTables.h"


def git(*arguments, data=None):
    return subprocess.run(["git", "-C", str(ROOT), *arguments], input=data,
                          capture_output=True, check=True).stdout


def forms(content):
    yield content
    if content[:2] in (b"\xff\xfe", b"\xfe\xff"):
        return  # Git does not convert UTF-16 files.
    text = content.replace(b"\r\n", b"\n")
    yield text
    yield text.replace(b"\n", b"\r\n")


def main():
    # HEAD has all releases in its history. Other branches do not change the result.
    listing = git("log", "--raw", "--no-abbrev", "--no-renames", "-m", "--format=", "HEAD",
                  "--", "installer/*.cin").decode()
    blobs = {line.split()[3] for line in listing.splitlines() if line.startswith(":")}
    blobs |= {line.split()[2] for line in
              git("ls-tree", "-r", "HEAD", "--", "installer/").decode().splitlines()
              if line.endswith(".cin")}
    blobs.discard("0" * 40)
    hashes = {hashlib.sha256(form).hexdigest()
              for blob in blobs for form in forms(git("cat-file", "blob", blob))}
    lines = ["#pragma once",
             "// scripts/list_supplied_table_hashes.py 產生這個檔案。",
             "// 各版 DIME 隨附碼表的 SHA-256。備份時不收錄內容相符的碼表。",
             "static const wchar_t* const SUPPLIED_TABLES[] = {",
             *(f'    L"{value}",' for value in sorted(hashes)), "};", ""]
    content = b"\xef\xbb\xbf" + "\r\n".join(lines).encode()
    if "--check" in sys.argv[1:]:
        current = HEADER.read_bytes().replace(b"\r\n", b"\n") if HEADER.exists() else b""
        if current != content.replace(b"\r\n", b"\n"):
            sys.exit("SuppliedTables.h is not current. Run scripts/list_supplied_table_hashes.py.")
    else:
        HEADER.write_bytes(content)
    print(f"{len(blobs)} tables, {len(hashes)} hashes")


main()
