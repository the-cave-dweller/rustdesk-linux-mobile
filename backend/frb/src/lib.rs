//! RustDesk's interface layer (`flutter.rs`, `flutter_ffi.rs`) takes two types
//! from flutter_rust_bridge: the stream that carries events to the interface,
//! and the mark of a function that answers at once. This crate has the same two
//! names over plain Rust, so that layer builds unchanged for an interface that
//! is not Dart.

use std::sync::Arc;

/// Carries events from the core to the interface. `add` is called on the
/// thread the event happens on; the receiver has to move it to its own.
pub struct StreamSink<T> {
    receiver: Arc<dyn Fn(T) -> bool + Send + Sync>,
}

impl<T> StreamSink<T> {
    pub fn new<F>(receiver: F) -> Self
    where
        F: Fn(T) -> bool + Send + Sync + 'static,
    {
        Self {
            receiver: Arc::new(receiver),
        }
    }

    /// False when nobody listens any more.
    pub fn add(&self, value: T) -> bool {
        (self.receiver)(value)
    }

    pub fn close(&self) -> bool {
        true
    }
}

impl<T> Clone for StreamSink<T> {
    fn clone(&self) -> Self {
        Self {
            receiver: self.receiver.clone(),
        }
    }
}

/// A value the interface may ask for on its own thread, as it does not wait.
pub struct SyncReturn<T>(pub T);
