#pragma once

#include <shared/update_check.h>

#include <QList>
#include <QString>
#include <QUrl>
#include <QWidget>

#include <functional>

class QPushButton;
class QTextBrowser;

namespace highraven
{

// What changed in some versions, newest first, from a changelog. A long one starts with the newest
// `step` versions, and a button under them adds as many older ones.
//
// The notes are Markdown from the network: HTML in them shows as text, no picture is loaded, and
// only links to web pages open.
class ReleaseNotesView : public QWidget
{
    Q_OBJECT

public:
    static constexpr int step = 10;

    // `openUrl` opens a link of the notes.
    explicit ReleaseNotesView(std::function<void(const QUrl &)> openUrl, QWidget *parent = nullptr);

    // `installed` marks that version. Empty marks none.
    void setReleases(QList<shared::update_check::Release> releases, QString installed = {});
    void showOlder();

    // As a reader sees it.
    QString text() const;

private:
    void write();

    QTextBrowser *m_text = nullptr;
    QPushButton *m_older = nullptr;
    QList<shared::update_check::Release> m_releases;
    QString m_installed;
    qsizetype m_shown = 0;
};

} // namespace highraven
