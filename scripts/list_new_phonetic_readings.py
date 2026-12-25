"""Write the readings of Big5 characters that DIME 1.3 did not have to a C++ header.

Purpose: installer/bpmf-ext.cin has more readings than phone.cin of DIME 1.3. The set
Big5 繁體中文 in 手動選字 leaves these readings out, so that the lists stay as in DIME 1.3.
The header has only rows of bpmf-ext.cin. Its source, OpenVanilla, is in the public domain.

Use: run this script from the repository after a change of installer/bpmf-ext.cin. It needs
the tag v1.3.644.
    python scripts/list_new_phonetic_readings.py          write the header
    python scripts/list_new_phonetic_readings.py --check  fail if the header is not current
The script also prints the number and the hash of the lists of DIME 1.3 for
PhoneticListsOfVersion13 in src/tests/InputTableTest.cpp.
"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
HEADER = ROOT / "src" / "PhoneticNewReadings.h"
OLD = "v1.3.644:installer/phone.cin"


def rows(data):
    text = data.decode("utf-16" if data[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8-sig")
    lists, mapping = {}, False
    for line in text.splitlines():
        line = line.strip()
        if line.lower().startswith("%chardef"):
            mapping = "begin" in line.lower()
            continue
        parts = line.split(None, 1)
        if mapping and len(parts) == 2:
            words = lists.setdefault(parts[0].strip('"').lower(), [])
            word = parts[1].strip().strip('"')
            if word not in words:
                words.append(word)
    return lists


def in_set(word):
    """The rule of CPhoneticFile::Keeps for Big5 繁體中文"""
    if "\u3105" <= word[0] <= "\u3129" or word[0] in "ˇˊˋ˙":
        return True
    try:
        pair = word[0].encode("cp950")
    except UnicodeEncodeError:
        return False
    code = pair[0] * 256 + pair[1] if len(pair) == 2 else 0
    return 0xA440 <= code <= 0xF9DC and not 0xC67E < code < 0xC940


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    old = rows(subprocess.run(["git", "-C", str(ROOT), "show", OLD], capture_output=True, check=True).stdout)
    new = rows((ROOT / "installer" / "bpmf-ext.cin").read_bytes())
    for code, words in old.items():
        if new.get(code, [])[:len(words)] != words:
            sys.exit(f"The list of {code} does not start with the list of DIME 1.3.")
    kept = sorted({word for words in old.values() for word in words if not in_set(word)})
    added = {code: [w for w in words if in_set(w) and w not in old.get(code, [])] for code, words in new.items()}
    added = {code: words for code, words in sorted(added.items()) if words}

    lines = [
        "#pragma once",
        "// scripts/list_new_phonetic_readings.py 產生這個檔案。資料取自 bpmf-ext.cin。",
        "// 這份清單只決定「Big5 繁體中文」在手動選字和聯想預選時列出哪些讀音：不列出 1.3 版沒有的讀音，候選清單才會和 1.3 版相同。",
        "// 這是使用者選擇的字集。其他字集和智慧選字都使用全部讀音，反查也列出全部讀音。這份清單不影響學習、聯想字和使用者的 Phone.cin。",
        f"// {len(added)} 個字碼，{sum(map(len, added.values()))} 筆。每行是一個字碼和它的字。",
        "static const wchar_t NEW_PHONETIC_READINGS[] =",
    ]
    quoted = lambda code: code.replace("\\", "\\\\").replace('"', '\\"')
    lines += [f'    L"{quoted(code)}\\t{"".join(words)}\\n"' for code, words in added.items()]
    lines[-1] += ";"
    lines += ["// Big5 繁體中文以外，但 1.3 版已經列出的字。", f'static const wchar_t OLD_PHONETIC_CHARACTERS[] = L"{"".join(kept)}";', ""]
    content = "\r\n".join(lines).encode("utf-8-sig")
    if "--check" in sys.argv[1:]:
        if HEADER.read_bytes().replace(b"\r\n", b"\n") != content.replace(b"\r\n", b"\n"):
            sys.exit(f"{HEADER} is not current. Run this script without --check.")
    else:
        HEADER.write_bytes(content)
    value = 2166136261
    # The user can type one consonant, one medial, one vowel and then one tone.
    typed = re.compile("(?=[^3467])[1qaz2wsxedcrfv5tgbyhn]?[ujm]?[8ik,9ol.0p;/-]?[3467]?")
    print("Codes that the user cannot type:", " ".join(sorted(code for code in old if not typed.fullmatch(code))))
    old = {code: words for code, words in old.items() if typed.fullmatch(code)}
    for code, words in sorted(old.items()):
        for unit in f"{code}\t{''.join(words)}\n":
            value = (value ^ ord(unit)) * 16777619 & 0xFFFFFFFF
    print(f"{len(added)} codes, {sum(map(len, added.values()))} readings, characters {''.join(kept)}; "
          f"DIME 1.3: {len(old)} lists, hash 0x{value:08x}")


main()
