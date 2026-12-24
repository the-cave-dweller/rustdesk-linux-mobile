// What the core asks the interface to show, as data: dialogs, menus, rows of
// settings. Both interfaces draw the same descriptions, so a screen is written
// once.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "Backend.h"

namespace core {

struct Choice {
  std::string value, label;
  bool enabled = true;
  std::string colour = "";  // "#rrggbb", for Chips and Colours
};

/// A piece of a dialog, top to bottom.
struct Item {
  enum Kind {
    Text,       // label; `quiet` for a small one
    Entry,      // a text field; value
    Check,      // a check box; value "Y" or ""
    Radio,      // one of `choices`; value
    Slider,     // value between from and to
    Separator,  //
    Code,       // a QR code of `value`
    Link,       // a row that runs `run`
    Tiles,      // small squares in a line, one of `choices`
    Chips,      // any of `choices`; value has the ones that are on, one in each line
    Colours,    // one of the colours of `choices`; value
    Keys,       // waits for a combination of a keyboard: `typed` reads it
  } kind = Text;
  std::string key, label, value;
  std::vector<Choice> choices;
  bool enabled = true;
  bool secret = false;     // Entry: a password
  bool digits = false;     // Entry: numbers only
  bool multiline = false;  // Entry
  bool quiet = false;      // Text
  std::string hint;        // Entry
  double from = 0, to = 1, step = 1;
  std::string unit;         // Slider
  std::string only_when;    // "key=value": shown only while that other item has that value
  std::function<void()> run;  // Link
  std::string icon;           // Link: the name of one, or a whole SVG
  bool short_ = false;        // Link: in one line, however long
  /// Keys: gets the code of the key (evdev plus 8) and what is held with it.
  /// Gives the value, and how it is shown.
  struct Held {
    bool ctrl = false, alt = false, shift = false, alt_graph = false;
  };
  std::function<Choice(int code, Held held)> typed;

  static Item words(std::string label, bool quiet = false);
  static Item entry(std::string key, std::string label, std::string value = "", std::string hint = "");
  static Item password(std::string key, std::string label);
  static Item check(std::string key, std::string label, bool on, bool enabled = true);
  static Item radio(std::string key, std::string value, std::vector<Choice> choices);
  static Item separator();
};

struct Button {
  enum Style { Plain, Suggested, Destructive } style = Plain;
  std::string id, label;
};

struct Dialog {
  std::string tag;    // a dialog takes the place of the one with its tag
  std::string icon;   // "", error, warning, info, question, password, wait
  std::string title, text;
  std::vector<Item> items;
  std::vector<Button> buttons;
  std::string submit;     // the button of the Enter key
  std::string cancel;     // the button that closing the dialog counts as; "" when it just closes
  std::string counting;   // the button that is pressed by itself after `seconds`
  int seconds = 0;
  bool locked = false;    // cannot be closed with a tap outside
  bool wait_buttons = false;  // the counting button cannot be pressed before its time is up

  /// Kept while the dialog is on the screen: what its functions work with.
  std::shared_ptr<void> owner;

  /// Something was changed by the person: options that act at once.
  std::function<void(const std::string &key, const std::string &value)> changed;
  /// A button was pressed. `values` has the items by key. Empty closes the
  /// dialog; "…" leaves it open and busy until dialogBusy() or closeDialog();
  /// anything else stays open and shows that text as the error.
  std::function<std::string(const std::string &button, const json &values)> answer;
};
inline const char *kBusy = "…";

struct MenuItem {
  std::string label, icon;
  std::function<void()> run;
  bool enabled = true;
  bool separator = false;
  bool checkable = false, checked = false;
  bool destructive = false;
  std::string id = "";  // the keyboard shortcut that does the same
};
using Menu = std::vector<MenuItem>;

struct Row {
  enum Kind { Switch, Action, Info } kind = Action;
  std::string icon, title, subtitle, value;
  bool on = false, enabled = true;
  bool arrow = false;    // leads to another page
  bool warning = false;  // with a warning sign
  std::function<void(bool)> toggled;
  std::function<void()> run;   // Action and Info: tapped
  std::function<void()> edit;  // Switch: a pencil beside it
};

struct Section {
  std::string title;
  std::vector<Row> rows;
};

class Session;

/// The interface, as the core sees it.
class Ui {
 public:
  virtual ~Ui() = default;
  virtual void showDialog(const Dialog &d) = 0;
  virtual void closeDialog(const std::string &tag) = 0;
  /// Ends the wait of a dialog that answered kBusy; `error` may be empty.
  virtual void dialogBusy(const std::string &tag, bool busy, const std::string &error) = 0;
  /// Puts more items at the end of a dialog, if it is still there.
  virtual void addItems(const std::string &tag, const std::vector<Item> &items) = 0;
  virtual void toast(const std::string &text) = 0;
  virtual void copy(const std::string &text) = 0;
  virtual void paste(std::function<void(const std::string &)> done) = 0;
  virtual void openLink(const std::string &address) = 0;
  virtual void openSession(std::shared_ptr<Session> session) = 0;
  virtual void openSettings(const std::string &page) = 0;
  /// The page that looks for a QR code with the camera.
  virtual void openScanner() = 0;
  virtual void pickFiles(bool folders, std::function<void(const std::vector<std::string> &)> done) = 0;
  /// Light, dark or as the system: "light", "dark", "".
  virtual void applyTheme(const std::string &theme) = 0;
  /// Every text has to be asked for again.
  virtual void languageChanged() = 0;
  virtual void bringForward() = 0;
  virtual void keepAwake(bool on) = 0;
};
Ui &ui();
void setUi(Ui *ui);

/// Something others follow: a list of functions called on change.
class Signal {
 public:
  int connect(std::function<void()> f) {
    listeners_.push_back({++last_, std::move(f)});
    return last_;
  }
  void disconnect(int number);
  void operator()() const;

 private:
  std::vector<std::pair<int, std::function<void()>>> listeners_;
  int last_ = 0;
};

// Dialogs used everywhere.
void inform(const std::string &title, const std::string &text, const std::string &icon = "info");
void confirm(const std::string &title, const std::string &text, std::function<void()> yes, bool destructive = false,
             std::function<void()> no = {});
void prompt(const std::string &title, const std::string &label, const std::string &value,
            std::function<std::string(const std::string &)> done, const std::string &text = "");
void choose(const std::string &title, const std::string &value, const std::vector<Choice> &choices,
            std::function<void(const std::string &)> done);
}  // namespace core
