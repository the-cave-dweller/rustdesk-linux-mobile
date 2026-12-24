// The page of settings, as data. Both interfaces show these rows.
#pragma once
#include <string>
#include <vector>

#include "Model.h"

namespace core {
class Settings {
 public:
  /// "" for the main page, "display" for what new sessions start with,
  /// "shortcuts" for the ones of the keyboard.
  std::vector<Section> page(const std::string &name);
  static std::string title(const std::string &name);
  /// The rows have to be asked for again.
  Signal changed;

  /// `shared`: filled in with what another RustDesk exported. False, and
  /// without a dialog, when that is not a server.
  bool askServer(const std::string &shared = "");
  /// Whether the person may choose the server.
  static bool hasServer();
  /// Tells a server that only takes the devices it knows about this one.
  /// `needed`: it was the server who said so.
  void askDeploy(bool needed = false);
  static std::string theme();

 private:
  std::vector<Section> mainPage();
  std::vector<Section> displayPage();
  Row option(const std::string &key, const std::string &title, bool local = false, bool inverted = false);
  void askList(const std::string &key, const std::string &title, const std::string &hint, bool addresses);
  void askProxy();
  void askNumber(const std::string &key, const std::string &title, const std::string &hint);
  void ask2fa();
  void askBot();
  void askTrusted();
  void askLanguage();
};
}  // namespace core
