#pragma once

#include "../collector/TestServer.h"
#include "PanelTestHelpers.h"
#include "RealPanels.h"
#include "mirante/look/AppStyle.h"
#include "support/Wait.h"
#include "ui/data/RowModel.h"
#include "ui/rows/RowListView.h"

#include <QTimeZone>

#include <memory>

namespace highraven::testing
{

// The panels over the real collector, in this process. Its clock stands at the time when the test
// began, so that the ages are right. Its days are those of a time zone where that is about noon, so
// that today's Hours have the work of the hours before, whenever the test runs.
struct LivePanels {
    // `config` is what the collector's config.json says.
    explicit LivePanels(const TestServer::Config &config = {}) : LivePanels(config, currentTime())
    {
    }
    LivePanels(const TestServer::Config &config, Time startedAt)
        : timeZone(noonZone(startedAt)),
          server(config, timeZone),
          panels(server.place(), kToken, TestServer::identity().fingerprint())
    {
        server.board.setTime(startedAt);
    }

    Board &board() { return *server.board; }
    CollectorData &data() { return panels.data; }
    Time now() const { return server.board.time(); }
    // False when the collector did not answer.
    bool connect()
    {
        panels.data.start();
        return waitUntil([this] { return panels.data.isLive(); },
                         std::chrono::seconds(30)); // a busy computer
    }
    std::unique_ptr<mirante::PanelWidget> make(const QString &type,
                                               const QJsonObject &settings = {})
    {
        std::unique_ptr<mirante::PanelWidget> panel(
            panels.registry.type(type).createWidget(nullptr));
        panel->setSettings(settings);
        return panel;
    }

    QTimeZone timeZone; // of the collector's days and hours
    TestServer server;
    RealPanels panels;
};

} // namespace highraven::testing
