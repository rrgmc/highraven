#pragma once

#include "collector/CollectorConfig.h"
#include "dialogs/PagedDialog.h"

#include <QList>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace highraven
{

class Collector;
class DurationField;

// "Settings…" of the collector: what its config.json holds, the paired machines, and the tokens for
// GitHub and GitLab. All of it counts at once, but for the name, the address and the port, for
// which the collector restarts.
class CollectorSettingsDialog : public PagedDialog
{
    Q_OBJECT

public:
    // The collector must outlive this.
    CollectorSettingsDialog(Collector &collector, const AppPaths &paths, QWidget *parent = nullptr);

protected:
    QString apply() override;

private:
    struct Kind {
        QCheckBox *box;
        bool NoticeRules::*value;
    };
    struct Limit {
        DurationField *field;
        Rules::Duration Rules::*value;
    };

    void addGeneral();
    void addLists();
    void addNotifications();
    void addLimits();
    CollectorConfig wanted() const;
    void update();

    Collector &m_collector;
    const AppPaths m_paths;
    CollectorConfig m_before; // as the file was when this opened
    int m_shownPort = 0;
    bool m_startedAtSignIn = false;

    QLineEdit *m_name = nullptr;
    QCheckBox *m_startAtSignIn = nullptr;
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
