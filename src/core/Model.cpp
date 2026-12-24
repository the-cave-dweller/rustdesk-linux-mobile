#include "Model.h"

#include <algorithm>

namespace core {
static Ui *the_ui = nullptr;
Ui &ui() { return *the_ui; }
void setUi(Ui *ui) { the_ui = ui; }

Item Item::words(std::string label, bool quiet) {
  Item i;
  i.label = std::move(label);
  i.quiet = quiet;
  return i;
}
Item Item::entry(std::string key, std::string label, std::string value, std::string hint) {
  Item i;
  i.kind = Entry;
  i.key = std::move(key);
  i.label = std::move(label);
  i.value = std::move(value);
  i.hint = std::move(hint);
  return i;
}
Item Item::password(std::string key, std::string label) {
  Item i = entry(std::move(key), std::move(label));
  i.secret = true;
  return i;
}
Item Item::check(std::string key, std::string label, bool on, bool enabled) {
  Item i;
  i.kind = Check;
  i.key = std::move(key);
  i.label = std::move(label);
  i.value = on ? "Y" : "";
  i.enabled = enabled;
  return i;
}
Item Item::radio(std::string key, std::string value, std::vector<Choice> choices) {
  Item i;
  i.kind = Radio;
  i.key = std::move(key);
  i.value = std::move(value);
  i.choices = std::move(choices);
  return i;
}
Item Item::separator() {
  Item i;
  i.kind = Separator;
  return i;
}

void Signal::disconnect(int number) {
  listeners_.erase(std::remove_if(listeners_.begin(), listeners_.end(), [number](auto &l) { return l.first == number; }),
                   listeners_.end());
}

void Signal::operator()() const {
  const auto now = listeners_;  // one of them may connect or disconnect others
  for (const auto &l : now) {
    const bool there = std::any_of(listeners_.begin(), listeners_.end(), [&](auto &o) { return o.first == l.first; });
    if (there) l.second();
  }
}

void inform(const std::string &title, const std::string &text, const std::string &icon) {
  Dialog d;
  d.tag = "inform";
  d.icon = icon;
  d.title = title;
  d.text = text;
  d.buttons = {{Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  ui().showDialog(d);
}

void confirm(const std::string &title, const std::string &text, std::function<void()> yes, bool destructive,
             std::function<void()> no) {
  Dialog d;
  d.tag = "confirm";
  d.icon = destructive ? "warning" : "question";
  d.title = title;
  d.text = text;
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")},
               {destructive ? Button::Destructive : Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  d.cancel = "cancel";
  d.answer = [yes = std::move(yes), no = std::move(no)](const std::string &button, const json &) -> std::string {
    if (button == "ok") {
      yes();
    } else if (no) {
      no();
    }
    return "";
  };
  ui().showDialog(d);
}

void prompt(const std::string &title, const std::string &label, const std::string &value,
            std::function<std::string(const std::string &)> done, const std::string &text) {
  Dialog d;
  d.tag = "prompt";
  d.title = title;
  d.text = text;
  d.items = {Item::entry("value", label, value)};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Suggested, "ok", tr("OK")}};
  d.submit = "ok";
  d.answer = [done = std::move(done)](const std::string &button, const json &values) -> std::string {
    return button == "ok" ? done(core::text(values, "value")) : "";
  };
  ui().showDialog(d);
}

void choose(const std::string &title, const std::string &value, const std::vector<Choice> &choices,
            std::function<void(const std::string &)> done) {
  Dialog d;
  d.tag = "choose";
  d.title = title;
  d.items = {Item::radio("value", value, choices)};
  d.buttons = {{Button::Plain, "cancel", tr("Close")}};
  d.changed = [done = std::move(done)](const std::string &, const std::string &v) {
    ui().closeDialog("choose");
    done(v);
  };
  ui().showDialog(d);
}
}  // namespace core
