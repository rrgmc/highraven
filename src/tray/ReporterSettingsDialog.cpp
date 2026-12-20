#include "tray/ReporterSettingsDialog.h"

#include "dialogs/DialogParts.h"
#include "reporter/Notices.h"
#include "reporter/Reporter.h"
#include "secure/ShownName.h"
#include "tray/AgentsDialog.h"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>

namespace highraven
{

using namespace Qt::StringLiterals;

const QString ReporterSettingsDialog::kAgentsPage = u"agentsDialog"_s;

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

// One that config.json may exceed, since it has no limit.
QSpinBox *makeNumber(const QString &name, int value, int most, QWidget *parent)
{
    auto *number = new QSpinBox(parent);
    number->setObjectName(name);
    number->setRange(0, qMax(value, most));
    number->setValue(value);
    return number;
}

} // namespace

ReporterSettingsDialog::ReporterSettingsDialog(Reporter &reporter, const AppPaths &paths,
                                               const QString &home, QWidget *parent)
    : PagedDialog(parent), m_reporter(reporter), m_before(reporter.config())
{
    setObjectName(u"reporterSettings"_s);
    setWindowTitle(paths.titled(tr("Reporter Settings")));
    // It can have been edited by hand since Reporter started.
    QString error;
    if (const auto config = ReporterConfig::load(paths, error))
        m_before = *config;
    addGeneral();
    addDialog(new AgentsDialog(paths, home, this));
    addNotifications();
    addSummaries();
    say(error);
}

void ReporterSettingsDialog::addGeneral()
{
    QFormLayout *form = addForm(u"general"_s, tr("General"));
    QWidget *page = form->parentWidget();
    const Autostart *autostart = m_reporter.autostart();
    m_startedAtSignIn = autostart && autostart->state() == Autostart::State::On;
    m_startAtSignIn = new QCheckBox(tr("Start Reporter when I &sign in"), page);
    m_startAtSignIn->setObjectName(u"startAtSignIn"_s);
    m_startAtSignIn->setChecked(m_startedAtSignIn);
    m_startAtSignIn->setEnabled(autostart != nullptr);
    form->addRow(m_startAtSignIn);

    m_heartbeat = makeNumber(u"heartbeat"_s, int(m_before.heartbeat.count()), 600, page);
    m_heartbeat->setSuffix(tr(" seconds"));
    m_heartbeat->setSpecialValueText(tr("send every tool call"));
    m_heartbeat->setToolTip(tr("What changes a session's state is always sent at once."));
    form->addRow(tr("&While a session works, send one tool call every:"), m_heartbeat);
}

void ReporterSettingsDialog::addNotifications()
{
    const Notices &notices = m_reporter.notices();
    QFormLayout *form =
        addForm(u"notifications"_s, tr("Notifications"),
                tr("Whether this computer shows notifications. What is worth one is decided by the "
                   "collector, in its own settings."));
    QWidget *page = form->parentWidget();
    m_notify = new QCheckBox(tr("Show &notifications on this computer"), page);
    m_notify->setObjectName(u"notify"_s);
    m_notify->setChecked(notices.canShow() && notices.isOn());
    m_notify->setEnabled(notices.canShow());
    form->addRow(m_notify);
    if (!notices.canShow()) {
        const QString why = notices.status()["why_none"_L1].toString();
        form->addRow(dialogs::makeText(page, u"whyNone"_s,
                                       why.isEmpty() ? tr("This copy shows none.")
                                                     : tr("This copy shows none: %1.").arg(why)));
    }
    m_onlyInUse = new QCheckBox(tr("Only &when I use this computer"), page);
    m_onlyInUse->setObjectName(u"onlyInUse"_s);
    m_onlyInUse->setToolTip(tr("While you use another computer, that one shows them."));
    m_onlyInUse->setChecked(notices.isOnlyInUse());
    form->addRow(m_onlyInUse);
    m_machines = new QLineEdit(joined(m_before.notifications.machines), page);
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

void ReporterSettingsDialog::addSummaries()
{
    const ReporterConfig::Summaries &summaries = m_before.summaries;
    QFormLayout *form = addForm(
        u"summaries"_s, tr("Summaries"),
        tr("After a turn, Claude Code can write one line about the session for the dashboards. "
           "This "
           "uses the allowance of the session's account. Only the line leaves this computer."));
    QWidget *page = form->parentWidget();
    m_automatic = new QCheckBox(tr("Write summaries &automatically"), page);
    m_automatic->setObjectName(u"automatic"_s);
    m_automatic->setChecked(summaries.automatic);
    form->addRow(m_automatic);

    m_interval = makeNumber(u"interval"_s, int(summaries.interval.count()), 1440, page);
    m_interval->setSuffix(tr(" minutes"));
    m_interval->setSpecialValueText(tr("after every turn"));
    form->addRow(tr("At most one for a session &every:"), m_interval);

    m_model = new QLineEdit(summaries.model, page);
    m_model->setObjectName(u"model"_s);
    m_model->setPlaceholderText(ReporterConfig::Summaries().model);
    form->addRow(tr("&Model:"), m_model);

    m_prompts = makeNumber(u"prompts"_s, summaries.prompts, 100, page);
    m_prompts->setSpecialValueText(tr("none"));
    m_prompts->setToolTip(tr("They are kept on this computer, for the next summary."));
    form->addRow(tr("&Last prompts to summarize:"), m_prompts);

    auto *program = new QWidget(page);
    m_claude = new QLineEdit(QDir::toNativeSeparators(summaries.claude), program);
    m_claude->setObjectName(u"claude"_s);
    m_claude->setPlaceholderText(tr("found by itself"));
    auto *browse = new QPushButton(tr("&Browse..."), program);
    browse->setAutoDefault(false);
    connect(browse, &QPushButton::clicked, this, &ReporterSettingsDialog::chooseClaude);
    auto *row = new QHBoxLayout(program);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(m_claude, 1);
    row->addWidget(browse);
    form->addRow(tr("&Claude Code's program:"), program);
    program->setFocusProxy(m_claude);
}

void ReporterSettingsDialog::chooseClaude()
{
    const QString file =
        QFileDialog::getOpenFileName(this, tr("Claude Code's Program"), m_claude->text());
    if (!file.isEmpty())
        m_claude->setText(QDir::toNativeSeparators(file));
}

ReporterConfig ReporterSettingsDialog::wanted() const
{
    ReporterConfig config = m_before;
    config.heartbeat = std::chrono::seconds(m_heartbeat->value());
    // A name can hold a comma, so what nobody has touched stays as it was.
    if (m_machines->text() != joined(m_before.notifications.machines))
        config.notifications.machines = separated(m_machines->text());
    config.summaries.automatic = m_automatic->isChecked();
    config.summaries.interval = std::chrono::minutes(m_interval->value());
    const QString model = m_model->text().trimmed();
    config.summaries.model = model.isEmpty() ? ReporterConfig::Summaries().model : model;
    config.summaries.prompts = m_prompts->value();
    const QString claude = m_claude->text().trimmed();
    config.summaries.claude =
        claude.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(claude));
    return config;
}

QString ReporterSettingsDialog::apply()
{
    const ReporterConfig config = wanted();
    const QString &claude = config.summaries.claude;
    if (claude != m_before.summaries.claude && !claude.isEmpty() &&
        !(QDir::isAbsolutePath(claude) && QFileInfo(claude).isFile())) {
        showPage(u"summaries"_s);
        return tr("There is no program \"%1\".").arg(QDir::toNativeSeparators(claude));
    }
    QString error;
    if (config != m_before && !m_reporter.changeConfig(m_before, config, &error))
        return error;
    m_before = config; // another try writes it no second time

    Notices &notices = m_reporter.notices();
    if (notices.canShow() && ((m_onlyInUse->isChecked() != notices.isOnlyInUse() &&
                               !notices.setOnlyInUse(m_onlyInUse->isChecked(), &error)) ||
                              (m_notify->isChecked() != notices.isOn() &&
                               !notices.setOn(m_notify->isChecked(), &error))))
        return error;
    if (m_startAtSignIn->isEnabled() && m_startAtSignIn->isChecked() != m_startedAtSignIn) {
        if (!m_reporter.setAutostart(m_startAtSignIn->isChecked(), &error))
            return error;
        m_startedAtSignIn = m_startAtSignIn->isChecked();
    }
    return {};
}

} // namespace highraven
