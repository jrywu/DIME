# 比較 DIME 聯想詞與重碼字預選。使用 Python 3.10 以上版本執行 python scripts/compare_phrase_frequency.py。
# 將公開資料讀入記憶體，讀取本機 Windows 碼表，不變更輸入法設定。
from collections import Counter, defaultdict
from io import BytesIO
from pathlib import Path
from urllib.parse import quote
from urllib.request import urlopen
from xml.etree import ElementTree as ET
from zipfile import ZipFile
import hashlib
import os
import re

TTS = Path(os.environ.get("ProgramW6432", r"C:\Program Files")) / "Windows NT/TableTextService"
HAN = re.compile(r"[\u3400-\u4dbf\u4e00-\u9fff]{2,4}")
# 固定本次比較使用的 51 個測試詞。
TERMS = """
手機 軟體 硬體 網路 網站 網頁 滑鼠 螢幕 簡訊
帳號 密碼 登入 下載 上傳 分享 訂閱 直播 影片
社群 粉專 貼文 按讚 打卡 網紅 外送 行動支付 電商
網購 雲端 資安 個資 詐騙 晶片 半導體 人工智慧 生成式
生成式人工智慧 大數據 演算法 機器學習 深度學習 口罩 疫情 疫苗 快篩
視訊 居家辦公 遠距 捷運 高鐵 超商
""".split()


def download(name, url, checksum):
    with urlopen(url, timeout=60) as response:
        data = response.read()
    if not hashlib.sha256(data).hexdigest().startswith(checksum):
        raise ValueError(f"{name} 內容有異動，請先核對來源及版本。")
    return data


def load_naer(data=None):
    url = "https://coct.naer.edu.tw/file/files/" + quote("通用詞頻表 - 定稿1141208.xlsx") + "?download=true"
    data = data or download("naer-1141208.xlsx", url, "bfd3b73938e115ae39a44c5e11c97135c09939cf598157cb2fe0b33c4302de75")
    values = {}
    with ZipFile(BytesIO(data)) as z:
        strings = ["".join(s.itertext()) for s in ET.fromstring(z.read("xl/sharedStrings.xml"))]
        for _, row in ET.iterparse(z.open("xl/worksheets/sheet1.xml")):
            if not row.tag.endswith("}row"):
                continue
            cells = {}
            for cell in row:
                col = cell.get("r").rstrip("0123456789")
                val = cell.findtext("{*}v")
                if val and col in "BDGJL":
                    cells[col] = strings[int(val)] if cell.get("t") == "s" else val
            row.clear()
            if "B" not in cells or cells["B"] == "詞" or "L" not in cells:
                continue
            scores = tuple(float(cells.get(k, 0)) for k in "LDGJ")
            if cells["B"] not in values or scores[0] > values[cells["B"]][0]:
                values[cells["B"]] = scores
    return values


def windows(name):
    raw = (TTS / f"TableTextService{name}.txt").read_bytes()
    print(name, hashlib.sha256(raw).hexdigest()[:16])
    text = raw.decode("utf16")

    def section(label):
        for line in text.split(f"[{label}]")[1].split("\n[")[0].splitlines():
            if line.startswith('"'):
                key, *items = re.findall('"([^"]+)"', line)
                yield key, items

    phrases = {}
    for key, items in section("Phrase"):
        for suffix in items:
            phrases.setdefault(key + suffix, -len(phrases))
    codes = defaultdict(list)
    for code, items in section("Text"):
        if re.fullmatch(r"[A-Z0-9,./;]+", code):
            for item in items:
                if item not in codes[code]:
                    codes[code].append(item)
    return phrases, list(dict.fromkeys(tuple(row[:10]) for row in codes.values() if len(row) > 1))


def evaluate(name, scores, pairs):
    grouped = defaultdict(list)
    for w in scores:
        if HAN.fullmatch(w):
            grouped[w[0]].append(w)
    rank = {}
    for words in grouped.values():
        words.sort(key=lambda w: (-scores[w], w))
        rank.update({w: i for i, w in enumerate(words, 1)})
    result = [sum(n for w, n in pairs.items() if rank.get(w, 999999) <= k) for k in (1, 5, 10)]
    print(name, len(rank), sum(len(w) == 2 for w in rank), len(set(TERMS) & scores.keys()),
          len(set(TERMS) & rank.keys()), result, [round(100 * x / pairs.total(), 2) for x in result])
    if name in ("TTS", "NAER", "Mc"):
        print("天", grouped["天"][:10])
    return rank


def preselect(rows, pairs, tts, scores):
    # 同一個目標字可能有多個輸入碼。各碼平均分配權重，避免偏重多碼字。
    by_char = defaultdict(list)
    for row in rows:
        for c in row:
            if len(c) == 1:
                by_char[c].append(row)
    cases = []
    for (prefix, target), n in pairs.items():
        for row in by_char[target]:
            options = [prefix + c if len(c) == 1 else "" for c in row]
            old = next((i for i, w in enumerate(options) if w in tts), 0)
            cases.append((row.index(target), n / len(by_char[target]), old, [scores.get(w, 0) for w in options]))
    total = sum(c[1] for c in cases)
    print("cases", len(cases), round(total, 2))
    for rule in ("first", "TTS", "match", "max", "1", "5", "10", "50"):
        correct = gain = loss = 0
        for target, weight, old, values in cases:
            if rule == "TTS":
                idx = old
            elif rule == "first":
                idx = 0
            elif rule == "match":
                idx = next((i for i, v in enumerate(values) if v > 0), 0)
            else:
                best = max(values)
                idx = values.index(best) if rule == "max" or best >= float(rule) else 0
            correct += weight * (idx == target)
            gain += weight * (old != target and idx == target)
            loss += weight * (old == target and idx != target)
        print(rule, *[round(100 * x / total, 2) for x in (correct, gain, loss)])


def compare_sources(tts, scores, counts, pairs, lines):
    import gzip
    import html
    from itertools import combinations
    ranked = {"Windows": tts, "NAER": scores, "Mc": counts, "Moz": pairs}
    train, test = Counter(), Counter()
    for line in lines:
        target = test if int(hashlib.sha256(line.encode()).hexdigest(), 16) % 5 == 0 else train
        target.update(line[i:i+2] for i in range(len(line)-1) if HAN.fullmatch(line[i:i+2]))
    print("holdout",train.total(),test.total())
    for name, data in list(ranked.items()) + [("MozNAER", {w: n for w,n in train.items() if w in scores})]:
        if name == "Moz":
            data = train
        evaluate("holdout_"+name, {w:v for w,v in data.items() if len(w)==2 and (name=="Windows" or v>0)}, test)
    groups = {}
    for name, data in ranked.items():
        g = defaultdict(list)
        for w in data:
            if len(w) == 2 and HAN.fullmatch(w) and (name == "Windows" or data[w] > 0):
                g[w[0]].append(w)
        for ws in g.values():
            ws.sort(key=lambda w: (-data[w], w))
        groups[name] = g
        print(name, g["天"][:5], g["手"][:5])
    eligible = [k for k in groups["Moz"] if all(len(g.get(k, [])) >= 5 for g in groups.values())]
    shared = set.intersection(*[set(w for ws in g.values() for w in ws) for g in groups.values()])
    print("prefixes, shared", len(eligible), len(shared))
    comparisons = [(x, y) for ws in groups["Moz"].values() for x, y in combinations([w for w in ws if w in shared], 2)
                   if all(data[x] != data[y] for data in ranked.values())]
    for a, b in combinations(groups, 2):
        overlap = sum(len(set(groups[a][k][:5]) & set(groups[b][k][:5])) for k in eligible)
        agree = sum((ranked[a][x] > ranked[a][y]) == (ranked[b][x] > ranked[b][y]) for x,y in comparisons)
        print(a,b,round(20*overlap/len(eligible),2),len(comparisons),round(100*agree/len(comparisons),2))
    print("singletons",sum(n == 1 for n in pairs.values()))
    moz = {line[i:i+n] for line in lines for n in (2,3,4) for i in range(len(line)-n+1) if HAN.fullmatch(line[i:i+n])}
    ced = urlopen("https://www.mdbg.net/chinese/export/cedict/cedict_1_0_ts_utf-8_mdbg.txt.gz",timeout=60).read()
    print("CEDICT",hashlib.sha256(ced).hexdigest()[:12])
    ch = download("chewing", "https://raw.githubusercontent.com/chewing/libchewing-data/c44e81aef24b/dict/chewing/tsi.csv", "c889a1ac3ae1")
    tables = {"Windows":set(tts),"NAER":set(scores),"Mc":set(counts),"Moz":moz,
              "CED":{l.split(" ")[0] for l in gzip.decompress(ced).decode().splitlines() if not l.startswith("#")},
              "Chewing":{l.split(",")[0] for l in ch.decode().splitlines() if not l.startswith("#")}}
    for name, table in tables.items():
        valid = {w for w in table if HAN.fullmatch(w)}
        two = {w for w in valid if len(w)==2}
        print(name,len(valid),len(two),len(two & tts.keys()),len(table.intersection(TERMS)),len(two.intersection(TERMS)),len(two & pairs.keys()))
    print("moz extra",set(TERMS) & moz - set(scores),any("生成式人工智慧" in l for l in lines))
    for year in (2025,2026):
        raw = urlopen(f"https://trends.withgoogle.com/year-in-search/{year}/tw/",timeout=60).read().decode()
        terms = {html.unescape(w) for w in re.findall(r'data-searchterms="([^"]+)"',raw)}
        sample = {w for w in terms if HAN.fullmatch(w)}
        print(year,len(terms),len(sample),hashlib.sha256("\n".join(sorted(sample)).encode()).hexdigest()[:12])
        for name, table in tables.items():
            print(name,len(sample & table),sorted(sample & table))


def main():
    values = load_naer()
    mc = download("mcbopomofo-154a5537b6e2.occ",
                  "https://raw.githubusercontent.com/openvanilla/McBopomofo/154a5537b6e2/Source/Data/phrase.occ",
                  "a16fb2136770b8430d338573b528c63c8798bbf21373dfd6c8f9ea88ad6d0ca3")
    counts = {line.split()[0]: float(line.split()[-1]) for line in mc.decode("utf8").splitlines()
              if len(line.split()) > 1}
    moz = download("moztw-b473f2a3ee52.zip", "https://codeload.github.com/moztw/cc0-sentences/zip/b473f2a3ee52",
                   "1ee335636a3b598554ff64900ac9b66d1567004b866118306e79f96fecbb44a8")
    with ZipFile(BytesIO(moz)) as z:
        lines = {line.strip() for p in z.namelist() if "/zh-TW/" in p and p.endswith(".txt")
                 for line in z.read(p).decode("utf-8-sig", errors="ignore").splitlines() if line.strip()}
    pairs = Counter(line[i:i+2] for line in lines for i in range(len(line)-1) if HAN.fullmatch(line[i:i+2]))
    tts, dayi = windows("DaYi")
    array_tts, array = windows("Array")
    print("lines, types, occurrences", len(lines), len(pairs), pairs.total())
    scores = {w: v[0] for w, v in values.items()}
    compare_sources(tts, scores, counts, pairs, lines)
    print("NAER", len(values), "missing", [w for w in TERMS if w not in values])
    print("TTS coverage", sum(len(w) == 2 and w in scores and bool(HAN.fullmatch(w)) for w in tts))
    for term in "天氣 天下 人性 人產 手機 網路 資安 疫情 快篩 滑鼠 直播 網紅".split():
        print(term, [round(v, 3) for v in values.get(term, ())], counts.get(term), pairs[term])
    shared = {w for w in tts if HAN.fullmatch(w) and scores.get(w, 0) > 0 and counts.get(w, 0) > 0}
    ranks = {}
    for name, data in [("TTS", tts), ("Mc", counts), ("NAER", scores),
                       ("written", {w: v[1] for w, v in values.items()}),
                       ("spoken", {w: v[2] for w, v in values.items()}),
                       ("news", {w: v[3] for w, v in values.items()})]:
        ranks[name] = evaluate(name, {w: v for w, v in data.items() if name == "TTS" or v > 0}, pairs)
        if name in ("TTS", "Mc", "NAER"):
            evaluate(name + "_shared", {w: data[w] for w in shared}, pairs)
    for name, rank in ranks.items():
        # 同一個位置即使有多種長度的候選詞符合，也只計入一次。
        hits = sum(any(rank.get(line[i:i+n], 11) <= 10 for n in (2, 3, 4))
                   for line in lines for i in range(len(line)-1) if HAN.fullmatch(line[i:i+2]))
        print(name, "2-4", hits, round(100 * hits / pairs.total(), 2))
    print("NAER 2", sum(w in scores for w in TERMS if len(w) == 2))
    for name, rows, base in [("DaYi", dayi, tts), ("Array", array, array_tts)]:
        print(name, len(rows))
        preselect(rows, pairs, base, scores)
        print(name, "Mc")
        preselect(rows, pairs, base, counts)


if __name__ == "__main__":
    main()
