#include "tray/Tray.h"

#include "platform/channel/SharedIcon.h"
#include "tray/TrayPicture.h"

#include <QAction>

#include <algorithm>

namespace highraven
{

Tray::Tray(Program program, TrayPlace place, const Timing &timing, QObject *parent)
    : QObject(parent), m_program(std::move(program)), m_place(std::move(place)), m_timing(timing)
{
    fillMenu();
    if (m_program.host) {
        connect(m_program.host, &IconHost::menuChanged, this, &Tray::showGuest);
        connect(m_program.host, &IconHost::frontWanted, this, [this] { m_program.openUi(); });
    }
    connect(&m_menu, &QMenu::aboutToShow, this, [this] {
        if (m_program.host)
            m_program.host->look();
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

Tray::~Tray()
{
    if (m_program.host) {
        m_program.host->disconnect(this);
        m_program.host->setShown(false);
    }
}

// The UI's part comes first while it is here, from its name to m_afterGuest.
void Tray::fillMenu()
{
    m_afterGuestLines = m_menu.addSeparator();
    m_afterGuestLines->setVisible(false);
    m_afterGuest = m_menu.addSeparator();
    m_afterGuest->setVisible(false);
    QString title = m_program.name;
    if (!m_program.version.isEmpty())
        title += u' ' + m_program.version;
    QAction *name = m_menu.addAction(title.replace(u'&', QStringLiteral("&&")));
    name->setEnabled(false);
    m_afterLines = m_menu.addSeparator();
    m_open = m_menu.addAction(tr("&Open High Raven"));
    connect(m_open, &QAction::triggered, this, [this] { m_program.openUi(); });
    m_menu.setDefaultAction(m_open); // what a click on the icon does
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

// The entries stay the same ones while only their looks change, as the menu can be open.
void Tray::showGuest()
{
    const std::optional<SharedMenu> &menu = m_program.host->menu();
    const QList<SharedMenu::Entry> entries = menu ? menu->entries : QList<SharedMenu::Entry>();
    const bool same = std::ranges::equal(
        m_guest, entries, [](const QAction *action, const SharedMenu::Entry &entry) {
            return action->data().toInt() == entry.id && action->isCheckable() == !!entry.on;
        });
    if (!same) {
        qDeleteAll(m_guest);
        m_guest.clear();
        qDeleteAll(m_guestSeparators);
        m_guestSeparators.clear();
        bool inSwitches = false;
        for (const SharedMenu::Entry &entry : entries) {
            if (entry.on.has_value() != inSwitches) {
                inSwitches = !inSwitches;
                m_guestSeparators.append(m_menu.insertSeparator(m_afterGuest));
            }
            auto *action = new QAction(this);
            action->setData(entry.id);
            action->setCheckable(entry.on.has_value());
            connect(action, &QAction::triggered, this,
                    [this, id = entry.id](bool on) { m_program.host->run(id, on); });
            m_menu.insertAction(m_afterGuest, action);
            m_guest.append(action);
        }
    }
    if (m_afterGuest->isVisible() != menu.has_value()) {
        m_afterGuest->setVisible(menu.has_value());
        m_afterGuestLines->setVisible(menu.has_value());
        const QList<QAction *> actions = m_menu.actions();
        m_menu.insertAction(
            actions.value(actions.indexOf(menu ? m_afterGuestLines : m_afterLines) + 1), m_open);
        m_menu.setDefaultAction(m_open);
    }
    for (qsizetype i = 0; i < entries.size(); ++i) {
        m_guest[i]->setText(entries[i].text);
        m_guest[i]->setEnabled(entries[i].enabled);
        m_guest[i]->setChecked(entries[i].on.value_or(false));
    }
    look();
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
        if (m_program.host)
            m_program.host->setShown(true);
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

void Tray::showLines(QList<QAction *> &shown, const QStringList &lines, QAction *before)
{
    const auto escaped = [](const QString &line) {
        return QString(line).replace(u'&', QStringLiteral("&&"));
    };
    if (std::ranges::equal(shown, lines, [&](const QAction *action, const QString &line) {
            return action->text() == escaped(line);
        }))
        return;
    qDeleteAll(shown);
    shown.clear();
    for (const QString &line : lines) {
        auto *action = new QAction(escaped(line), this);
        action->setEnabled(false);
        m_menu.insertAction(before, action);
        shown.append(action);
    }
}

void Tray::look()
{
    TrayView view = m_program.look();
    QStringList lines = view.lines;
    if (!m_problem.isEmpty())
        lines << m_problem;
    showLines(m_lines, lines, m_afterLines);
    QStringList guestLines;
    if (m_program.host && m_program.host->menu()) {
        guestLines << tr("High Raven") << m_program.host->menu()->lines;
        view.lines << m_program.host->menu()->lines;
    }
    showLines(m_guestLines, guestLines, m_afterGuestLines);
    if (m_view == view)
        return;
    const bool newPicture =
        !m_view || m_view->health != view.health || m_view->withCollector != view.withCollector;
    m_view = view;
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
