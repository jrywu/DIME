//! Private ABI for the C++ Model owner. All buffers use UTF-16 code units.
//!
//! Safety: each live pointer comes from the matching open operation. The C++ owner
//! serializes access, closes once, and keeps each input array alive until return.
use crate::model::{Entry, Model, Rows};
use crate::sqlite::Result;
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::ptr::null_mut;

#[repr(C)]
#[derive(Clone, Copy)]
pub(crate) struct Text {
    data: *const u16,
    len: usize,
}

impl Text {
    pub(crate) fn view(data: &[u16]) -> Self {
        Self {
            data: data.as_ptr(),
            len: data.len(),
        }
    }

    pub(crate) fn units(&self) -> &[u16] {
        if self.len == 0 {
            return &[];
        }
        // The adapter borrows a std::wstring for the entire operation.
        unsafe { std::slice::from_raw_parts(self.data, self.len) }
    }
}

#[repr(C)]
struct Pair {
    context: Text,
    word: Text,
}

#[repr(C)]
struct Row {
    word: Text,
    entry: Entry,
}

struct Batch {
    _storage: Rows,
    rows: Vec<Row>,
}

pub(crate) fn boundary<T>(fallback: T, operation: impl FnOnce() -> T) -> T {
    catch_unwind(AssertUnwindSafe(operation)).unwrap_or(fallback)
}

// SQLite errors during a read invalidate the model. A failed write can be retried.
fn call(ptr: *mut Model, invalidate: bool, op: impl FnOnce(&mut Model) -> Result<()>) -> i32 {
    if ptr.is_null() {
        return 0;
    }
    let model = unsafe { &mut *ptr };
    if !model.valid {
        return 0;
    }
    match catch_unwind(AssertUnwindSafe(|| op(model))) {
        Ok(Ok(())) => 1,
        Ok(Err(_)) if !invalidate => 0,
        _ => {
            model.valid = false;
            0
        }
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_open(
    file: Text,
    seed: Text,
    read_only: i32,
    first_use: i32,
) -> *mut Model {
    boundary(null_mut(), || {
        let file = String::from_utf16_lossy(file.units());
        let seed = String::from_utf16_lossy(seed.units());
        Model::open(&file, &seed, read_only != 0, first_use != 0)
            .map(|model| Box::into_raw(Box::new(model)))
            .unwrap_or(null_mut())
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_close(ptr: *mut Model) {
    if !ptr.is_null() {
        boundary((), || drop(unsafe { Box::from_raw(ptr) }));
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_valid(ptr: *mut Model) -> i32 {
    i32::from(!ptr.is_null() && unsafe { (*ptr).valid })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_begin(ptr: *mut Model) -> i32 {
    call(ptr, false, Model::begin)
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_end(ptr: *mut Model) {
    if !ptr.is_null() {
        let model = unsafe { &mut *ptr };
        if !boundary(false, || model.end().is_ok()) {
            model.valid = false;
        }
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_lookup(
    ptr: *mut Model,
    context: Text,
    word: Text,
    out: *mut Entry,
) -> i32 {
    call(ptr, true, |m| {
        let entry = m.lookup(context.units(), word.units())?;
        unsafe { out.write(entry) };
        Ok(())
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_scan(
    ptr: *mut Model,
    context: Text,
    head: Text,
    complete: i32,
    data: *mut *const Row,
    count: *mut usize,
) -> *mut Batch {
    let mut batch = null_mut();
    call(ptr, complete == 0, |m| {
        let mut storage = if complete == 0 {
            m.scan(context.units(), head.units())?
        } else {
            #[cfg(feature = "model-tests")]
            {
                m.complete(head.units())?
            }
            #[cfg(not(feature = "model-tests"))]
            {
                return Err(1);
            }
        };
        if storage.is_empty() {
            return Ok(());
        }
        // Visitors may start a second scan. Each batch owns its strings independently.
        let rows: Vec<_> = storage
            .iter_mut()
            .map(|(word, entry)| {
                let len = word.len();
                word.push(0);
                Row {
                    word: Text {
                        data: word.as_ptr(),
                        len,
                    },
                    entry: *entry,
                }
            })
            .collect();
        let result = Box::new(Batch {
            _storage: storage,
            rows,
        });
        unsafe {
            data.write(result.rows.as_ptr());
            count.write(result.rows.len());
        }
        batch = Box::into_raw(result);
        Ok(())
    });
    batch
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_free_rows(ptr: *mut Batch) {
    if !ptr.is_null() {
        boundary((), || drop(unsafe { Box::from_raw(ptr) }));
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_add(ptr: *mut Model, reading: Text, word: Text) -> i32 {
    call(ptr, false, |m| m.add(reading.units(), word.units()))
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_learn(
    ptr: *mut Model,
    data: *const Pair,
    count: usize,
    word_count: usize,
) -> i32 {
    if count == 0 {
        return 0;
    }
    call(ptr, false, |m| {
        let input = unsafe { std::slice::from_raw_parts(data, count) };
        let values: Vec<_> = input
            .iter()
            .map(|p| (p.context.units(), p.word.units()))
            .collect();
        m.learn(&values, word_count)
    })
}

#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_sync(
    ptr: *mut Model,
    head: Text,
    data: *const Text,
    count: usize,
) -> i32 {
    call(ptr, false, |m| {
        let input = if count == 0 {
            &[]
        } else {
            unsafe { std::slice::from_raw_parts(data, count) }
        };
        let suffixes: Vec<_> = input.iter().map(Text::units).collect();
        m.sync(head.units(), &suffixes)
    })
}

#[cfg(feature = "model-tests")]
#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_clear(ptr: *mut Model) -> i32 {
    call(ptr, false, Model::clear)
}

#[cfg(feature = "model-tests")]
#[unsafe(no_mangle)]
unsafe extern "C" fn dime_model_number(ptr: *mut Model, sql: *const std::ffi::c_char) -> i32 {
    let mut result = -1;
    call(ptr, false, |m| {
        result = m.db.number(unsafe { std::ffi::CStr::from_ptr(sql) })?;
        Ok(())
    });
    result
}
