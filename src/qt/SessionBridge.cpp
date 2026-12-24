#include "SessionBridge.h"

#include "Bridge.h"
#include "RemoteScreen.h"
#include "Values.h"

QVariantList messageValues(const core::Chat &chat);  // Bridge.cpp

// The rows of a folder ----------------------------------------------------------

QHash<int, QByteArray> FileRows::roleNames() const {
  return {{Qt::UserRole, "name"}, {Qt::UserRole + 1, "about"}, {Qt::UserRole + 2, "pic"}, {Qt::UserRole + 3, "folder"}, {Qt::UserRole + 4, "drive"}, {Qt::UserRole + 5, "chosen"}};
}

QVariant FileRows::data(const QModelIndex &i, int role) const {
  if (!i.isValid() || i.row() >= int(rows_.size())) return {};
  const Line &l = rows_[size_t(i.row())];
  switch (role - Qt::UserRole) {
    case 0: return l.name;
    case 1: return l.about;
    case 2: return l.icon;
    case 3: return l.folder;
    case 4: return l.drive;
    case 5: return l.selected;
  }
  return {};
}

void FileRows::refresh() {
  std::vector<Line> now;
  for (const auto &e : page_.here().entries)
    now.push_back({e.path, q(e.name), q(e.about()), e.drive ? "drive" : e.folder ? "folder_filled" : "file", e.folder, e.drive, page_.selected(e)});
  if (now == rows_) return;
  const bool same = now.size() == rows_.size() && std::equal(now.begin(), now.end(), rows_.begin(), [](auto &a, auto &b) { return a.path == b.path; });
  if (same) {  // the place in the list is kept
    rows_ = std::move(now);
    Q_EMIT dataChanged(index(0), index(int(rows_.size()) - 1));
    return;
  }
  beginResetModel();
  rows_ = std::move(now);
  endResetModel();
}

// The session ----------------------------------------------------------------------

SessionBridge::SessionBridge(Bridge &app, std::shared_ptr<core::Session> session) : app_(app), session_(std::move(session)) {
  session_->setView(this);
  chat_listener_ = session_->chat.changed.connect([this] { Q_EMIT chatChanged(), Q_EMIT changedState(); });
  // What it needs is made when it starts; its page is not there yet.
  session_->start();
  if (session_->files) {
    files_ = std::make_unique<core::FilesPage>(session_->files);
    rows_ = std::make_unique<FileRows>(*files_);
    files_listener_ = files_->changed.connect([this] { rows_->refresh(), Q_EMIT filesChanged(); });
  }
  if (session_->terminal) terminal_listener_ = session_->terminal->changed.connect([this] { Q_EMIT shellsChanged(); });
}

SessionBridge::~SessionBridge() {
  session_->chat.changed.disconnect(chat_listener_);
  if (files_) files_->changed.disconnect(files_listener_);
  if (session_->terminal) session_->terminal->changed.disconnect(terminal_listener_);
  session_->setView(nullptr);
}

void SessionBridge::release() {
  session_->setView(nullptr);
  screen_ = nullptr;
  deleteLater();
}

QString SessionBridge::title() const { return q(session_->title()); }

QVariantMap SessionBridge::state() {
  const core::Peer &p = session_->peer();
  return {{"known", p.known}, {"controls", session_->mayControl()}, {"touch", session_->touchMode()}, {"waiting", session_->waitingForPicture()},
          {"android", p.android()}, {"mac", p.mac()}, {"pc", p.windows() || p.linux_()},
          {"ctrl", session_->ctrl}, {"alt", session_->alt}, {"shift", session_->shift}, {"command", session_->command},
          {"calling", session_->voice != core::Session::Voice::None}, {"unread", session_->chat.unread}, {"quality", q(session_->qualityText())}};
}

QVariantList SessionBridge::moreKeys() { return keys(core::moreKeys(session_->peer().mac(), session_->peer().windows() || session_->peer().linux_())); }
QVariantList SessionBridge::functionKeys() { return keys(core::functionKeys()); }
QVariantList SessionBridge::terminalKeys() { return keys(core::terminalKeys()); }

QVariantMap SessionBridge::mouse() {
  auto &m = session_->mouse;
  return {{"on", m.on()}, {"stick", m.stick()}, {"size", m.size()}, {"least", m.kLeast}, {"most", m.kMost}, {"relative", m.relative}, {"canRelative", session_->relativeMouse()}};
}

void SessionBridge::setMouse(const QString &option, double value) {
  auto &m = session_->mouse;
  if (option == "on") m.setOn(value != 0);
  if (option == "stick") m.setStick(value != 0);
  if (option == "size") m.setSize(value);
  if (option == "relative") m.relative = value != 0;
  if (!m.on() || !m.stick()) m.relative = false;
  if (option != "size") Q_EMIT changedState();
}

void SessionBridge::setTouchMode(bool on) {
  session_->setTouchMode(on);
  Q_EMIT changedState();
}

void SessionBridge::modifier(const QString &name) {
  bool &m = name == "ctrl" ? session_->ctrl : name == "alt" ? session_->alt : name == "shift" ? session_->shift : session_->command;
  m = !m;
  Q_EMIT changedState();
}

void SessionBridge::key(const QString &name, bool combined) {
  if (combined) {
    session_->combine(s(name));
  } else {
    session_->key(s(name));
  }
}

QVariantMap SessionBridge::menu(const QString &what, int argument) {
  if (what == "actions") return app_.keepMenu(session_->actions());
  if (what == "chat") return app_.keepMenu(session_->chatMenu());
  if (what == "files") return app_.keepMenu(files_->menu());
  if (what == "sort") return app_.keepMenu(files_->sortMenu());
  if (what == "file") return app_.keepMenu(files_->entryMenu(size_t(argument)));
  if (what == "shells") {
    const auto t = session_->terminal;
    // The menu may still be open when the session is over.
    auto held = [s = session_](std::function<void()> f) {
      return [s, f = std::move(f)] {
        if (!s->over()) f();
      };
    };
    return app_.keepMenu({{core::tr("New tab"), "add", held([t] { t->open(); })},
                          {core::tr("Paste"), "paste", held([t] { core::ui().paste([t](const std::string &x) { t->paste(x); }); })},
                          {core::tr("Copy"), "copy", [t] {
                            if (auto *x = t->screen()) core::ui().copy(x->allText()), core::ui().toast(core::tr("Copied"));
                          }},
                          {core::tr("Close"), "close", held([t] { t->closeCurrent(); })}});
  }
  return {};
}

void SessionBridge::beforeTyping() {
  session_->beforeTyping([this] { Q_EMIT canType(); });
}

void SessionBridge::keepView(bool on) { on ? session_->canvas.keep() : session_->canvas.restore(); }

QVariantList SessionBridge::messages() { return messageValues(session_->chat); }
void SessionBridge::readChat() {
  if (!session_->chat.unread) return;
  session_->chat.unread = 0;
  Q_EMIT changedState();
}

QObject *SessionBridge::rows() { return rows_.get(); }

QVariantMap SessionBridge::files() {
  if (!files_) return {};
  const auto &side = files_->here();
  QVariantList crumbs, actions;
  for (const auto &[name, path] : files_->files().crumbs(files_->local())) crumbs.append(QVariantMap{{"name", q(name)}, {"path", q(path)}});
  const core::FilesPage::Sheet x = files_->sheet();
  for (const auto &a : x.actions) actions.append(QVariantMap{{"icon", q(a.icon)}, {"label", q(a.label)}, {"enabled", a.enabled}});
  return {{"local", files_->local()}, {"loading", side.loading}, {"status", side.entries.empty() || !side.error.empty() ? q(files_->status()) : QString()},
          {"crumbs", crumbs}, {"selecting", files_->selecting()}, {"choosing", files_->choosing()},
          {"sheet", QVariantMap{{"icon", q(x.icon)}, {"title", q(x.title)}, {"text", q(x.text)}, {"part", x.part}, {"waiting", x.waiting}, {"failed", x.failed}, {"actions", actions}}}};
}

void SessionBridge::go(const QString &where) {
  if (where == "back") files_->back();
  if (where == "home") files_->home();
  if (where == "up") files_->up();
}

void SessionBridge::sheetAction(int n) {
  const auto actions = files_->sheet().actions;
  if (n < int(actions.size()) && actions[size_t(n)].enabled) core::post(actions[size_t(n)].run);
}

QVariantMap SessionBridge::shells() {
  const auto &t = session_->terminal;
  if (!t) return {};
  QVariantList all;
  for (const auto &x : t->screens) all.append(q(core::tr("Terminal") + " " + std::to_string(x->id)));
  auto *x = t->screen();
  return {{"tabs", all}, {"current", t->current}, {"ctrl", t->ctrl}, {"alt", t->alt}, {"opened", x && x->opened},
          {"title", x && !x->title.empty() ? q(x->title) : q(core::tr("Terminal"))}};
}

void SessionBridge::terminalKey(const QString &key, bool writes) {
  auto &t = *session_->terminal;
  if (key == "Ctrl" || key == "Alt") {
    bool &m = key == "Ctrl" ? t.ctrl : t.alt;
    m = !m;
    t.changed();
  } else {
    writes ? t.type(s(key)) : t.key(s(key));
  }
}

void SessionBridge::frame(const uint8_t *rgba, int width, int height) {
  if (screen_) screen_->setPicture(rgba, width, height);
}
void SessionBridge::canvasChanged() {
  if (screen_) screen_->update();
}
void SessionBridge::pointerChanged() {
  if (screen_) screen_->pointerChanged();
}
void SessionBridge::closed() {
  if (over_) return;
  over_ = true;
  Q_EMIT ended();
}
