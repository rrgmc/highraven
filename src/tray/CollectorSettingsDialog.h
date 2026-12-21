#pragma once

#include "dialogs/PagedDialog.h"
#include "platform/core/AppPaths.h"

class QCheckBox;

namespace highraven
{

class Autostart;
class CollectorPages;

// "Settings…" of the collector of this computer, for its own icon: whether it starts at sign-in,
// and its pages (tray/CollectorPages.h), which speak to it over its API, so that it may be in
// another process.
class CollectorSettingsDialog : public PagedDialog
{
    Q_OBJECT

public:
    // `name` is the collector's, for the lists. `autostart` is the logon entry of its program,
    // which must outlive this, or null for none.
    CollectorSettingsDialog(const AppPaths &paths, const QString &name, Autostart *autostart,
                            QWidget *parent = nullptr);

    // The collector has told its settings. For pictures and tests.
    bool isLoaded() const;

signals:
    // The collector has to start again for what was saved.
    void restartWanted();

protected:
    void applyThen(const Done &done) override;

private:
    Autostart *const m_autostart;
    bool m_startedAtSignIn = false;
    QCheckBox *m_startAtSignIn = nullptr;
    CollectorPages *m_pages = nullptr;
    bool m_restarts = false; // for what was saved
};

} // namespace highraven
