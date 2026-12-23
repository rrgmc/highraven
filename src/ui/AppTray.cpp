#include "ui/AppTray.h"

#include "notices/Notices.h"

#include <QApplication>

namespace highraven
{

AppTray::AppTray(const QString &name, Commands commands, TrayPlace place,
                 std::unique_ptr<GlobalHotkey> key, std::unique_ptr<GlobalHotkey> nextKey,
                 Autostart *autostart, Notices *notices, QObject *parent)
    : QObject(parent),
      m_name(name),
      m_commands(std::move(commands)),
      m_place(std::move(place)),
      m_key(std::move(key)),
      m_nextKey(std::move(nextKey)),
      m_autostart(autostart),
      m_notices(notices)
{
    connect(m_key.get(), &GlobalHotkey::activated, this, [this] { m_commands.toggle(); });
    connect(m_nextKey.get(), &GlobalHotkey::activated, this, [this] { m_commands.next(); });
}

AppTray::~AppTray()
{
    m_tray.reset();
    lookAtQuitting();
}

QString AppTray::takeKeys(const UiSettings &settings, bool evenWithoutKey)
{
    const QKeySequence before = m_key->shortcut();
    const QKeySequence nextBefore = m_nextKey->shortcut();
    if (settings.globalKey == before && settings.nextKey == nextBefore)
        return {};
    if (!settings.globalKey.isEmpty() && settings.globalKey == settings.nextKey) {
        if (evenWithoutKey)
            m_key->setShortcut(settings.globalKey);
        return tr("The two keys must not be the same.");
    }
    // Both go first, as the new one of one can be the old one of the other.
    m_key->setShortcut({});
    m_nextKey->setShortcut({});
    QString problem;
    QString nextProblem;
    m_key->setShortcut(settings.globalKey, &problem);
    m_nextKey->setShortcut(settings.nextKey, &nextProblem);
    if (problem.isEmpty())
        problem = nextProblem;
    if (!problem.isEmpty() && !evenWithoutKey) {
        m_key->setShortcut({});
        m_nextKey->setShortcut({});
        m_key->setShortcut(before);
        m_nextKey->setShortcut(nextBefore);
    }
    return problem;
}

QString AppTray::apply(const UiSettings &settings, bool evenWithoutKey)
{
    const QString problem = takeKeys(settings, evenWithoutKey);
    if (!problem.isEmpty() && !evenWithoutKey)
        return problem;
    if (!settings.needsTray()) {
        // Later: its menu may be what led here.
        if (m_tray)
            m_tray.release()->deleteLater();
        m_gaveUp = false;
    } else if (!m_tray) {
        m_gaveUp = false;
        m_tray = std::make_unique<Tray>(program(), m_place, Tray::Timing());
        connect(m_tray.get(), &Tray::shown, this, &AppTray::lookAtQuitting);
        connect(m_tray.get(), &Tray::gaveUp, this, [this] {
            m_gaveUp = true;
            emit gaveUp();
        });
    }
    lookAtQuitting();
    return problem;
}

Tray::Program AppTray::program() const
{
    Tray::Program program;
    program.app = App::Ui;
    program.name = m_name;
    program.look = [notices = m_notices] {
        TrayView view{.health = TrayView::Health::Good, .lines = {}};
        if (notices && notices->isOn() && notices->system() == Notifier::Setting::Off)
            view.lines << tr("Notifications are off in the system's settings");
        return view;
    };
    program.openUi = m_commands.show;
    program.commands = {{.text = tr("&Settings..."), .run = m_commands.settings}};
    if (m_notices) {
        program.switches.append({.text = tr("Show &notifications"),
                                 .state = [notices = m_notices]() -> std::optional<bool> {
                                     if (!notices->canShow())
                                         return std::nullopt;
                                     return notices->isOn();
                                 },
                                 .set =
                                     [notices = m_notices](bool on) {
                                         QString error;
                                         notices->setOn(on, &error);
                                         return error;
                                     }});
    }
    program.switches.append({.text = tr("Start when I &sign in"),
                             .state = [autostart = m_autostart]() -> std::optional<bool> {
                                 if (!autostart)
                                     return std::nullopt;
                                 return autostart->state() == Autostart::State::On;
                             },
                             .set =
                                 [autostart = m_autostart](bool on) {
                                     QString error;
                                     autostart->setOn(on, &error);
                                     return error;
                                 }});
    program.stopText = tr("&Quit");
    program.stop = m_commands.quit;
    return program;
}

// While the app is hidden, closing the last window that shows, such as a message, must not end it.
void AppTray::lookAtQuitting() const
{
    QApplication::setQuitOnLastWindowClosed(!isShown());
}

} // namespace highraven
