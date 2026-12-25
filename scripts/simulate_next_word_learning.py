"""Simulate a user who types for six months, and measure how the learning changes the list of 聯想字.

Purpose: select and check the order of the list before lime-core has it. The model values are the real ones of lime.db, and the
function `Model.ends` has the rules of next.rs for the values. The simulation knows three orders: no learning, the present rule
(used texts that the model does not know first), and the weighed order (uses + M x model) / (all uses + M).

Texts: speeches of the Legislative Yuan (data set aigrant/taiwan-legislator-transcript). The present model does not use them.
One user is the own speech of one person. The output has no names. Keep the texts out of git.

Use:
  python scripts/simulate_next_word_learning.py --model lime.db --speeches FOLDER_WITH_CSV --user 0 [--words] [--places 1500]
  python scripts/simulate_next_word_learning.py --model lime.db --texts test2.tsv        (mixed texts, first half learned)
  --own small|FILE   add an own list (Phrase.cin) and compare the scores for its rows. small: the texts of two or more characters that
                     the user typed three times or more in the first month and that the model does not have, and as many other rows.

One month is 30 days with 2,000 Chinese characters. After 0, 1, 3 and 6 months, the program tests the next characters of the same user.
"""
import argparse
import collections
import csv
import heapq
import os
import random
import re
import shutil
import sqlite3
from pathlib import Path

MONTH = 60_000
# M and the discount of the weighed order
CHOSEN = (50, .75)
HAN = '[\u3400-\u9fff]'


class Model:
    def __init__(self, path):
        db = sqlite3.connect(f'file:{Path(path).as_posix()}?mode=ro', uri=True)
        self.word, self.after, self.longer = {}, collections.defaultdict(list), collections.defaultdict(list)
        self.known, self.cache = set(), {}
        han = re.compile(HAN + '+')
        for context, word, base in db.execute('SELECT context,word,basescore FROM ngram WHERE basescore IS NOT NULL'):
            if not han.fullmatch(word):
                continue
            if not context:
                self.word[word] = 10 ** base
                for n in range(1, len(word)):
                    self.longer[word[:n]].append((word[n:], 10 ** base))
            elif han.fullmatch(context):
                self.after[context].append((word, 10 ** base))
        db.close()

    def values(self, end):
        """The value of each text after one end: a completion, or a next word."""
        if end not in self.cache:
            whole, longer, found = self.word.get(end, 0.0), self.longer.get(end, ()), {}
            total = whole + sum(p for _, p in longer)
            for word, p in longer:
                found[word] = p / total
            for word, p in self.after.get(end, ()):
                found[word] = max(found.get(word, 0.0), whole / total * p if total else 0.0)
            self.cache[end] = found
        return self.cache[end]

    def segment(self, run):
        """The most probable words of a text, at most four characters."""
        best = [(0.0, 0)] + [(-1e300, 0)] * len(run)
        from math import log
        for i in range(len(run)):
            for n in range(1, min(4, len(run) - i) + 1):
                p = self.word.get(run[i:i + n]) or (1e-9 if n == 1 else 0)
                if p and best[i][0] + log(p) > best[i + n][0]:
                    best[i + n] = (best[i][0] + log(p), i)
        words, i = [], len(run)
        while i:
            words.append(run[best[i][1]:i])
            i = best[i][1]
        return words[::-1]


class User:
    def __init__(self, model):
        self.model, self.uses, self.all = model, collections.defaultdict(collections.Counter), collections.Counter()

    def type(self, before, word):
        for n in (1, 2):
            if len(before) >= n:
                self.uses[before[-n:]][word] += 1
                self.all[before[-n:]] += 1

    def model_order(self, text, last=1):
        """The order without learning: the longer end first, and then the value (next.rs, group 3)."""
        found = {}
        for n in range(min(8, len(text)), 0, -1):
            values = self.model.values(text[-n:])
            late = last > 1 and n <= last
            for word, value in values.items():
                # After a complete word, the completions come after the next words, or at the end.
                place = (-(late and word not in dict(self.model.after.get(text[-n:], ()))) * (9 if n < last else 0), n, value)
                if word not in found or place > found[word]:
                    found[word] = place
        return found

    def present(self, text, last=1):
        found = {word: (0, 0) + place for word, place in self.model_order(text, last).items()}
        for n in (1,):
            for word, uses in self.uses.get(text[-n:], {}).items():
                known = word in self.model.values(text[-n:])
                if not known or uses and False:
                    found[word] = (1, uses, 0, n, 0.0)
        return found

    def mixed(self, text, last, share):
        """One probability for each text: the longest end has the largest share, and the rest goes to the shorter ends."""
        found, rest = collections.defaultdict(float), 1.0
        for n in range(min(8, len(text)), 0, -1):
            end = text[-n:]
            values = self.model.values(end)
            if not values:
                continue
            part = rest * (share if n > 1 else 1.0)
            if last > 1 and n < last:
                part *= 0.02
            for word, value in values.items():
                found[word] += part * value
            rest -= rest * share if n > 1 else 0
        return found

    def weighed(self, text, last, m, ends, share, d=0.0, value=None):
        value = self.mixed(text, last, share) if value is None else value
        for n in ends:
            if len(text) < n:
                continue
            uses, total = self.uses.get(text[-n:]), self.all[text[-n:]]
            if total:
                # The discount d of each text goes to the model, so one use alone has a small weight.
                rest = m + d * len(uses)
                value = {w: (max(uses.get(w, 0) - d, 0) + rest * value.get(w, 0.0)) / (total + m) for w in value.keys() | uses.keys()}
        return value


def first(values, count=10):
    return heapq.nlargest(count, values, key=lambda w: (values[w], w))


def orders(user, grid):
    yield 'no learning', lambda t, last: user.model_order(t, last)
    yield 'present rule', lambda t, last: user.present(t, last)
    share = .97
    yield 'one model value', lambda t, last: user.mixed(t, last, share)
    for d in ((0, .5, .75, .9) if grid else (0, CHOSEN[1])):
        for m in ((5, 20, 50, 100, 200, 400) if grid else (50, CHOSEN[0]) if d == 0 else (CHOSEN[0],)):
            for ends in ((1,), (1, 2)):
                yield f'weighed m={m} d={d} ends={ends}', lambda t, last, m=m, e=ends, d=d: user.weighed(t, last, m, e, share, d)


def measure(user, places, grid, title):
    for name, order in orders(user, grid):
        hits = collections.Counter()
        for text, rest, last in places:
            found = first(order(text, last))
            k = next((j for j, w in enumerate(found) if rest.startswith(w)), 99)
            for x in (1, 5, 10):
                hits[x] += k < x
        n = len(places)
        print(f'{title}\t{name}\t' + '\t'.join(f'{100 * hits[x] / n:.1f}' for x in (1, 5, 10)), flush=True)


def own_rows(source, user, first_month):
    rows = collections.OrderedDict()
    if source != 'small':
        inside = False
        for line in open(source, encoding='utf-8-sig'):
            if line.startswith('%chardef'):
                inside = 'begin' in line
            elif inside and len(part := line.split()) == 2:
                rows.setdefault((part[0], part[1]), len(rows))
        return rows
    seen = collections.Counter(run[i:i + n] for run in first_month for n in (2, 3, 4) for i in range(len(run) - n + 1))
    good = [w for w, c in seen.items() if c >= 3 and w not in user.model.word and w[1:] not in user.model.values(w[0])]
    # A longer text with the same count replaces its parts.
    longer = collections.Counter({w[a:b]: 0 for w in good for a in range(len(w)) for b in range(a + 2, len(w) + 1)})
    for w in good:
        for a in range(len(w)):
            for b in range(a + 2, len(w) + 1):
                if b - a < len(w):
                    longer[w[a:b]] = max(longer[w[a:b]], seen[w])
    good = [w for w in good if longer[w] < seen[w] * .7]
    rng = random.Random(4)
    known = rng.sample(sorted(w for w in user.model.word if 2 <= len(w) <= 4), len(good))
    for w in rng.sample(good + known, 2 * len(good)):
        rows.setdefault((w[0], w[1:]), len(rows))
    return rows


def own_list(user, source, first_month, tests, title):
    rows = own_rows(source, user, first_month)
    after = collections.defaultdict(list)
    for head, word in rows:
        after[head].append(word)
    new = sum(word not in user.model.values(head) for head, word in rows)
    print(f'{title}\town list\t{len(rows)} rows, {new} not in the model, at most {max(map(len, after.values()))} after one character', flush=True)

    def order(kind, text):
        """The rows get a model value, and then the uses count as for each other text."""
        base = user.mixed(text, 1, .97)
        own = after.get(text[-1], []) if kind != 'none' else []
        if own and isinstance(kind, int):
            best = heapq.nlargest(kind, base.values())
            floor = best[-1] if best else 1.0
            for w in own:
                base[w] = max(base.get(w, 0.0), floor)
        elif own:
            for w in own:
                base.setdefault(w, 0.0)
        place = {w: -i for i, w in enumerate(own)}
        value = user.weighed(text, 1, CHOSEN[0], (1, 2), .97, CHOSEN[1], base)
        return {w: (kind == 'first' and w in place, 0.0 if kind == 'first' and w in place else v, w in place, place.get(w, 0)) for w, v in value.items()}

    for kind in ('none', 'model only', 100, 50, 30, 20, 10, 7, 5, 3, 'first'):
        hits, need, there = collections.Counter(), 0, collections.Counter()
        for text, rest, _ in tests:
            found = first_by_file(order(kind, text), 50)
            k = next((j for j, w in enumerate(found) if rest.startswith(w)), 99)
            wanted = [w for w in after.get(text[-1], ()) if rest.startswith(w)]
            for x in (1, 5, 10):
                hits[x] += k < x
            if wanted:
                need += 1
                place = min((found.index(w) for w in wanted if w in found), default=99)
                for x in (5, 10, 50):
                    there[x] += place < x
        n = len(tests)
        print(f'{title}\town list: {kind}\t' + '\t'.join(f'{100 * hits[x] / n:.1f}' for x in (1, 5, 10)) +
              f'\trows that the user wants ({need}): in 5 / 10 / 50\t' + '\t'.join(f'{100 * there[x] / max(need, 1):.0f}' for x in (5, 10, 50)), flush=True)


def first_by_file(found, count):
    return heapq.nlargest(count, found, key=lambda w: found[w] + (w,))


def accidents(user, runs, later, grid, title):
    """One wrong text after a character: is it in the list, and is it still there after one month more?"""
    rng = random.Random(5)
    letters = [run[i] for run in runs for i in range(len(run))]
    cases = []
    while len(cases) < 400:
        a, b = rng.choice(letters), rng.choice(letters)
        if not user.uses.get(a, {}).get(b) and b not in first(user.mixed(a, 1, .97), 30):
            cases.append((a, b))
    for step, text in (('at once', None), ('after one correct use', 'one'), ('after one month', later)):
        counts = {x: 0 for x in ('w1', 'w10', 'p1', 'p10')}
        extra = User(user.model)
        if text not in (None, 'one'):
            for run in text:
                for i in range(1, len(run)):
                    extra.type(run[:i], run[i])
        for a, b in cases:
            saved = (user.uses[a].copy(), user.all[a])
            user.uses[a][b] += 1
            user.all[a] += 1
            if text == 'one':
                right = first({w: v for w, v in user.mixed(a, 1, .97).items()}, 1)
                for w in right:
                    user.uses[a][w] += 1
                    user.all[a] += 1
            user.uses[a].update(extra.uses.get(a, {}))
            user.all[a] += extra.all[a]
            for key, order in (('w', user.weighed(a, 1, CHOSEN[0], (1, 2), .97, CHOSEN[1])), ('p', user.present(a))):
                found = first(order)
                counts[key + '1'] += found[:1] == [b]
                counts[key + '10'] += b in found
            user.uses[a], user.all[a] = saved
        print(f'{title}\taccident {step}\tweighed: first {counts["w1"] / 4:.1f} %, in ten {counts["w10"] / 4:.1f} %\t'
              f'present: first {counts["p1"] / 4:.1f} %, in ten {counts["p10"] / 4:.1f} %', flush=True)


def size(user, model, title):
    """The growth of lime.db, for typed rows after one character, and after one and two characters."""
    for ends in ((1,), (1, 2)):
        path = Path(os.environ['TEMP']) / f'dime-next/size-{os.getpid()}.db'
        shutil.copy(model, path)
        before = path.stat().st_size
        rows = [('@>' + first_text, word, uses) for first_text, words in user.uses.items() if len(first_text) in ends for word, uses in words.items()]
        db = sqlite3.connect(path)
        rng = random.Random(1)
        rng.shuffle(rows)
        db.executemany('INSERT INTO ngram(context,word,userscore) VALUES(?,?,?)', rows)
        db.commit()
        db.close()
        print(f'{title}\trows after {ends}\t{len(rows)}\t{(path.stat().st_size - before) / 1e6:.2f} MB of {before / 1e6:.1f} MB', flush=True)
        path.unlink()


def speeches(folder, number, most):
    csv.field_size_limit(10 ** 9)
    people = collections.defaultdict(list)
    for file in sorted(Path(folder).glob('*.csv')):
        for row in csv.DictReader(open(file, encoding='utf-8-sig')):
            people[row['legislator_name'] or ''].append((row['meet_date'], row['speech_start_time'], row['transcript'] or ''))
    count = lambda name: sum(len(t) for *_, t in people[name])
    names = sorted((n for n in people if n), key=count, reverse=True)
    name, runs = names[number], []
    for _, _, text in sorted(people[name]):
        own = False
        for line in re.split(r'\n', text):
            label = re.match(r'([\u4e00-\u9fff]{2,10})：', line)
            if label:
                own = '委員' in label[1] and label[1].replace('委員', '').startswith(name[:1])
                line = line[label.end():]
            if own:
                runs += re.findall(HAN + '{2,}', re.sub(r'（[^）]*）', '，', line))
        if sum(map(len, runs)) > most:
            break
    return runs


def places(runs, count, model, words):
    found = []
    for run in runs:
        text = ''
        for word in model.segment(run) if words else run:
            if text:
                found.append((text[-8:], run[len(text):], last))
            text, last = text + word, len(word)
    random.Random(3).shuffle(found)
    return found[:count]


def learn(user, runs, words):
    for run in runs:
        text = ''
        for word in user.model.segment(run) if words else run:
            if text:
                user.type(text, word)
            text += word


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--model', required=True)
    parser.add_argument('--speeches')
    parser.add_argument('--texts')
    parser.add_argument('--user', type=int, default=0)
    parser.add_argument('--words', action='store_true')
    parser.add_argument('--grid', action='store_true')
    parser.add_argument('--places', type=int, default=1500)
    parser.add_argument('--own')
    options = parser.parse_args()
    model = Model(options.model)
    user = User(model)
    unit = 'words' if options.words else 'characters'
    if options.texts:
        lines = [line.rstrip('\n').split('\t')[-1] for line in open(options.texts, encoding='utf-8')]
        runs = [run for line in lines for run in re.findall(HAN + '{2,}', line)]
        random.Random(2).shuffle(runs)
        half = len(runs) // 2
        learn(user, runs[:half], options.words)
        measure(user, places(runs[half:], options.places, model, options.words), options.grid, f'mixed {unit}')
        return
    runs, at, parts = speeches(options.speeches, options.user, 8 * MONTH), 0, []
    for months in (0, 1, 3, 6, 7):
        start, total = at, sum(map(len, runs[:at]))
        while at < len(runs) and total < months * MONTH:
            total += len(runs[at])
            at += 1
        parts.append((months, runs[start:at], total))
    for k, (months, part, total) in enumerate(parts[:-1]):
        learn(user, part, options.words)
        title = f'user {options.user} {unit} month {months} ({total})'
        test = runs[sum(len(p[1]) for p in parts[:k + 1]):]
        # The next 10 days of the same user
        days, n = [], 0
        for run in test:
            days.append(run)
            n += len(run)
            if n > MONTH // 3:
                break
        if not days:
            print(title, 'has no more text')
            break
        if options.own:
            if months in (1, 6):
                own_list(user, options.own, parts[1][1], places(days, options.places, model, options.words), title)
            continue
        measure(user, places(days, options.places, model, options.words), options.grid, title)
        if months and not options.grid:
            size(user, options.model, title)
            if not options.words and k + 1 < len(parts):
                accidents(user, part, parts[k + 1][1], options.grid, title)


if __name__ == '__main__':
    main()
