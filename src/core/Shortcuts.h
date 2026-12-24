// The keyboard shortcuts of a session: which there are, the combination of
// each, and the dialog that changes it. They are kept where every RustDesk
// keeps them, and the core is who recognizes them while the person types.
#pragma once
#include <string>
#include <vector>

#include "Model.h"

namespace core::shortcuts {
struct Action {
  const char *id, *label;  // the label, for tr()
};
struct Group {
  const char *title, *subtitle;  // the subtitle may be null
  std::vector<Action> actions;
};
/// The ones that a phone has.
const std::vector<Group> &groups();

bool enabled();
void enable(bool on);
/// Everything goes to the other side, without forgetting the shortcuts.
bool passThrough();
void setPassThrough(bool on);
void reset();
/// "Ctrl+Alt+Shift+Del"; empty when the action has none.
std::string shown(const std::string &id);
void edit(const Action &action, std::function<void()> done);
/// The rows of the page of settings.
std::vector<Section> page(std::function<void()> changed);
}  // namespace core::shortcuts
