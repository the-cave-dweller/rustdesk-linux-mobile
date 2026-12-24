// The address books of an account: the own one, the ones shared with it, and
// the single one of the servers from before there were several. Reading them,
// and everything that the Android app lets change.
#pragma once
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "Http.h"
#include "Model.h"
#include "Peers.h"
#include "Timer.h"

namespace core {
struct Tag {
  std::string name;
  uint32_t colour = 0;  // 0xffrrggbb, as the server keeps it
};

/// A tag as it is shown: a chip that is turned on and off.
struct Chip {
  std::string name, label, colour;  // "#rrggbb"; empty for the one of no tags
  bool on = false;
  bool menu = false;
};

struct Book {
  std::string guid, name, owner, password;  // the password shared for all of it
  enum Rule { Read = 1, Write = 2, Full = 3 };
  int rule = Read;
  bool personal = false;
  bool legacy = false;
  bool read = false;  // its contents are here
  size_t most = 0;    // devices that it may have; 0 when there is no limit
  std::vector<Device> devices;
  std::vector<Tag> tags;
  std::set<std::string> chosen;  // the tags to show

  bool own() const { return personal || legacy; }
  bool writable() const { return own() || rule >= Write; }
  bool full() const { return most > 0 && devices.size() >= most; }
  std::string title() const;
  const Tag *tag(const std::string &name) const;
  Device *device(const std::string &id);
};

class AddressBooks {
 public:
  AddressBooks();

  /// Reads the books. `whole`: which ones there are too, not only this one.
  void pull(bool whole = true);
  void clear();
  bool loading() const { return loading_; }
  std::string error;

  const std::vector<Book> &all() const { return books_; }
  Book *now();
  void choose(const std::string &name);
  Menu books();

  // The tags of the book in sight.
  std::vector<Chip> chips();
  void toggle(const std::string &tag);
  Menu menu();
  Menu tagMenu(const std::string &tag);
  bool shows(const Device &d);

  /// What the menu of a device of this book has: before and after the line of
  /// what every list has.
  void deviceMenu(Menu &m, const Device &d);
  void removeMenu(Menu &m, const Device &d);
  /// Asks for the book, when there is more than one to put it in.
  void askAdd(const Device &d);
  bool canAdd();
  /// The password to connect with, when the book shares one.
  std::string password(const Device &d);
  /// The other side took this password: the own book remembers it.
  void remember(const std::string &id, const std::string &hash);

 private:
  using Requests = std::vector<http::Request>;
  void arrived(std::vector<Book> books, std::string why, bool expired);
  void publish();
  Book *find(const std::string &name);
  /// Sends changes of a book and reads it again. A legacy one is sent whole.
  void send(const Book &b, Requests requests, const std::string &dialog = "", bool quiet = false);
  void askId();
  void askTags();
  void askEditTags(const Device &d);
  void askNote(const Device &d);
  void askPassword(const Device &d);
  void askRename(const Device &d);
  void askRenameTag(const std::string &tag);
  void askColour(const std::string &tag);
  std::string add(Book &b, json device, const std::string &dialog);
  void sync();
  void store();
  void load();

  std::vector<Book> books_;
  std::string name_;  // of the one in sight
  bool loading_ = false, again_ = false, everything_ = true, asked_ = false;
  Timer sync_;
};
}  // namespace core
