#include "tray/ProgramMenu.h"

namespace highraven
{

SharedMenu ProgramMenu::own() const
{
    SharedMenu own = menu(false);
    own.lines.prepend(m_program.title());
    own.entries.removeLast();
    return own;
}

SharedMenu ProgramMenu::beside() const
{
    return menu(true);
}

// The IDs count the commands, then the switches, then the stop.
SharedMenu ProgramMenu::menu(bool isBeside) const
{
    const auto named = [isBeside](const QString &text, const QString &textBeside) {
        return isBeside && !textBeside.isEmpty() ? textBeside : text;
    };
    SharedMenu menu;
    menu.lines = m_program.look().lines;
    if (!m_problem.isEmpty())
        menu.lines << m_problem;
    int id = 0;
    for (const Tray::Command &entry : m_program.commands) {
        const QString text =
            entry.changingText ? entry.changingText() : named(entry.text, entry.textBeside);
        if (!text.isEmpty())
            menu.entries.append({.id = id, .text = text});
        ++id;
    }
    for (const Tray::Switch &entry : m_program.switches) {
        const std::optional<bool> on = entry.state();
        menu.entries.append({.id = id++,
                             .text = named(entry.text, entry.textBeside),
                             .enabled = on.has_value(),
                             .on = on.value_or(false)});
    }
    menu.entries.append({.id = id, .text = named(m_program.stopText, m_program.stopTextBeside)});
    return menu;
}

ProgramMenu::Kind ProgramMenu::run(int id, bool on)
{
    const auto commands = static_cast<int>(m_program.commands.size());
    const auto switches = static_cast<int>(m_program.switches.size());
    if (id >= 0 && id < commands) {
        m_program.commands[id].run();
        return Kind::Command;
    }
    if (id >= commands && id < commands + switches) {
        m_problem = m_program.switches[id - commands].set(on);
        return Kind::Switch;
    }
    if (id == commands + switches) {
        m_program.stop();
        return Kind::Stop;
    }
    return Kind::Unknown;
}

} // namespace highraven
