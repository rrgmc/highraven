#pragma once

#include <QString>
#include <QWebEnginePage>

class QWebEngineNewWindowRequest;
class QWebEnginePermission;

namespace highraven
{

// A page in a tab or a window of ours, after the WebPage of Mirante Pages. What it opens beside
// itself goes to the browser, except a sign-in window, which must share its web folder
// (PageDialog). Of what a page can ask for, the user is asked about the clipboard, and the rest is
// refused.
class WebPage : public QWebEnginePage
{
    Q_OBJECT

public:
    explicit WebPage(QWebEngineProfile *profile, QObject *parent = nullptr);

signals:
    // The page cannot be shown, and why.
    void failed(const QString &reason);

private:
    void openBeside(QWebEngineNewWindowRequest &request);
    void decide(QWebEnginePermission permission);
    QWidget *window() const;
};

// The host of a page as its user has to see it, to know whose it is. Not with the letters of
// another alphabet, some of which look like Latin ones: "xn--..." in their place.
QString shownHost(const QUrl &url);

} // namespace highraven
