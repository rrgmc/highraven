#pragma once

#include <QImage>
#include <QString>

namespace highraven
{

// The picture beside a notification: a disc in the colour of what the notice is about, with a mark
// in it ("?" for a question, a cross for a failed check, a tick for a merge). Drawn in code like
// the app icons, so that the notifications look like the rest of the app.
QImage noticePicture(const QString &kind, int size);

// Writes the picture of a kind into `folder` as PNG, for a system that takes a file, and gives its
// path; empty on failure. One file per kind, written again each time, so a new version's drawing
// replaces the last. A kind this version does not know gets the plain one.
QString writeNoticePicture(const QString &folder, const QString &kind);

} // namespace highraven
