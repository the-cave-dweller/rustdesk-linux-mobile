// The page of the transfer of files without its drawing: the side in sight,
// what is selected, and what the sheet below says.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "Files.h"

namespace core {
class FilesPage {
 public:
  explicit FilesPage(std::shared_ptr<Files> files);
  ~FilesPage();

  Signal changed;
  Files &files() { return *files_; }
  Files::Side &here() { return files_->side(local_); }
  bool local() const { return local_; }
  void show(bool local);

  // Going around.
  void back();
  void home();
  void up();
  void open(const std::string &path);
  void tapped(size_t entry);
  /// What is said in place of an empty list.
  std::string status();

  // Choosing several.
  bool selecting() const { return selecting_ && from_local_ == local_; }
  bool choosing() const { return selecting_; }
  bool selected(const FileEntry &e) const;
  void select(size_t entry, bool on);

  Menu menu();
  Menu entryMenu(size_t entry);
  Menu sortMenu();

  struct Action {
    std::string icon, label;
    std::function<void()> run;
    bool enabled = true;
  };
  /// Things chosen to be sent, or the job under way. Nothing without a title.
  struct Sheet {
    std::string icon, title, text;
    double part = -1;  // of the job, 0 to 1
    bool waiting = false, failed = false;
    std::vector<Action> actions;
  };
  Sheet sheet();

 private:
  void leaveSelection();
  std::shared_ptr<Files> files_;
  int listener_ = 0;
  bool local_ = true, selecting_ = false, from_local_ = true;
  std::vector<FileEntry> selected_;
  Alive alive_;
};
}  // namespace core
