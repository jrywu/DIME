//! Desktop composition edits. The caller supplies a private copy of unit metadata.
//! All strings are borrowed UTF-16 views. No reference survives a host call.
use crate::model_ffi::{Text, boundary};
use crate::selection::tail;
use std::sync::atomic::{AtomicU64, Ordering};

const NONE: usize = usize::MAX;
static NEXT: AtomicU64 = AtomicU64::new(1);

#[repr(C)]
#[derive(Clone, Copy)]
struct Cell {
    key: Text,
    value: Text,
    count: usize,
    span: usize,
    selected: u32,
    initial: u32,
    locked: i32,
    end: i32,
}
#[repr(C)]
struct Item {
    start: usize,
    indices: *const u32,
    count: usize,
}
impl Item {
    fn indices(&self) -> &[u32] {
        if self.count == 0 {
            &[]
        } else {
            unsafe { std::slice::from_raw_parts(self.indices, self.count) }
        }
    }
}
#[repr(C)]
struct State {
    cursor: usize,
    anchor: usize,
    phonetic: i32,
    reset_graph: i32,
    clear_menu: i32,
}
impl State {
    fn mark(&mut self, units: &[Cell], right: bool) -> bool {
        if self.cursor >= units.len() || units[self.cursor].key.units().is_empty() {
            return false;
        }
        let next = if right {
            self.cursor + 1
        } else {
            self.cursor.wrapping_sub(1)
        };
        let origin = if self.anchor < units.len() {
            self.anchor
        } else {
            self.cursor
        };
        if next >= units.len() || next.abs_diff(origin) >= 8 || units[next].key.units().is_empty() {
            return false;
        }
        self.anchor = if next == origin { NONE } else { origin };
        self.cursor = next;
        true
    }

    fn split(units: &mut [Cell], pos: usize) {
        for (i, u) in units[..pos].iter_mut().rev().take(8).enumerate() {
            if u.span > i + 1 {
                u.span = 0;
            }
        }
    }
    fn choose(&mut self, units: &mut [Cell], menu: &[Item], index: u32) -> bool {
        let (start, indices) = if menu.is_empty() {
            (self.cursor, std::slice::from_ref(&index))
        } else if let Some(item) = menu.get(index as usize) {
            (item.start, item.indices())
        } else {
            return false;
        };
        if indices.is_empty()
            || start >= units.len()
            || indices.len() > units.len() - start
            || units[start..]
                .iter()
                .zip(indices)
                .any(|(u, &i)| i as usize >= u.count)
        {
            return false;
        }
        Self::split(units, start);
        for (u, &i) in units[start..].iter_mut().zip(indices) {
            u.selected = i;
            u.locked = 1;
            u.span = 0;
        }
        units[start].span = indices.len();
        self.cursor = start + indices.len() - 1;
        self.reset_graph = 1;
        self.clear_menu = 1;
        true
    }
    fn highlight(&self, units: &[Cell], menu: &[Item]) -> usize {
        let Some(current) = units.get(self.cursor) else {
            return 0;
        };
        if menu.is_empty() {
            return current.selected as usize;
        }
        let mut start = self.cursor;
        let mut end = self.cursor;
        while start > 0 && units[start - 1].end == 0 {
            start -= 1;
        }
        while end + 1 < units.len() && units[end].end == 0 {
            end += 1;
        }
        let mut single = 0;
        for (i, item) in menu.iter().enumerate() {
            let indices = item.indices();
            if item.start == self.cursor && indices == [current.selected] {
                single = i;
            }
            if item.start == start
                && indices
                    .iter()
                    .copied()
                    .eq(units[start..=end].iter().map(|u| u.selected))
            {
                return i;
            }
        }
        single
    }
    fn insert(&mut self, units: &mut [Cell]) -> usize {
        let pos = units.len().min(self.cursor.saturating_add(1));
        if pos < units.len() {
            Self::split(units, pos);
            self.reset_graph = 1;
        }
        self.cursor = pos;
        self.anchor = NONE;
        self.clear_menu = 1;
        pos
    }
    fn erase(&mut self, units: &mut [Cell]) -> usize {
        self.clear_menu = 1;
        self.anchor = NONE;
        if self.cursor >= units.len() {
            return NONE;
        }
        let pos = self.cursor;
        self.reset_graph = 1;
        Self::split(units, pos);
        self.cursor = pos.saturating_sub(1);
        let previous = if pos == 0 { 1 } else { pos - 1 };
        if self.phonetic == 0
            && let Some(u) = units.get_mut(previous)
            && u.locked == 0
        {
            u.selected = u.initial;
        }
        pos
    }
    fn lock_phrase(&mut self, units: &mut [Cell]) -> bool {
        let first = self.anchor.min(self.cursor);
        let last = self.anchor.max(self.cursor);
        if last >= units.len() || first == last || last - first >= 8 {
            return false;
        }
        let valid = units[first..=last].iter().all(|u| {
            let value = u.value.units();
            !u.key.units().is_empty() && !value.is_empty() && tail(value, 1) == value
        });
        if !valid {
            return false;
        }
        Self::split(units, first);
        for u in &mut units[first..=last] {
            u.locked = 1;
            u.span = 0;
            u.end = 0;
        }
        units[first].span = last - first + 1;
        units[last].end = 1;
        self.cursor = last;
        self.anchor = NONE;
        self.reset_graph = 1;
        true
    }
    fn release(&mut self, units: &[Cell], segment: usize) -> usize {
        let count = if segment == 0 {
            units.iter().position(|u| u.end != 0).map_or(1, |i| i + 1)
        } else {
            segment
        };
        if count >= units.len() {
            return NONE;
        }
        self.cursor = self.cursor.saturating_sub(count);
        self.anchor = NONE;
        self.reset_graph = 1;
        self.clear_menu = 1;
        count
    }
}

// Each request uses one stack frame in the adapter. The pointers refer to
// disjoint arrays. The adapter discards the temporary state on failure.
#[repr(C)]
struct Request {
    state: State,
    cells: *mut Cell,
    count: usize,
    menu: *const Item,
    menu_count: usize,
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_session_edit(req: &mut Request, op: u32, arg: usize) -> usize {
    boundary(NONE, || {
        let units = if req.count == 0 {
            &mut []
        } else {
            unsafe { std::slice::from_raw_parts_mut(req.cells, req.count) }
        };
        let menu = if req.menu_count == 0 {
            &[]
        } else {
            unsafe { std::slice::from_raw_parts(req.menu, req.menu_count) }
        };
        let s = &mut req.state;
        let ok = match op {
            0 => s.mark(units, arg != 0),
            1 => return s.insert(units),
            2 => return s.erase(units),
            3 => s.choose(units, menu, arg as u32),
            4 => return s.highlight(units, menu),
            5 => s.lock_phrase(units),
            6 => return s.release(units, arg),
            7 => {
                return units
                    .iter()
                    .take(s.cursor.saturating_add(1))
                    .map(|u| u.value.units().len())
                    .sum();
            }
            8 => {
                return units
                    .iter()
                    .skip(s.cursor.saturating_add(1))
                    .map(|u| u.value.units().len())
                    .sum();
            }
            9 if !units.is_empty() => {
                s.cursor = match arg {
                    0 => 0,
                    1 => units.len() - 1,
                    2 if s.cursor > 0 => s.cursor - 1,
                    3 if s.cursor + 1 < units.len() => s.cursor + 1,
                    _ => return NONE,
                };
                true
            }
            10 if arg <= units.len() => {
                State::split(units, arg);
                true
            }
            _ => false,
        };
        if ok { 0 } else { NONE }
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_session_slot(
    words: *const Text,
    count: usize,
    short: i32,
    slot: usize,
    keep: *mut u32,
    selected: &mut u32,
) -> usize {
    boundary(NONE, || {
        if slot >= count {
            return NONE;
        }
        let words = unsafe { std::slice::from_raw_parts(words, count) };
        let valid =
            |word: &Text| !word.units().is_empty() && (short == 0 || word.units() != [0x2394]);
        if !valid(&words[slot]) {
            return NONE;
        }
        let mut size = 0;
        for (i, word) in words.iter().enumerate() {
            if valid(word) {
                if slot == i {
                    *selected = size as u32;
                }
                unsafe { keep.add(size).write(i as u32) };
                size += 1;
            }
        }
        size
    })
}

#[unsafe(no_mangle)]
extern "C" fn dime_session_context(text: Text) -> usize {
    boundary(0, || tail(text.units(), 8).len())
}

#[unsafe(no_mangle)]
extern "C" fn dime_session_begin() -> u64 {
    loop {
        let id = NEXT.fetch_add(1, Ordering::Relaxed);
        if id != 0 {
            return id;
        }
    }
}

// A replacement composition or a nested action invalidates the previous ID.
#[unsafe(no_mangle)]
extern "C" fn dime_session_finish(pending: &mut u64, id: u64, accepted: i32) -> i32 {
    if id == 0 || *pending != id {
        return 0;
    }
    *pending = 0;
    if accepted != 0 { 1 } else { -1 }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn reject_duplicate_and_stale_callbacks() {
        let first = dime_session_begin();
        let mut pending = first;
        assert_eq!(dime_session_finish(&mut pending, first, 0), -1);
        assert_eq!(dime_session_finish(&mut pending, first, 1), 0);
        let next = dime_session_begin();
        pending = next;
        assert_eq!(dime_session_finish(&mut pending, first, 0), 0);
        assert_eq!(dime_session_finish(&mut pending, next, 1), 1);
        assert_eq!(dime_session_finish(&mut pending, next, 1), 0);
    }
}
