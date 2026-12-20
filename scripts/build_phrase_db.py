# 產生 DIME 初始詞庫。從儲存庫根目錄執行 python scripts/build_phrase_db.py。
# 只下載公開語料，使用訓練集計算雙詞機率，保留測試集供驗證。
from collections import Counter
from io import BytesIO
from math import log10
from pathlib import Path
import hashlib
import re
import sqlite3
from urllib.request import urlopen
from zipfile import ZipFile

from compare_phrase_frequency import download, load_naer

ROOT = Path(__file__).resolve().parent.parent
HAN = re.compile(r"[\u3400-\u4dbf\u4e00-\u9fff]{1,8}")
MOZ = "https://codeload.github.com/moztw/cc0-sentences/zip/b473f2a3ee52"
UD = "https://raw.githubusercontent.com/UniversalDependencies/UD_Chinese-GSD/r2.17/zh_gsd-ud-train.conllu"


def segment(text, lexicon):
    # 每個位置只保留累計對數機率最高的斷詞結果。
    best = [(0, 0)]
    for end in range(1, len(text) + 1):
        best.append(max((best[start][0] + lexicon.get(text[start:end], -8.25), start)
                        for start in range(max(0, end - 8), end)
                        if start == end - 1 or text[start:end] in lexicon))
    words = []
    end = len(text)
    while end:
        start = best[end][1]
        words.append(text[start:end])
        end = start
    return words[::-1]


def sentences(lexicon):
    raw = download("MozTW", MOZ, "1ee335636a3b598554ff64900ac9b66d1567004b866118306e79f96fecbb44a8")
    with ZipFile(BytesIO(raw)) as archive:
        lines = {line.strip() for name in archive.namelist()
                 if "/zh-TW/" in name and name.endswith(".txt")
                 for line in archive.read(name).decode("utf-8-sig", errors="ignore").splitlines()}
    for line in sorted(lines):
        for part in re.findall(r"[\u3400-\u4dbf\u4e00-\u9fff]+", line):
            yield segment(part, lexicon)
    with urlopen(UD, timeout=120) as response:
        data = response.read()
    if hashlib.sha256(data).hexdigest() != "de36e605a4786edb00097165cfc0ee425ab668a2dfc1da7ce4652ba4d2585b1e":
        raise ValueError("UD training data changed")
    for sentence in data.decode().strip().split("\n\n"):
        yield [p[1] for line in sentence.splitlines()
               if (p := line.split("\t"))[0].isdigit()]


def add_readings(db, lexicon):
    url = "https://raw.githubusercontent.com/openvanilla/McBopomofo/154a5537b6e2/Source/Data/BPMFMappings.txt"
    data = download("McBopomofo", url, "ce9336fa2a7ecc766ce294752c3843639b293be183f443f25a1ad0ea2ad6fea9")
    table = (ROOT / "installer/bpmf-ext.cin").read_text("utf-16")
    keys = {v: k for k, v in re.findall(r'^"([^"]+)"\s+"(.)"', table.split("%keyname end")[0], re.M)}
    rows = {}
    for line in data.decode("utf-8-sig").splitlines():
        fields = line.split()
        if not fields or not HAN.fullmatch(fields[0]):
            continue
        word, *sounds = fields
        if len(word) != len(sounds) or any(c not in keys for sound in sounds for c in sound):
            continue
        query = "@" + " ".join("".join(keys[c] for c in sound) for sound in sounds)
        rows[query, word] = lexicon.get(word, -7.5)
    if len(rows) < 50000:
        raise ValueError("注音對照表不完整")
    db.executemany("INSERT INTO ngram(context,word,basescore) VALUES(?,?,?)",
                   ((a, b, rows[a, b]) for a, b in sorted(rows)))
    print("readings", len(rows))


def count_neighbors(tokens, neighbors):
    for group in re.findall(r"[\u3400-\u4dbf\u4e00-\u9fff]+", "".join(tokens)):
        neighbors.update(zip(group, group[1:]))


def neighbor_scores(neighbors, known):
    totals = Counter()
    for (a, b), n in neighbors.items():
        totals[a] += n
    return {(a, b): log10((n - 0.75) / (totals[a] + 20))
            for (a, b), n in neighbors.items() if (a, b) not in known}


def build(path):
    lexicon = {w: log10(v[0] / 1e6) for w, v in load_naer().items()
               if v[0] > 0 and HAN.fullmatch(w)}
    pairs = Counter()
    counts = Counter()
    neighbors = Counter()
    for words in sentences(lexicon):
        count_neighbors(words, neighbors)
        counts.update(w for w in words if HAN.fullmatch(w))
        pairs.update((a, b) for a, b in zip(words, words[1:])
                     if HAN.fullmatch(a) and HAN.fullmatch(b))
    # 以國教院詞頻為主。其他語料補足未收錄的詞，降低低頻詞對的權重。
    for word, n in counts.items():
        lexicon.setdefault(word, log10(n / counts.total()) - 1)
    totals = Counter()
    for (a, b), n in pairs.items():
        totals[a] += n
    rows = {("", word): score for word, score in lexicon.items()}
    for (a, b), n in pairs.items():
        rows[a, b] = log10((n - 0.75) / (totals[a] + 20))
    extra = neighbor_scores(neighbors, pairs)
    rows.update({("~"+a, b): score-1 for (a, b), score in extra.items()})
    print("character pairs", len(extra))
    tmp = path.with_suffix(".building")
    if tmp.exists():
        raise FileExistsError(tmp)
    db = sqlite3.connect(tmp)
    try:
        db.executescript("""
            PRAGMA user_version=3;
            CREATE TABLE ngram(
                context TEXT NOT NULL, word TEXT NOT NULL,
                basescore REAL, userscore INTEGER NOT NULL DEFAULT 0,
                customorder INTEGER, PRIMARY KEY(context,word)
            ) WITHOUT ROWID;
            CREATE INDEX imported ON ngram(customorder) WHERE customorder IS NOT NULL;
            CREATE TABLE metadata(key TEXT PRIMARY KEY, value TEXT);
            INSERT INTO metadata VALUES('model','3');
        """)
        db.executemany("INSERT INTO ngram(context,word,basescore) VALUES(?,?,?)",
                       ((a, b, rows[a, b]) for a, b in sorted(rows)))
        add_readings(db, lexicon)
        db.commit()
        if db.execute("PRAGMA integrity_check").fetchone() != ("ok",):
            raise ValueError("詞庫檢查失敗")
        print("unigrams", len(lexicon), "bigrams", len(pairs), "entries", len(rows))
    finally:
        db.close()
    tmp.replace(path)


if __name__ == "__main__":
    build(ROOT / "installer" / "Phrase.db")
