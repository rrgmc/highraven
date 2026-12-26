// Copied from src/model/IconLibrary.h and src/ui/ActionIcon.h of favdir
// (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QColor>
#include <QImage>
#include <QList>
#include <QRectF>
#include <QString>

class QPainter;

namespace highraven
{
class PillLooks;
}

// The bundled icons that a pill can have: general line icons and logos (docs/pills.md, "The icon
// set"). They are read the first time that one is needed.
namespace highraven::iconlibrary
{

struct Icon {
    QString id; // "lucide:laptop", "brand:claude"
    QString title;
    QColor color; // a logo's; none for a line icon
    QString keywords;
    bool isEvenOdd = false; // how `fill` is filled
    // Path data in a box of 24 by 24.
    QByteArrayView lines;
    QByteArrayView fill;
};

// AI tools first, then the line icons, then the other logos.
const QList<Icon> &all();

// Null for an unknown ID, such as one from a newer version.
const Icon *find(const QString &id);

// The icons that have, for every word of `text`, a word in their title or keywords that starts with
// it. The one with `text` as its title comes first, then those whose title starts with it, then
// those with it elsewhere in the title. All of them for an empty text.
QList<const Icon *> search(const QString &text);

// Images that the user took from files (PillLook::image), which paint() then knows by their IDs.
// From any thread, as paint() and imageOf().
void addImage(const QString &id, const QByteArray &png);
void addImages(const PillLooks &looks);
// Null for an ID that was not added, or an image that cannot be read.
QImage imageOf(const QString &id);

// An image keeps its colors. A line icon takes the `ink`, and so does a logo that would hardly show
// on the `ground`. False for an unknown ID, with nothing painted.
bool paint(QPainter &painter, const QRectF &rect, const QString &id, const QColor &ink,
           const QColor &ground);

} // namespace highraven::iconlibrary
