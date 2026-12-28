#pragma once

#include "dialogs/PagedDialog.h"
#include "platform/core/AppPaths.h"
#include "protocol/CollectorSettings.h"
#include "secure/PinnedClient.h"

#include <QList>
#include <QObject>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace highraven
{

class DurationField;
class SettingsCard;
class SettingsPage;

// The settings of the collector of this computer, as pages of a settings window: its own settings
// as rows of a card and under "More options" of a page that the window gives, then the paired
// machines, the categories, the tokens for GitHub and GitLab, the notifications and the time
// limits. They speak to the collector over its API, as its owner (docs/protocol.md, "Settings"), so
// it may be in another process. All of it counts at once, but for the name, the address and the
// port, for which the collector starts again. On a secondary what it copies from its primary is
// turned off, and the pages say so (docs/one-app.md, "The icon and the settings").
class CollectorPages : public QObject
{
    Q_OBJECT

public:
    // `card` is on `own`, a page of `window`, which must outlive this. `name` is the collector's,
    // for the lists. Asks the collector for its settings.
    CollectorPages(PagedDialog &window, SettingsPage &own, SettingsCard &card,
                   const AppPaths &paths, const QString &name);
    ~CollectorPages() override;

    // The collector has told its settings.
    bool isLoaded() const { return m_shared && m_own; }
    // Asks again, when it has not told them, as after the collector has started.
    void load();
    // Forgets what it told, until load(): as after a secondary was made the primary.
    void forget();
    // Takes what was changed, and calls `done` once, maybe later. restartWanted() comes first when
    // the collector has to start again.
    void applyThen(const PagedDialog::Done &done);

signals:
    void loaded();
    // The collector has to start again for what was saved.
    void restartWanted();

private:
    struct Kind {
        QCheckBox *box;
        bool NoticeRules::*value;
    };
    // Two switches that are one choice: its value is 1 for the first and 2 for the second.
    struct Pair {
        QComboBox *box;
        bool NoticeRules::*first;
        bool NoticeRules::*second;
        QStringList texts; // by the value; an empty one means the same as 0
        int rare;          // the one that is offered only while it is the one that is set, or -1
        int shown;         // the value that the collector told
    };
    struct Limit {
        DurationField *field;
        Rules::Duration Rules::*value;
    };
    using Then = std::function<void(const PinnedAnswer &answer, const QString &problem)>;

    void addOwn(SettingsPage &page, SettingsCard &card);
    void addLists(const QString &name);
    void addNotifications();
    static void showPair(Pair &pair, int value);
    void addLimits();
    void ask(const QByteArray &method, const QByteArray &path, const QJsonObject &body,
             const Then &then);
    void say(const QString &problem);
    void showSettings();
    void showCopied();
    void showReach();
    // How a secondary's copying goes.
    QString copyText() const;
    QJsonObject sharedChanges() const;
    OwnSettings wantedOwn() const;
    void saveOwn(const PagedDialog::Done &done);
    void finish(const PagedDialog::Done &done);
    void update();

    PagedDialog &m_window;
    const AppPaths m_paths;
    std::unique_ptr<PinnedClient> m_owner;
    std::optional<SharedSettings> m_shared; // as the collector last told them
    std::optional<OwnSettings> m_own;
    int m_loading = 0;
    int m_generation = 0; // of what was asked; one more at each forget()
    QString m_said;       // the last problem of loading

    QList<QWidget *> m_forms;      // off until the collector has told its settings
    QList<SettingsPage *> m_pages; // those with "More options"
    QLineEdit *m_name = nullptr;
    QCheckBox *m_others = nullptr;
    QComboBox *m_listen = nullptr;
    QSpinBox *m_port = nullptr;
    QLabel *m_restart = nullptr;
    QList<Kind> m_kinds;
    QList<Pair> m_pairs;
    DurationField *m_after = nullptr;
    DurationField *m_canWaitAfter = nullptr;
    DurationField *m_guessAfter = nullptr;
    QComboBox *m_computers = nullptr;
    QComboBox *m_phones = nullptr;
    DurationField *m_awayAfter = nullptr;
    QLineEdit *m_ntfy = nullptr;
    QLineEdit *m_ntfyToken = nullptr;
    QList<Limit> m_limits;
    QList<QLabel *> m_copied; // on the pages that a secondary copies, where from
    QLabel *m_ntfyUnused = nullptr;
    QLabel *m_listenHere = nullptr;
    QLabel *m_copyState = nullptr;
    std::function<void()> m_follow; // turns on what goes by the other fields of the notices
};

} // namespace highraven
