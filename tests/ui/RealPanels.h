#pragma once

#include "../support/FakeChoice.h"
#include "ui/data/CollectorData.h"
#include "ui/panels/DataPanelTypes.h"
#include "ui/panels/PanelRegistry.h"
#include "ui/sessions/SessionWindows.h"

namespace highraven::testing
{

// The program's own panels, with a collector or with none. It must outlive every panel.
struct RealPanels {
    explicit RealPanels(const QString &collector = {}, const QString &token = {},
                        const Fingerprint &key = {})
        : choice(collector, token, key), data(choice, timing()), windows(data)
    {
        addDataPanels(registry, {data, windows});
    }

    // Soon tells that nothing answers.
    static CollectorClient::Timing timing()
    {
        CollectorClient::Timing timing;
        timing.firstAnswer = std::chrono::seconds(1);
        return timing;
    }

    FakeChoice choice;
    CollectorData data;
    SessionWindows windows;
    PanelRegistry registry;
};

// Every list that has chosen no layout looks like this.
inline void useLook(CollectorData &data, const SessionLook &look)
{
    SessionLayoutSet set;
    set.setDefault(set.withLook(look, QStringLiteral("Test")));
    data.layouts().change(set);
}

} // namespace highraven::testing
