#pragma once
#include <gtk/gtk.h>
#include <cstdint>
#include <initializer_list>

// Never override a user-selected renderer. Keep the GL texture and GSK
// on the same driver for systems with the native Android media bridge.
inline bool droidVideoEnabled() {
  return g_strcmp0(g_getenv("RUSTDESK_DROID_EGL"), "0") != 0 &&
         g_file_test("/usr/lib/aarch64-linux-gnu/libgstdroid-1.0.so.0", G_FILE_TEST_EXISTS) &&
         g_file_test("/usr/lib/aarch64-linux-gnu/gstreamer-1.0/libgstdroid.so", G_FILE_TEST_EXISTS);
}

inline int videoDivisor(int width, int height, int target) {
  for (int d : {4, 2})
    if (target > 0 && width / d >= target && width % (2*d) == 0 && height % (2*d) == 0) return d;
  return 1;
}

class DroidVideo {
 public:
  static DroidVideo *create(GtkWidget *widget);
  ~DroidVideo();
  uintptr_t display() const { return display_; }
  GdkTexture *draw(const void *buffer, int width, int height);

 private:
  DroidVideo() = default;
  DroidVideo(const DroidVideo &) = delete;
  DroidVideo &operator=(const DroidVideo &) = delete;
  bool init(GdkDisplay *display);
  GdkGLContext *context_ = nullptr;
  uintptr_t display_ = 0;
  void *library_ = nullptr;
  void *(*native_)(const void *) = nullptr;
  unsigned program_ = 0, framebuffer_ = 0, external_ = 0;
};
