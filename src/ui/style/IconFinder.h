// Copied from src/model/IconFinder.h of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#pragma once

#include <QList>
#include <QSize>
#include <QString>
#include <QStringList>

// Looks for image files in a folder that are likely its icon: files named like icon, logo or
// favicon (or launcher, as Android names it), files in folders named that way (and mipmap), and
// files named after the folder itself. Ranks them by name, format, depth and pixel size. Besides
// the image formats, it reads Android's XML vector drawables and adaptive icons (AndroidIcon).
// Nothing in it knows any particular project layout.
namespace highraven::iconfinder
{

// Absolute paths of the candidates, best first. The search goes a few levels deep, skips hidden
// folders and the usual build and dependency folders, and stops after a fixed amount of work,
// so a huge folder costs no more than a small one.
QStringList find(const QString &folder, int limit = 30);

// The size of each image in the file, in the order of QImageReader's image numbers (one for most
// formats, several for .ico and .icns); invalid for an image that cannot be read. Formats that
// do not tell the size up front (ICNS) are decoded to learn it.
QList<QSize> imageSizes(const QString &path);

// The image formats a candidate may have: the icon formats Qt can read here.
QStringList readableSuffixes();

} // namespace highraven::iconfinder
