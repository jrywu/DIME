//! Windows SQLite provider. Each connection keeps the DLL loaded until its last statement closes.
use std::collections::HashMap;
use std::ffi::{CStr, CString, c_char, c_void};
use std::ptr::{null, null_mut};

type Ptr = *mut c_void;
pub type Result<T> = std::result::Result<T, i32>;
const ROW: i32 = 100;
const DONE: i32 = 101;
const SQL_NULL: i32 = 5;
const TRANSIENT: isize = -1;

#[link(name = "kernel32")]
unsafe extern "system" {
    fn LoadLibraryExW(name: *const u16, file: Ptr, flags: u32) -> Ptr;
    fn GetProcAddress(module: Ptr, name: *const c_char) -> Ptr;
    fn FreeLibrary(module: Ptr) -> i32;
}

struct Module(Ptr);

impl Drop for Module {
    fn drop(&mut self) {
        unsafe { FreeLibrary(self.0) };
    }
}

// The Windows SDK declares SQLITE_APICALL as stdcall on 32-bit Windows.
macro_rules! provider {
    ($($name:ident($($arg:ty),*) -> $ret:ty;)+) => {
        struct Api {
            _module: Module,
            $($name: unsafe extern "system" fn($($arg),*) -> $ret,)+
        }
        impl Api {
            fn load() -> Result<Self> {
                const SEARCH_SYSTEM32: u32 = 0x800;
                let name: Vec<_> = "winsqlite3.dll\0".encode_utf16().collect();
                let handle = unsafe { LoadLibraryExW(name.as_ptr(), null_mut(), SEARCH_SYSTEM32) };
                if handle.is_null() { return Err(1); }
                let module = Module(handle);
                $(
                    let symbol = concat!("sqlite3_", stringify!($name), "\0");
                    let address = unsafe { GetProcAddress(handle, symbol.as_ptr().cast()) };
                    if address.is_null() { return Err(1); }
                    let $name = unsafe { std::mem::transmute::<Ptr, unsafe extern "system" fn($($arg),*) -> $ret>(address) };
                )+
                Ok(Self { _module: module, $($name,)+ })
            }
        }
    };
}

provider! {
    open_v2(*const c_char, *mut Ptr, i32, *const c_char) -> i32;
    close(Ptr) -> i32;
    prepare_v2(Ptr, *const c_char, i32, *mut Ptr, *mut *const c_char) -> i32;
    step(Ptr) -> i32;
    reset(Ptr) -> i32;
    finalize(Ptr) -> i32;
    bind_text16(Ptr, i32, *const c_void, i32, isize) -> i32;
    column_text16(Ptr, i32) -> *const u16;
    column_bytes16(Ptr, i32) -> i32;
    column_int(Ptr, i32) -> i32;
    column_double(Ptr, i32) -> f64;
    column_type(Ptr, i32) -> i32;
}

fn check(code: i32) -> Result<()> {
    if code == 0 { Ok(()) } else { Err(code) }
}

pub struct Connection {
    api: Api,
    db: Ptr,
    prepared: HashMap<&'static CStr, Ptr>,
}

impl Connection {
    pub fn open(path: &str, read_only: bool) -> Result<Self> {
        let api = Api::load()?;
        let path = CString::new(path).map_err(|_| 14)?;
        let mut db = null_mut();
        // SQLITE_OPEN_READONLY or SQLITE_OPEN_READWRITE. Never create a blank database.
        let flags = if read_only { 1 } else { 2 };
        let rc = unsafe { (api.open_v2)(path.as_ptr(), &mut db, flags, null()) };
        let connection = Self {
            api,
            db,
            prepared: HashMap::new(),
        };
        check(rc)?;
        Ok(connection)
    }

    fn prepare(&self, sql: &CStr) -> Result<Ptr> {
        let mut raw = null_mut();
        check(unsafe { (self.api.prepare_v2)(self.db, sql.as_ptr(), -1, &mut raw, null_mut()) })?;
        if raw.is_null() {
            return Err(1);
        }
        Ok(raw)
    }

    pub fn query(&mut self, sql: &'static CStr, values: &[&[u16]]) -> Result<Statement<'_>> {
        let raw = if let Some(&raw) = self.prepared.get(sql) {
            raw
        } else {
            let raw = self.prepare(sql)?;
            self.prepared.insert(sql, raw);
            raw
        };
        let mut stmt = Statement {
            api: &self.api,
            raw,
            cached: true,
        };
        stmt.bind(values)?;
        Ok(stmt)
    }

    fn once(&self, sql: &CStr) -> Result<Statement<'_>> {
        Ok(Statement {
            api: &self.api,
            raw: self.prepare(sql)?,
            cached: false,
        })
    }

    pub fn number(&self, sql: &CStr) -> Result<i32> {
        let mut stmt = self.once(sql)?;
        if !stmt.next()? {
            return Err(1);
        }
        Ok(stmt.int(0))
    }

    pub fn execute(&self, sql: &CStr, values: &[&[u16]]) -> Result<()> {
        let mut stmt = self.once(sql)?;
        stmt.bind(values)?;
        stmt.finish()
    }

    pub fn write(&mut self, operation: impl FnOnce(&mut Self) -> Result<()>) -> Result<()> {
        self.execute(c"BEGIN IMMEDIATE", &[])?;
        let result = operation(self).and_then(|_| self.execute(c"COMMIT", &[]));
        if result.is_err() {
            let _ = self.execute(c"ROLLBACK", &[]);
        }
        result
    }
}

impl Drop for Connection {
    fn drop(&mut self) {
        unsafe {
            for &stmt in self.prepared.values() {
                (self.api.finalize)(stmt);
            }
            if !self.db.is_null() {
                (self.api.close)(self.db);
            }
        }
    }
}

pub struct Statement<'a> {
    api: &'a Api,
    raw: Ptr,
    cached: bool,
}

impl Statement<'_> {
    fn bind(&mut self, values: &[&[u16]]) -> Result<()> {
        for (i, text) in values.iter().enumerate() {
            let bytes = i32::try_from(std::mem::size_of_val(*text)).map_err(|_| 18)?;
            // TRANSIENT makes SQLite copy the buffer before this call returns.
            check(unsafe {
                (self.api.bind_text16)(
                    self.raw,
                    (i + 1) as i32,
                    text.as_ptr().cast(),
                    bytes,
                    TRANSIENT,
                )
            })?;
        }
        Ok(())
    }

    pub fn next(&mut self) -> Result<bool> {
        match unsafe { (self.api.step)(self.raw) } {
            ROW => Ok(true),
            DONE => Ok(false),
            rc => Err(rc),
        }
    }

    pub fn finish(&mut self) -> Result<()> {
        while self.next()? {}
        Ok(())
    }

    pub fn int(&self, column: i32) -> i32 {
        unsafe { (self.api.column_int)(self.raw, column) }
    }

    pub fn base(&self, column: i32) -> f64 {
        unsafe {
            if (self.api.column_type)(self.raw, column) == SQL_NULL {
                -100.0
            } else {
                (self.api.column_double)(self.raw, column)
            }
        }
    }

    pub fn text(&self, column: i32) -> Result<Vec<u16>> {
        unsafe {
            let data = (self.api.column_text16)(self.raw, column);
            if data.is_null() {
                return Err(1);
            }
            let len = (self.api.column_bytes16)(self.raw, column) as usize / 2;
            Ok(std::slice::from_raw_parts(data, len).to_vec())
        }
    }
}

impl Drop for Statement<'_> {
    fn drop(&mut self) {
        unsafe {
            if self.cached {
                (self.api.reset)(self.raw);
            } else {
                (self.api.finalize)(self.raw);
            }
        }
    }
}
