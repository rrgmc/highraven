#pragma once

#include "dialogs/PagedDialog.h"
#include "platform/core/AppPaths.h"
#include "protocol/CollectorSettings.h"
#include "secure/PinnedClient.h"

#include <QList>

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

class Autostart;
class DurationField;

// "Settings…" of the collector of this computer: its own settings, the paired machines, the tokens
// for GitHub and GitLab, and the shared settings. It speaks to the collector over its API, as its
// owner (docs/protocol.md, "Settings"), so the collector may be in another process. All of it
// counts at once, but for the name, the address and the port, for which the collector starts again.
class CollectorSettingsDialog : public PagedDialog
{
    Q_OBJECT

public:
    // `name` is the collector's, for the lists. `autostart` is the logon entry of its program,
    // which must outlive this, or null for none.
    CollectorSettingsDialog(const AppPaths &paths, const QString &name, Autostart *autostart,
                            QWidget *parent = nullptr);
    ~CollectorSettingsDialog() override;

    // The collector has told its settings. For pictures and tests.
    bool isLoaded() const { return m_shared && m_own; }

signals:
    // The collector has to start again for what was saved.
    void restartWanted();

protected:
    void applyThen(const Done &done) override;

private:
    struct Kind {
        QCheckBox *box;
        bool NoticeRules::*value;
    };
    struct Limit {
        DurationField *field;
        Rules::Duration Rules::*value;
    };
    using Then = std::function<void(const PinnedAnswer &answer, const QString &problem)>;

    void addGeneral();
    void addLists(const QString &name);
    void addNotifications();
    void addLimits();
    void ask(const QByteArray &method, const QByteArray &path, const QJsonObject &body,
             const Then &then);
    void load();
    void showSettings();
    QJsonObject sharedChanges() const;
    OwnSettings wantedOwn() const;
    void saveOwn(const Done &done);
    void finish(const Done &done);
    void update();

    const AppPaths m_paths;
    Autostart *const m_autostart;
    std::unique_ptr<PinnedClient> m_owner;
    std::optional<SharedSettings> m_shared; // as the collector last told them
    std::optional<OwnSettings> m_own;
    bool m_startedAtSignIn = false;

    QList<QWidget *> m_forms; // off until the collector has told its settings
    QCheckBox *m_startAtSignIn = nullptr;
    QLineEdit *m_name = nullptr;
    QComboBox *m_listen = nullptr;
    QSpinBox *m_port = nullptr;
    QLabel *m_restart = nullptr;
    QList<Kind> m_kinds;
    DurationField *m_after = nullptr;
    DurationField *m_guessAfter = nullptr;
    QComboBox *m_computers = nullptr;
    QLineEdit *m_ntfy = nullptr;
    QLineEdit *m_ntfyToken = nullptr;
    QList<Limit> m_limits;
};

} // namespace highraven
