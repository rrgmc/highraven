#pragma once

#include "protocol/Notice.h"
#include "protocol/PillLook.h"

#include <QColor>
#include <QImage>
#include <QRectF>
#include <QString>

class QPainter;

namespace highraven
{

// The square picture beside the text of a notification: the notice's project, with its status as a
// badge at a corner. The project has the icon chosen for its pill (docs/pills.md), or its initials.
// The phone apps draw the same: a change here is one there.
class NoticePicture
{
public:
    static QImage draw(const Notice &notice, const PillLooks &looks);

    // Writes it into `folder` as PNG, and gives its path; empty on failure. The names go round a
    // few files: a notification that still shows keeps its own while the next ones are written.
    static QString write(const QString &folder, const Notice &notice, const PillLooks &looks);

    // The project alone, in the middle of a square of any size, as a session list has it. `icon` is
    // the one chosen for its pill, or empty.
    static void paintProject(QPainter &painter, const QRectF &rect, const QString &project,
                             const QString &icon);

    // "PA" of "example/personal-assistant", "SH" of "example/shop".
    static QString initials(const QString &project);
    // Always the same for one name, on every computer.
    static QColor projectColor(const QString &project);

    static constexpr int kSide = 256; // in pixels: the systems show it 32 to 64 points wide
    static constexpr int kFiles = 16;
};

} // namespace highraven
