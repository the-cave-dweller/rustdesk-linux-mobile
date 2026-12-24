// Transfer of files: the folders of both sides and the jobs between them.
#pragma once
#include <deque>
#include <set>
#include <string>
#include <vector>

#include "Model.h"

namespace core {
class Session;

struct FileEntry {
  std::string name, path;
  long long size = 0, modified = 0;
  bool folder = false, drive = false, link = false;
  std::string about() const;  // its date and its size
};

class Files {
 public:
  enum Sort { Name, Modified, Size, Type };
  struct Side {
    bool local = true, windows = false;
    std::string path, home;
    std::vector<FileEntry> entries;
    bool hidden = false, loading = false;
    std::string error;
    std::vector<std::string> history;
    Sort sort = Name;
    bool descending = false;
  };
  struct Job {
    enum Type { Send, Receive, Remove } type = Send;
    enum State { Waiting, Running, Done, Failed } state = Waiting;
    int id = 0;
    std::string name, error;
    int files = 0, file = 0;
    long long size = 0, done = 0;
    double speed = 0;
    std::vector<std::string> left;  // Remove: the files of a folder
    std::string folder;             // Remove: the folder itself
  };

  explicit Files(Session &session);
  void ready();
  void close();
  bool onEvent(const std::string &name, const json &e);

  Side local, remote;
  std::vector<Job> jobs;
  Signal changed;

  Side &side(bool is_local) { return is_local ? local : remote; }
  void open(bool is_local, const std::string &path, bool remember = true);
  void refresh(bool is_local);
  void up(bool is_local);
  /// False when there is nowhere to go back to.
  bool back(bool is_local);
  void setHidden(bool is_local, bool on);
  void setSort(bool is_local, Sort sort);
  /// The parts of the path, each with where it leads.
  std::vector<std::pair<std::string, std::string>> crumbs(bool is_local) const;

  /// Sends things of one side to the folder open on the other.
  void send(bool from_local, const std::vector<FileEntry> &what);
  /// Sends files chosen in the system to the folder open on the other side.
  void sendPaths(const std::vector<std::string> &paths);
  void askRemove(bool is_local, const std::vector<FileEntry> &what);
  void askFolder(bool is_local);
  void askRename(bool is_local, const FileEntry &what);
  void cancel(int job);
  void clearJobs();

  static std::string sizeText(double bytes);
  static std::string timeText(long long seconds);
  static std::string join(const std::string &folder, const std::string &name, bool windows);
  static std::string parent(const std::string &path, bool windows);
  /// A name that is only a name: one from the other side ends up in a path here.
  static bool goodName(const std::string &name, bool windows);

 private:
  void show(Side &s, const json &folder);
  void sortEntries(Side &s);
  Job *job(int id);
  int newJob(Job::Type type, const std::string &name, long long size);
  void removeNext(Job &j, bool is_local);
  void askOverwrite();
  bool isLocalJob(int id) const { return local_removals_.count(id) > 0; }

  Session &session_;
  std::set<int> local_removals_;
  std::deque<json> conflicts_;
  bool asking_ = false, over_ = false, opened_ = false;
  std::string wanted_;  // the remote folder asked for
  Alive alive_;
};
}  // namespace core
