#include "ui/AppTray.h"

#include <QApplication>

namespace highraven
{

AppTray::AppTray(const QString &name, Commands commands, TrayPlace place,
                 std::unique_ptr<GlobalHotkey> key, Autostart *autostart, QObject *parent)
    : QObject(parent),
      m_name(name),
      m_commands(std::move(commands)),
      m_place(std::move(place)),
      m_key(std::move(key)),
      m_autostart(autostart)
{
    connect(m_key.get(), &GlobalHotkey::activated, this, [this] { m_commands.toggle(); });
}

AppTray::~AppTray()
{
    m_tray.reset();
    lookAtQuitting();
}

QString AppTray::apply(const UiSettings &settings, bool evenWithoutKey)
{
    QString problem;
    if (!m_key->setShortcut(settings.globalKey, &problem) && !evenWithoutKey)
        return problem;
    if (!settings.needsTray()) {
        // Later: its menu may be what led here.
        if (m_tray)
            m_tray.release()->deleteLater();
        m_gaveUp = false;
    } else if (!m_tray) {
        m_gaveUp = false;
        Tray::Program program;
        program.app = App::Ui;
        program.name = m_name;
        program.look = [] { return TrayView{.health = TrayView::Health::Good, .lines = {}}; };
        program.openUi = m_commands.show;
        program.commands = {{.text = tr("&Settings..."), .run = m_commands.settings}};
        program.switches = {{.text = tr("Start when I &sign in"),
                             .state = [this]() -> std::optional<bool> {
                                 if (!m_autostart)
                                     return std::nullopt;
                                 return m_autostart->state() == Autostart::State::On;
                             },
                             .set = [this](bool on) {
                                 QString error;
                                 m_autostart->setOn(on, &error);
                                 return error;
                             }}};
        program.stopText = tr("&Quit");
        program.stop = m_commands.quit;
        m_tray = std::make_unique<Tray>(std::move(program), m_place, Tray::Timing());
        connect(m_tray.get(), &Tray::shown, this, &AppTray::lookAtQuitting);
        connect(m_tray.get(), &Tray::gaveUp, this, [this] {
            m_gaveUp = true;
            emit gaveUp();
        });
    }
    lookAtQuitting();
    return problem;
}

// While the app is hidden, closing the last window that shows, such as a message, must not end it.
void AppTray::lookAtQuitting() const
{
    QApplication::setQuitOnLastWindowClosed(!isShown());
}

} // namespace highraven
