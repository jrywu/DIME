# 產生 DIME 與 LIME 的初始詞庫。從儲存庫根目錄執行 python scripts/build_phrase_db.py [輸出檔案] [--own-words] [--joined]。
# 加上 --own-words 時，詞庫也收錄 scripts/own_words.txt 的詞語。預設不收錄。
# 加上 --joined 時，「不是、還有」等片語的分數改用詞與詞對合成的分數。預設不改，結果和 installer/lime.db 相同。
# 語料是 build/model-sources 的固定副本，來源與授權列在 scripts/model_sources.json。建立詞庫時不使用網路。
# 沒有指定輸出檔案時，寫入 build/lime.db，不改動 installer/lime.db。
from collections import Counter, defaultdict
from itertools import product
from math import log10
from pathlib import Path
from statistics import linear_regression
import re
import sqlite3
import sys

from compare_phrase_frequency import load_naer
from model_sources import MANIFEST, RUN, articles, han, moztw, news, read, tatoeba

ROOT = Path(__file__).resolve().parent.parent
HAN = re.compile(r"[\u3400-\u4dbf\u4e00-\u9fff]{1,8}")  # FILTER M-10

# 詞庫資料的版本。每次發布不同的詞庫時加 1，見 lime-core 的 LIME_CORE_LD_QP.md 第 14 節。
DATA_VERSION = 1
# 以下數值以調整用的語料選出，沒有使用測試語料。見 txt/language-model-release-report.md。
OPTIONS = {
    "limit": 250_000,      # 每個新聞來源最多取用的漢字數
    "sources": 3,          # 新聞的詞對至少要出現在幾個來源
    "once": True,          # 同一篇文章的相同詞對只計一次
    "phrases": 0.5,        # 小麥注音詞頻換算後的扣分。None 表示不加入這些詞
    "words": True,         # 從語料找出新詞
    "rare": False,         # 是否也讓其他輸入法查到分數最低（-7.5）的小麥注音詞
    "moztw": 1,            # 只在 MozTW 出現的詞對至少要有幾次
    "characters": 2,       # 補充字對至少要出現在幾個來源
    "single": 2,           # 只在 MozTW 出現的補充字對至少要有幾次
    "surnames": True,      # 補充字對的第一個字是姓時，也只保留 MozTW 有的字對
    "tatoeba": 1,          # 只在 Tatoeba 出現的詞對至少要有幾次。0 表示不使用 Tatoeba
    "tatoeba_single": 2,   # 只在 Tatoeba 出現的補充字對至少要有幾次
    "weight": 0.5,         # 新聞詞對次數的權重。日常用語的權重是 1
    "joined": None,        # 片語改用詞與詞對合成的分數時的扣分。None 表示不改。命令列的 --joined 使用 0
    "joined_rest": True,   # 是否再扣最後一個詞的回退權重，見 joined_scores
    "joined_count": 3,     # 這些片語至少要出現幾次
    "joined_ends": 2,      # 至少要在幾個句子的開頭和幾個句子的結尾出現
    "joined_share": 0.01,  # 在開頭和結尾出現的次數，至少各占全部次數的這個比例
    "joined_length": 4,    # 這些片語最多有幾個字
    "joined_rivals": True, # 是否用同鍵的詞限制片語的分數，見 below_rivals
    "joined_readings": False,  # 是否也改注音資料列的分數
    "own": False,          # 是否加入 scripts/own_words.txt 的詞語。命令列的 --own-words 會開啟
}
# 自訂詞語的分數，與小麥注音詞語的最低分數相同。分數是 -7 時，二碼的「好運來」會取代「好過來」。
OWN_SCORE = -7.5

# 簡體、日本或舊印刷字形，以及臺灣通用的字形。每組兩個字，前者換成後者，次數因此合併。
# 只列 Big5（cp950）沒有的字。臺灣人名、地名和專有名詞使用的字不列入，例如「堃、峯、舘、温、酶」。
FORMS = str.maketrans(dict(  # FILTER M-14
    "内內 麽麼 啓啟 脚腳 値值 説說 诗詩 会會 条條 爲為 靭韌 别別 没沒 衆眾 鎭鎮 綫線 滙匯 着著 册冊 却卻 号號 响響 够夠 奬獎 寛寬 "
    "强強 抛拋 撃擊 敍敘 来來 様樣 歳歲 毎每 楽樂 沢澤 産產 絶絕 綉繡 葱蔥 蔵藏 衞衛 鈎鉤 鑛礦 顔顏 駅驛 駡罵 鷄雞 黄黃 个個 医醫 "
    "塩鹽 螨蟎 岀出 抺抹 鬪鬥 劵券 猫貓".split()))

# 這些簡體字在 Big5 也有，而且在「皇后、制度、系統」中是正確的字。所以要比較整個詞。
# 換成右邊的字後，若得到的詞常見至少 10 倍，就不收原來的詞，例如「關系」和「關係」。
WORD_FORMS = {"于": "於", "后": "後", "制": "製", "系": "係繫", "干": "乾幹", "体": "體", "征": "徵", "余": "餘"}  # FILTER M-14

# 臺灣常見的姓。只用來找出新聞中的人名，不寫入詞庫。
SURNAMES = set("陳林黃張李王吳劉蔡楊許鄭謝洪郭邱曾廖賴徐周葉蘇莊呂江何蕭羅高潘簡朱鍾游彭詹胡施沈余盧梁趙顏柯翁魏孫戴"
               "范方宋鄧杜傅侯曹薛丁卓阮馬董温溫唐藍蔣石古紀姚連馮歐程湯黎田康姜白汪尤鄒巫鐘涂龔嚴韓袁金童陸夏柳凃邵錢伍倪于譚駱熊任甘"
               "秦顧毛章史官萬俞雷粘饒張闕凌崔尹孔辛武辜陶段龍韋葛池孟褚殷麥賀賈莫文管關包丘梅華裴樊房全佘左花魯安鮑郝穆塗邢蒲成谷常閻練盛鄔耿聶")
# 這些字在三字詞的開頭時，幾乎都是姓。
CLEAR_SURNAMES = set("陳林黃張李王吳劉蔡楊鄭謝郭邱廖賴徐蘇莊呂羅潘朱彭詹沈盧梁趙柯翁魏孫戴宋鄧侯曹薛蔣姚馮倪")
TITLES = ("先生 女士 小姐 男子 女子 主任 科長 組長 局長 副局長 署長 副署長 處長 副處長 司長 副司長 部長 次長 政務次長 常務次長 主委 副主委 主任委員 副主任委員 委員 "
          "校長 教授 副教授 助理教授 博士 醫師 老師 所長 副所長 隊長 副隊長 分隊長 小隊長 大隊長 分局長 警員 巡佐 巡官 警務員 偵查佐 專員 秘書 主秘 主任秘書 專門委員 簡任技正 技正 技士 "
          "科員 課長 股長 經理 總經理 副總經理 董事長 執行長 理事長 會長 館長 副館長 院長 副院長 縣長 市長 鄉長 鎮長 區長 里長 村長 議員 立委 立法委員 總統 副總統 老闆 導演 "
          "研究員 副研究員 助理研究員 組員 同學 選手 藝師 薪傳師 團長 召集人 發言人 代表 律師 檢察官 警官 警長 員警 民眾 女 男 嫌 婦 翁 童").split()
# 這些字常與單字姓連用，但不是人名的一部分。
# 新詞的第一個或最後一個詞不能是這些詞。
STOP = set("的 是 在 有 和 與 及 等 也 都 不 了 為 於 以 將 並 而 或 到 由 就 之 其 會 可 要 再 更 最 很 被 把 從 向 對 此 該 這 那 各 每 無 未 已 又 則 且 如 若 因 所 自 至 "
           "他 她 它 我 你 您 們 我們 他們 你們 這個 一個 以及 因此 但 但是 如果 可以 個 年 月 日 時 元 名 位 件 項 次 人 等等 並且 因為 所以 今 今天 請 後 前 中 內 外 上 下 "
           "一 二 三 四 五 六 七 八 九 十 兩 第 約 共 近 達 逾 含 依 經 於是 持續 進行 表示 指出 說明 提供 透過 相關 包括 包含 可能 已經 還 還是 沒有 沒 讓 給 用 做 去 來 說 看 "
           "句 篇 層 條 張 屆 場 家 間 隻 支 份 組 站 級 號 款 種 位於 立 赴 涉 型 著 偵辦 總隊 大隊 再次 務必 即將".split())
# 兩個單字的詞可以包含上列的字，例如「此次」。但量詞和「第、許、止」的組合不是詞。
UNITS = re.compile("^[之句層字圖項件時]|[第許止]$")  # FILTER M-13
# 地方行政區與機關、颱風與「姓名＋職稱」不當成新詞。
OFFICES = "(?:副?(?:總統|院長|部長|署長|主委|市長|縣長|局長|處長|司長)|[政常]?務?次長)"
SURNAME = "[" + "".join(sorted(SURNAMES)) + "]"
EVENT = re.compile("颱風|[縣市](?:政府|警察局)|[縣市].*[鄉鎮市區村里]$|^.{1,3}[縣鄉鎮]$|(?<!園)(?<!地)(?<!社)區$"  # FILTER M-06
                   f"|^{SURNAME}.{{0,2}}{OFFICES}$|^{OFFICES}{SURNAME}.{{0,2}}$")
COMMON = set("的是在有和與及等也都不了為於以將並而或到由就之其會可能要再更最很被把從向對此該這那各每無未已又則且如若因所自至"
             "上下中大小人年月日時分多少一二三四五六七八九十百千萬")

# 片語不能以這些詞開頭或結尾，例如「年起、並於、也不」。「過去的」的第一個詞是「過去」，所以不受影響。
NOT_FIRST = set("的年月日並")
NOT_LAST = set("不於以將從把被向對與和及並而或且")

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


def find_names(texts):  # FILTER M-02
    # 名字旁邊有職稱或稱謂時，把姓名收入名單。之後在所有新聞中移除名單上的姓名。
    titles = "|".join(sorted(TITLES, key=lambda t: (-len(t), t)))
    before = re.compile(rf"(?:聯絡人|連絡人|發言人|承辦人|{titles})[\s:：]*({SURNAME}[\u4e00-\u9fff]{{2}})(?![\u4e00-\u9fff])")
    after = re.compile(rf"(?<![\u4e00-\u9fff])({SURNAME}[\u4e00-\u9fff]{{2}}|{SURNAME}[\u4e00-\u9fff])[\s]*(?:{titles})")
    names = Counter()
    for text in texts:
        for pattern in (before, after):
            names.update(n for n in pattern.findall(text) if not COMMON & set(n[1:]))
    return names


def hide_names(words, names):  # FILTER M-02
    # 斷詞後連續單字若是「姓＋名」，把該處當成句子的邊界。名單上的姓名也一樣處理。
    parts, part, i = [], [], 0
    while i < len(words):
        size = 0
        if words[i][0] in SURNAMES:
            for n in (3, 2):
                if "".join(words[i:i+n]) in names:
                    size = n
                    break
            if not size and words[i] in SURNAMES and i + 2 < len(words) and \
                    all(len(w) == 1 and w not in COMMON for w in words[i+1:i+3]):
                size = 3
        if size:
            parts.append(part)
            part = []
            i += size
        else:
            part.append(words[i])
            i += 1
    return [p for p in parts + [part] if p]


def contact_line(line):  # FILTER M-04
    return re.search(r"聯絡|連絡|電話|分機|傳真|[Ee]-?mail|信箱|撰稿|供稿|攝影|發稿|\d{2,4}-\d{3,4}", line) and len(han(line)) < 80


def collect(lexicon, options, skip=lambda text: False):
    """依來源統計詞、詞對與相鄰字。skip 供評估程式保留測試語料。"""
    counts = {}
    texts = {"moztw": [line.translate(FORMS) for line in moztw() if not skip(line)]}
    for name in news():
        size, texts[name] = 0, []
        for article in articles(name):
            if size >= options["limit"]:  # FILTER M-07
                break
            article = "\n".join(line for line in article.translate(FORMS).splitlines() if not contact_line(line))
            size += len(han(article))
            texts[name].append(article)
    # Tatoeba 的例句常用「湯姆」和「瑪麗」。把這些名字當成句子的邊界。
    texts["tatoeba"] = [re.sub("湯姆|瑪[麗莉]亞?", " ", line.translate(FORMS)) for line in tatoeba()]  # FILTER M-05
    names = {n for n in find_names(t for name in news() for t in texts[name]) if n not in lexicon}
    for name, items in texts.items():
        words, pairs, neighbors, runs, edges = Counter(), Counter(), Counter(), [], []
        for item in items:
            parts = []
            for match in RUN.finditer(item):
                run, found = match[0], [segment(match[0], lexicon)]
                if name not in ("moztw", "tatoeba"):
                    found = hide_names(found[0], names)
                parts += found
                edges += [(i == 0 and run.startswith("".join(p)) and not beside_number(item[max(0, match.start() - 3):match.start()][::-1]),
                           i == len(found) - 1 and run.endswith("".join(p)) and not beside_number(item[match.end():match.end() + 3]))
                          for i, p in enumerate(found)]
            here, near = Counter(), Counter()
            for part in parts:
                words.update(w for w in part if HAN.fullmatch(w))
                here.update((a, b) for a, b in zip(part, part[1:]) if HAN.fullmatch(a) and HAN.fullmatch(b))
                count_neighbors(part, near)
            once = options["once"] and name in MANIFEST and name not in ("moztw", "tatoeba")  # FILTER M-08
            pairs.update(set(here) if once else here)
            neighbors.update(set(near) if once else near)
            runs += parts
        counts[name] = words, pairs, neighbors, runs, edges
    return counts, names


def beside_number(text):
    # 數字和英文字母旁邊不是句子的開頭或結尾，例如「3 日至 5 日」的「日至」。
    return text.lstrip(" \u3000")[:1].isalnum()


def new_words(counts, lexicon, names=()):  # FILTER M-13
    """找出相鄰的詞合成的新詞。條件是次數、來源數、結合程度，以及前後接續的字夠多樣。"""
    single, found = Counter(), defaultdict(lambda: [0, set(), Counter(), Counter()])
    for name, (_, _, _, runs, _) in counts.items():
        for part in runs:
            single.update(part)
            for i in range(len(part)):
                for n in (2, 3):
                    word = "".join(part[i:i+n])
                    if i + n > len(part) or not 2 <= len(word) <= 6 or word in lexicon:
                        continue
                    if (part[i] in STOP or part[i+n-1] in STOP) and (len(word) > 2 or UNITS.search(word)):
                        continue
                    item = found[tuple(part[i:i+n])]
                    item[0] += 1
                    item[1].add(name)
                    if i:
                        item[2][part[i-1]] += 1
                    if i + n < len(part):
                        item[3][part[i+n]] += 1
    total = single.total()
    result = {}
    for parts, (n, sources, left, right) in found.items():
        if n < 12 or len(sources) < 3:
            continue
        # 每增加一個詞，詞語出現的次數至少是隨機相鄰的 100 倍。次數和來源夠多時，至少是 30 倍。
        chance = sum(log10(single[p] / total) for p in parts)
        cohesion = (log10(n / total) - chance) / (len(parts) - 1)
        # 句子的邊界也算是不同的接續。
        varied = min(1 - max(side.values(), default=0) / n for side in (left, right))
        if cohesion >= (1.5 if n >= 50 and len(sources) >= 6 else 2) and varied >= 0.5:
            word = "".join(parts)
            if not EVENT.search(word) and not any(word[i:i+3] in names for i in range(len(word) - 2)):
                result[word] = result.get(word, 0) + n
    return {w: log10(n / total) - 1 for w, n in result.items()}


def phrase_places(rows, counts, longest):
    """傳回片語 -> [次數, 在句子開頭的次數, 在句子結尾的次數]。只算斷詞後由兩個以上的詞組成的片語。"""
    known = {word for context, word in rows if not context and 1 < len(word) <= longest}
    places = {}
    for _, _, _, runs, edges in counts.values():
        for part, (first, last) in zip(runs, edges, strict=True):
            for i, phrase in enumerate(part):
                for j in range(i + 1, len(part)):
                    phrase += part[j]
                    if len(phrase) > longest:
                        break
                    if phrase in known:
                        place = places.setdefault(phrase, [0, 0, 0])
                        place[0] += 1
                        place[1] += first and i == 0
                        place[2] += last and j == len(part) - 1
    return places


def joined_scores(rows, places, options):
    """傳回分數太低的片語 -> 由詞與詞對合成的分數。

    國教院把「不是」算成兩個詞，所以「不是」自己的分數很低，但「不」和詞對「不、是」的分數高。
    合成的規則和引擎相同：沒有詞對時，用前詞的回退權重加上後詞的分數。但每個接點都要有詞對，否則不改分數。
    片語要在句子的開頭和結尾都出現過。「的人」不在開頭，「是不」不在結尾，所以都不算。
    """
    mass = Counter()
    for (context, _), score in rows.items():
        if context and context[0] not in "@~":
            mass[context] += 10 ** score
    rest = lambda word: log10(max(0.001, 1 - mass[word]))
    result = {}
    for phrase, (n, first, last) in sorted(places.items()):
        if n < options["joined_count"] or min(first, last) < max(options["joined_ends"], options["joined_share"] * n):
            continue
        # 每個位置保留以各個詞結尾的最佳分數，以及是否每個接點都有詞對。
        best = [{"": (0, True)}] + [{} for _ in phrase]
        for end in range(1, len(phrase) + 1):
            for start in range(end):
                word = phrase[start:end]
                if word == phrase or ("", word) not in rows:
                    continue
                if not start and word in NOT_FIRST or end == len(phrase) and word in NOT_LAST:
                    continue
                for before, (score, linked) in best[start].items():
                    pair = rows.get((before, word)) if before else None
                    value = score + max(rows["", word] + (rest(before) if before else 0), -100 if pair is None else pair)
                    item = value, linked and (not before or pair is not None)
                    if word not in best[end] or item > best[end][word]:
                        best[end][word] = item
        score, linked, word = max(((*item, word) for word, item in best[-1].items()), default=(-100, False, ""))
        score -= options["joined"] - (rest(word) if options["joined_rest"] else 0)
        if linked and score > rows["", phrase]:
            result[phrase] = score
    return below_rivals(result, rows, rest) if options["joined_rivals"] else result


def below_rivals(better, rows, rest):
    """片語的分數不能超過以罕見讀音才同音的詞。

    空白前文的資料列沒有讀音，所以注音輸入也會用罕見的讀音查到片語。例如「那」也有讀音「ㄧㄡˇ」，
    「那個」的分數提高後，會取代「有個」。這時「那個」的分數要比「有個」低。
    以片語開頭、只多一個字的詞也一樣，例如「不懂」加上「是」不能超過「不懂事」。
    """
    table = (ROOT / "installer/bpmf-ext.cin").read_text("utf-16").split("%chardef begin")[-1]
    order, sounds, words = Counter(), {}, {}
    for key, char in re.findall(r'^"([^"]+)"\s+"(.)"', table, re.M):
        key = key.lower()
        order[key] += 1
        sounds.setdefault(char, {}).setdefault(key, 1 / order[key])
    weigh = lambda char, key: log10(sounds[char][key] / sum(sounds[char].values()))
    ends = {}
    for char, keys in sounds.items():
        for key in keys:
            ends[key] = max(ends.get(key, -100), rows.get(("", char), -10) + weigh(char, key))
    longer = {}
    for (context, word), score in rows.items():
        if context[:1] == "@" and len(word) > 1:
            # 0.75 是引擎給注音資料列的加分。後面沒有詞對時，引擎再加上回退權重。
            keys = context[1:].lower()
            score = max(score + 0.75, rows.get(("", word), -100)) + rest(word)
            words.setdefault(keys, {})[word] = score
            if word[:-1] in better:
                *keys, last = keys.split()
                longer.setdefault(word[:-1], []).append((keys, score - ends.get(last, 0)))
    result = {}
    for phrase, score in better.items():
        limits = [(tuple(item[0]), item[1]) for item in longer.get(phrase, ()) if all(k in sounds.get(c, {}) for c, k in zip(phrase, item[0]))]
        for keys in product(*(sounds.get(char, {}) for char in phrase)):
            rivals = words.get(" ".join(keys), {})
            if rivals and phrase not in rivals:
                limits.append((keys, max(rivals.values())))
        for keys, limit in sorted(limits):
            # 引擎依讀音在各鍵的順序扣單字的分數。扣分後仍然較高，或原來的分數已經較高時，限制沒有作用。
            if max(score + sum(map(weigh, phrase, keys)), rows["", phrase]) < limit <= score:
                score = limit - 0.01
        if score > rows["", phrase]:
            result[phrase] = score
    return result


def phrase_scores(lexicon, deduction):
    # 小麥注音的詞頻換算成詞庫的分數。以兩份資料都有的詞計算換算式。國教院詞頻未收錄這些詞，所以再扣分。
    counts = Counter()
    for line in read("mcbopomofo_counts").decode("utf-8").splitlines():
        if len(f := line.split()) > 1:
            counts[f[0].translate(FORMS)] += float(f[-1])
    shared = sorted(w for w in counts if len(w) > 1 and counts[w] > 0 and w in lexicon)
    slope, start = linear_regression([log10(counts[w]) for w in shared], [lexicon[w] for w in shared])
    return {w: max(-7.5, start - deduction + slope * log10(n)) for w, n in counts.items()
            if n > 0 and w not in lexicon and not like_name(w, lexicon)}


def like_name(word, lexicon):  # FILTER M-01
    # 三個字、以姓開頭，而且國教院詞頻沒有其中任何兩字詞。這些詞幾乎都是人名，所以只保留讀音。
    # 常見的姓開頭時，後兩字是詞也算，例如「明哲」。少數一般詞也因此只能用注音查到。
    return len(word) == 3 and (word[0] in CLEAR_SURNAMES or word[0] in SURNAMES and not COMMON & set(word[1:])
                               and all(len(w) == 1 for w in segment(word, lexicon)))


def wrong_words(rows):  # FILTER M-14
    # 找出簡體寫法的詞。沒有單詞分數的詞使用讀音資料的最低分數。
    score = {word: value for (context, word), value in rows.items() if not context}
    words = score.keys() | {word for context, word in rows if context.startswith("@")}
    return {word for word in words if len(word) > 1
            if any(score.get(other, -7.5) - score.get(word, -7.5) >= 1
                   for i, char in enumerate(word) for new in WORD_FORMS.get(char, "")
                   if (other := word[:i] + new + word[i + 1:]) in words)}


def own_words():
    lines = (ROOT / "scripts/own_words.txt").read_text("utf-8-sig").splitlines()
    return [line for line in lines if line and not line.startswith("#")]


def reading_rows(lexicon, scores, own=()):
    data = read("mcbopomofo_readings")
    table = (ROOT / "installer/bpmf-ext.cin").read_text("utf-16")
    keys = {v: k for k, v in re.findall(r'^"([^"]+)"\s+"(.)"', table.split("%keyname end")[0], re.M)}
    rows = {}
    for line in [*data.decode("utf-8-sig").splitlines(), *own]:
        fields = line.split()
        if not fields or not HAN.fullmatch(fields[0]):
            continue
        word, *sounds = fields
        word = word.translate(FORMS)
        if len(word) != len(sounds) or any(c not in keys for sound in sounds for c in sound):
            continue
        query = "@" + " ".join("".join(keys[c] for c in sound) for sound in sounds)
        rows[query, word] = lexicon.get(word, scores.get(word, -7.5))
    if len(rows) < 50000:
        raise ValueError("注音對照表不完整")
    return rows


def count_neighbors(tokens, neighbors):
    for group in re.findall(r"[\u3400-\u4dbf\u4e00-\u9fff]+", "".join(tokens)):
        neighbors.update(zip(group, group[1:]))


def base_words():
    # 國教院詞頻。同一個詞的不同字形合併次數。
    total = Counter()
    for word, values in load_naer(read("naer")).items():
        if values[0] > 0 and HAN.fullmatch(word):
            total[word.translate(FORMS)] += values[0]
    return {w: log10(n / 1e6) for w, n in total.items()}


def model_rows(options, skip=lambda text: False, collected=None):
    base = base_words()
    counts, names = collected or collect(base, options, skip)
    counts = {name: c for name, c in counts.items() if options["tatoeba"] or name != "tatoeba"}
    lexicon = dict(base)
    # 以國教院詞頻為主。其他語料補足未收錄的詞，降低低頻詞對的權重。
    words = sum((c[0] for c in counts.values()), Counter())
    for word, n in words.items():
        if word in counts["moztw"][0] or n >= 3:  # FILTER M-10
            lexicon.setdefault(word, log10(n / words.total()) - 1)
    # 詞頻換算的分數優先，因為資料較多。
    scores = phrase_scores(lexicon, options["phrases"]) if options["phrases"] is not None else {}
    if options["words"]:
        for word, score in new_words(counts, base, names).items():
            if word not in scores:
                lexicon.setdefault(word, score)
    own = own_words() if options["own"] else []
    for line in own:
        word = line.split()[0]
        lexicon.setdefault(word, max(OWN_SCORE, scores.get(word, OWN_SCORE)))
    readings = reading_rows(lexicon, scores, own)
    if missing := [line for line in own if line.split()[0] not in {word for _, word in readings}]:
        raise ValueError(f"scripts/own_words.txt 的注音不正確：{missing}")
    rows = {("", word): score for word, score in lexicon.items()}
    if options["phrases"] is not None:
        # 只有讀音的詞也要有空白前文的資料列。其他輸入法依第一個字查詞，沒有注音。
        rows.update({("", word): score for (_, word), score in readings.items()
                     if word not in lexicon and (options["rare"] or score > -7.5)})  # FILTER M-15
    # 姓後面的詞可能是名字，例如「林」接「俊秀」。新聞的這種詞對全部不用。
    person = lambda a: a in SURNAMES and a not in COMMON
    kept = {}
    for index, sources, least in ((1, options["sources"], options["moztw"]), (2, options["characters"], options["single"])):  # FILTER M-11, M-12
        merged = Counter()
        for name, c in counts.items():
            weight = 1 if name in ("moztw", "tatoeba") else options["weight"]
            for pair, n in c[index].items():
                merged[pair] += n * weight
        support = Counter(p for c in counts.values() for p in c[index])
        totals = Counter()
        for (a, _), n in merged.items():
            totals[a] += n
        # 前詞的總次數包含未收錄的詞對，因此回退權重不變。
        own = counts["moztw"][index]
        other = counts["tatoeba"][index] if options["tatoeba"] else Counter()
        enough = max(options["tatoeba"], 1) if index == 1 else options["tatoeba_single"]
        kept[index] = {(a, b): log10(max(n - 0.75, 0.1) / (totals[a] + 20)) for (a, b), n in merged.items()
                       if own[a, b] >= least or other[a, b] >= enough or
                       support[a, b] >= sources and
                       (own[a, b] or not person(a) or index == 2 and not options["surnames"])}  # FILTER M-03
    rows.update(kept[1])
    # 補充資料的查詢鍵以「~」開頭。
    extra = {("~" + a, b): score - 1 for (a, b), score in kept[2].items() if (a, b) not in kept[1]}
    rows.update(extra)
    rows.update(readings)
    wrong = wrong_words(rows)
    rows = {(a, b): score for (a, b), score in rows.items() if a not in wrong and b not in wrong}
    if options["joined"] is not None:
        better = joined_scores(rows, phrase_places(rows, counts, options["joined_length"]), options)
        rows.update({(a, b): max(score, better[b]) for (a, b), score in rows.items()
                     if b in better and (not a or options["joined_readings"] and a[0] == "@")})
    return rows


def write(rows, path):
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
        db.execute("INSERT INTO metadata VALUES('ngram_data',?)", (str(DATA_VERSION),))
        db.executemany("INSERT INTO ngram(context,word,basescore) VALUES(?,?,?)",
                       ((a, b, rows[a, b]) for a, b in sorted(rows)))
        db.commit()
        if db.execute("PRAGMA integrity_check").fetchone() != ("ok",):
            raise ValueError("詞庫檢查失敗")
        kinds = Counter({"@": "readings", "~": "characters", "": "words"}.get(a[:1], "pairs") for a, _ in rows)
        print(dict(kinds), "entries", len(rows))
    finally:
        db.close()
    tmp.replace(path)


def build(path, options=OPTIONS):
    write(model_rows(options), path)


if __name__ == "__main__":
    paths = [arg for arg in sys.argv[1:] if arg not in ("--own-words", "--joined")]
    build(Path(paths[0]) if paths else ROOT / "build" / "lime.db", {**OPTIONS, "own": "--own-words" in sys.argv,
                                                                                    "joined": 0 if "--joined" in sys.argv else None})
