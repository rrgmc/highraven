#include "tray/TrayGuest.h"

#include <QApplication>

#include <utility>

namespace highraven
{

TrayGuest::TrayGuest(Tray::Program program, const AppPaths &paths, const IconGuest::Timing &timing,
                     QObject *parent)
    : QObject(parent),
      m_menu(std::move(program)),
      m_guest(paths,
              {.menu = [this] { return m_menu.beside(); },
               .run = [this](int id, bool on) { run(id, on); }},
              timing)
{
    connect(&m_guest, &IconGuest::joined, this, &TrayGuest::joined);
    connect(&m_guest, &IconGuest::left, this, &TrayGuest::left);
}

void TrayGuest::run(int id, bool on)
{
    const ProgramMenu::Kind kind = m_menu.run(id, on);
    // The click went to another program, which has to bring this one to the front: for what an
    // entry opened, or for a dialog that the program does not end under.
    if (kind == ProgramMenu::Kind::Command ||
        (kind == ProgramMenu::Kind::Stop && QApplication::activeModalWidget()))
        m_guest.askForFront();
}

} // namespace highraven
