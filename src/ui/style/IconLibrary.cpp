// Copied from src/model/IconLibrary.cpp and src/ui/ActionIcon.cpp of favdir
// (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "ui/style/IconLibrary.h"

#include "protocol/PillLook.h"

#include <QCache>
#include <QFile>
#include <QHash>
#include <QMutex>
#include <QPainter>
#include <QStringList>
#include <QSvgRenderer>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

// The resources of a static library are not registered by themselves, and the macro cannot be used
// in a namespace.
static void initPillIcons()
{
    Q_INIT_RESOURCE(pillicons);
}

namespace highraven::iconlibrary
{

using namespace Qt::StringLiterals;

namespace
{

// Below this contrast with what is behind it, a logo takes the ink.
constexpr double kLeastContrast = 1.8;
constexpr int kKept = 256; // drawings, each for one color

// Whether a word of `text` starts with `start`: "git" is in "Git branch", not in "digit".
bool hasWordStart(const QString &text, const QString &start)
{
    qsizetype at = text.indexOf(start, 0, Qt::CaseInsensitive);
    while (at > 0 && text.at(at - 1).isLetterOrNumber())
        at = text.indexOf(start, at + 1, Qt::CaseInsensitive);
    return at >= 0;
}

QList<Icon> read()
{
    initPillIcons();
    QFile file(u":/pills/icons.tsv"_s);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    static const QByteArray data = file.readAll(); // the paths of the icons point into it

    QList<Icon> icons;
    icons.reserve(data.count('\n'));
    for (qsizetype start = 0; start < data.size();) {
        const qsizetype newline = data.indexOf('\n', start);
        const qsizetype end = newline < 0 ? data.size() : newline;
        // ID, title, color, keywords, rule, lines, fill
        std::array<QByteArrayView, 7> fields;
        qsizetype from = start;
        for (size_t i = 0; i < fields.size(); ++i) {
            const qsizetype tab = i + 1 < fields.size() ? data.indexOf('\t', from) : end;
            if (tab < 0 || tab > end)
                break;
            fields[i] = QByteArrayView(data).sliced(from, tab - from);
            from = tab + 1;
        }
        start = end + 1;
        if (fields[5].isEmpty() && fields[6].isEmpty())
            continue;
        icons.append(
            {QString::fromUtf8(fields[0]), QString::fromUtf8(fields[1]),
             fields[2].isEmpty() ? QColor() : QColor(u'#' + QString::fromLatin1(fields[2])),
             QString::fromUtf8(fields[3]), fields[4] == "evenodd", fields[5], fields[6]});
    }
    return icons;
}

QByteArray svgOf(const Icon &icon, const QColor &color)
{
    const QByteArray name = color.name(QColor::HexRgb).toLatin1();
    QByteArray svg = R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">)";
    if (!icon.fill.isEmpty()) {
        svg += "<path fill=\"" + name + '"' + (icon.isEvenOdd ? " fill-rule=\"evenodd\"" : "") +
               " d=\"" + icon.fill.toByteArray() + "\"/>";
    }
    if (!icon.lines.isEmpty()) {
        svg += "<path fill=\"none\" stroke=\"" + name +
               "\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\" d=\"" +
               icon.lines.toByteArray() + "\"/>";
    }
    return svg + "</svg>";
}

// The relative luminance of WCAG 2, from 0 (black) to 1 (white).
double luminance(const QColor &color)
{
    const auto channel = [](double value) {
        return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(color.redF()) + 0.7152 * channel(color.greenF()) +
           0.0722 * channel(color.blueF());
}

double contrast(const QColor &a, const QColor &b)
{
    const auto [low, high] = std::minmax({luminance(a), luminance(b)});
    return (high + 0.05) / (low + 0.05);
}

struct Images {
    QMutex mutex;
    QHash<QString, QImage> byId;
};

// Those of the user, few and small: they stay until the program ends.
Images &images()
{
    static Images all;
    return all;
}

} // namespace

const QList<Icon> &all()
{
    static const QList<Icon> icons = read();
    return icons;
}

const Icon *find(const QString &id)
{
    if (id.isEmpty())
        return nullptr;
    static const QHash<QString, const Icon *> byId = [] {
        QHash<QString, const Icon *> index;
        index.reserve(all().size());
        for (const Icon &icon : all())
            index.insert(icon.id, &icon);
        return index;
    }();
    return byId.value(id);
}

QList<const Icon *> search(const QString &text)
{
    const QString phrase = text.simplified();
    const QStringList words = phrase.split(u' ', Qt::SkipEmptyParts);

    enum Rank { SameTitle, TitleStart, InTitle, Elsewhere, RankCount };
    std::array<QList<const Icon *>, RankCount> ranked;
    for (const Icon &icon : all()) {
        const bool matches = std::ranges::all_of(words, [&icon](const QString &word) {
            return hasWordStart(icon.title, word) || hasWordStart(icon.keywords, word);
        });
        if (!matches)
            continue;
        const qsizetype at = icon.title.indexOf(phrase, 0, Qt::CaseInsensitive);
        const Rank rank = at < 0                               ? Elsewhere
                          : at > 0                             ? InTitle
                          : icon.title.size() == phrase.size() ? SameTitle
                                                               : TitleStart;
        ranked[rank].append(&icon);
    }
    QList<const Icon *> found;
    for (const QList<const Icon *> &part : ranked)
        found += part;
    return found;
}

void addImages(const PillLooks &looks)
{
    for (const ChosenLook &chosen : looks.all()) {
        if (!chosen.look.image.isEmpty())
            addImage(chosen.look.icon, chosen.look.image);
    }
}

void addImage(const QString &id, const QByteArray &png)
{
    Images &all = images();
    const QMutexLocker lock(&all.mutex);
    if (all.byId.contains(id))
        return;
    all.byId.insert(id, QImage::fromData(png, "PNG"));
}

QImage imageOf(const QString &id)
{
    if (!PillLook::isImageId(id))
        return {};
    Images &all = images();
    const QMutexLocker lock(&all.mutex);
    return all.byId.value(id);
}

bool paint(QPainter &painter, const QRectF &rect, const QString &id, const QColor &ink,
           const QColor &ground)
{
    if (const QImage image = imageOf(id); !image.isNull()) {
        const qreal side = std::min(rect.width(), rect.height());
        QRectF place(0, 0, side, side);
        place.moveCenter(rect.center());
        painter.save();
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        // Drawn from a copy of about its size: a painter alone makes a much smaller one rough.
        const int pixels = qCeil(side * painter.device()->devicePixelRatio());
        painter.drawImage(
            place, pixels * 2 <= image.width()
                       ? image.scaled(pixels, pixels, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                       : image);
        painter.restore();
        return true;
    }
    const Icon *icon = find(id);
    if (!icon)
        return false;
    const bool ownColor = icon->color.isValid() && contrast(icon->color, ground) >= kLeastContrast;
    const QColor color = ownColor ? icon->color : ink;

    // One for each thread: the pictures of the notifications are not painted in the main one.
    thread_local QCache<std::pair<QString, QRgb>, QSvgRenderer> drawings(kKept);
    const std::pair key(id, color.rgb());
    QSvgRenderer *drawing = drawings.object(key);
    if (!drawing) {
        drawing = new QSvgRenderer(svgOf(*icon, color));
        drawings.insert(key, drawing);
    }
    const qreal side = std::min(rect.width(), rect.height());
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    drawing->render(&painter, QRectF(rect.x() + (rect.width() - side) / 2,
                                     rect.y() + (rect.height() - side) / 2, side, side));
    painter.restore();
    return true;
}

} // namespace highraven::iconlibrary
