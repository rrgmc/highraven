#include "tray/Tray.h"

#include "tray/TrayPicture.h"

#include <QAction>

namespace highraven
{

Tray::Tray(Program program, TrayPlace place, const Timing &timing, QObject *parent)
    : QObject(parent), m_program(std::move(program)), m_place(std::move(place)), m_timing(timing)
{
    fillMenu();
    connect(&m_menu, &QMenu::aboutToShow, this, [this] {
        look();
        lookAtCommands();
        lookAtSwitches();
    });
    m_look.setInterval(m_timing.look);
    connect(&m_look, &QTimer::timeout, this, &Tray::look);
    m_retry.setInterval(m_timing.retry);
    connect(&m_retry, &QTimer::timeout, this, &Tray::tryToShow);
    look();
    lookAtCommands();
    lookAtSwitches();
    tryToShow();
}

Tray::~Tray() = default;

void Tray::fillMenu()
{
    QString title = m_program.name;
    if (!m_program.version.isEmpty())
        title += u' ' + m_program.version;
    QAction *name = m_menu.addAction(title.replace(u'&', QStringLiteral("&&")));
    name->setEnabled(false);
    m_afterLines = m_menu.addSeparator();
    QAction *open = m_menu.addAction(tr("&Open High Raven"));
    connect(open, &QAction::triggered, this, [this] { m_program.openUi(); });
    m_menu.setDefaultAction(open); // what a click on the icon does
    for (const Command &entry : m_program.commands) {
        QAction *action = m_menu.addAction(entry.text);
        connect(action, &QAction::triggered, this, entry.run);
        m_commands.append(action);
    }
    m_menu.addSeparator();
    for (const Switch &entry : m_program.switches) {
        QAction *action = m_menu.addAction(entry.text);
        action->setCheckable(true);
        connect(action, &QAction::triggered, this, [this, set = entry.set, action] {
            m_problem = set(action->data().toBool());
            m_view.reset();
            look();
            lookAtSwitches();
        });
        m_switches.append(action);
    }
    if (!m_switches.isEmpty())
        m_menu.addSeparator();
    m_stop = m_menu.addAction(m_program.stopText);
    connect(m_stop, &QAction::triggered, this, [this] { m_program.stop(); });
}

void Tray::tryToShow()
{
    if (m_place.isAvailable()) {
        m_retry.stop();
        m_icon = m_place.show(picture(), &m_menu);
        connect(m_icon.get(), &TrayIcon::triggered, this, [this] { m_program.openUi(); });
        m_view.reset();
        look();
        m_look.start();
        emit shown();
        return;
    }
    if (!m_retry.isActive()) {
        m_retry.start();
        return;
    }
    m_waited += m_timing.retry;
    if (m_waited >= m_timing.giveUp) {
        m_retry.stop();
        qInfo("this desktop shows no tray icons, so it goes on without one");
        emit gaveUp();
    }
}

QIcon Tray::picture() const
{
    const TrayView view = m_view.value_or(TrayView());
    return trayPicture(view.withCollector ? App::Collector : m_program.app, view.health,
                       m_place.oneColour);
}

void Tray::look()
{
    const TrayView view = m_program.look();
    if (m_view == view)
        return;
    const bool newPicture =
        !m_view || m_view->health != view.health || m_view->withCollector != view.withCollector;
    m_view = view;
    qDeleteAll(m_lines);
    m_lines.clear();
    QStringList lines = view.lines;
    if (!m_problem.isEmpty())
        lines << m_problem;
    for (const QString &line : lines) {
        auto *action = new QAction(QString(line).replace(u'&', QStringLiteral("&&")), this);
        action->setEnabled(false);
        m_menu.insertAction(m_afterLines, action);
        m_lines.append(action);
    }
    if (!m_icon)
        return;
    if (newPicture)
        m_icon->setIcon(picture());
    m_icon->setToolTip(trayToolTip(m_program.name, view));
}

void Tray::lookAtCommands()
{
    for (qsizetype i = 0; i < m_commands.size(); ++i) {
        const auto &changingText = m_program.commands[i].changingText;
        if (!changingText)
            continue;
        const QString text = changingText();
        m_commands[i]->setText(text);
        m_commands[i]->setVisible(!text.isEmpty());
    }
    if (m_program.changingStopText)
        m_stop->setText(m_program.changingStopText());
}

// Only when the menu opens: asking the system about the logon entry is slow on macOS.
void Tray::lookAtSwitches()
{
    for (qsizetype i = 0; i < m_switches.size(); ++i) {
        const std::optional<bool> on = m_program.switches[i].state();
        m_switches[i]->setEnabled(on.has_value());
        m_switches[i]->setChecked(on.value_or(false));
        m_switches[i]->setData(!on.value_or(false)); // what a click sets
    }
}

} // namespace highraven
