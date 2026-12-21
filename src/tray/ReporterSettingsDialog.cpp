#include "tray/ReporterSettingsDialog.h"

#include "dialogs/DialogParts.h"
#include "reporter/Reporter.h"
#include "secure/ShownName.h"
#include "tray/AgentsDialog.h"
#include "tray/CollectorPages.h"
#include "tray/OwnCollector.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QSysInfo>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

const QString ReporterSettingsDialog::kAgentsPage = u"agentsDialog"_s;
const QString ReporterSettingsDialog::kCollectorPage = u"collector"_s;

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
                                               const QString &home, OwnCollector *collector,
                                               QWidget *parent)
    : PagedDialog(parent), m_reporter(reporter), m_before(reporter.config()), m_collector(collector)
{
    setObjectName(u"reporterSettings"_s);
    setWindowTitle(paths.titled(collector ? tr("High Raven Settings") : tr("Reporter Settings")));
    // It can have been edited by hand since Reporter started.
    QString error;
    if (const auto config = ReporterConfig::load(paths, error))
        m_before = *config;
    addGeneral();
    addDialog(new AgentsDialog(paths, home, this));
    addSummaries();
    if (m_collector)
        addCollector(paths);
    say(error);
}

bool ReporterSettingsDialog::isLoaded() const
{
    return !m_collectorPages || m_collectorPages->isLoaded();
}

// docs/one-app.md, "The icon and the settings".
void ReporterSettingsDialog::addCollector(const AppPaths &paths)
{
    QFormLayout *form = addForm(
        kCollectorPage, tr("Collector"),
        tr("A collector keeps the sessions of the computers that report to it, for the "
           "dashboards. One computer is enough: the others report to its collector, and need "
           "none of their own."));
    QWidget *page = form->parentWidget();
    m_role = new QComboBox(page);
    m_role->setObjectName(u"role"_s);
    m_role->addItem(tr("Primary: the collector of my computers"), int(CollectorRole::Primary));
    m_role->addItem(tr("Off: this computer reports to another one's"), int(CollectorRole::Off));
    // Becoming one, and the primary in its place, come with the primary's yes and with Make This
    // the Primary (docs/one-app.md, "Becoming a secondary").
    if (m_collector->role() == CollectorRole::Secondary) {
        const QString primary = m_collector->primary();
        m_role->addItem(primary.isEmpty()
                            ? tr("Secondary: copies the settings of the primary")
                            : tr("Secondary: copies the settings of \"%1\"").arg(primary),
                        int(CollectorRole::Secondary));
        if (auto *items = qobject_cast<QStandardItemModel *>(m_role->model())) {
            QStandardItem *toPrimary = items->item(m_role->findData(int(CollectorRole::Primary)));
            toPrimary->setEnabled(false);
            toPrimary->setToolTip(tr("A secondary is not made the primary here."));
        }
    }
    m_role->setCurrentIndex(m_role->findData(int(m_collector->role())));
    m_role->setEnabled(m_collector->roleError().isEmpty());
    form->addRow(tr("This computer's &collector:"), m_role);
    m_collectorState = dialogs::makeText(page, u"collectorState"_s);
    form->addRow(m_collectorState);
    m_roleChange = dialogs::makeText(page, u"roleChange"_s);
    m_roleChange->hide();
    form->addRow(m_roleChange);
    // As the first start leaves a collector that did not start by itself (docs/one-app.md, "From
    // the two apps of today").
    if (m_collector->role() == CollectorRole::Off &&
        QFile::exists(QDir(paths.dataFolder(App::Collector)).filePath(u"collector.db"_s)))
        form->addRow(dialogs::makeText(
            page, u"collectorData"_s,
            tr("A collector ran on this computer before. Its sessions and settings stay here, "
               "and so do the computers paired with it, for when it is Primary again.")));
    connect(m_role, &QComboBox::currentIndexChanged, this, [this] {
        const auto wanted = CollectorRole(m_role->currentData().toInt());
        m_roleChange->setText(
            wanted == CollectorRole::Off
                ? tr("OK stops the collector of this computer. Its data stays, and the computers "
                     "that report to it keep their events until it is back.")
                : tr("OK starts the collector of this computer. Its settings are here then."));
        m_roleChange->setVisible(wanted != m_collector->role());
        dialogs::fit(this);
    });

    if (m_collector->role() != CollectorRole::Off && m_collector->roleError().isEmpty()) {
        QString name = m_collector->name();
        if (!isShownName(name))
            name = toShownName(QSysInfo::machineHostName().section(u'.', 0, 0));
        m_collectorPages = new CollectorPages(*this, form, paths, name);
        connect(m_collectorPages, &CollectorPages::restartWanted, m_collector,
                &OwnCollector::restart);
    }
    connect(m_collector, &OwnCollector::changed, this, &ReporterSettingsDialog::showCollector);
    showCollector();
}

void ReporterSettingsDialog::showCollector()
{
    if (!m_collector->roleError().isEmpty()) {
        m_collectorState->setText(m_collector->roleError());
        m_collectorState->show();
        return;
    }
    const QStringList lines = m_collector->view().lines;
    m_collectorState->setText(lines.join(u'\n'));
    m_collectorState->setVisible(!lines.isEmpty());
    using State = CollectorStarter::State;
    const State state = m_collector->starter().state();
    // It answers now.
    if (m_collectorPages && std::exchange(m_collectorWas, int(state)) != int(state) &&
        (state == State::Running || state == State::Found))
        m_collectorPages->load();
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

void ReporterSettingsDialog::applyThen(const Done &done)
{
    if (const QString problem = apply(); !problem.isEmpty() || !m_collector) {
        done(problem);
        return;
    }
    const auto wanted = CollectorRole(m_role->currentData().toInt());
    if (m_role->isEnabled() && wanted != m_collector->role()) {
        QString error;
        if (!m_collector->setRole(wanted, &error)) {
            showPage(kCollectorPage);
            done(error);
            return;
        }
        if (wanted == CollectorRole::Off) {
            done({});
            return;
        }
    }
    // Its settings are only for one that answers; the window says when it does not.
    if (!m_collectorPages || !m_collectorPages->isLoaded()) {
        done({});
        return;
    }
    m_collectorPages->applyThen(done);
}

} // namespace highraven
