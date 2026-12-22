#pragma once

#include "platform/core/AppPaths.h"

#include <QStringList>

#include <optional>

namespace highraven
{

// The commands of highraven-collector for its paired machines, for a computer without a display.
// They speak to the running collector, print to stdout, and give the exit code: 0 when done, 1 when
// not. Each needs a QCoreApplication.

// "pair": opens pairing, shows the number, and asks whether it is the same on the machine.
int pairAMachine(const AppPaths &paths);
// What "pair" writes for a phone or tablet: the QR code of the link, or else why there is none. For
// a terminal of so many columns; nothing when stdout is no terminal.
QStringList pairingCodeLines(const QString &link, std::optional<int> columns);
// "machines"
int printMachines(const AppPaths &paths);
// What "machines <change> <number or name>" does to one.
enum class MachineChange {
    Remove,         // "remove"
    AllowSecondary, // "allow-secondary": its collector may be a secondary of this one
    DenySecondary,  // "deny-secondary": takes that back, or refuses it
};
// The change that a word of the command names.
std::optional<MachineChange> machineChangeOf(const QString &word);
int changeMachine(const AppPaths &paths, MachineChange change, const QString &which);
// "step-down <number or name> [secondary|off|refuse]": this collector's owner answers the machine
// whose collector asks to take its place (docs/protocol.md, "Stepping down"). Without the last
// word it becomes a secondary of that one, or Off when no Watcher beside it reports to it.
int stepDown(const AppPaths &paths, const QString &which, const QString &then);
// Whether that is a last word that stepDown() takes.
bool isStepDownAnswer(const QString &word);

} // namespace highraven
