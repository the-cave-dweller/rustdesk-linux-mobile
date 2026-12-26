// A connection to another device: what comes from it, what is sent to it, and
// the dialogs and menus around it.
#pragma once
#include <glib.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Canvas.h"
#include "Chat.h"
#include "Gestures.h"
#include "Model.h"
#include "VirtualMouse.h"


namespace core {
class Files;
class Terminal;

enum class Kind { Desktop, Files, Camera, Terminal };

struct Target {
  std::string id;
  Kind kind = Kind::Desktop;
  std::string password;
  bool shared = false;  // the password is the one that an address book shares
  bool relay = false;
  bool ask = false;    // ask the other side to accept instead of sending a password
  bool admin = false;  // a terminal of the administrator
};

struct Display {
  double x = 0, y = 0;
  int width = 0, height = 0;    // of the picture
  int original_width = 0, original_height = 0;
  double scale = 1;             // pixels of the picture in a unit of the desktop
  bool cursor_embedded = false;
};

struct Peer {
  bool known = false;  // the connection was accepted
  std::string version, user, host, platform;
  bool sas = false, privacy_mode = false;
  int current = 0;
  std::vector<Display> displays;
  std::vector<std::pair<int, int>> resolutions;
  json additions = json::object();
  bool android() const { return platform == "Android"; }
  bool windows() const { return platform == "Windows"; }
  bool linux_() const { return platform == "Linux"; }
  bool mac() const { return platform == "Mac OS"; }
  bool wayland() const { return linux_() && isTrue(additions, "is_wayland"); }
};

struct Shape {  // of the pointer
  int width = 0, height = 0, hot_x = 0, hot_y = 0;
  std::vector<uint8_t> rgba;
};

struct Quality {
  std::string speed, fps, delay, bitrate, codec, chroma;
};

/// What the page of a session does for it.
class SessionView {
 public:
  virtual ~SessionView() = default;
  /// A picture arrived. Retain a reference for as long as the renderer reads the pixels.
  virtual void frame(GBytes *rgba, int width, int height) = 0;
  virtual bool nativeFrame(std::shared_ptr<const void>, int, int) { return false; }
  /// The place of the picture or the pointer changed.
  virtual void canvasChanged() = 0;
  /// The shape of the pointer changed.
  virtual void pointerChanged() = 0;
  /// Buttons, permissions, the state of the call…
  virtual void changed() = 0;
  /// The session is over: the page goes away.
  virtual void closed() = 0;
  /// Shows or hides the text chat.
  virtual void toggleChat() {}
};

class Session : public std::enable_shared_from_this<Session>, private Gestures::Target, private VirtualMouse::Target {
 public:
  explicit Session(const core::Target &target);
  ~Session() override;
  void start();
  void setView(SessionView *view) { view_ = view; }
  /// Ends it without asking.
  void close();
  /// Asks first, as the X of the toolbar.
  void askClose();
  bool over() const { return over_; }

  const core::Target &target() const { return target_; }
  const std::string &id() const { return target_.id; }
  const std::string &uuid() const { return uuid_; }
  const Peer &peer() const { return peer_; }
  /// The name shown for the other side.
  std::string title() const;
  void refreshPicture() { askLater({}, "session_refresh", peer_.current); }
  bool waitingForPicture() const { return waiting_; }

  // What may be done.
  bool allowed(const std::string &permission) const;
  bool mayControl() const { return allowed("keyboard") && !view_only_ && target_.kind == Kind::Desktop; }
  bool viewOnly() const { return view_only_; }
  bool pointerHidden() const;
  bool recording() const { return recording_; }
  std::string security() const;

  // Touch, mouse and keys.
  Canvas canvas;
  Gestures gestures;
  /// The mouse and the joystick over the picture, for who wants them.
  VirtualMouse mouse;
  /// A finger on the page: it goes to one or to the other.
  void fingerDown(long id, Point p);
  void fingerMoved(long id, Point p);
  void fingerUp(long id);
  void fingersGone();
  /// The other side understands steps of the mouse.
  bool relativeMouse() const;
  bool touchMode() const { return gestures.touch_mode; }
  void setTouchMode(bool on);
  const Shape *shape() const;
  void hover(Point p);
  void button(const std::string &name, bool down);  // left right wheel back forward
  void wheel(int x, int y);
  /// A key by its name in the core (VK_RETURN) or as one character.
  void key(const std::string &name);
  void type(const std::string &text);
  /// A key of a real keyboard, by its code in evdev plus 8.
  void physicalKey(int code, bool down, bool caps_lock, bool num_lock);
  void focus(bool in);
  bool ctrl = false, alt = false, shift = false, command = false;
  void combine(const std::string &name);  // with Ctrl, or Cmd on a Mac
  /// Asks before typing on Wayland, where the text goes through the clipboard.
  void beforeTyping(std::function<void()> go);

  // Menus and dialogs of the toolbar.
  Menu actions();
  Menu chatMenu();
  void showDisplayOptions();
  /// Does what a keyboard shortcut is for, when it can be done now.
  void shortcut(const std::string &id);
  /// Lines of speed, frames and codec, for a corner of the picture.
  std::string qualityText() const;

  Chat chat;
  void say(const std::string &text);
  enum class Voice { None, Waiting, Incoming, On } voice = Voice::None;

  std::shared_ptr<Files> files;
  std::shared_ptr<Terminal> terminal;

  // For Files and Terminal.
  template <class... A> json ask(const char *function, A &&...a) { return core::call(function, uuid_, std::forward<A>(a)...); }
  template <class... A> void askLater(std::function<void(json)> done, const char *function, A &&...a) {
    core::later(std::move(done), function, uuid_, std::forward<A>(a)...);
  }

 private:
  bool moveTo(Point p) override;
  void press(Gestures::Button b, bool down) override;
  void push(double dx, double dy) override;
  void drag(double dx, double dy) override;
  void pan(double dx, double dy) override;
  void zoom(double factor, Point focus) override;
  void wheel(int steps) override;
  // Of the virtual mouse, besides the ones above.
  bool wanted() override;
  bool touching() override { return touchMode(); }
  void press(const char *name, bool down) override { button(name, down); }
  void pushRelative(int dx, int dy) override;
  Canvas &canvasOf() override { return canvas; }

  void onEvent(const json &e);
  void onFrame(size_t display);
  void onPeer(const json &e);
  void onDisplay(const json &e);
  void onMessage(const json &e);
  void message(const std::string &type, const std::string &title, const std::string &text, const std::string &link, bool retry);
  void enterPassword(bool os_account, bool password);
  void enter2fa();
  void waitDialog(const std::string &title, const std::string &text);
  void reconnect(bool relay);
  void showDisplay();
  void applyViewStyle();
  void sendMouse(json m);
  bool toggled(const std::string &option);
  void toggle(const std::string &option);
  std::string option(const std::string &name);
  void osPassword(bool edit);
  void elevation();
  std::vector<Item> displayItems();
  void setDisplayOption(const std::string &key, const std::string &value);
  void showDisplay(int which);
  bool virtualDisplays() const;
  void askVirtualDisplays();
  void togglePrivacy(const std::string &way);
  void resolutionMenu();
  void privacyMenu();
  void customQuality();
  void notify();
  void present(Dialog d);
  Menu held(Menu m);

  core::Target target_;
  std::string uuid_;
  SessionView *view_ = nullptr;
  bool over_ = false, started_ = false;
  Peer peer_;
  std::map<std::string, bool> permissions_;
  bool waiting_ = true;
  bool view_only_ = false, recording_ = false, shows_quality_ = false, blocked_input_ = false;
  bool elevation_offered_ = false;
  bool transport_ready_ = false;
  bool secure_ = false, direct_ = false;
  std::string stream_, fingerprint_, privacy_;
  Quality quality_;
  std::map<std::string, Shape> shapes_;
  std::string shape_id_;
  bool typing_allowed_ = false;
  int retry_seconds_ = 1;
};
}  // namespace core
