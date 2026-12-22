"""Write the Dayi comparison inputs for scripts/compare_dayi_table.ps1.

Use: python scripts/make_dayi_inputs.py <TableTextServiceDaYi.txt> <output folder>
Output:
  inputs.txt        every code, every prefix, every shortcut code, every symbol key and phrase head,
                    and a sample of wildcard forms
  wildcards.txt     every form of every code with one "?" or with one "*" for one or more keys
  words.txt         a reverse lookup for each Unicode character in the basic plane, and other text
  bench.txt         codes, wildcard forms and words for the benchmark
  DAYI-CUSTOM.cin   a custom table that repeats and extends the Windows table
  Dayi.cin          a small user table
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


def section(name):
    return text.split(f"\n[{name}]")[1].split("\n[")[0]


def write(name, lines):
    (output / name).write_text("\n".join(lines) + "\n", encoding="utf-8")


source, output = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
text = source.read_text(encoding="utf-16")
rows = re.findall(r'^"(.+?)"="(.+?)"\s*$', section("Text"), re.M)
codes = sorted({c for c, _ in rows})
shortcuts = [(c[0] + c[1] + c[3], w) for c, w in rows if len(c) == 4 and len(w) == 1 and level_one(w)]
symbols = [s.replace('\\"', '"').replace("\\\\", "\\") for s in re.findall(r'^"(=.+?)"="', section("Symbol"), re.M)]
phrases = re.findall(r'^"(.+?)"="', section("Phrase"), re.M)

wildcards = set()
for code in codes:
    wildcards |= {code[:i] + "?" + code[i + 1:] for i in range(len(code))}
    wildcards |= {code[:i] + "*" + code[j:] for i in range(len(code)) for j in range(i + 1, len(code) + 1)}
wildcards = sorted(w for w in wildcards if w.strip("*?"))

inputs = {c[:n] for c in codes for n in range(1, len(c) + 1)} | {c for c, _ in shortcuts} | set(symbols)
inputs |= set(wildcards[::40]) | {"ZZZ", "=", "=1", "***", "?*", "*?1", "1**2", "1?*", "[1", "1[", "-1", "1'", "11111"}
# Users type lowercase letters. The engine also accepts uppercase letters.
ordered = [c.lower() if i % 2 else c for i, c in enumerate(sorted(inputs))]
heads = sorted(set(phrases)) + ["\u4e00\u4e00", "\u3002"]
write("inputs.txt", ordered + ["P:" + p for p in heads])
write("wildcards.txt", [c.lower() if i % 2 else c for i, c in enumerate(wildcards)])
characters = [chr(c) for c in range(0x20, 0x10000) if not 0xD800 <= c < 0xE000]
other = ["\U00020000", "\U0001f600", "\u4e00*", "*\u4e00", "\u4e00\u4e01", "\u4e00 ", "?\u4e00", "ab"]
write("words.txt", ["R:" + c for c in characters + other])

four = [c for c in codes if len(c) == 4]
step = len(four) / 200
bench = [four[int(i * step)] for i in range(200)]
bench = [bench[i * 77 % 200].lower() for i in range(200)]
patterns = [f"W:{c[0]}{c[1]}*{c[3]}" for c in bench[:40]] + [f"W:{c[0]}?{c[2]}{c[3]}" for c in bench[40:80]] + [f"W:*{c[2]}{c[3]}" for c in bench[80:120]]
common = [w for _, w in shortcuts][:: len(shortcuts) // 120]
write("bench.txt", bench + patterns + ["R:" + w for w in common] + ["R:\u3042", "R:\uf9ba"])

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
    # Windows treats these compatibility characters as equal to a common character.
    if word in "\u4e86\u91cf\u5317\u6613\u53e5":
        custom.append((code, {"\u4e86": "\uf9ba", "\u91cf": "\uf97e", "\u5317": "\uf963", "\u6613": "\uf9e0", "\u53e5": "\uf906"}[word]))


def table(name, entries):
    lines = ["%gen_inp", *(["%keyname begin", "1\t\u8a00", "a\t\u4eba", "%keyname end"] if name == "Dayi.cin" else []),
             "%chardef begin", *(f'"{c.lower()}"\t"{w}"' for c, w in entries), "%chardef end", ""]
    (output / name).write_bytes(("\ufeff" + "\r\n".join(lines)).encode("utf-16-le"))


table("DAYI-CUSTOM.cin", custom)
table("Dayi.cin", [r for i, r in enumerate(rows) if i % 5 == 0])
print(f"inputs={len(ordered)} phrases={len(heads)} wildcards={len(wildcards)} words={len(characters) + len(other)} "
      f"codes={len(codes)} rows={len(rows)} shortcuts={len(shortcuts)} custom={len(custom)}")
