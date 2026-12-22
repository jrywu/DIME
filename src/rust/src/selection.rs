/*
Copyright (c) 2012, Yahoo! Inc.  All rights reserved.

Redistribution and use of this software in source and binary forms,
with or without modification, are permitted provided that the following
conditions are met:

* Redistributions of source code must retain the above
  copyright notice, this list of conditions and the
  following disclaimer.

* Redistributions in binary form must reproduce the above
  copyright notice, this list of conditions and the
  following disclaimer in the documentation and/or other
  materials provided with the distribution.

* Neither the name of Yahoo! Inc. nor the names of its
  contributors may be used to endorse or promote products
  derived from this software without specific prior
  written permission of Yahoo! Inc.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS
IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A
PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/
//! Incremental Smart IM segmentation. The order of paths resolves equal scores.
use crate::model::{Entry, Rows};
use crate::sqlite::Result;
use std::collections::{BTreeMap, HashMap, HashSet};

pub type Word = Vec<u16>;
pub trait Dictionary {
    fn lookup(&mut self, word: &[u16]) -> Result<Entry>;
    fn scan(&mut self, context: &[u16], head: &[u16]) -> Result<Rows>;
}

#[derive(Default)]
pub struct Unit<'a> {
    pub words: Vec<&'a [u16]>,
    pub scores: &'a [f64],
    pub key: &'a [u16],
    pub value: &'a [u16],
    pub selected: u32,
    pub locked: bool,
    pub punctuation: bool,
    pub span: usize,
    pub short: bool,
    pub symbol: bool,
}

pub(crate) fn tail(s: &[u16], limit: usize) -> &[u16] {
    let mut start = s.len();
    for _ in 0..limit {
        if start == 0 {
            break;
        }
        match s[start - 1] {
            0x3400..=0x4dbf | 0x4e00..=0x9fff => start -= 1,
            low @ 0xdc00..=0xdfff if start >= 2 && (0xd800..=0xdbff).contains(&s[start - 2]) => {
                let cp = 0x10000 + ((s[start - 2] as u32 - 0xd800) << 10) + (low as u32 - 0xdc00);
                if !(0x20000..=0x323af).contains(&cp) {
                    break;
                }
                start -= 2;
            }
            _ => break,
        }
    }
    &s[start..]
}

fn single(s: &[u16]) -> bool {
    !s.is_empty() && tail(s, 1) == s
}
fn character(s: &[u16]) -> &[u16] {
    match s.first() {
        Some(0xd800..=0xdbff) if s.len() > 1 => &s[..2],
        Some(_) => &s[..1],
        None => s,
    }
}

fn score(e: Entry) -> f64 {
    let base = if (e.order != 0 || e.uses != 0) && e.base < -10.0 {
        -6.0
    } else {
        e.base
    };
    base + (1.0 + 30.0 * f64::from(e.uses)).log10()
}
pub fn highest(unigram: f64, bigram: f64, backoff: f64) -> f64 {
    let fallback = unigram + backoff;
    if bigram > fallback { bigram } else { fallback }
}

struct Path {
    word: Word,
    score: f64,
    start: usize,
    prior: usize,
    linked: bool,
}
struct Partial {
    word: Word,
    entry: Entry,
    start: usize,
    offset: usize,
}
#[derive(Default)]
pub struct Layer {
    choices: BTreeMap<Word, u32>,
    paths: Vec<Path>,
    longer: Vec<Partial>,
    best: usize,
    evidence: bool,
    transitions: HashMap<Word, (f64, usize)>,
    ready: bool,
    key: Word,
    pub fallback: f64,
    prior: usize,
}

impl Layer {
    fn prepare(&mut self, db: &mut impl Dictionary) -> Result<()> {
        if self.ready {
            return Ok(());
        }
        for (i, node) in self.paths.iter().enumerate() {
            let mut mass = 0.0;
            let mut transition = |next: Word, pair: Entry| {
                if next.starts_with(&[b'@' as u16]) && pair.uses == 0 {
                    return;
                }
                let value = node.score
                    + if pair.uses != 0 {
                        -0.1 / f64::from(pair.uses)
                    } else {
                        score(pair)
                    };
                let hit = self.transitions.entry(next).or_insert((value, i));
                if value > hit.0 {
                    *hit = (value, i);
                }
            };
            for (word, e) in db.scan(&node.word, &[])? {
                if e.base > -100.0 {
                    mass += 10f64.powf(e.base);
                }
                transition(word, e);
            }
            if node.word.len() == 1 {
                for (word, e) in db.scan(&[b'~' as u16, node.word[0]], &[])? {
                    transition(word, e);
                }
            }
            let value = node.score + (1.0 - mass).max(0.001).log10();
            if i == 0 || value > self.fallback {
                self.fallback = value;
                self.prior = i;
            }
        }
        self.ready = true;
        Ok(())
    }
}

#[derive(Default)]
pub struct Graph {
    pub layers: Vec<Layer>,
    pub fixed: usize,
    pub skipped: usize,
    phonetic: bool,
}
pub struct Choice {
    pub position: usize,
    pub selected: u32,
    pub end: bool,
}
pub struct MenuItem {
    pub word: Word,
    pub start: usize,
    pub indices: Vec<u32>,
    pub score: f64,
}
impl Graph {
    fn add(
        &mut self,
        db: &mut impl Dictionary,
        out: &mut Layer,
        start: usize,
        word: &[u16],
        e: Entry,
    ) -> Result<()> {
        let base = if e.base <= -100.0 && e.order == 0 && e.uses == 0 {
            -10.0
        } else {
            score(e)
        };
        let mut path = Path {
            word: word.to_vec(),
            score: base,
            start,
            prior: 0,
            linked: false,
        };
        if start != 0 {
            self.layers[start - 1].prepare(db)?;
            let prev = &self.layers[start - 1];
            path.prior = prev.prior;
            path.score += prev.fallback;
            let mut hit = prev.transitions.get(word);
            if !out.key.is_empty() {
                let mut query = vec![b'@' as u16];
                for layer in &self.layers[start..] {
                    query.extend(&layer.key);
                    query.push(b' ' as u16);
                }
                query.extend(&out.key);
                query.push(b':' as u16);
                query.extend(word);
                hit = prev.transitions.get(&query).or(hit);
            }
            if let Some(&(value, index)) = hit {
                out.evidence = true;
                let best = highest(path.score, value, 0.0);
                if best > path.score {
                    path.score = best;
                    path.prior = index;
                    path.linked = true;
                }
            }
        }
        out.evidence |= start < self.layers.len() || e.uses != 0;
        if out.paths.is_empty() || path.score > out.paths[out.best].score {
            out.best = out.paths.len();
        }
        out.paths.push(path);
        Ok(())
    }

    pub fn extend(&mut self, db: &mut impl Dictionary, unit: &Unit) -> Result<bool> {
        let end = self.layers.len();
        let mut out = Layer {
            key: unit.key.to_vec(),
            ..Layer::default()
        };
        for (i, &word) in unit.words.iter().enumerate() {
            if (unit.locked && i != unit.selected as usize)
                || !single(word)
                || out.choices.contains_key(word)
            {
                continue;
            }
            out.choices.insert(word.to_vec(), i as u32);
            let mut e = db.lookup(word)?;
            if !unit.locked
                && e.base > -100.0
                && e.uses == 0
                && e.order == 0
                && let Some(weight) = unit.scores.get(i)
            {
                e.base += weight;
            }
            self.add(db, &mut out, end, word, e)?;
        }
        if out.paths.is_empty() {
            return Ok(false);
        }
        if let Some(prev) = self.layers.last() {
            // Keep unfinished words on their original layer for reuse by the graph.
            let mut matches = Vec::new();
            let mut advance = |word: &[u16], entry: Entry, start: usize, offset: usize| {
                if offset >= word.len() {
                    return;
                }
                let ch = character(&word[offset..]);
                if !out.choices.contains_key(ch) {
                    return;
                }
                let offset = offset + ch.len();
                if offset == word.len() {
                    matches.push((start, word.to_vec(), entry));
                } else if end + 1 - start < 8 {
                    out.longer.push(Partial {
                        word: word.to_vec(),
                        entry,
                        start,
                        offset,
                    });
                }
            };
            if !self.phonetic || !prev.key.is_empty() || end <= self.fixed {
                for head in prev.choices.keys() {
                    for (word, e) in db.scan(&[], head)? {
                        advance(&word, e, end - 1, head.len());
                    }
                }
            }
            for p in &prev.longer {
                advance(&p.word, p.entry, p.start, p.offset);
            }
            for (start, word, e) in matches {
                self.add(db, &mut out, start, &word, e)?;
            }
        }
        let mut query = Vec::new();
        for n in 1..=8.min(end + 1) {
            let start = end + 1 - n;
            let key = if start == end {
                unit.key
            } else {
                &self.layers[start].key
            };
            if key.is_empty() {
                break;
            }
            if !query.is_empty() {
                query[0] = b' ' as u16;
            }
            query = [&[b'@' as u16], key, query.as_slice()].concat();
            for (word, mut e) in db.scan(&query, &[])? {
                if n == 1 && e.uses == 0 {
                    continue;
                }
                let mut rest = word.as_slice();
                let valid = self.layers[start..].iter().chain([&out]).all(|layer| {
                    let ch = character(rest);
                    rest = &rest[ch.len()..];
                    !ch.is_empty() && layer.choices.contains_key(ch)
                });
                if !valid || !rest.is_empty() {
                    continue;
                }
                if e.uses != 0 {
                    e.base = (if n == 1 { -2.5 } else { -0.6 }) / f64::from(e.uses);
                    e.uses = 0;
                    out.evidence = true;
                } else if e.order != 0 {
                    e.base = -1.5;
                } else {
                    e.base += 0.75;
                }
                self.add(db, &mut out, start, &word, e)?;
            }
        }
        self.layers.push(out);
        Ok(true)
    }

    pub fn build(
        &mut self,
        db: &mut impl Dictionary,
        before: &[u16],
        units: &[Unit],
        phonetic: bool,
    ) -> Result<()> {
        self.phonetic = phonetic;
        if self.layers.is_empty() && self.skipped == 0 {
            let mut rest = tail(before, 8);
            while !rest.is_empty() {
                let ch = character(rest);
                self.extend(
                    db,
                    &Unit {
                        words: vec![ch],
                        ..Default::default()
                    },
                )?;
                rest = &rest[ch.len()..];
            }
            self.fixed = self.layers.len();
        }
        for (i, unit) in units
            .iter()
            .enumerate()
            .skip(self.skipped + self.layers.len() - self.fixed)
        {
            if phonetic && unit.punctuation {
                let mut boundary = Layer {
                    evidence: true,
                    ..Default::default()
                };
                boundary.choices.insert(unit.value.to_vec(), unit.selected);
                boundary.paths.push(Path {
                    word: unit.value.to_vec(),
                    score: 0.0,
                    start: self.layers.len(),
                    prior: self.layers.last().map_or(0, |l| l.best),
                    linked: false,
                });
                self.layers.push(boundary);
            } else if !self.extend(db, unit)? {
                self.layers.clear();
                self.fixed = 0;
                self.skipped = i + 1;
            }
        }
        Ok(())
    }

    fn best_path(&self) -> impl Iterator<Item = (usize, &Path)> {
        let mut end = self.layers.len();
        let mut index = self.layers.last().map_or(0, |l| l.best);
        std::iter::from_fn(move || {
            if end <= self.fixed {
                return None;
            }
            let path = &self.layers[end - 1].paths[index];
            let result = (end, path);
            index = path.prior;
            end = path.start;
            Some(result)
        })
    }

    pub fn choices(&self) -> Vec<Choice> {
        let mut linked = false;
        let mut result = Vec::new();
        for (end, path) in self.best_path() {
            let mut rest = path.word.as_slice();
            for i in path.start..end {
                let ch = character(rest);
                if i >= self.fixed {
                    let selected = if self.layers[end - 1].evidence || linked {
                        self.layers[i].choices[ch]
                    } else {
                        0
                    };
                    result.push(Choice {
                        position: self.skipped + i - self.fixed,
                        selected,
                        end: i + 1 == end,
                    });
                }
                rest = &rest[ch.len()..];
            }
            linked = path.linked;
        }
        result
    }
    pub fn first(&self) -> usize {
        self.best_path()
            .last()
            .map_or(1, |(end, _)| end - self.fixed)
    }

    pub fn menu(
        db: Option<&mut impl Dictionary>,
        units: &mut [Unit],
        cursor: usize,
        before: &[u16],
        phonetic: bool,
    ) -> Result<Vec<MenuItem>> {
        let Some(current) = units.get(cursor) else {
            return Ok(vec![]);
        };
        if current.punctuation {
            return Ok(vec![]);
        }
        let mut graph = Graph::default();
        if let Some(db) = db {
            let end = if phonetic {
                units.len()
            } else {
                cursor
                    + units[cursor..]
                        .iter()
                        .take_while(|u| tail(u.value, 1) == u.value)
                        .count()
            };
            for u in &mut units[..end] {
                u.locked = false;
            }
            graph.build(db, before, &units[..end], phonetic)?;
        }
        let mut items = Vec::new();
        let mut seen = HashSet::new();
        if cursor >= graph.skipped {
            let pos = graph.fixed + cursor - graph.skipped;
            for end in pos..graph.layers.len().min(pos + 8) {
                for path in &graph.layers[end].paths {
                    if path.start < graph.fixed
                        || path.start > pos
                        || path.start == end
                        || !seen.insert(&path.word)
                    {
                        continue;
                    }
                    let mut rest = path.word.as_slice();
                    let mut indices = Vec::new();
                    for layer in &graph.layers[path.start..=end] {
                        let ch = character(rest);
                        indices.push(layer.choices[ch]);
                        rest = &rest[ch.len()..];
                    }
                    items.push(MenuItem {
                        word: path.word.clone(),
                        start: graph.skipped + path.start - graph.fixed,
                        indices,
                        score: path.score,
                    });
                }
            }
        }
        items.sort_by(|a, b| {
            b.indices.len().cmp(&a.indices.len()).then_with(|| {
                b.score
                    .partial_cmp(&a.score)
                    .unwrap_or(std::cmp::Ordering::Equal)
            })
        });
        for (i, word) in units[cursor].words.iter().enumerate() {
            items.push(MenuItem {
                word: word.to_vec(),
                start: cursor,
                indices: vec![i as u32],
                score: 0.0,
            });
        }
        Ok(items)
    }
}
fn learnable(u: &Unit) -> bool {
    !u.symbol && single(u.value)
}

pub fn corrections(units: &[Unit], phonetic: bool) -> Vec<Word> {
    let mut result = Vec::new();
    let mut i = 0;
    while i < units.len() {
        let u = &units[i];
        i += 1;
        if !u.locked {
            continue;
        }
        if phonetic {
            if u.key.is_empty() {
                continue;
            }
            let mut word = u.value.to_vec();
            while i < units.len()
                && units[i].locked
                && !units[i].key.is_empty()
                && units[i].span <= 1
                && word.len() < 8
            {
                word.extend(units[i].value);
                i += 1;
            }
            if !word.is_empty() && tail(&word, 8) == word {
                result.push(word);
            }
            continue;
        }
        if u.span == 0 || !learnable(u) {
            continue;
        }
        if (2..=8).contains(&u.span) && u.span <= units.len() + 1 - i {
            let rest = &units[i..i - 1 + u.span];
            if rest.iter().all(|v| learnable(v) && v.locked && v.span == 0) {
                let mut word = u.value.to_vec();
                for v in rest {
                    word.extend(v.value);
                }
                result.push(word);
                i += rest.len();
            }
            continue;
        }
        if u.short && units.len() > 1 {
            result.push(u.value.to_vec());
        }
        if i > 1 && learnable(&units[i - 2]) {
            if i == units.len() || !units[i].locked || units[i - 2].locked {
                result.push([units[i - 2].value, u.value].concat());
            }
        } else if i < units.len() && !units[i].locked && learnable(&units[i]) {
            result.push([u.value, units[i].value].concat());
        } else if units.len() == 1 {
            result.push(u.value.to_vec());
        }
    }
    result
}

pub fn context_choices(units: &[Unit], phonetic: bool, graph: Option<&Graph>) -> Vec<(Word, Word)> {
    let mut result = Vec::new();
    if !phonetic {
        for window in units.windows(2) {
            if window.iter().any(|u| u.short && u.locked) && window.iter().all(learnable) {
                result.push((window[0].value.to_vec(), window[1].value.to_vec()));
            }
        }
    }
    let mut previous = Vec::new();
    let mut i = 0;
    while i < units.len() {
        let u = &units[i];
        if u.key.is_empty() || (!phonetic && u.locked && u.span == 0) {
            previous.clear();
            i += 1;
            continue;
        }
        let mut end = i + 1;
        if u.locked {
            while end < units.len()
                && end - i < 8
                && units[end].locked
                && !units[end].key.is_empty()
                && (end - i < u.span || units[end].span == 1 || (phonetic && units[end].span == 0))
            {
                end += 1;
            }
        } else if let Some(g) = graph
            && i >= g.skipped
            && let Some((limit, _)) = g
                .best_path()
                .find(|(_, p)| p.start == i - g.skipped + g.fixed)
        {
            while end < limit - g.fixed + g.skipped && end < units.len() && !units[end].locked {
                end += 1;
            }
        }
        let mut word = Vec::new();
        let mut query = Vec::new();
        for (j, v) in units[i..end].iter().enumerate() {
            word.extend(v.value);
            query.push(if j == 0 { b'@' as u16 } else { b' ' as u16 });
            query.extend(v.key);
        }
        if u.locked && !word.is_empty() && tail(&word, 8) == word {
            result.push((query.clone(), word.clone()));
            if !previous.is_empty() {
                query.push(b':' as u16);
                query.extend(&word);
                result.push((previous, query));
            }
        }
        previous = word;
        i = end;
    }
    result
}
