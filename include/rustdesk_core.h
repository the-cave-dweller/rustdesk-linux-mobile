/* The official core of RustDesk (`librustdesk.so`) for a program in C or C++.
 * The functions are implemented in backend/bridge/bridge.rs and in upstream's
 * src/flutter.rs. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Runs the command line of RustDesk (--service, --server, --password...).
 * True when the program has to go on and show its interface. */
bool rustdesk_core_main(void);

/* Calls a public function of upstream's src/flutter_ffi.rs. `arguments` is a
 * JSON array. The answer is {"ok": value} or {"error": "text"}, for rd_free. */
char *rd_call(const char *function, const char *arguments);

/* The same on a thread of its own; `on_answer` runs on that thread. */
void rd_call_async(const char *function, const char *arguments,
                   void (*on_answer)(void *owner, const char *answer), void *owner);

void rd_free(char *text);

/* Events that belong to no session, as JSON, on the thread they happen on.
 * `channel` is "main" or "cm" (the connection manager). */
void rd_listen(const char *channel, void (*on_event)(void *owner, const char *json), void *owner);

enum { RD_EVENT = 0, RD_FRAME = 1, RD_CURSOR = 2 };

typedef struct {
  int32_t kind;
  size_t display;        /* RD_FRAME */
  const char *text;      /* RD_EVENT: JSON. RD_CURSOR: the id of the shape */
  int32_t hot_x, hot_y;  /* RD_CURSOR */
  int32_t width, height; /* RD_CURSOR */
  const uint8_t *pixels; /* RD_CURSOR: RGBA */
  size_t pixels_len;
} rd_session_event;

/* Starts a session made with session_add_sync. Null, or the error for rd_free. */
char *rd_session_start(const char *session, const char *peer,
                       void (*on_event)(void *owner, const rd_session_event *event), void *owner);

/* Atomically take and acknowledge the displayed buffer. A non-null token
 * owns the immutable pixels and must be released once, on any thread.
 * This interface and its library ship as a single package. */
typedef struct {
  const uint8_t *pixels;
  size_t len, width, height;
  void *token;
  size_t divisor; /* 1, 2 or 4. Width and height above are source dimensions. */
  const void *gst_buffer; /* Optional borrowed GstBuffer instead of pixels. */
} rd_frame;

bool rd_video_target(const char *session, size_t width, uintptr_t egl_display);

rd_frame rd_frame_take(const char *session, size_t display);
void rd_frame_release(void *token);
/* Temporary visibility hint, never written to preferences. */
bool rd_view_hidden(const char *session, bool hidden);

#ifdef __cplusplus
}
#endif
