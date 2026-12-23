#include "ui/SettingsDialog.h"

#include "dialogs/DialogParts.h"
#include "notices/Notices.h"
#include "platform/gui/Desktop.h"
#include "secure/ShownName.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QString joined(const QStringList &names)
{
    return names.join(u", "_s);
}

QStringList separated(const QString &text)
{
    QStringList names;
    const QStringList parts = text.split(u',');
    for (const QString &part : parts) {
        if (!part.trimmed().isEmpty())
            names.append(toShownName(part));
    }
    return names;
}

} // namespace

SettingsDialog::SettingsDialog(const UiSettings &settings, std::optional<bool> startAtSignIn,
                               bool hasTray, Notices *notices, Apply apply, QWidget *parent)
    : PagedDialog(parent), m_notices(notices), m_apply(std::move(apply))
{
    setObjectName(u"settingsDialog"_s);
    setWindowTitle(tr("Settings"));
    addGeneral(settings, startAtSignIn, hasTray);
    if (notices)
        addNotifications();
    resize(560, 340);
}

void SettingsDialog::addGeneral(const UiSettings &settings, std::optional<bool> startAtSignIn,
                                bool hasTray)
{
    const bool isMac = desktop::macLook();
    QFormLayout *form = addForm(u"general"_s, tr("General"));
    QWidget *page = form->parentWidget();

    m_close = new QCheckBox(isMac ? tr("&Closing the window keeps High Raven in the menu bar")
                                  : tr("&Closing the window keeps High Raven in the "
                                       "notification area"),
                            page);
    m_close->setObjectName(u"closeToTray"_s);
    m_close->setChecked(settings.closeToTray);
    m_close->setToolTip(tr("Notifications show only while High Raven runs."));
    m_minimise = new QCheckBox(isMac ? tr("&Minimising the window moves it to the menu bar")
                                     : tr("&Minimising the window moves it to the "
                                          "notification area"),
                               page);
    m_minimise->setObjectName(u"minimiseToTray"_s);
    m_minimise->setChecked(settings.minimiseToTray);
    m_close->setEnabled(hasTray);
    m_minimise->setEnabled(hasTray);

    m_startAtSignIn = new QCheckBox(tr("Start High Raven when I &sign in"), page);
    m_startAtSignIn->setObjectName(u"startAtSignIn"_s);
    m_startAtSignIn->setChecked(startAtSignIn.value_or(false));
    m_startAtSignIn->setEnabled(startAtSignIn.has_value());
    m_startAtSignIn->setToolTip(
        isMac ? tr("Starts hidden in the menu bar when one of the options above is on.")
              : tr("Starts hidden in the notification area when one of the options above is on."));

    m_key = new QKeySequenceEdit(settings.globalKey, page);
    m_key->setObjectName(u"globalKey"_s);
    m_key->setMaximumSequenceLength(1);
    m_key->setClearButtonEnabled(true);
    QLabel *about = dialogs::makeText(
        page, u"aboutKey"_s,
        isMac ? tr("It works in every program, and needs Command, Option or Control.")
              : tr("It works in every program, and needs Ctrl, Alt or Win."));
    about->setForegroundRole(QPalette::PlaceholderText);

    form->addRow(m_close);
    form->addRow(m_minimise);
    if (!hasTray) {
        form->addRow(
            dialogs::makeText(page, u"noTray"_s, tr("This desktop has no place for the icon.")));
    }
    form->addRow(m_startAtSignIn);
    form->addRow(tr("&Key that shows or hides High Raven:"), m_key);
    form->addRow(about);

    m_stateAsCircle = new QCheckBox(tr("Show a session's st&ate as a coloured circle"), page);
    m_stateAsCircle->setObjectName(u"stateAsCircle"_s);
    m_stateAsCircle->setChecked(settings.symbols.state);
    m_stateAsCircle->setToolTip(tr("In the session lists, in place of a label such as Working or "
                                   "Idle. Hold the mouse over it to read it."));
    m_statusAsSquare = new QCheckBox(tr("Show a session's stat&us as a coloured square"), page);
    m_statusAsSquare->setObjectName(u"statusAsSquare"_s);
    m_statusAsSquare->setChecked(settings.symbols.status);
    m_statusAsSquare->setToolTip(tr("In the session lists, in place of a label such as PR blocked "
                                    "or Merged. Hold the mouse over it to read it."));
    form->addRow(m_stateAsCircle);
    form->addRow(m_statusAsSquare);
}

void SettingsDialog::addNotifications()
{
    QFormLayout *form =
        addForm(u"notifications"_s, tr("Notifications"),
                tr("High Raven shows them while it runs, also when its window is hidden. What is "
                   "worth one is decided by the collector, in its own settings."));
    QWidget *page = form->parentWidget();
    m_notify = new QCheckBox(tr("Show &notifications on this computer"), page);
    m_notify->setObjectName(u"notify"_s);
    m_notify->setChecked(m_notices->canShow() && m_notices->isOn());
    m_notify->setEnabled(m_notices->canShow());
    form->addRow(m_notify);
    const auto tell = [form, page](const QString &name, const QString &text) {
        form->addRow(dialogs::makeText(page, name, text));
    };
    if (!m_notices->canShow()) {
        const QString why = m_notices->whyNone();
        tell(u"whyNone"_s, why.isEmpty() ? tr("This copy shows none.")
                                         : tr("This copy shows none: %1.").arg(why));
    } else if (m_notices->system() == Notifier::Setting::Off) {
        tell(u"offInSystem"_s, tr("They are turned off in the system's settings."));
    } else if (const QString error = m_notices->lastError(); !error.isEmpty()) {
        tell(u"lastError"_s, tr("The last one did not show: %1").arg(error));
    }
    m_onlyInUse = new QCheckBox(tr("Only &when I use this computer"), page);
    m_onlyInUse->setObjectName(u"onlyInUse"_s);
    m_onlyInUse->setToolTip(tr("While you use another computer, that one shows them."));
    m_onlyInUse->setChecked(m_notices->isOnlyInUse());
    form->addRow(m_onlyInUse);
    m_machines = new QLineEdit(joined(m_notices->machines()), page);
    m_machines->setObjectName(u"machines"_s);
    m_machines->setPlaceholderText(tr("all machines"));
    m_machines->setToolTip(tr("The names of the machines, with commas between them."));
    form->addRow(tr("Only of sessions &on:"), m_machines);

    const auto update = [this] {
        m_onlyInUse->setEnabled(m_notify->isChecked());
        m_machines->setEnabled(m_notify->isChecked());
    };
    connect(m_notify, &QCheckBox::toggled, this, update);
    update();
}

QString SettingsDialog::apply()
{
    const QString problem = m_apply({.closeToTray = m_close->isChecked(),
                                     .minimiseToTray = m_minimise->isChecked(),
                                     .globalKey = m_key->keySequence(),
                                     .symbols = {.state = m_stateAsCircle->isChecked(),
                                                 .status = m_statusAsSquare->isChecked()}},
                                    m_startAtSignIn->isChecked());
    if (!problem.isEmpty()) {
        showPage(u"general"_s);
        return problem;
    }
    if (!m_notices || !m_notices->canShow())
        return {};
    QString error;
    if (m_onlyInUse->isChecked() != m_notices->isOnlyInUse() &&
        !m_notices->setOnlyInUse(m_onlyInUse->isChecked(), &error))
        return error;
    // A name can hold a comma, so what nobody has touched stays as it was.
    if (m_machines->text() != joined(m_notices->machines()) &&
        !m_notices->setMachines(separated(m_machines->text()), &error))
        return error;
    if (m_notify->isChecked() != m_notices->isOn() &&
        !m_notices->setOn(m_notify->isChecked(), &error))
        return error;
    return {};
}

} // namespace highraven
