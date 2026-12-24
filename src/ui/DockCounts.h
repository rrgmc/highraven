#pragma once

#include "protocol/SessionFilter.h"

#include <QJsonObject>
#include <QObject>

namespace highraven
{

class CollectorData;

// A number on the app's icon in the Dock of macOS: how many sessions its filter lets in
// (docs/design.md, "The numbers on the Dock icon").
struct DockCount {
    bool isOn = false;
    SessionFilter filter = {};

    bool operator==(const DockCount &) const = default;
};

struct DockCounts {
    DockCount left;
    DockCount right;

    // The sessions that need input at the right. The left one is off, and set to those whose pull
    // request waits for the user.
    static DockCounts standard();
    // {"left": {"on": true, "filter": {...}}, "right": ...}. What is missing is the standard one.
    static DockCounts fromJson(const QJsonObject &json);
    // With the keys of `stored` that this version does not know.
    QJsonObject toJson(const QJsonObject &stored) const;

    bool operator==(const DockCounts &) const = default;
};

// Counts the sessions of the UI's copy. The archived ones never count, nor does one whose level
// keeps it out of the way (Session::isApart()), unless the filter asks for a level. The quick
// filters and the search change nothing. While the collector does not answer, the numbers stay as
// they were, as in the panels.
class DockCounter : public QObject
{
    Q_OBJECT

public:
    explicit DockCounter(const CollectorData &data, QObject *parent = nullptr);

    void setCounts(const DockCounts &counts);
    int left() const { return m_left; }
    int right() const { return m_right; }

signals:
    // Zero is also a number that is off.
    void changed(int left, int right);

private:
    void count();

    const CollectorData &m_data;
    DockCounts m_counts;
    int m_left = 0;
    int m_right = 0;
};

} // namespace highraven
