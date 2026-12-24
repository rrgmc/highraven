#pragma once

#include <QMainWindow>
#include <QUrl>

class QAction;
class QLabel;
class QStackedWidget;
class QWebEngineProfile;
class QWebEngineView;

namespace highraven
{

class WebPage;

// The window with the web page of one session.
class SessionPage : public QMainWindow
{
    Q_OBJECT

public:
    // `title` is the window's until the page has one of its own. `account` is the name of the one that
    // the session belongs to, to sign in with; it can be empty.
    SessionPage(QWebEngineProfile *profile, const QUrl &address, const QString &title,
                const QString &account, const QList<QAction *> &appActions,
                QWidget *parent = nullptr);
    ~SessionPage() override;

    WebPage *page() const { return m_page; }

private:
    void makeToolBar(const QString &account);
    void showTitle();
    void showFailure(const QString &reason);
    void reload();

    const QUrl m_address; // the session's
    const QString m_title;
    QStackedWidget *m_stack = nullptr;
    QWebEngineView *m_view = nullptr;
    QWidget *m_message = nullptr; // in place of a page that cannot be shown
    WebPage *m_page = nullptr;
    QLabel *m_host = nullptr;
};

} // namespace highraven
