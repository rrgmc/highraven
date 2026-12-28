// readImage() is copied from src/ui/FolderIcon.cpp of favdir (https://github.com/rrgmc/favdir), and
// adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "ui/style/ImageIcon.h"

#include "protocol/PillLook.h"
#include "ui/style/AndroidIcon.h"
#include "ui/style/IconFinder.h"
#include "ui/style/ImageFile.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QImageReader>
#include <QPainter>

#include <algorithm>

namespace highraven::imageicon
{

using namespace Qt::StringLiterals;

namespace
{

// Reads the image (or draws an Android XML icon), picking from a file with several sizes (.ico,
// .icns) the smallest one that is at least `target` pixels, or else the largest.
QImage readImage(const QString &path, int target)
{
    if (path.endsWith(".xml"_L1, Qt::CaseInsensitive))
        return androidicon::render(path, target);
    ImageFile file(path);
    QImageReader &reader = file.reader();
    reader.setAutoTransform(true);
    if (reader.imageCount() > 1) {
        const QList<QSize> sizes = iconfinder::imageSizes(path);
        int best = -1;
        int bestSide = 0;
        for (int i = 0; i < sizes.size(); ++i) {
            const int side = std::min(sizes.at(i).width(), sizes.at(i).height());
            const bool better = best < 0 || (bestSide < target ? side > bestSide
                                                               : side >= target && side < bestSide);
            if (side > 0 && better) {
                best = i;
                bestSide = side;
            }
        }
        reader.jumpToImage(std::max(best, 0));
    }
    // Vector images are sharp at any size when asked for it up front.
    const QSize natural = reader.size();
    if (reader.format() == "svg" && natural.isValid() && !natural.isEmpty())
        reader.setScaledSize(natural.scaled(target, target, Qt::KeepAspectRatio));
    return reader.read();
}

} // namespace

QImage read(const QString &path, int side)
{
    const QImage image = readImage(path, side);
    if (image.isNull())
        return {};
    const QImage fitted = image.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QImage square(side, side, QImage::Format_ARGB32_Premultiplied);
    square.fill(Qt::transparent);
    QPainter painter(&square);
    painter.drawImage((side - fitted.width()) / 2, (side - fitted.height()) / 2, fitted);
    painter.end();
    return square;
}

QByteArray toPng(const QString &path)
{
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    const QImage image = read(path, PillLook::kImageSide);
    return !image.isNull() && image.save(&buffer, "PNG") && PillLook::isImage(png) ? png
                                                                                   : QByteArray();
}

QString fileFilter()
{
    QStringList patterns;
    for (const QString &suffix : iconfinder::readableSuffixes())
        patterns.append("*."_L1 + suffix);
    patterns.append(u"*.xml"_s); // Android's vector drawables and adaptive icons
    return QCoreApplication::translate("ImageIcon", "Images (%1)").arg(patterns.join(u' ')) +
           ";;"_L1 + QCoreApplication::translate("ImageIcon", "All files (*)");
}

} // namespace highraven::imageicon
