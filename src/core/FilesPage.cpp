#include "FilesPage.h"

#include <algorithm>

namespace core {
FilesPage::FilesPage(std::shared_ptr<Files> files) : files_(std::move(files)) {
  listener_ = files_->changed.connect([this] { changed(); });
}
FilesPage::~FilesPage() { files_->changed.disconnect(listener_); }

void FilesPage::show(bool local) {
  if (local_ == local) return;
  local_ = local;
  changed();
}

void FilesPage::back() {
  if (!files_->back(local_)) up();
}
void FilesPage::home() { open(here().home); }
void FilesPage::up() { files_->up(local_); }
void FilesPage::open(const std::string &path) { files_->open(local_, path); }

void FilesPage::tapped(size_t n) {
  if (n >= here().entries.size()) return;
  const FileEntry e = here().entries[n];
  if (selecting()) {
    select(n, !selected(e));
  } else if (e.folder || e.drive) {
    open(e.path);
  }
}

std::string FilesPage::status() {
  const Files::Side &s = here();
  if (!s.error.empty()) return s.error;
  if (s.loading) return tr("Waiting") + "…";
  return s.entries.empty() ? tr("Empty Directory") : "";
}

bool FilesPage::selected(const FileEntry &e) const {
  return selecting() && std::any_of(selected_.begin(), selected_.end(), [&](auto &o) { return o.path == e.path; });
}

void FilesPage::select(size_t n, bool on) {
  if (!selecting() || n >= here().entries.size()) return;
  const FileEntry &e = here().entries[n];
  auto found = std::find_if(selected_.begin(), selected_.end(), [&](auto &o) { return o.path == e.path; });
  if (on == (found != selected_.end())) return;
  if (on) {
    selected_.push_back(e);
  } else {
    selected_.erase(found);
  }
  changed();
}

void FilesPage::leaveSelection() {
  selecting_ = false;
  selected_.clear();
  changed();
}

Menu FilesPage::menu() {
  const bool top = here().path == "/" && here().windows;
  Menu m;
  m.push_back({tr("Refresh File"), "refresh", alive_.guard([this] { files_->refresh(local_); })});
  if (!local_)
    m.push_back({tr("Upload files"), "upload", [f = files_] {
      ui().pickFiles(false, [f](const std::vector<std::string> &paths) { f->sendPaths(paths); });
    }, !top});
  m.push_back({tr("Multi Select"), "check", alive_.guard([this] {
    selecting_ = true, from_local_ = local_, selected_.clear();
    changed();
  }), !top});
  m.push_back({tr("Create Folder"), "add_folder", alive_.guard([this] { files_->askFolder(local_); }), !top});
  m.push_back({tr("Show Hidden Files"), "", alive_.guard([this] { files_->setHidden(local_, !here().hidden); })});
  m.back().checkable = true, m.back().checked = here().hidden;
  return m;
}

Menu FilesPage::entryMenu(size_t n) {
  Menu m;
  if (n >= here().entries.size()) return m;
  const FileEntry e = here().entries[n];
  if (e.drive) return m;
  m.push_back({tr(local_ ? "Send" : "Receive"), local_ ? "upload" : "download", [f = files_, l = local_, e] { f->send(l, {e}); }});
  m.push_back({tr("Multi Select"), "check", alive_.guard([this, e] {
    selecting_ = true, from_local_ = local_, selected_ = {e};
    changed();
  })});
  m.push_back({tr("Rename"), "edit", [f = files_, l = local_, e] { f->askRename(l, e); }});
  m.push_back({tr("Delete"), "delete", [f = files_, l = local_, e] { f->askRemove(l, {e}); }});
  m.back().destructive = true;
  return m;
}

Menu FilesPage::sortMenu() {
  Menu m;
  for (auto [s, name] : {std::pair{Files::Name, tr("Name")}, {Files::Modified, tr("Modified")}, {Files::Size, tr("Size")}}) {
    const bool now = here().sort == s;
    m.push_back({name + (!now ? "" : here().descending ? "  ↓" : "  ↑"), "", [f = files_, l = local_, s = s] { f->setSort(l, s); }});
    m.back().checkable = true, m.back().checked = now;
  }
  return m;
}

FilesPage::Sheet FilesPage::sheet() {
  Sheet s;
  if (selecting_) {
    s.text = std::to_string(selected_.size()) + " " + tr("items") + " [" + tr(from_local_ ? "Local" : "Remote") + "]";
    const Action other{"right", tr(local_ ? "Remote" : "Local"), alive_.guard([this] { show(!local_); })};
    if (selected_.empty() || from_local_ == local_) {
      s.title = tr("Selected"), s.icon = "select";
      s.actions = {other, {"delete", tr("Delete"), alive_.guard([this] {
        const auto what = selected_;
        leaveSelection();
        files_->askRemove(local_, what);
      }), !selected_.empty()}};
    } else {
      s.title = tr("Paste here?"), s.icon = "paste";
      s.actions = {other, {"paste", tr("Paste"), alive_.guard([this] {
        const auto what = selected_;
        const bool from = from_local_;
        leaveSelection();
        files_->send(from, what);
      })}};
    }
    s.actions.push_back({"close", tr("Cancel"), alive_.guard([this] { leaveSelection(); })});
    return s;
  }
  const auto &jobs = files_->jobs;
  if (jobs.empty()) return s;
  auto find = [&](Files::Job::State state) { return std::find_if(jobs.begin(), jobs.end(), [=](auto &j) { return j.state == state; }); };
  auto now = find(Files::Job::Running);
  if (now == jobs.end()) now = find(Files::Job::Waiting);
  if (now == jobs.end()) {
    now = std::prev(jobs.end());
    s.failed = now->state == Files::Job::Failed;
    s.title = tr(s.failed ? "Failed" : "Successful"), s.icon = s.failed ? "error" : "check";
    s.text = now->name + (s.failed && !now->error.empty() ? "\n" + tr(now->error) : "");
    s.actions = {{"close", tr("Close"), [f = files_] { f->clearJobs(); }}};
    return s;
  }
  const auto waiting = std::count_if(jobs.begin(), jobs.end(), [](auto &j) { return j.state == Files::Job::Waiting; });
  s.waiting = true;
  s.title = tr(now->type == Files::Job::Send ? "Send" : now->type == Files::Job::Receive ? "Receive" : "Delete");
  if (waiting > 0) s.title += "  (+" + std::to_string(waiting) + ")";
  s.text = now->name;
  if (now->size > 0) s.part = std::clamp(double(now->done) / double(now->size), 0.0, 1.0);
  if (now->type != Files::Job::Remove)
    s.text += "\n" + Files::sizeText(double(now->done)) + " / " + Files::sizeText(double(now->size)) + "   " + Files::sizeText(now->speed) + "/s";
  s.actions = {{"close", tr("Cancel"), [f = files_, id = now->id] { f->cancel(id); }}};
  return s;
}
}  // namespace core
