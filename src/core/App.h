// What there is one of: the lists, the settings, the sessions.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "Account.h"
#include "AddressBook.h"
#include "Peers.h"
#include "Session.h"
#include "Settings.h"
#include "Sharing.h"

namespace core {
class App {
 public:
  /// `manager`: this process was started by the service only to show who
  /// connects.
  App(Ui &ui, bool manager);
  static const char *version();

  const bool manager;
  Account account;
  Peers peers;
  AddressBooks books;
  Sharing sharing;
  Settings settings;

  /// Opens a connection, from an id written by a person too.
  void connect(Target target);
  void connect(const std::string &id, Kind kind = Kind::Desktop);
  std::string lastId() const;
  std::vector<std::shared_ptr<Session>> sessions;
  void forget(Session *session);

  /// A rustdesk:// address, or the arguments of the command line.
  bool openLink(const std::string &address);
  /// The text of a QR code: a server, or an address like the ones above.
  /// False when it is none of ours.
  bool scanned(const std::string &text);
  void openArguments(const std::vector<std::string> &arguments);

  /// The window may go away without cutting anyone off.
  bool idle() const { return sessions.empty() && !sharing.busy(); }
  void quit();
};
App &app();
}  // namespace core
