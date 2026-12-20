#pragma once

#include "dialogs/PagedDialog.h"
#include "platform/core/AppPaths.h"
#include "reporter/ReporterConfig.h"

class QCheckBox;
class QLineEdit;
class QSpinBox;

namespace highraven
{

class Reporter;

// "Settings…" of Reporter: what its config.json holds and what it keeps elsewhere, and the hooks of
// the agents' accounts. What is changed here counts at once.
class ReporterSettingsDialog : public PagedDialog
{
    Q_OBJECT

public:
    // The name of the page with the hooks, for showPage().
    static const QString kAgentsPage;

    // `home` is where the agents' config folders are looked for. Reporter must outlive this.
    ReporterSettingsDialog(Reporter &reporter, const AppPaths &paths, const QString &home,
                           QWidget *parent = nullptr);

protected:
    QString apply() override;

private:
    void addGeneral();
    void addNotifications();
    void addSummaries();
    void chooseClaude();
    ReporterConfig wanted() const;

    Reporter &m_reporter;
    ReporterConfig m_before; // as the file was when this opened
    bool m_startedAtSignIn = false;

    QCheckBox *m_startAtSignIn = nullptr;
    QSpinBox *m_heartbeat = nullptr;
    QCheckBox *m_notify = nullptr;
    QCheckBox *m_onlyInUse = nullptr;
    QLineEdit *m_machines = nullptr;
    QCheckBox *m_automatic = nullptr;
    QSpinBox *m_interval = nullptr;
    QLineEdit *m_model = nullptr;
    QLineEdit *m_claude = nullptr;
    QSpinBox *m_prompts = nullptr;
};

} // namespace highraven
