#pragma once

#include <shared/update_check.h>

#include <QDialog>
#include <QUrl>

#include <functional>

class QStackedWidget;

namespace highraven
{

class ReleaseNotesView;

// Help > Changelog...: what changed in each version, with the running one marked. It is fetched
// each time the window opens, so that it also has the versions that came after this one.
class ChangelogDialog : public QDialog
{
    Q_OBJECT

public:
    // `page` has the releases, for who wants more. `openUrl` as for ReleaseNotesView.
    ChangelogDialog(const QUrl &changelog, const QUrl &page,
                    std::function<void(const QUrl &)> openUrl, QWidget *parent = nullptr);

private:
    void fetch();
    void finished(const QList<shared::update_check::Release> &releases, const QString &error);
    void turnTo(QWidget *page); // which the window owns from then on

    shared::update_check::Changelog *m_changelog = nullptr;
    QStackedWidget *m_pages = nullptr;
    ReleaseNotesView *m_notes = nullptr;
    QWidget *m_message = nullptr;
};

} // namespace highraven
