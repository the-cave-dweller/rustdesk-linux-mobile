#include "Scanner.h"

#include <gio/gio.h>
#include <gio/gunixfdlist.h>
#include <fcntl.h>
#include <glib/gstdio.h>
#include <gst/app/gstappsink.h>
#include <gst/gst.h>
#include <gst/video/video.h>
#include <unistd.h>
#include <zbar.h>

#include <algorithm>

#include "App.h"

namespace core {
namespace {
// Another source for the pictures, for tests: a piece of a pipeline.
constexpr char kVariable[] = "RUSTDESK_MOBILE_CAMERA";
constexpr int kPatience = 6000;  // ms for a camera to give its first picture

bool ready() {
  static const bool good = gst_init_check(nullptr, nullptr, nullptr);
  return good;
}
bool has(const char *element) {
  GstElementFactory *f = ready() ? gst_element_factory_find(element) : nullptr;
  if (f) gst_object_unref(f);
  return f;
}

std::string decode(const uint8_t *rgba, int stride, int width, int height) {
  using namespace zbar;
  std::vector<uint8_t> grey(size_t(width) * height);
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      const uint8_t *p = rgba + size_t(y) * stride + size_t(x) * 4;
      grey[size_t(y) * width + x] = uint8_t((p[0] * 77 + p[1] * 151 + p[2] * 28) >> 8);
    }
  zbar_image_scanner_t *scanner = zbar_image_scanner_create();
  zbar_image_scanner_set_config(scanner, ZBAR_NONE, ZBAR_CFG_ENABLE, 0);
  zbar_image_scanner_set_config(scanner, ZBAR_QRCODE, ZBAR_CFG_ENABLE, 1);
  zbar_image_t *image = zbar_image_create();
  zbar_image_set_format(image, zbar_fourcc('Y', '8', '0', '0'));
  zbar_image_set_size(image, width, height);
  zbar_image_set_data(image, grey.data(), grey.size(), nullptr);
  std::string text;
  if (zbar_scan_image(scanner, image) > 0)
    if (const zbar_symbol_t *s = zbar_image_first_symbol(image)) text.assign(zbar_symbol_get_data(s), zbar_symbol_get_data_length(s));
  zbar_image_destroy(image);
  zbar_image_scanner_destroy(scanner);
  return text;
}

// Runs `f` with the pixels of a sample of RGBA.
template <class F> void withPixels(GstSample *sample, F f) {
  GstVideoInfo info;
  GstVideoFrame frame;
  if (!gst_sample_get_caps(sample) || !gst_video_info_from_caps(&info, gst_sample_get_caps(sample))) return;
  if (!gst_video_frame_map(&frame, &info, gst_sample_get_buffer(sample), GST_MAP_READ)) return;
  f(static_cast<const uint8_t *>(GST_VIDEO_FRAME_PLANE_DATA(&frame, 0)), GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0), GST_VIDEO_FRAME_WIDTH(&frame), GST_VIDEO_FRAME_HEIGHT(&frame));
  gst_video_frame_unmap(&frame);
}

// The light of the camera, where the system lets the person use it.
std::vector<std::string> findLights() {
  std::vector<std::string> all;
  const std::string folder = "/sys/class/leds";
  if (GDir *d = g_dir_open(folder.c_str(), 0, nullptr)) {
    while (const char *name = g_dir_read_name(d)) {
      const std::string n = name, file = folder + "/" + n + "/brightness";
      if ((n.find("torch") != std::string::npos || n.find("flash") != std::string::npos) && g_access(file.c_str(), W_OK) == 0) all.push_back(file);
    }
    g_dir_close(d);
  }
  return all;
}
}  // namespace

struct Scanner::Shared {
  std::mutex mutex;
  std::vector<uint8_t> pixels;
  int width = 0, height = 0;
  std::atomic<bool> waiting{false};  // a picture is on its way to the main loop
  gint64 looked = 0;                 // when a code was last looked for
  std::string last;                  // the code found last, not to tell it twice
  std::function<void()> arrived;
  std::function<void(std::string)> read;
};

Scanner::Scanner(View &view) : view_(view), lights_(findLights()) {}

Scanner::~Scanner() {
  close();
  setLight(false);
  for (const Way &w : ways_)
    if (w.fd >= 0) ::close(w.fd);
  if (response_) {
    if (GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr)) g_dbus_connection_signal_unsubscribe(bus, response_), g_object_unref(bus);
  }
}

void Scanner::start() {
  for (const Way &w : ways_)
    if (w.fd >= 0) ::close(w.fd);
  ways_.clear();
  way_ = 0, portal_asked_ = false;
  message = tr("Loading...");
  if (const char *test = g_getenv(kVariable)) {
    ways_.push_back({test, -1});
  } else if (has("droidcamsrc")) {
    // Phones that run on the drivers of Android. The picture is asked for
    // small, as otherwise it comes as large as the camera can.
    cameras_ = 2;
    ways_.push_back({"droidcamsrc name=cam camera-device=" + std::to_string(front_ ? 1 : 0) +
                         " cam.vfsrc ! video/x-raw,format=NV21,width=[320,1920],height=[240,1088] ! queue leaky=downstream max-size-buffers=1", -1});
  }
  next();
}

// Each way to the camera in turn: the element of the phone, the portal, and
// the device files.
void Scanner::next() {
  close();
  while (way_ < ways_.size())
    if (open(ways_[way_++])) return;
  if (!portal_asked_ && !g_getenv(kVariable)) {
    portal_asked_ = true;
    askPortal();
    return;
  }
  failed();
}

void Scanner::failed() {
  close();
  message = tr("No camera was found. You can choose a picture of the code instead.");
  view_.changed();
}

bool Scanner::open(const Way &way) {
  if (!ready()) return false;
  const std::string flip = has("videoflip") ? " ! videoflip video-direction=auto" : "";
  const std::string whole = way.pipeline + " ! videoconvert" + flip +
                            " ! videoscale ! video/x-raw,format=RGBA,width=[16,960],height=[16,960],pixel-aspect-ratio=1/1"
                            " ! appsink name=out sync=false max-buffers=1 drop=true";
  GError *error = nullptr;
  pipeline_ = gst_parse_launch(whole.c_str(), &error);
  if (error) {
    g_warning("camera: %s", error->message);
    g_error_free(error);
    if (pipeline_) gst_object_unref(pipeline_), pipeline_ = nullptr;
    return false;
  }
  if (way.fd >= 0)
    if (GstElement *source = gst_bin_get_by_name(GST_BIN(pipeline_), "pipewire")) g_object_set(source, "fd", dup(way.fd), nullptr), gst_object_unref(source);

  shared_ = std::make_shared<Shared>();
  shared_->arrived = alive_.guard([this, weak = std::weak_ptr<Shared>(shared_)] {
    auto s = weak.lock();
    if (!s || s != shared_) return;
    std::vector<uint8_t> pixels;
    int width, height;
    {
      std::lock_guard lock(s->mutex);
      pixels.swap(s->pixels), width = s->width, height = s->height;
    }
    s->waiting = false;
    patience_.stop();
    if (!seeing_) seeing_ = true, message.clear(), view_.changed();
    if (!pixels.empty()) view_.picture(pixels.data(), width, height);
  });
  shared_->read = alive_.guard([this](const std::string &text) { found(text); });

  GstElement *out = gst_bin_get_by_name(GST_BIN(pipeline_), "out");
  GstAppSinkCallbacks callbacks{};
  callbacks.new_sample = [](GstAppSink *sink, gpointer data) -> GstFlowReturn {
    const auto s = *static_cast<std::shared_ptr<Shared> *>(data);
    GstSample *sample = gst_app_sink_pull_sample(sink);
    if (!sample) return GST_FLOW_EOS;
    withPixels(sample, [&](const uint8_t *p, int stride, int w, int h) {
      if (!s->waiting.exchange(true)) {
        {
          std::lock_guard lock(s->mutex);
          s->pixels.resize(size_t(w) * h * 4), s->width = w, s->height = h;
          for (int y = 0; y < h; ++y) std::copy_n(p + size_t(y) * stride, size_t(w) * 4, s->pixels.data() + size_t(y) * w * 4);
        }
        post(s->arrived);
      }
      const gint64 now = g_get_monotonic_time();
      if (now - s->looked < 150000) return;
      std::string text = decode(p, stride, w, h);
      s->looked = g_get_monotonic_time();
      if (text.empty() || text == s->last) return;
      s->last = text;
      post([read = s->read, text]() mutable { read(text); });
    });
    gst_sample_unref(sample);
    return GST_FLOW_OK;
  };
  gst_app_sink_set_callbacks(GST_APP_SINK(out), &callbacks, new std::shared_ptr<Shared>(shared_), [](gpointer p) { delete static_cast<std::shared_ptr<Shared> *>(p); });
  gst_object_unref(out);

  GstBus *bus = gst_element_get_bus(pipeline_);
  watch_ = gst_bus_add_watch(bus, [](GstBus *, GstMessage *m, gpointer data) -> gboolean {
    auto *self = static_cast<Scanner *>(data);
    if (GST_MESSAGE_TYPE(m) != GST_MESSAGE_ERROR) return G_SOURCE_CONTINUE;
    GError *e = nullptr;
    gst_message_parse_error(m, &e, nullptr);
    g_warning("camera: %s", e->message);
    g_error_free(e);
    self->watch_ = 0;
    self->next();
    return G_SOURCE_REMOVE;
  }, this);
  gst_object_unref(bus);
  if (gst_element_set_state(pipeline_, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
    close();
    return false;
  }
  patience_.once(kPatience, [this] { next(); });
  view_.changed();
  return true;
}

void Scanner::close() {
  patience_.stop();
  if (watch_) g_source_remove(watch_), watch_ = 0;
  if (pipeline_) {
    gst_element_set_state(pipeline_, GST_STATE_NULL);
    gst_object_unref(pipeline_);
    pipeline_ = nullptr;
  }
  shared_.reset();
  seeing_ = false;
}

// The portal asks the person, and gives the cameras that PipeWire has.
void Scanner::askPortal() {
  GDBusConnection *bus = has("pipewiresrc") ? g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr) : nullptr;
  if (!bus) return portalAnswered(false);
  static int number = 0;
  const std::string token = "rustdesk_mobile_" + std::to_string(getpid()) + "_" + std::to_string(++number);
  std::string sender = g_dbus_connection_get_unique_name(bus) + 1;
  std::replace(sender.begin(), sender.end(), '.', '_');
  const std::string path = "/org/freedesktop/portal/desktop/request/" + sender + "/" + token;
  using Answer = std::function<void(bool)>;
  auto *answer = new Answer(alive_.guard([this](bool allowed) { portalAnswered(allowed); }));
  if (response_) g_dbus_connection_signal_unsubscribe(bus, response_);
  response_ = g_dbus_connection_signal_subscribe(
      bus, "org.freedesktop.portal.Desktop", "org.freedesktop.portal.Request", "Response", path.c_str(), nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
      [](GDBusConnection *, const char *, const char *, const char *, const char *, GVariant *v, gpointer data) {
        guint32 code = 1;
        g_variant_get_child(v, 0, "u", &code);
        post([f = *static_cast<Answer *>(data), code]() mutable { f(code == 0); });
      },
      answer, [](gpointer p) { delete static_cast<Answer *>(p); });
  GVariantBuilder options;
  g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
  g_variant_builder_add(&options, "{sv}", "handle_token", g_variant_new_string(token.c_str()));
  g_dbus_connection_call(
      bus, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Camera", "AccessCamera", g_variant_new("(a{sv})", &options),
      G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, -1, nullptr,
      [](GObject *source, GAsyncResult *r, gpointer data) {
        auto *f = static_cast<Answer *>(data);
        GVariant *v = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), r, nullptr);
        if (v) {
          g_variant_unref(v);
        } else {
          (*f)(false);
        }
        delete f;
      },
      new Answer(*answer));
  g_object_unref(bus);
}

void Scanner::portalAnswered(bool allowed) {
  if (done_) return;
  GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
  if (bus && response_) g_dbus_connection_signal_unsubscribe(bus, response_);
  response_ = 0;
  if (allowed && bus) {
    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
    GUnixFDList *fds = nullptr;
    GVariant *v = g_dbus_connection_call_with_unix_fd_list_sync(bus, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Camera",
                                                                "OpenPipeWireRemote", g_variant_new("(a{sv})", &options), G_VARIANT_TYPE("(h)"), G_DBUS_CALL_FLAGS_NONE, 3000,
                                                                nullptr, &fds, nullptr, nullptr);
    if (v) {
      gint32 index = 0;
      g_variant_get(v, "(h)", &index);
      const int fd = g_unix_fd_list_get(fds, index, nullptr);
      if (fd >= 0) ways_.push_back({"pipewiresrc name=pipewire", fd});
      g_variant_unref(v);
    }
    if (fds) g_object_unref(fds);
  }
  if (bus) g_object_unref(bus);
  if (has("v4l2src"))
    for (int i = 0; i < 10; ++i) {
      const std::string device = "/dev/video" + std::to_string(i);
      if (g_access(device.c_str(), R_OK | W_OK) == 0) ways_.push_back({"v4l2src device=" + device, -1});
    }
  next();
}

void Scanner::flip() {
  front_ = !front_;
  start();
}

void Scanner::setLight(bool on) {
  if (light_ == on) return;
  light_ = on;
  for (const std::string &file : lights_)
    if (const int fd = ::open(file.c_str(), O_WRONLY | O_CLOEXEC); fd >= 0) {
      if (write(fd, on ? "1" : "0", 1) < 0) g_warning("the light of the camera: %s", g_strerror(errno));
      ::close(fd);
    }
  if (!done_) view_.changed();
}

std::string Scanner::read(const std::string &file) {
  if (!ready()) return "";
  char *uri = g_filename_to_uri(file.c_str(), nullptr, nullptr);
  if (!uri) return "";
  std::string text;
  // Large first, for a code that is far away; then smaller, as what is a
  // photo of a screen is seen better without its dots.
  for (const int most : {2000, 900, 450}) {
    GstElement *p = gst_parse_launch(("uridecodebin name=in ! videoconvert ! videoscale ! video/x-raw,format=RGBA,width=[1," + std::to_string(most) + "],height=[1," + std::to_string(most) +
                                      "],pixel-aspect-ratio=1/1 ! appsink name=out sync=false").c_str(), nullptr);
    if (!p) break;
    GstElement *in = gst_bin_get_by_name(GST_BIN(p), "in"), *out = gst_bin_get_by_name(GST_BIN(p), "out");
    g_object_set(in, "uri", uri, nullptr);
    gst_element_set_state(p, GST_STATE_PLAYING);
    GstSample *sample = gst_app_sink_try_pull_sample(GST_APP_SINK(out), 10 * GST_SECOND);
    if (sample) {
      withPixels(sample, [&](const uint8_t *px, int stride, int w, int h) { text = decode(px, stride, w, h); });
      gst_sample_unref(sample);
    }
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(in), gst_object_unref(out), gst_object_unref(p);
    if (!sample || !text.empty()) break;
  }
  g_free(uri);
  return text;
}

void Scanner::pickImage() {
  ui().pickFiles(false, alive_.guard([this](const std::vector<std::string> &files) {
    if (files.empty()) return;
    inThread([file = files[0], done = std::function<void(std::string)>(alive_.guard([this](const std::string &text) {
      if (text.empty()) return ui().toast(tr("No QR code found"));
      found(text);
    }))] { post([done, text = read(file)] { done(text); }); });
  }));
}

void Scanner::found(const std::string &text) {
  if (done_) return;
  if (!app().scanned(text)) return ui().toast(tr("Invalid QR code"));
  done_ = true;
  close();
  view_.finished();
}
}  // namespace core
