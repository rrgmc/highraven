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
    explicit RealPanels(const QUrl &collector = {}, const QString &token = {})
        : choice(collector, token), data(choice), windows(data)
    {
        addDataPanels(registry, {data, windows});
    }

    FakeChoice choice;
    CollectorData data;
    SessionWindows windows;
    PanelRegistry registry;
};

} // namespace highraven::testing
