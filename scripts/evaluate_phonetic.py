# 用 UD 開發集調整注音選字權重，再用測試集驗證。執行 python scripts/evaluate_phonetic.py。
# 加上 --pairs 可比較補充相鄰字的折扣。
import argparse
from collections import defaultdict
from math import log10
import re
import sqlite3

from build_phrase_db import ROOT, UD, download


def corpus(split, readings):
    checksum = {
        "dev": "09374c8361400861a536ae94a1d7710e1cdd72285c32b9764d94d2d956b4ae02",
        "test": "ff01a3d01d62b623756396085e78bdaeefb7c2b7935a890dde5b18e92712d54f",
    }
    data = download(split, UD.replace("train.", split + "."), checksum[split]).decode()
    for sentence in re.findall(r"^# text = (.*)$", data, re.M):
        part = ""
        for ch in sentence + " ":
            if "\u4e00" <= ch <= "\u9fff" and len(readings.get(ch, ())) == 1:
                part += ch
            else:
                if len(part) >= 3:
                    yield part
                part = ""


class Scorer:
    def __init__(self):
        self.table = defaultdict(list)
        self.readings = defaultdict(dict)
        cin = (ROOT / "installer/bpmf-ext.cin").read_text("utf-16").split("%chardef begin")[-1]
        for key, char in re.findall(r'^"([^"]+)"\s+"(.)"', cin, re.M):
            key = key.lower()
            if char.encode("cp950", "ignore") and key not in self.readings[char]:
                self.table[key].append(char)
                self.readings[char][key] = 1 / len(self.table[key])
        self.by_head = defaultdict(set)
        self.sounds = defaultdict(dict)
        self.base = {}
        self.pairs = defaultdict(dict)
        self.mass = defaultdict(float)
        self.extra = {}
        db = sqlite3.connect((ROOT / "installer/Phrase.db").as_uri() + "?mode=ro", uri=True)
        for prev, word, score in db.execute("SELECT context,word,basescore FROM ngram"):
            if prev.startswith("@"):
                self.sounds[prev[1:]][word] = score
            elif prev.startswith("~"):
                self.extra[prev[1:], word] = score + 1
            elif prev:
                self.pairs[word][prev] = score
                self.mass[prev] += 10 ** score
            else:
                self.base[word] = score
                if len(word) > 1:
                    self.by_head[word[0]].add(word)
        db.close()

    def nodes(self, text):
        keys = [next(iter(self.readings[ch])) for ch in text]
        choices = [self.table[key] for key in keys]
        layers = []
        for i, key in enumerate(keys):
            layer = []
            for char in choices[i]:
                ranks = self.readings[char]
                share = log10(ranks[key] / sum(ranks.values())) if char in self.base else 0
                layer.append((char, self.base.get(char, -10), share, None))
            for start in range(max(0, i - 7), i):
                exact = self.sounds.get(" ".join(keys[start:i+1]), {})
                words = set(exact)
                for ch in choices[start]:
                    words.update(w for w in self.by_head[ch] if len(w) == i+1-start)
                for word in sorted(words):
                    if all(c in choices[start+n] for n, c in enumerate(word)):
                        layer.append((word, self.base.get(word, -100), 0, exact.get(word)))
            layers.append(layer)
        return layers

    def decode(self, layers, weight, bonus, discount):
        scores = [{}]
        fallback = [(0, "")]
        evidence = [False]
        for layer in layers:
            current = {}
            found = False
            for word, base, share, exact in layer:
                start = len(scores)-len(word)
                found |= len(word) > 1
                prior, prev = fallback[start]
                top = prior + max(base + weight * share, exact + bonus if exact is not None else -100)
                linked = False
                if start:
                    pairs = self.pairs.get(word, {})
                    history = scores[start]
                    for left in sorted(pairs.keys() & history.keys()):
                        found = True
                        score = history[left][0] + pairs[left] - discount
                        if score > top:
                            top, prev, linked = score, left, True
                current[word] = top, prev, linked
            scores.append(current)
            evidence.append(found)
            fallback.append(max((v[0]+log10(max(.001, 1-self.mass.get(w, 0))), w) for w, v in current.items()))
        i = len(layers)
        word = max(scores[i], key=lambda x: scores[i][x][0])
        result, linked = "", False
        while i:
            result = (word if linked or evidence[i] else layers[i-1][0][0]) + result
            _, prev, linked = scores[i][word]
            i -= len(word)
            word = prev
        return result


if __name__ == "__main__":
    model = Scorer()
    baseline = (1, .25, 0)
    grid = [(r, b, d) for r in (1, 1.5, 2) for b in (.25, .75, 1.25) for d in (0, .75, 1.5)]
    parser = argparse.ArgumentParser(description="以 UD 中文語料評估注音選字")
    parser.add_argument("--pairs", action="store_true", help="測試補充相鄰字")
    alternate = parser.parse_args().pairs
    if alternate:
        extra = model.extra
        print("extra", len(extra))
        grid = [None, 1, 1.5, 2, 2.5, 3]
    for split in ("dev", "test"):
        samples = [(s, model.nodes(s)) for s in corpus(split, model.readings)]
        print(split, len(samples), sum(len(s) for s, _ in samples), flush=True)
        results = {}
        for params in grid:
            if alternate:
                if params is not None:
                    for (a, b), score in extra.items():
                        model.pairs[b][a] = score-params
                else:
                    for a, b in extra:
                        model.pairs[b].pop(a, None)
            weights = (1, .75, 0) if alternate else params
            hits = sum(a == b for s, layers in samples
                       for a, b in zip(s, model.decode(layers, *weights), strict=True))
            results[params] = hits
            print(params, hits, flush=True)
        if alternate:
            grid = list(dict.fromkeys((None, max(results, key=results.get), 1)))
        else:
            grid = list(dict.fromkeys((baseline, max(results, key=results.get), (1, .75, 0))))
