use std::collections::HashMap;
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::sync::{LazyLock, Mutex};

const OK: i32 = 0;
const INVALID_ARGUMENT: i32 = 1;
const INVALID_HANDLE: i32 = 2;
const INVALID_UTF16: i32 = 3;
const BUFFER_TOO_SMALL: i32 = 4;
const INTERNAL_ERROR: i32 = 5;

#[cfg(windows)]
mod model;
#[cfg(windows)]
mod model_ffi;
#[cfg(windows)]
mod selection;
#[cfg(windows)]
mod selection_ffi;
#[cfg(windows)]
mod session;
#[cfg(windows)]
mod sqlite;

#[derive(Default)]
struct Registry {
    last: u64,
    texts: HashMap<u64, Vec<u16>>,
}

static REGISTRY: LazyLock<Mutex<Registry>> = LazyLock::new(Mutex::default);

fn boundary(operation: impl FnOnce(&mut Registry) -> i32) -> i32 {
    catch_unwind(AssertUnwindSafe(|| match REGISTRY.lock() {
        Ok(mut registry) => operation(&mut registry),
        Err(_) => INTERNAL_ERROR,
    }))
    .unwrap_or(INTERNAL_ERROR)
}

/// # Safety
/// A non-null output must point to a writable handle.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn dime_text_create(output: *mut u64) -> i32 {
    if output.is_null() {
        return INVALID_ARGUMENT;
    }
    boundary(|registry| {
        let Some(handle) = registry.last.checked_add(1) else {
            return INTERNAL_ERROR;
        };
        registry.last = handle;
        registry.texts.insert(handle, Vec::new());
        unsafe { output.write(handle) };
        OK
    })
}

#[unsafe(no_mangle)]
pub extern "C" fn dime_text_release(handle: u64) -> i32 {
    boundary(|registry| {
        if registry.texts.remove(&handle).is_some() {
            // Release the allocation before the host unloads the library.
            if registry.texts.is_empty() {
                registry.texts = HashMap::new();
            }
            OK
        } else {
            INVALID_HANDLE
        }
    })
}

/// # Safety
/// Supply a readable UTF-16 array and a separate writable offset.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn dime_text_append(
    handle: u64,
    text: *const u16,
    length: usize,
    end_offset: *mut usize,
) -> i32 {
    if text.is_null() || end_offset.is_null() || length == 0 || length > isize::MAX as usize / 2 {
        return INVALID_ARGUMENT;
    }
    boundary(|registry| {
        let Some(buffer) = registry.texts.get_mut(&handle) else {
            return INVALID_HANDLE;
        };
        let input = unsafe { std::slice::from_raw_parts(text, length) };
        if char::decode_utf16(input.iter().copied()).any(|ch| ch.is_err()) {
            return INVALID_UTF16;
        }
        if buffer.try_reserve(length).is_err() {
            return INTERNAL_ERROR;
        }
        buffer.extend_from_slice(input);
        unsafe { end_offset.write(buffer.len()) };
        OK
    })
}

/// # Safety
/// Supply separate writable storage for the output array and length.
/// The output array may be null when capacity is zero.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn dime_text_copy(
    handle: u64,
    output: *mut u16,
    capacity: usize,
    required: *mut usize,
) -> i32 {
    if required.is_null() || (output.is_null() && capacity != 0) {
        return INVALID_ARGUMENT;
    }
    boundary(|registry| {
        let Some(buffer) = registry.texts.get(&handle) else {
            return INVALID_HANDLE;
        };
        unsafe { required.write(buffer.len()) };
        if capacity < buffer.len() {
            return BUFFER_TOO_SMALL;
        }
        if !buffer.is_empty() {
            unsafe { output.copy_from_nonoverlapping(buffer.as_ptr(), buffer.len()) };
        }
        OK
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn concurrent_handles_are_independent() {
        std::thread::scope(|scope| {
            for value in 1..=16u16 {
                scope.spawn(move || {
                    let (mut handle, mut length, mut output) = (0, 0, 0);
                    unsafe {
                        assert_eq!(dime_text_create(&mut handle), OK);
                        assert_eq!(dime_text_append(handle, &value, 1, &mut length), OK);
                        assert_eq!(dime_text_copy(handle, &mut output, 1, &mut length), OK);
                    }
                    assert_eq!((length, output), (1, value));
                    assert_eq!(dime_text_release(handle), OK);
                    assert_eq!(dime_text_release(handle), INVALID_HANDLE);
                });
            }
        });
    }
}
