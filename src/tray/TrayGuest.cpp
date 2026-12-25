#include "tray/TrayGuest.h"

#include <QApplication>

#include <utility>

namespace highraven
{

namespace
{

QString besideOr(const QString &beside, const QString &text)
{
    return beside.isEmpty() ? text : beside;
}

} // namespace

TrayGuest::TrayGuest(Tray::Program program, const AppPaths &paths, const IconGuest::Timing &timing,
                     QObject *parent)
    : QObject(parent),
      m_program(std::move(program)),
      m_guest(paths,
              {.menu = [this] { return menu(); }, .run = [this](int id, bool on) { run(id, on); }},
              timing)
{
    connect(&m_guest, &IconGuest::joined, this, &TrayGuest::joined);
    connect(&m_guest, &IconGuest::left, this, &TrayGuest::left);
}

// The IDs count the commands, then the switches, then the stop.
SharedMenu TrayGuest::menu() const
{
    SharedMenu menu;
    menu.lines = m_program.look().lines;
    if (!m_problem.isEmpty())
        menu.lines << m_problem;
    int id = 0;
    for (const Tray::Command &entry : m_program.commands) {
        const QString text =
            entry.changingText ? entry.changingText() : besideOr(entry.textBeside, entry.text);
        if (!text.isEmpty())
            menu.entries.append({.id = id, .text = text});
        ++id;
    }
    for (const Tray::Switch &entry : m_program.switches) {
        const std::optional<bool> on = entry.state();
        menu.entries.append({.id = id++,
                             .text = besideOr(entry.textBeside, entry.text),
                             .enabled = on.has_value(),
                             .on = on.value_or(false)});
    }
    menu.entries.append({.id = id, .text = besideOr(m_program.stopTextBeside, m_program.stopText)});
    return menu;
}

void TrayGuest::run(int id, bool on)
{
    const auto commands = static_cast<int>(m_program.commands.size());
    const auto switches = static_cast<int>(m_program.switches.size());
    if (id >= 0 && id < commands) {
        m_program.commands[id].run();
        // The click went to another program, which has to bring this one to the front.
        m_guest.askForFront();
    } else if (id >= commands && id < commands + switches) {
        m_problem = m_program.switches[id - commands].set(on);
    } else if (id == commands + switches) {
        m_program.stop();
        if (QApplication::activeModalWidget()) // which it does not end under
            m_guest.askForFront();
    }
}

} // namespace highraven
