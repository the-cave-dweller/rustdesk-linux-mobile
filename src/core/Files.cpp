#include "Files.h"

#include <glib.h>
#include <sys/stat.h>

#include <algorithm>

#include "Session.h"

namespace core {
namespace {
std::string str(const json &v) { return v.is_string() ? v.get<std::string>() : std::string(); }
long long big(const json &o, const char *key) {
  auto found = o.find(key);
  if (found == o.end()) return 0;
  if (found->is_number()) return static_cast<long long>(found->get<double>());
  return found->is_string() ? static_cast<long long>(g_ascii_strtod(found->get_ref<const std::string &>().c_str(), nullptr)) : 0;
}
}  // namespace

std::string FileEntry::about() const {
  return drive ? "" : Files::timeText(modified) + (folder ? "" : "   " + Files::sizeText(double(size)));
}

Files::Files(Session &session) : session_(session) { remote.local = false; }

std::string Files::join(const std::string &folder, const std::string &name, bool windows) {
  if (folder.empty()) return name;
  // The top of Windows is a list of drives, which are paths by themselves.
  if (windows && folder == "/") return name.back() == '\\' ? name : name + "\\";
  const char last = folder.back();
  return last == '/' || (windows && last == '\\') ? folder + name : folder + (windows ? '\\' : '/') + name;
}

std::string Files::parent(const std::string &path, bool windows) {
  std::string p = path;
  const char *separators = windows ? "\\/" : "/";
  while (p.size() > 1 && std::string(separators).find(p.back()) != std::string::npos) p.pop_back();
  if (windows && p.size() == 2 && p[1] == ':') return "/";
  const size_t at = p.find_last_of(separators);
  if (at == std::string::npos) return windows ? "/" : p;
  if (at == 0) return "/";
  p.resize(at);
  if (windows && p.size() == 2 && p[1] == ':') p += '\\';
  return p;
}

bool Files::goodName(const std::string &name, bool windows) {
  if (name.empty() || name == "." || name == "..") return false;
  return name.find_first_of(windows ? std::string("<>:\"/\\|?*") : std::string("/")) == std::string::npos;
}

std::string Files::sizeText(double bytes) {
  static const char *units[] = {"B", "KB", "MB", "GB", "TB"};
  int u = 0;
  while (bytes >= 1024 && u < 4) bytes /= 1024, ++u;
  char text[32];
  g_snprintf(text, sizeof text, u == 0 || bytes >= 100 ? "%.0f %s" : "%.1f %s", bytes, units[u]);
  return text;
}

std::string Files::timeText(long long seconds) {
  if (seconds <= 0) return "";
  GDateTime *t = g_date_time_new_from_unix_local(seconds);
  if (!t) return "";
  char *s = g_date_time_format(t, "%x %H:%M");
  std::string text = s ? s : "";
  g_free(s);
  g_date_time_unref(t);
  return text;
}

void Files::ready() {
  if (!opened_) {
    local.home = str(call("main_get_home_dir"));
    local.hidden = !str(session_.ask("session_get_peer_option", "local_show_hidden")).empty();
    remote.hidden = !str(session_.ask("session_get_peer_option", "remote_show_hidden")).empty();
    remote.windows = session_.peer().windows();
    std::string saved = str(session_.ask("session_get_peer_option", "local_dir"));
    struct stat st;
    if (saved.empty() || stat(saved.c_str(), &st) != 0) saved = local.home;
    open(true, saved, false);
    // The other side sends its home by itself when the session opens.
    saved = str(session_.ask("session_get_peer_option", "remote_dir"));
    if (!saved.empty()) open(false, saved, false);
    remote.loading = true;
    opened_ = true;
  } else {
    refresh(false);
  }
  changed();
}

void Files::close() {
  if (over_) return;
  over_ = true;
  if (!opened_) return;
  session_.ask("session_peer_option", "local_dir", local.path);
  session_.ask("session_peer_option", "remote_dir", remote.path);
  session_.ask("session_peer_option", "local_show_hidden", local.hidden ? "Y" : "");
  session_.ask("session_peer_option", "remote_show_hidden", remote.hidden ? "Y" : "");
}

Files::Job *Files::job(int id) {
  for (Job &j : jobs)
    if (j.id == id) return &j;
  return nullptr;
}

int Files::newJob(Job::Type type, const std::string &name, long long size) {
  Job j;
  j.type = type;
  j.name = name;
  j.size = size;
  j.id = std::atoi(str(call("main_get_common_sync", "transfer-job-id")).c_str());
  jobs.push_back(j);
  return j.id;
}

// Folders --------------------------------------------------------------------

void Files::open(bool is_local, const std::string &path, bool remember) {
  Side &s = side(is_local);
  std::string p = path;
  if (s.windows && p.size() > 1 && p[0] == '/') p = p.substr(1);  // "/C:" is "C:\"
  if (s.windows && p.size() == 2 && p[1] == ':') p += '\\';
  if (remember && !s.path.empty() && s.path != p) s.history.push_back(s.path);
  s.loading = true;
  s.error.clear();
  if (is_local) {
    session_.askLater(alive_.guard([this, p](const json &answer) {
      const json folder = parse(str(answer));
      local.loading = false;
      if (folder.is_object() && folder.contains("entries")) {
        show(local, folder);
      } else {
        local.path = p;
        local.entries.clear();
        local.error = tr("Failed");
        changed();
      }
    }), "session_read_local_dir_sync", p, s.hidden);
  } else {
    wanted_ = p;
    session_.askLater({}, "session_read_remote_dir", p, s.hidden);
  }
  changed();
}

void Files::show(Side &s, const json &folder) {
  s.path = text(folder, "path");
  s.loading = false;
  s.error.clear();
  s.entries.clear();
  for (const auto &e : folder.value("entries", json::array())) {
    FileEntry f;
    f.name = text(e, "name");
    const int type = number(e, "entry_type");  // 0 folder, 2 link to one, 3 drive, 4 file, 5 link
    f.folder = type < 3 || type == 3;
    f.drive = type == 3;
    f.link = type == 2 || type == 5;
    f.size = big(e, "size");
    f.modified = big(e, "modified_time");
    f.path = join(s.path, f.name, s.windows);
    s.entries.push_back(std::move(f));
  }
  sortEntries(s);
  changed();
}

void Files::sortEntries(Side &s) {
  auto lower = [](const std::string &t) {
    char *k = g_utf8_casefold(t.c_str(), -1);
    std::string r = k;
    g_free(k);
    return r;
  };
  auto extension = [&](const FileEntry &f) {
    const size_t at = f.name.rfind('.');
    return f.folder || at == std::string::npos ? std::string() : lower(f.name.substr(at));
  };
  std::stable_sort(s.entries.begin(), s.entries.end(), [&](const FileEntry &a, const FileEntry &b) {
    if (a.folder != b.folder) return a.folder;
    int order = 0;
    if (s.sort == Modified) order = a.modified < b.modified ? -1 : a.modified > b.modified;
    if (s.sort == Size) order = a.size < b.size ? -1 : a.size > b.size;
    if (s.sort == Type) order = extension(a).compare(extension(b));
    if (order == 0) order = lower(a.name).compare(lower(b.name));
    return s.descending ? order > 0 : order < 0;
  });
}

void Files::setSort(bool is_local, Sort sort) {
  Side &s = side(is_local);
  s.descending = s.sort == sort && !s.descending;
  s.sort = sort;
  sortEntries(s);
  changed();
}

void Files::refresh(bool is_local) { open(is_local, side(is_local).path, false); }

void Files::up(bool is_local) {
  const Side &s = side(is_local);
  const std::string to = parent(s.path, s.windows);
  if (to != s.path) open(is_local, to);
}

bool Files::back(bool is_local) {
  Side &s = side(is_local);
  while (!s.history.empty()) {
    const std::string to = s.history.back();
    s.history.pop_back();
    if (to == s.path) continue;
    open(is_local, to, false);
    return true;
  }
  return false;
}

void Files::setHidden(bool is_local, bool on) {
  side(is_local).hidden = on;
  refresh(is_local);
}

std::vector<std::pair<std::string, std::string>> Files::crumbs(bool is_local) const {
  const Side &s = is_local ? local : remote;
  std::vector<std::pair<std::string, std::string>> parts;
  std::string p = s.path;
  for (int i = 0; i < 64 && !p.empty() && p != "/"; ++i) {
    std::string name = p;
    while (name.size() > 1 && (name.back() == '/' || (s.windows && name.back() == '\\'))) name.pop_back();
    const size_t at = name.find_last_of(s.windows ? "\\/" : "/");
    if (at != std::string::npos) name = name.substr(at + 1);
    parts.insert(parts.begin(), {name, p});
    const std::string next = parent(p, s.windows);
    if (next == p) break;
    p = next;
  }
  return parts;
}

// Jobs -----------------------------------------------------------------------

void Files::send(bool from_local, const std::vector<FileEntry> &what) {
  const Side &from = side(from_local), &to = side(!from_local);
  if (to.path.empty()) return;
  for (const FileEntry &f : what) {
    if (f.drive) continue;
    const int id = newJob(from_local ? Job::Send : Job::Receive, f.name, f.size);
    if (!goodName(f.name, to.windows)) {
      job(id)->state = Job::Failed;
      job(id)->error = tr("Invalid file name");
      continue;
    }
    session_.askLater({}, "session_send_files", id, f.path, join(to.path, f.name, to.windows), 0, to.hidden, !from_local, f.folder);
    if (!f.folder || !from_local) continue;
    // A job carries files; the folders with nothing in them are made apart.
    session_.askLater(alive_.guard([this, root = from.path, base = to.path](const json &answer) {
      const json folders = parse(str(answer));
      if (!folders.is_array()) return;
      for (const auto &e : folders) {
        std::string path = text(e, "path");
        if (path.rfind(root, 0) != 0) continue;
        path = path.substr(root.size());
        std::string made = base;
        for (size_t at = 0; at < path.size();) {
          const size_t end = std::min(path.find('/', at), path.size());
          if (end > at) made = join(made, path.substr(at, end - at), remote.windows);
          at = end + 1;
        }
        session_.askLater({}, "session_create_dir", std::atoi(str(call("main_get_common_sync", "transfer-job-id")).c_str()), made, true);
      }
    }), "session_read_local_empty_dirs_recursive_sync", f.path, to.hidden);
  }
  changed();
}

void Files::sendPaths(const std::vector<std::string> &paths) {
  std::vector<FileEntry> list;
  for (const std::string &p : paths) {
    struct stat st;
    if (stat(p.c_str(), &st) != 0) continue;
    FileEntry f;
    char *name = g_path_get_basename(p.c_str());
    f.name = name;
    g_free(name);
    f.path = p;
    f.folder = S_ISDIR(st.st_mode);
    f.size = f.folder ? 0 : st.st_size;
    list.push_back(f);
  }
  if (!list.empty()) send(true, list);
}

void Files::askRemove(bool is_local, const std::vector<FileEntry> &what) {
  if (what.empty()) return;
  std::string names;
  for (size_t i = 0; i < what.size() && i < 6; ++i) names += (i ? "\n" : "") + what[i].name;
  if (what.size() > 6) names += "\n… +" + std::to_string(what.size() - 6);
  const bool folder = std::any_of(what.begin(), what.end(), [](const FileEntry &f) { return f.folder; });
  confirm(tr(folder ? "Are you sure you want to delete the file of this directory?" : "Are you sure you want to delete this file?"),
          names, alive_.guard([this, is_local, what] {
            for (const FileEntry &f : what) {
              if (f.drive) continue;
              const int id = newJob(Job::Remove, f.name, f.size);
              if (is_local) local_removals_.insert(id);
              if (f.folder && !f.link) {
                job(id)->folder = f.path;
                // The answer is a "file_dir" with the number of the job.
                session_.askLater({}, "session_read_dir_to_remove_recursive", id, f.path, !is_local, true);
              } else {
                job(id)->left = {f.path};
                job(id)->files = 1;
                removeNext(*job(id), is_local);
              }
            }
            changed();
          }), true);
}

void Files::removeNext(Job &j, bool is_local) {
  j.state = Job::Running;
  if (j.file < int(j.left.size())) {
    session_.askLater({}, "session_remove_file", j.id, j.left[j.file], j.file, !is_local);
    return;
  }
  if (!j.folder.empty()) session_.askLater({}, "session_remove_all_empty_dirs", j.id, j.folder, !is_local);
  j.state = Job::Done;
  j.left.clear();
  // The folder goes on a thread of the core; look when it had the time to.
  g_timeout_add_full(G_PRIORITY_DEFAULT, 300, [](gpointer f) -> gboolean {
    (*static_cast<std::function<void()> *>(f))();
    return G_SOURCE_REMOVE;
  }, new std::function<void()>(alive_.guard([this, is_local] { refresh(is_local); })), [](gpointer f) { delete static_cast<std::function<void()> *>(f); });
}

void Files::askFolder(bool is_local) {
  prompt(tr("Create Folder"), tr("Please enter the folder name"), "", [this, is_local, keep = session_.shared_from_this()](const std::string &name) -> std::string {
    const Side &s = side(is_local);
    if (!goodName(name, s.windows)) return tr("Invalid folder name");
    const int id = std::atoi(str(call("main_get_common_sync", "transfer-job-id")).c_str());
    session_.askLater(alive_.guard([this, is_local](const json &) { refresh(is_local); }), "session_create_dir", id, join(s.path, name, s.windows), !is_local);
    return "";
  });
}

void Files::askRename(bool is_local, const FileEntry &what) {
  prompt(tr("Rename"), tr("Name"), what.name, [this, is_local, what, keep = session_.shared_from_this()](const std::string &name) -> std::string {
    const Side &s = side(is_local);
    if (name == what.name) return "";
    if (!goodName(name, s.windows)) return tr(what.folder ? "Invalid folder name" : "Invalid file name");
    for (const FileEntry &e : s.entries)
      if (e.name == name) return tr("Already exists");
    const int id = std::atoi(str(call("main_get_common_sync", "transfer-job-id")).c_str());
    session_.askLater(alive_.guard([this, is_local](const json &) { refresh(is_local); }), "session_rename_file", id, what.path, name, !is_local);
    return "";
  });
}

void Files::cancel(int id) {
  session_.askLater({}, "session_cancel_job", id);
  jobs.erase(std::remove_if(jobs.begin(), jobs.end(), [id](const Job &j) { return j.id == id; }), jobs.end());
  changed();
}

void Files::clearJobs() {
  jobs.erase(std::remove_if(jobs.begin(), jobs.end(), [](const Job &j) { return j.state == Job::Done || j.state == Job::Failed; }), jobs.end());
  changed();
}

void Files::askOverwrite() {
  if (asking_ || conflicts_.empty()) return;
  const json e = conflicts_.front();
  conflicts_.pop_front();
  const int id = number(e, "id");
  const Job *j = job(id);
  if (!j || j->state == Job::Failed) return askOverwrite();
  asking_ = true;
  Dialog d;
  d.tag = session_.uuid() + "-overwrite";
  d.icon = "warning";
  d.title = tr("Overwrite");
  d.text = tr("This file exists, skip or overwrite this file?") + "\n\n" + text(e, "read_path");
  if (isTrue(e, "is_identical")) d.text += "\n\n" + tr("identical_file_tip");
  d.items = {Item::check("all", tr("Do this for all conflicts"), false)};
  d.buttons = {{Button::Plain, "cancel", tr("Cancel")}, {Button::Plain, "skip", tr("Skip")}, {Button::Destructive, "ok", tr("Overwrite")}};
  d.submit = "ok", d.cancel = "cancel";
  d.locked = true;
  d.owner = session_.shared_from_this();
  d.answer = [this, id, e](const std::string &button, const json &v) -> std::string {
    asking_ = false;
    if (button == "cancel") {
      cancel(id);
    } else {
      session_.askLater({}, "session_set_confirm_override_file", id, number(e, "file_num"), button == "ok", isTrue(v, "all"),
                        isTrue(e, "is_upload"));
    }
    post(alive_.guard([this] { askOverwrite(); }));
    return "";
  };
  ui().showDialog(d);
}

bool Files::onEvent(const std::string &name, const json &e) {
  if (name == "file_dir") {
    const json folder = parse(text(e, "value"));
    if (!folder.is_object()) return true;
    const int id = number(folder, "id");
    if (id > 0) {
      Job *j = job(id);
      if (!j) return true;
      const bool windows = isLocalJob(id) ? local.windows : remote.windows;
      const json entries = folder.value("entries", json::array());
      if (j->type == Job::Remove) {
        for (const auto &f : entries) j->left.push_back(join(j->folder, text(f, "name"), windows));
        j->files = int(j->left.size());
        removeNext(*j, isLocalJob(id));
      } else {
        j->files = int(entries.size());
        j->size = 0;
        for (const auto &f : entries) j->size += big(f, "size");
      }
      changed();
      return true;
    }
    const std::string path = text(folder, "path");
    if (remote.home.empty()) remote.home = path;
    // An answer that is late for a folder that was left already.
    if (!wanted_.empty() && path != wanted_ && !remote.path.empty()) return true;
    show(remote, folder);
  } else if (name == "job_progress") {
    if (Job *j = job(number(e, "id"))) {
      j->state = Job::Running;
      j->file = number(e, "file_num");
      j->speed = g_ascii_strtod(text(e, "speed").c_str(), nullptr);
      j->done = big(e, "finished_size");
      changed();
    }
  } else if (name == "job_done") {
    const int id = number(e, "id");
    Job *j = job(id);
    if (!j) {
      refresh(false);
      return true;
    }
    if (j->type == Job::Remove) {
      if (j->state == Job::Running) j->file = number(e, "file_num") + 1, removeNext(*j, isLocalJob(id));
    } else if (j->state != Job::Failed) {
      j->state = Job::Done;
      j->done = j->size;
      refresh(j->type == Job::Receive);
    }
    changed();
  } else if (name == "job_error") {
    const std::string error = text(e, "err");
    Job *j = job(number(e, "id"));
    if (!j) {
      // Without a job it is about reading a folder.
      remote.loading = false;
      remote.error = tr(error);
    } else if (error == "skipped") {
      j->state = Job::Done;
      j->done = j->size;
    } else {
      j->state = Job::Failed;
      j->error = tr(error);
      if (j->type == Job::Remove) refresh(isLocalJob(j->id));
    }
    changed();
  } else if (name == "override_file_confirm") {
    conflicts_.push_back(e);
    askOverwrite();
  } else if (name == "update_folder_files") {
    const json info = parse(text(e, "info"));
    if (Job *j = job(number(info, "id"))) {
      j->files = number(info, "num_entries");
      j->size = big(info, "total_size");
      changed();
    }
  } else if (name == "load_last_job") {
    // As on Android: only a transfer cut by a lost connection goes on by itself.
    const json last = parse(text(e, "value"));
    if (!isTrue(last, "auto_start") || number(last, "id") <= 0) return true;
    const int id = number(last, "id");
    const bool receiving = isTrue(last, "is_remote");
    const std::string from = text(last, "remote"), to = text(last, "to");
    if (!job(id)) {
      Job j;
      j.type = receiving ? Job::Receive : Job::Send;
      j.id = id;
      j.name = receiving ? from : to;
      jobs.push_back(j);
    }
    session_.ask("session_add_job", id, receiving ? from : to, receiving ? to : from, number(last, "file_num"),
                 isTrue(last, "show_hidden"), receiving);
    session_.askLater({}, "session_resume_job", id, receiving);
    changed();
  } else {
    return false;
  }
  return true;
}
}  // namespace core
