#pragma once

#include <QJsonObject>
#include <QStringList>

namespace highraven
{

// What an icon and the first lines of its menu say.
struct TrayView {
    enum class Health {
        Good,
        Starting, // it does not know yet
        Waiting,  // it works, and something waits, such as events for a collector that is away
        Trouble,  // something is lost, or needs me
    };
    Health health = Health::Starting;
    QStringList lines;
    bool withCollector = false; // this computer has a collector, which the picture shows too

    bool operator==(const TrayView &) const = default;
};

// From what the programs answer to {"do": "status"}.
TrayView reporterView(const QJsonObject &status);
TrayView collectorView(const QJsonObject &status);

// The name and the lines, cut to what Windows shows of a tool tip (127 UTF-16 units).
QString trayToolTip(const QString &name, const TrayView &view);

} // namespace highraven
