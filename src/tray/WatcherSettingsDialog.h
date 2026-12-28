#pragma once

#include "dialogs/PagedDialog.h"
#include "paired/PairedList.h"
#include "paired/PrimaryRequest.h"
#include "paired/SecondaryRequest.h"
#include "platform/core/AppPaths.h"
#include "watcher/WatcherConfig.h"

#include <QList>
#include <QTimer>

#include <chrono>

#include <memory>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace highraven
{

class CollectorPages;
class OwnCollector;
class SettingsCard;
class SettingsPage;
class Watcher;

// "Settings…" of the app. Under "This computer" what counts for it alone: how it starts and what
// Watcher sends, with the role and the own settings of this computer's collector, the hooks of the
// agents' accounts, and the summaries. While the collector is not Off, its other pages follow under
// "All computers" (tray/CollectorPages.h). What only config.json has is in docs/watcher.md,
// "Configuration". What is changed here counts at once.
class WatcherSettingsDialog : public PagedDialog
{
    Q_OBJECT

public:
    // The name of the page with the hooks, for showPage().
    static const QString kAgentsPage;

    // The name of the first page, which has the collector's role, for showPage().
    static const QString kGeneralPage;

    // `home` is where the agents' config folders are looked for. Watcher must outlive this, and
    // so must `collector`, which may be null for a window without the collector's pages.
    WatcherSettingsDialog(Watcher &watcher, const AppPaths &paths, const QString &home,
                          OwnCollector *collector = nullptr, QWidget *parent = nullptr);

    // The collector has told its settings, or the window has none of them. For pictures and tests.
    bool isLoaded() const;
    // For the tests: how often it asks a primary for the yes to a secondary.
    void setSecondaryOptions(const SecondaryRequest::Options &options)
    {
        m_secondaryOptions = options;
    }
    // How Make This the Primary asks the old primary to step down (docs/protocol.md, "Stepping
    // down"), and waits for its last list of machines.
    struct StepDownOptions {
        PrimaryRequest::Options ask;
        // How long it waits for this computer's collector to have that list, looking this often.
        std::chrono::milliseconds lastList = std::chrono::seconds(30);
        std::chrono::milliseconds lookEvery = std::chrono::milliseconds(500);
    };
    void setStepDownOptions(const StepDownOptions &options) { m_stepDownOptions = options; }

protected:
    QString apply() override;
    void applyThen(const Done &done) override;
    void done(int result) override;

private:
    SettingsPage *addGeneral();
    void addSent(SettingsPage &page);
    void addSummaries();
    void addCollector(SettingsPage &page, const AppPaths &paths);
    void showCollector();
    void showRoleChange();
    // The paired collectors that it can copy from, as they answer.
    void listPrimaries();
    void becomeSecondary(const Done &done);
    // Make This the Primary, after a question: asks the old primary first, while it answers.
    void askToMakePrimary();
    void makePrimary();
    void stopAsking();
    // Once the old primary stepped down: its last list of machines, then the primary.
    void awaitLastList(qint64 revision);
    void becomePrimary();
    void chooseClaude();
    WatcherConfig wanted() const;

    Watcher &m_watcher;
    WatcherConfig m_before; // as the file was when this opened
    bool m_startedAtSignIn = false;

    QCheckBox *m_startAtSignIn = nullptr;
    QCheckBox *m_sendLoad = nullptr;
    QCheckBox *m_automatic = nullptr;
    QComboBox *m_interval = nullptr;
    QCheckBox *m_automaticProgress = nullptr;
    QCheckBox *m_readUsage = nullptr;
    QLineEdit *m_model = nullptr;
    QLineEdit *m_claude = nullptr;

    OwnCollector *const m_collector;
    const AppPaths m_paths;
    QComboBox *m_role = nullptr;
    // Which paired collector a secondary copies from, with what each one is.
    QComboBox *m_primary = nullptr;
    QLabel *m_primaryNote = nullptr;
    QList<KnownCollector> m_primaries;
    std::vector<std::unique_ptr<CopiedFromAsk>> m_primaryAsks;
    SecondaryRequest::Options m_secondaryOptions;
    std::unique_ptr<SecondaryRequest> m_secondary; // while it waits for the yes
    SettingsCard *m_roleCard = nullptr;
    QPushButton *m_makePrimary = nullptr; // on a secondary
    QPushButton *m_anyway = nullptr;      // while the old primary does not answer
    StepDownOptions m_stepDownOptions;
    std::unique_ptr<PrimaryRequest> m_stepDown; // while it waits for the old primary's answer
    QTimer m_lastList;                          // while it waits for its list of machines
    qint64 m_lastRevision = 0;
    std::chrono::steady_clock::time_point m_lastListUntil;
    QLabel *m_roleChange = nullptr;
    QLabel *m_collectorState = nullptr;
    CollectorPages *m_collectorPages = nullptr; // while it is not Off
    int m_collectorWas = -1;                    // its state, as last shown
    // The process of the collector before it was made the primary, -1 for none, until another one
    // runs; 0 when it was not.
    qint64 m_beforePrimary = 0;
};

} // namespace highraven
