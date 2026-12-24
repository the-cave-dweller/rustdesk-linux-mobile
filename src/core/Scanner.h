// The camera of the phone looking for the QR code of a server, and the same in
// a picture that was already taken.
#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "Backend.h"
#include "Timer.h"

typedef struct _GstElement GstElement;
typedef struct _GstMessage GstMessage;

namespace core {
class Scanner {
 public:
  struct View {
    virtual ~View() = default;
    /// What the camera sees. The pixels are only there during the call.
    virtual void picture(const uint8_t *rgba, int width, int height) = 0;
    /// `message` or the buttons are others.
    virtual void changed() = 0;
    /// It is done: the page goes away.
    virtual void finished() = 0;
  };
  explicit Scanner(View &view);
  ~Scanner();
  void start();

  std::string message;  // instead of the picture, while there is none
  bool seeing() const { return seeing_; }
  bool canFlip() const { return cameras_ > 1; }
  void flip();
  bool canLight() const { return !lights_.empty(); }
  bool light() const { return light_; }
  void setLight(bool on);
  void pickImage();

  /// The text of the code in a file; empty when there is none. It takes its
  /// time: not for the main loop.
  static std::string read(const std::string &file);

 private:
  struct Way {  // to a camera
    std::string pipeline;
    int fd = -1;
  };
  void next();
  bool open(const Way &way);
  void askPortal();
  void portalAnswered(bool allowed);
  void close();
  void failed();
  void found(const std::string &text);

  struct Shared;  // with the thread of the pictures
  View &view_;
  std::vector<Way> ways_;
  size_t way_ = 0;
  GstElement *pipeline_ = nullptr;
  unsigned watch_ = 0, response_ = 0;
  std::shared_ptr<Shared> shared_;
  bool seeing_ = false, light_ = false, done_ = false, front_ = false, portal_asked_ = false;
  int cameras_ = 1;
  std::vector<std::string> lights_;
  Timer patience_;
  Alive alive_;
};
}  // namespace core
