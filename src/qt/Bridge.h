// The core as QML sees it: `app`. It is also the interface as the core sees it.
#pragma once
#include <QObject>
#include <QQuickWindow>
#include <QVariant>
#include <memory>

#include "App.h"

class SessionBridge;

class Bridge : public QObject, public core::Ui {
  Q_OBJECT
  Q_PROPERTY(bool manager READ manager CONSTANT)
  Q_PROPERTY(bool connects READ connects CONSTANT)
  Q_PROPERTY(bool shares READ shares CONSTANT)
  Q_PROPERTY(bool dark READ dark NOTIFY themeChanged)
  Q_PROPERTY(QVariantMap peers READ peers NOTIFY peersChanged)
  Q_PROPERTY(QVariantMap sharing READ sharing NOTIFY sharingChanged)
  Q_PROPERTY(QVariantList clients READ clients NOTIFY sharingChanged)
  Q_PROPERTY(QVariantList permissions READ permissions NOTIFY sharingChanged)
 public:
  explicit Bridge(bool manager);
  ~Bridge() override;
  void setWindow(QQuickWindow *window) { window_ = window; }
  QQuickWindow *window() const { return window_; }
  core::App &core() { return *app_; }

  bool manager() const { return manager_; }
  bool connects() const { return connects_; }
  bool shares() const { return shares_; }
  bool dark() const;

  Q_INVOKABLE QString t(const QString &text) { return QString::fromStdString(core::tr(text.toStdString())); }
  Q_INVOKABLE QString formatId(const QString &id);
  Q_INVOKABLE QString plainId(const QString &id);

  // Connection.
  QVariantMap peers();
  Q_INVOKABLE QVariantList tabs();
  Q_INVOKABLE void showTab(int tab);
  Q_INVOKABLE void search(const QString &text);
  Q_INVOKABLE void connectTo(const QString &id);
  Q_INVOKABLE void openDevice(const QString &id);
  Q_INVOKABLE QString lastId();
  Q_INVOKABLE QVariantList suggestions(const QString &text);
  Q_INVOKABLE void toggleTag(const QString &tag) { core::post([this, t = tag.toStdString()] { app_->books.toggle(t); }); }
  Q_INVOKABLE void login() { app_->account.askLogin(); }
  Q_INVOKABLE bool hasServer() { return core::Settings::hasServer(); }
  Q_INVOKABLE void seen(const QString &tab);  // the tab of the main screen in sight

  // Sharing.
  QVariantMap sharing();
  QVariantList clients();
  QVariantList permissions();
  Q_INVOKABLE void toggleService() { app_->sharing.askToggleService(); }
  Q_INVOKABLE void newPassword() { app_->sharing.newPassword(); }
  Q_INVOKABLE void setPermission(const QString &key, bool on);
  Q_INVOKABLE void client(int id, const QString &what);  // accept refuse disconnect answer hangUp
  Q_INVOKABLE void copyText(const QString &text);

  // Chat. `session` 0 is one of the clients; else the page of a session says it.
  Q_INVOKABLE QVariantList messages(int client);
  Q_INVOKABLE void say(int client, const QString &text);
  Q_INVOKABLE void readChat(int client);

  // Settings.
  Q_INVOKABLE QVariantList settings(const QString &page);
  Q_INVOKABLE QString settingsTitle(const QString &page) { return QString::fromStdString(core::Settings::title(page.toStdString())); }
  Q_INVOKABLE void row(const QString &page, int section, int row, const QString &what, bool on = false);

  // Menus: the items of one, and the choice.
  Q_INVOKABLE QVariantMap menu(const QString &what, const QString &argument = {});
  QVariantMap keepMenu(const core::Menu &menu);
  Q_INVOKABLE void pick(int menu, int item);

  // Dialogs.
  Q_INVOKABLE void answer(const QString &tag, int serial, const QString &button, const QVariantMap &values);
  /// Closed without a button.
  Q_INVOKABLE void dismissed(const QString &tag, int serial, const QVariantMap &values);
  Q_INVOKABLE void dialogValue(const QString &tag, int serial, const QString &key, const QString &value);
  Q_INVOKABLE void dialogRun(const QString &tag, int serial, int item);
  /// A key pressed on an item that waits for a combination: its value and label.
  Q_INVOKABLE QVariantMap dialogTyped(const QString &tag, int serial, int item, int code, int key, int modifiers);

  Q_INVOKABLE void closeWindow();

  // Asked by the core.
  void showDialog(const core::Dialog &d) override;
  void closeDialog(const std::string &tag) override;
  void dialogBusy(const std::string &tag, bool busy, const std::string &error) override;
  void addItems(const std::string &tag, const std::vector<core::Item> &items) override;
  void toast(const std::string &text) override;
  void copy(const std::string &text) override;
  void paste(std::function<void(const std::string &)> done) override;
  void openLink(const std::string &address) override;
  void openSession(std::shared_ptr<core::Session> session) override;
  void openSettings(const std::string &page) override;
  Q_INVOKABLE void openScanner() override { Q_EMIT pageAsked("ScanPage", {}); }
  void pickFiles(bool folders, std::function<void(const std::vector<std::string> &)> done) override;
  Q_INVOKABLE void filesPicked(const QList<QUrl> &files);
  void applyTheme(const std::string &theme) override;
  void languageChanged() override;
  void bringForward() override;
  void keepAwake(bool on) override;

 Q_SIGNALS:
  void themeChanged();
  void peersChanged();
  void sharingChanged();
  void chatChanged();
  void settingsChanged();
  void newLanguage();
  void dialogShown(const QVariantMap &dialog);
  void dialogClosed(const QString &tag);
  void dialogState(const QString &tag, bool busy, const QString &error);
  void dialogGrown(const QString &tag, const QVariantList &items);
  void toasted(const QString &text);
  void pageAsked(const QString &file, const QVariantMap &properties);
  void filesAsked(bool folders);

 private:
  struct Open {
    core::Dialog what;
    int serial;
  };
  bool manager_, connects_ = true, shares_ = true;
  std::unique_ptr<core::App> app_;
  QQuickWindow *window_ = nullptr;
  std::string theme_;
  std::map<std::string, Open> dialogs_;
  std::map<int, core::Menu> menus_;
  int last_ = 0;
  std::map<std::string, std::vector<core::Section>> settings_;
  std::vector<core::Device> shown_;
  std::map<int, std::weak_ptr<core::Chat>> followed_;
  std::function<void(const std::vector<std::string> &)> picked_;
  unsigned awake_ = 0;
};
