#include "tray/ReporterSettingsDialog.h"

#include "dialogs/DialogParts.h"
#include "reporter/Reporter.h"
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

    if (m_startAtSignIn->isEnabled() && m_startAtSignIn->isChecked() != m_startedAtSignIn) {
        if (!m_reporter.setAutostart(m_startAtSignIn->isChecked(), &error))
            return error;
        m_startedAtSignIn = m_startAtSignIn->isChecked();
    }
    return {};
}

} // namespace highraven
