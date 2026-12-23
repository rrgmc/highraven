#pragma once

#include "protocol/Notice.h"
#include "protocol/PillLook.h"

#include <QFont>
#include <QImage>
#include <QString>

namespace highraven
{

// A notice's session as the session rows show it, for a notification: its status badge, then the
// pills of its project and computer, on one line. The systems draw a notification's text their own
// way, so this comes as a picture.
class NoticeStrip
{
public:
    // The picture is `width` wide in pixels of the screen, at `scale` of them per pixel, with the
    // parts from its left side, so that a system that stretches it to its width keeps their size.
    struct Look {
        QFont font;
        bool dark = false; // of the notification, not of the app
        qreal scale = 1;
        int width = 360;
        PillLooks looks = {}; // of the pills
    };

    static QImage draw(const Notice &notice, const Look &look);

    // Writes it into `folder` as PNG for a system that takes a file, and gives its path; empty on
    // failure or when there is nothing to draw. The names go round a few files: a notification
    // that still shows keeps its own while the next ones are written.
    static QString write(const QString &folder, const Notice &notice, const Look &look);

    static constexpr int kFiles = 16;
};

} // namespace highraven
