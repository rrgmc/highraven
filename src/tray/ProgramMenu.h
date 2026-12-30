#pragma once

#include "platform/channel/SharedMenu.h"
#include "tray/Tray.h"

namespace highraven
{

// The menu of a program's icon, for another program that shows it and sends back the clicks.
// What an entry says and does comes from the same Tray::Program as in the icon.
class ProgramMenu
{
public:
    enum class Kind { Command, Switch, Stop, Unknown };

    explicit ProgramMenu(Tray::Program program) : m_program(std::move(program)) {}

    // As in the program's own icon, with its title as the first line, for the menu bar of another
    // program. Without the stop: there it would seem to be about that other program.
    SharedMenu own() const;
    // As it is in the icon of another program, under names that say whose the entries are.
    SharedMenu beside() const;
    // `on` is for a switch: what it becomes. Gives what kind of entry it was.
    Kind run(int id, bool on);

private:
    SharedMenu menu(bool isBeside) const;

    const Tray::Program m_program;
    QString m_problem; // with the last switch
};

} // namespace highraven
