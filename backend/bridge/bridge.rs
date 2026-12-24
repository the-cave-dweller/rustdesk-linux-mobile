// The bridge between RustDesk's interface layer and a C program. It takes the
// place of the file flutter_rust_bridge generates for Dart. The declarations
// for C are in `include/rustdesk_core.h`; `gen_bridge.py` fills in the functions.

use crate::{
    flutter,
    flutter_ffi::{self as ffi, EventToUI, SessionID},
};
use flutter_rust_bridge::StreamSink;
use serde_json::Value;
use std::{
    ffi::{c_char, c_void, CStr, CString},
    panic::{catch_unwind, AssertUnwindSafe},
    str::FromStr,
};

type Answer = Result<Value, String>;

/// An opaque pointer of the caller, handed back to it. The caller promises that
/// its callbacks may run on any thread.
#[derive(Clone, Copy)]
struct Owner(*mut c_void);
unsafe impl Send for Owner {}
unsafe impl Sync for Owner {}
impl Owner {
    fn get(&self) -> *mut c_void {
        self.0
    }
}

trait FromValue: Sized {
    fn from_value(v: Value) -> Option<Self>;
}

macro_rules! from_json {
    ($($t:ty),*) => { $(
        impl FromValue for $t {
            fn from_value(v: Value) -> Option<Self> {
                serde_json::from_value(v).ok()
            }
        }
    )* };
}
from_json!(String, bool, i32, u32, u64, usize, Option<String>, Vec<String>, Vec<i32>);

impl FromValue for SessionID {
    fn from_value(v: Value) -> Option<Self> {
        SessionID::from_str(v.as_str()?).ok()
    }
}

struct Arguments {
    function: String,
    values: Vec<Value>,
}

impl Arguments {
    fn take<T: FromValue>(&mut self, index: usize) -> Result<T, String> {
        let v = self.values.get_mut(index).map(Value::take).unwrap_or(Value::Null);
        let shown = v.to_string();
        T::from_value(v).ok_or_else(|| {
            format!("{}: argument {} cannot be {}", self.function, index, shown.chars().take(60).collect::<String>())
        })
    }
}

fn value<T: serde::Serialize>(v: T) -> Answer {
    serde_json::to_value(v).map_err(|e| e.to_string())
}

fn dispatch(function: &str, a: &mut Arguments) -> Answer {
    match function {
        // @FUNCTIONS@
        _ => Err(format!("no function {function}")),
    }
}

fn text(p: *const c_char) -> String {
    if p.is_null() {
        return String::new();
    }
    unsafe { CStr::from_ptr(p) }.to_string_lossy().into_owned()
}

fn hand_over(s: String) -> *mut c_char {
    // A NUL inside would cut the text short; JSON writes it as \u0000, and an
    // error message has none.
    CString::new(s.replace('\0', "")).map(CString::into_raw).unwrap_or(std::ptr::null_mut())
}

fn call(function: String, arguments: String) -> String {
    let done = catch_unwind(AssertUnwindSafe(|| {
        let values = if arguments.is_empty() {
            Vec::new()
        } else {
            serde_json::from_str::<Vec<Value>>(&arguments).map_err(|e| format!("{function}: {e}"))?
        };
        let mut a = Arguments { function: function.clone(), values };
        dispatch(&function, &mut a)
    }));
    let answer = done.unwrap_or_else(|_| Err(format!("{function}: panic")));
    match answer {
        Ok(v) => serde_json::json!({ "ok": v }),
        Err(e) => {
            hbb_common::log::error!("interface: {}", e);
            serde_json::json!({ "error": e })
        }
    }
    .to_string()
}

#[no_mangle]
pub extern "C" fn rd_call(function: *const c_char, arguments: *const c_char) -> *mut c_char {
    hand_over(call(text(function), text(arguments)))
}

type OnAnswer = unsafe extern "C" fn(*mut c_void, *const c_char);

#[no_mangle]
pub extern "C" fn rd_call_async(
    function: *const c_char,
    arguments: *const c_char,
    on_answer: Option<OnAnswer>,
    owner: *mut c_void,
) {
    let (function, arguments, owner) = (text(function), text(arguments), Owner(owner));
    std::thread::spawn(move || {
        let answer = call(function, arguments);
        if let (Some(f), Ok(c)) = (on_answer, CString::new(answer)) {
            unsafe { f(owner.get(), c.as_ptr()) };
        }
    });
}

#[no_mangle]
pub extern "C" fn rd_free(s: *mut c_char) {
    if !s.is_null() {
        drop(unsafe { CString::from_raw(s) });
    }
}

type OnEvent = unsafe extern "C" fn(*mut c_void, *const c_char);

/// The events that belong to no session: `main` and `cm` are the channels.
#[no_mangle]
pub extern "C" fn rd_listen(channel: *const c_char, on_event: OnEvent, owner: *mut c_void) {
    let owner = Owner(owner);
    let sink = StreamSink::new(move |event: String| {
        if let Ok(c) = CString::new(event) {
            unsafe { on_event(owner.get(), c.as_ptr()) };
        }
        true
    });
    let _ = flutter::start_global_event_stream(sink, text(channel));
}

/// Same layout as `rd_session_event` in the header.
#[repr(C)]
pub struct SessionEvent {
    kind: i32,
    display: usize,
    text: *const c_char,
    hot_x: i32,
    hot_y: i32,
    width: i32,
    height: i32,
    pixels: *const u8,
    pixels_len: usize,
}

type OnSessionEvent = unsafe extern "C" fn(*mut c_void, *const SessionEvent);

impl SessionEvent {
    fn new(kind: i32) -> Self {
        Self {
            kind,
            display: 0,
            text: std::ptr::null(),
            hot_x: 0,
            hot_y: 0,
            width: 0,
            height: 0,
            pixels: std::ptr::null(),
            pixels_len: 0,
        }
    }
}

/// Starts a session that `session_add_sync` made. Null when it did, otherwise
/// what went wrong, for `rd_free`.
#[no_mangle]
pub extern "C" fn rd_session_start(
    session: *const c_char,
    peer: *const c_char,
    on_event: OnSessionEvent,
    owner: *mut c_void,
) -> *mut c_char {
    let owner = Owner(owner);
    let sink = StreamSink::new(move |event: EventToUI| {
        // The texts live until the callback returns.
        match event {
            EventToUI::Event(json) => {
                if let Ok(c) = CString::new(json) {
                    let mut e = SessionEvent::new(0);
                    e.text = c.as_ptr();
                    unsafe { on_event(owner.get(), &e) };
                }
            }
            EventToUI::Rgba(display) => {
                let mut e = SessionEvent::new(1);
                e.display = display;
                unsafe { on_event(owner.get(), &e) };
            }
            EventToUI::Cursor { id, hotx, hoty, width, height, colors } => {
                if let Ok(c) = CString::new(id) {
                    let mut e = SessionEvent::new(2);
                    e.text = c.as_ptr();
                    e.hot_x = hotx;
                    e.hot_y = hoty;
                    e.width = width;
                    e.height = height;
                    e.pixels = colors.as_ptr();
                    e.pixels_len = colors.len();
                    unsafe { on_event(owner.get(), &e) };
                }
            }
            // Made for the textures of Flutter, which do not exist here.
            EventToUI::Texture(..) => {}
        }
        true
    });
    let id = match SessionID::from_str(&text(session)) {
        Ok(id) => id,
        Err(e) => return hand_over(e.to_string()),
    };
    match ffi::session_start(sink, id, text(peer)) {
        Ok(()) => std::ptr::null_mut(),
        Err(e) => hand_over(e.to_string()),
    }
}
