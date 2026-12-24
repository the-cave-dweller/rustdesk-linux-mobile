// A session as its page sees it: `session`.
#pragma once
#include <QAbstractListModel>
#include <QImage>
#include <QObject>
#include <QVariant>
#include <memory>

#include "FilesPage.h"
#include "Session.h"
#include "Terminal.h"

class Bridge;
class RemoteScreen;

/// The rows of a folder.
class FileRows : public QAbstractListModel {
  Q_OBJECT
 public:
  explicit FileRows(core::FilesPage &page) : page_(page) {}
  int rowCount(const QModelIndex & = {}) const override { return int(rows_.size()); }
  QVariant data(const QModelIndex &i, int role) const override;
  QHash<int, QByteArray> roleNames() const override;
  void refresh();

 private:
  struct Line {
    std::string path;
    QString name, about, icon;
    bool folder, drive, selected;
    bool operator==(const Line &o) const { return path == o.path && about == o.about && selected == o.selected; }
  };
  core::FilesPage &page_;
  std::vector<Line> rows_;
};

class SessionBridge : public QObject, public core::SessionView {
  Q_OBJECT
  Q_PROPERTY(QString title READ title NOTIFY changedState)
  Q_PROPERTY(QVariantMap state READ state NOTIFY changedState)
  Q_PROPERTY(QVariantList moreKeys READ moreKeys NOTIFY changedState)
  Q_PROPERTY(QVariantList functionKeys READ functionKeys CONSTANT)
  Q_PROPERTY(QVariantList terminalKeys READ terminalKeys CONSTANT)
  Q_PROPERTY(QObject *rows READ rows CONSTANT)
  Q_PROPERTY(QVariantMap files READ files NOTIFY filesChanged)
  Q_PROPERTY(QVariantMap shells READ shells NOTIFY shellsChanged)
 public:
  SessionBridge(Bridge &app, std::shared_ptr<core::Session> session);
  ~SessionBridge() override;
  core::Session &core() { return *session_; }
  Bridge &app() { return app_; }
  bool over() const { return over_; }
  void setScreen(RemoteScreen *screen) { screen_ = screen; }

  QString title() const;
  QVariantMap state();
  QVariantList moreKeys();
  QVariantList functionKeys();
  QVariantList terminalKeys();

  Q_INVOKABLE void askClose() { session_->askClose(); }
  Q_INVOKABLE void displayOptions() { session_->showDisplayOptions(); }
  Q_INVOKABLE void setTouchMode(bool on);
  /// The virtual mouse: on, stick, size and relative.
  Q_PROPERTY(QVariantMap mouse READ mouse NOTIFY changedState)
  QVariantMap mouse();
  Q_INVOKABLE void setMouse(const QString &option, double value);
  Q_INVOKABLE void modifier(const QString &name);
  Q_INVOKABLE void key(const QString &name, bool combined);
  Q_INVOKABLE QVariantMap menu(const QString &what, int argument = 0);
  /// Asks what has to be asked before writing, and then says canType.
  Q_INVOKABLE void beforeTyping();
  Q_INVOKABLE void keepView(bool on);

  Q_INVOKABLE QVariantList messages();
  Q_INVOKABLE void say(const QString &text) { session_->say(text.toStdString()); }
  Q_INVOKABLE void readChat();

  // Files.
  QObject *rows();
  QVariantMap files();
  Q_INVOKABLE void showSide(bool local) { files_->show(local); }
  Q_INVOKABLE void go(const QString &where);  // back home up
  Q_INVOKABLE void openPath(const QString &path) { files_->open(path.toStdString()); }
  Q_INVOKABLE void tapped(int row) { files_->tapped(size_t(row)); }
  Q_INVOKABLE void sheetAction(int n);

  // Terminals.
  QVariantMap shells();
  Q_INVOKABLE void selectShell(int n) { session_->terminal->select(n); }
  Q_INVOKABLE void terminalKey(const QString &key, bool writes);
  std::shared_ptr<core::Terminal> terminal() { return session_->terminal; }

  /// The page is gone.
  Q_INVOKABLE void release();

  void frame(const uint8_t *rgba, int width, int height) override;
  void canvasChanged() override;
  void pointerChanged() override;
  void changed() override { Q_EMIT changedState(); }
  void closed() override;
  void toggleChat() override { Q_EMIT chatAsked(); }

 Q_SIGNALS:
  void changedState();
  void chatChanged();
  void chatAsked();
  void filesChanged();
  void shellsChanged();
  void canType();
  void ended();

 private:
  Bridge &app_;
  std::shared_ptr<core::Session> session_;
  RemoteScreen *screen_ = nullptr;
  std::unique_ptr<core::FilesPage> files_;
  std::unique_ptr<FileRows> rows_;
  int chat_listener_ = 0, files_listener_ = 0, terminal_listener_ = 0;
  bool over_ = false;
};
