#pragma once

#include "protocol/Attention.h"
#include "protocol/Notice.h"
#include "protocol/PillLook.h"
#include "protocol/Time.h"
#include "ui/data/GroupColours.h"

#include <QObject>

namespace highraven
{

// What the rows of a session list are drawn with, beside the sessions themselves. The real lists
// have it from CollectorData, and the preview of a layout from itself, without a collector.
class SessionContext : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // The time that what is shown is true for.
    virtual Time asOf() const = 0;
    // Whether what is at work goes on at this moment, as far as is known.
    virtual bool isLive() const = 0;
    // How pills look (docs/pills.md).
    virtual const PillLooks &looks() const = 0;
    // The levels and switches that the collector of these sessions has, with their names and icons.
    // Empty before they are loaded, and from a collector without them.
    virtual const AttentionChoices &attention() const = 0;
    // The colours of the groups.
    virtual const GroupColours &groupColours() const = 0;
    // The last notice of this session, while its line has the bell for it (NoticeMarks). Null for
    // none, and only good until something changes.
    virtual const Notice *noticeOf(const QString &session) const = 0;

signals:
    void clockTicked();  // twice a minute: the ages have changed
    void stateChanged(); // isLive(), or whatever else a list says of its data
    void looksChanged();
    void attentionChanged();
    void groupColoursChanged();
    void noticesChanged();
};

} // namespace highraven
