#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>

// An image file as an icon (docs/pills.md, "An icon from a file").
namespace highraven::imageicon
{

// The image at `path` in a square of `side` pixels, with clear bars where it is not square. From a
// file with several sizes it takes the one that fits best. Null for one that cannot be read.
QImage read(const QString &path, int side);

// As a look has it (PillLook::image). Empty for one that cannot be read.
QByteArray toPng(const QString &path);

// The filter of a file dialog.
QString fileFilter();

} // namespace highraven::imageicon
