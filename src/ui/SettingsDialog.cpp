#include "ui/SettingsDialog.h"

#include "dialogs/DialogParts.h"
#include "platform/gui/Desktop.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QVBoxLayout>

namespace highraven
{

using namespace Qt::StringLiterals;

SettingsDialog::SettingsDialog(const UiSettings &settings, std::optional<bool> startAtSignIn,
                               bool hasTray, Apply apply, QWidget *parent)
    : QDialog(parent), m_apply(std::move(apply))
{
    setObjectName(u"settingsDialog"_s);
    setWindowTitle(tr("Settings"));
    const bool isMac = desktop::macLook();

    m_close = new QCheckBox(isMac ? tr("&Closing the window keeps High Raven in the menu bar")
                                  : tr("&Closing the window keeps High Raven in the "
                                       "notification area"),
                            this);
    m_close->setObjectName(u"closeToTray"_s);
    m_close->setChecked(settings.closeToTray);
    m_minimise = new QCheckBox(isMac ? tr("&Minimising the window moves it to the menu bar")
                                     : tr("&Minimising the window moves it to the "
                                          "notification area"),
                               this);
    m_minimise->setObjectName(u"minimiseToTray"_s);
    m_minimise->setChecked(settings.minimiseToTray);
    QLabel *noTray =
        dialogs::makeText(this, u"noTray"_s, tr("This desktop has no place for the icon."));
    noTray->setVisible(!hasTray);
    m_close->setEnabled(hasTray);
    m_minimise->setEnabled(hasTray);

    m_startAtSignIn = new QCheckBox(tr("Start High Raven when I &sign in"), this);
    m_startAtSignIn->setObjectName(u"startAtSignIn"_s);
    m_startAtSignIn->setChecked(startAtSignIn.value_or(false));
    m_startAtSignIn->setEnabled(startAtSignIn.has_value());
    m_startAtSignIn->setToolTip(
        isMac ? tr("Starts hidden in the menu bar when one of the options above is on.")
              : tr("Starts hidden in the notification area when one of the options above is on."));

    m_key = new QKeySequenceEdit(settings.globalKey, this);
    m_key->setObjectName(u"globalKey"_s);
    m_key->setMaximumSequenceLength(1);
    m_key->setClearButtonEnabled(true);
    QLabel *about = dialogs::makeText(
        this, u"aboutKey"_s,
        isMac ? tr("It works in every program, and needs Command, Option or Control.")
              : tr("It works in every program, and needs Ctrl, Alt or Win."));
    about->setForegroundRole(QPalette::PlaceholderText);
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::save);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("&Key that shows or hides High Raven:"), m_key);
    form->addRow(about);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_close);
    layout->addWidget(m_minimise);
    layout->addWidget(noTray);
    layout->addWidget(m_startAtSignIn);
    layout->addSpacing(8);
    layout->addLayout(form);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);
    dialogs::fit(this);
}

void SettingsDialog::save()
{
    const QString problem = m_apply({.closeToTray = m_close->isChecked(),
                                     .minimiseToTray = m_minimise->isChecked(),
                                     .globalKey = m_key->keySequence()},
                                    m_startAtSignIn->isChecked());
    if (problem.isEmpty()) {
        accept();
        return;
    }
    m_problem->setText(problem);
    m_problem->show();
    dialogs::fit(this);
}

} // namespace highraven
