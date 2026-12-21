#include "tray/CollectorSettingsDialog.h"

#include "platform/core/Autostart.h"
#include "tray/CollectorPages.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QPushButton>

namespace highraven
{

using namespace Qt::StringLiterals;

CollectorSettingsDialog::CollectorSettingsDialog(const AppPaths &paths, const QString &name,
                                                 Autostart *autostart, QWidget *parent)
    : PagedDialog(parent), m_autostart(autostart)
{
    setObjectName(u"collectorSettings"_s);
    setWindowTitle(paths.titled(tr("Collector Settings")));
    QFormLayout *form = addForm(u"general"_s, tr("General"));
    m_startedAtSignIn = m_autostart && m_autostart->state() == Autostart::State::On;
    m_startAtSignIn =
        new QCheckBox(tr("Start the collector when I &sign in"), form->parentWidget());
    m_startAtSignIn->setObjectName(u"startAtSignIn"_s);
    m_startAtSignIn->setChecked(m_startedAtSignIn);
    m_startAtSignIn->setEnabled(m_autostart != nullptr);
    form->addRow(m_startAtSignIn);

    okButton()->setEnabled(false);
    m_pages = new CollectorPages(*this, form, paths, name);
    connect(m_pages, &CollectorPages::loaded, this, [this] { okButton()->setEnabled(true); });
    connect(m_pages, &CollectorPages::restartWanted, this, [this] { m_restarts = true; });
}

bool CollectorSettingsDialog::isLoaded() const
{
    return m_pages->isLoaded();
}

void CollectorSettingsDialog::applyThen(const Done &done)
{
    m_restarts = false;
    // Not after the window has gone: the pages go with it.
    m_pages->applyThen([this, done](const QString &problem) {
        if (!problem.isEmpty()) {
            done(problem);
            return;
        }
        if (m_startAtSignIn->isEnabled() && m_startAtSignIn->isChecked() != m_startedAtSignIn) {
            QString error;
            if (!m_autostart->setOn(m_startAtSignIn->isChecked(), &error)) {
                done(error);
                return;
            }
            m_startedAtSignIn = m_startAtSignIn->isChecked();
        }
        if (m_restarts)
            emit restartWanted();
        done({});
    });
}

} // namespace highraven
