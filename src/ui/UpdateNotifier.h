#pragma once

#include <shared/update_check.h>

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUrl>

#include <chrono>
#include <functional>
#include <optional>

class QDialog;
class QWidget;

namespace highraven
{

class ChangelogDialog;

// Tells the user when a newer High Raven is out (docs/design.md, "Updates"), through
// shared::update_check of personal-ai-shared and the update.json that each release carries. It only
// tells: the user downloads the new version. An automatic check asks at most once a day and is
// silent unless there is a newer version. "Check for Updates..." always answers.
//
// It also shows the changelog, whose versions since the running one are in the notice too.
class UpdateNotifier : public QObject
{
    Q_OBJECT

public:
    struct Options {
        QString file;               // keeps the last check and the version that was skipped
        std::function<bool()> isOn; // whether the user wants automatic checks
        QUrl manifest = manifestUrl();
        QUrl changelog = changelogUrl();
        std::chrono::milliseconds delay = std::chrono::seconds(10); // so that the start stays quick
        // How often it looks whether a day has passed: the program can run for weeks.
        std::chrono::milliseconds interval = std::chrono::hours(6);
        std::function<void(const QUrl &)> openUrl = {};              // empty: in the browser
        std::optional<shared::update_check::Platform> platform = {}; // empty: this one
    };

    // `window` owns the notices, and must outlive this. A notice that is found while it is hidden
    // or minimized waits until it shows.
    UpdateNotifier(Options options, QWidget *window, QObject *parent = nullptr);

    // The automatic checks, from now on.
    void start();
    // Asks now, whatever the settings, the last check and the skipped version say.
    void checkNow();
    // The window with what changed in every version.
    void showChangelog();

    // The one of the latest release, or HIGHRAVEN_UPDATE_URL: an address or a file, for trying it.
    static QUrl manifestUrl();
    // The one of the default branch, or HIGHRAVEN_CHANGELOG_URL: as above.
    static QUrl changelogUrl();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void check(shared::update_check::Trigger trigger);
    void finished(const shared::update_check::Result &result);
    bool canShow() const;
    void showUpdate(const shared::update_check::Update &update);
    void showAnswer(bool isWarning, const QString &text);
    void put(QDialog *box); // in place of the one that shows

    const Options m_options;
    QWidget *const m_window;
    shared::update_check::Checker *m_checker = nullptr;
    QTimer m_timer;
    bool m_isAsked = false; // the check that runs was asked for
    bool m_askNext = false; // one was asked for while an automatic one ran
    std::optional<shared::update_check::Update> m_pending;
    QPointer<QDialog> m_box;
    QString m_shown; // the version that m_box is about; empty for an answer
    QPointer<ChangelogDialog> m_changelog;
};

} // namespace highraven
