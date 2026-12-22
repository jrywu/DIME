"""Write the Dayi comparison inputs for scripts/compare_dayi_shortcuts.ps1.

Use: python scripts/make_dayi_inputs.py <TableTextServiceDaYi.txt> <output folder>
Output: inputs.txt, shortcut-codes.txt and DAYI-CUSTOM.cin.
"""
import pathlib
import re
import sys


def level_one(word):
    try:
        data = word.encode("cp950")
    except UnicodeEncodeError:
        return False
    return len(data) == 2 and 0xA440 <= int.from_bytes(data, "big") <= 0xC67E


source, output = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
text = source.read_text(encoding="utf-16").split("[Text]")[1].split("\n[")[0]
rows = re.findall(r'^"(.+?)"="(.+?)"\s*$', text, re.M)
shortcuts = [(c[0] + c[1] + c[3], w) for c, w in rows if len(c) == 4 and len(w) == 1 and level_one(w)]
codes = sorted({c for c, _ in shortcuts})

inputs = {c[:n] for c, _ in rows for n in range(1, len(c) + 1)} | set(codes)
for i, code in enumerate(codes):
    if i % 5 == 0:
        inputs |= {code[:2] + "*", code[0] + "?" + code[2], code + "*", code[0] + "*" + code[2], "?" + code[1:]}
for i, (code, _) in enumerate(rows):
    if len(code) == 4 and i % 20 == 0:
        inputs |= {code[:2] + "?" + code[3], code[:3] + "?", code[:2] + "*" + code[3]}
inputs |= {"ZZZ", "=", "=1", "***", "?*"}
# Users type lowercase letters. The engine also accepts uppercase letters.
ordered = sorted(inputs)
ordered = [c.lower() if i % 2 else c for i, c in enumerate(ordered)]
(output / "inputs.txt").write_text("\n".join(ordered) + "\n", encoding="ascii")
(output / "shortcut-codes.txt").write_text("\n".join(codes[i * 1009 % len(codes)] for i in range(len(codes))) + "\n", encoding="ascii")

# Repeat native words and shortcut words, and add new words, phrases and longer codes.
custom = []
for i, (code, word) in enumerate(shortcuts):
    if i % 7 == 0:
        custom.append((code, word))
    if i % 11 == 0:
        custom.append((code, "\u81ea\u8a02"))
    if i % 13 == 0:
        custom.append((code + "Z", word))
for i, (code, word) in enumerate(rows):
    if i % 97 == 0:
        custom.append((code, word))
lines = ["%gen_inp", "%chardef begin", *(f'"{c.lower()}"\t"{w}"' for c, w in custom), "%chardef end", ""]
(output / "DAYI-CUSTOM.cin").write_text("\r\n".join(lines), encoding="utf-16")
print(f"inputs={len(ordered)} shortcut_codes={len(codes)} shortcuts={len(shortcuts)} custom={len(custom)}")
