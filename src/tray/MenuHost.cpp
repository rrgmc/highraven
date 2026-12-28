#include "tray/MenuHost.h"

#include <QJsonObject>
#include <QTimer>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr auto kMenu = "menu"_L1;
constexpr auto kRunEntry = "runEntry"_L1;
constexpr auto kSettings = "settings"_L1;

} // namespace

MenuHost::MenuHost(ProgramChannel &channel, Tray::Program program, QObject *parent)
    : QObject(parent), m_channel(&channel), m_menu(program)
{
    channel.setAction(kMenu, [this](const QJsonObject &, const ProgramChannel::Answer &answer) {
        answer({{"ok"_L1, true}, {"menu"_L1, toJson(m_menu.own())}});
    });
    channel.setAction(kRunEntry, [this](const QJsonObject &request,
                                        const ProgramChannel::Answer &answer) {
        const QJsonValue id = request.value("id"_L1);
        answer({{"ok"_L1, id.isDouble()}});
        if (!id.isDouble())
            return;
        // Later: it can end the app, or wait for the user, and the answer goes first.
        QTimer::singleShot(0, this, [this, id = id.toInt(), on = request.value("on"_L1).toBool()] {
            m_menu.run(id, on);
        });
    });
    if (!program.openSettings)
        return;
    channel.setAction(
        kSettings, [this, open = std::move(program.openSettings)](
                       const QJsonObject &request, const ProgramChannel::Answer &answer) {
            answer({{"ok"_L1, true}});
            QTimer::singleShot(0, this,
                               [open, page = request.value("page"_L1).toString()] { open(page); });
        });
}

MenuHost::~MenuHost()
{
    if (!m_channel)
        return;
    m_channel->setAction(kMenu, {});
    m_channel->setAction(kRunEntry, {});
    m_channel->setAction(kSettings, {});
}

} // namespace highraven
