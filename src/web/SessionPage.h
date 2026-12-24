#pragma once

#include <QIcon>
#include <QPointer>
#include <QUrl>
#include <QWidget>

class QAction;
class QLabel;
class QStackedWidget;
class QWebEngineProfile;
class QWebEngineView;

namespace highraven
{

class WebPage;

// The web page of one session, with a row of buttons over it. Its title and icon, for a tab, are
// those of its window. It starts empty, and can let its page go, to show it again later.
class SessionPage : public QWidget
{
    Q_OBJECT

public:
    // `title` and `icon` are there until the page has its own. `account` is the name of the one
    // that the session belongs to, to sign in with; it can be empty.
    SessionPage(QWebEngineProfile *profile, const QUrl &address, const QString &title,
                const QIcon &icon, const QString &account, QWidget *parent = nullptr);
    ~SessionPage() override;

    // Loads the page where it was, or the session's address at first. Nothing when it is there.
    void load();
    // Ends the page, which frees its memory. What was typed there is lost.
    void unload();
    bool isLoaded() const { return m_view; }

    WebPage *page() const { return m_page; } // null while it is not loaded

private:
    QWidget *makeRow(const QString &account);
    void showTitle();
    void showFailure(const QString &reason);
    void reload();
    // Where it is, or was.
    QUrl shownAddress() const;

    QWebEngineProfile *const m_profile;
    QUrl m_address;
    QStackedWidget *m_stack = nullptr;
    QWebEngineView *m_view = nullptr;
    QPointer<QWidget> m_message; // in place of a page that cannot be shown
    WebPage *m_page = nullptr;
    QAction *m_back = nullptr;
    QAction *m_reload = nullptr;
    QLabel *m_host = nullptr;
};

} // namespace highraven
