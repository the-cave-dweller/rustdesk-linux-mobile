// This device as the one being controlled: its id, its password, who is
// connected. The page "Share screen" of the Android app.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "Chat.h"
#include "Model.h"

namespace core {
struct Client {
  int id = 0;
  bool accepted = false, gone = false;
  bool files = false, camera = false, terminal = false;
  std::string port, name, peer;
  bool in_call = false, call_waiting = false;
  std::shared_ptr<Chat> chat = std::make_shared<Chat>();
  const char *kind() const;  // for tr()
};

struct Permission {
  std::string key, title;
  bool on = false, fixed = false;
};

class Sharing {
 public:
  Sharing();
  std::string id() const { return id_; }
  std::string password() const { return password_; }  // "-" when there is none to give
  /// -1 not ready, 0 connecting, 1 ready.
  int status() const { return status_; }
  bool serviceOn() const { return service_; }
  void askToggleService();
  void newPassword();
  std::vector<Permission> permissions() const;
  void setPermission(const std::string &key, bool on);
  Menu menu();

  std::vector<Client> clients;
  Client *client(int id);
  bool busy() const;  // someone is connected
  /// With only the password allowed there is nothing to accept here.
  bool mayAccept() const;
  void accept(int client, bool yes);
  void disconnect(int client);
  void answerCall(int client, bool yes);
  void endCall(int client);
  void say(int client, const std::string &text);

  /// The page is seen: its state is read twice a second, as upstream does.
  void setVisible(bool on);
  Signal changed;
  /// The process that only answers connections: it leaves with the last one.
  Signal empty;

 private:
  void poll();
  void addClient(const json &c);
  void askAccept(const Client &c);
  void updateAwake();
  void setPermanentPassword(std::function<void()> then = {});
  void changeId();
  std::string id_, password_ = "-";
  int status_ = 0;
  bool service_ = true, visible_ = false;
  std::string length_;
  Timer timer_;
};
}  // namespace core
