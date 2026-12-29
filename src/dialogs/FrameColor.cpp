// Copied from src/ui/FrameColour.cpp and IconTint.cpp of Mirante Pages, the author's own, and
// adapted. Copyright (c) 2026 rrgmc, MIT license: licenses/mirante-pages.txt
#include "dialogs/FrameColor.h"

#include "dialogs/ColorDot.h"

#include <QApplication>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QVariant>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>

namespace highraven::framecolor
{

namespace
{

constexpr char framedProperty[] = "highravenFramed";

constexpr double kHighlightContrast = 1.5; // the least of the selection with the frame
constexpr double kIconContrast = 3.0;
constexpr double kLinkContrast = 4.0;

// How far these go from the frame's color towards that of its text.
constexpr double kPlaceholder = 0.65;
constexpr double kDisabled = 0.45;
constexpr double kField = 0.14;
constexpr double kAlternate = 0.04;
constexpr double kLinkInk = 0.6; // of a link that does not stand out, from its own color

QColor mixed(const QColor &one, const QColor &other, double part)
{
    const auto mix = [part](float a, float b) { return float(a + (b - a) * part); };
    return QColor::fromRgbF(mix(one.redF(), other.redF()), mix(one.greenF(), other.greenF()),
                            mix(one.blueF(), other.blueF()));
}

double luminance(const QColor &color)
{
    const auto linear = [](double part) {
        return part <= 0.04045 ? part / 12.92 : std::pow((part + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) +
           0.0722 * linear(color.blueF());
}

// Nothing for a picture of several colors, such as a web page's icon.
std::optional<QColor> singleColor(const QPixmap &pixmap)
{
    constexpr int kLeastAlpha = 96; // the edges of a line are see-through
    constexpr int kTolerance = 24;
    const QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
    std::optional<QRgb> first;
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = line[x];
            if (qAlpha(pixel) < kLeastAlpha)
                continue;
            if (!first)
                first = pixel;
            if (std::abs(qRed(pixel) - qRed(*first)) > kTolerance ||
                std::abs(qGreen(pixel) - qGreen(*first)) > kTolerance ||
                std::abs(qBlue(pixel) - qBlue(*first)) > kTolerance)
                return std::nullopt;
        }
    }
    return first ? std::optional(QColor(*first)) : std::nullopt;
}

} // namespace

const QStringList &presets()
{
    static const QStringList colors{
        QStringLiteral("#fae59a"), // yellow
        QStringLiteral("#fbdfc4"), // peach
        QStringLiteral("#f8d8da"), // rose
        QStringLiteral("#e4dbf5"), // lavender
        QStringLiteral("#d0e2f7"), // blue
        QStringLiteral("#cbe8e3"), // teal
        QStringLiteral("#d8eaca"), // green
        QStringLiteral("#e5e2d8"), // sand
        QStringLiteral("#2c3b57"), // navy
        QStringLiteral("#2e4a41"), // forest
        QStringLiteral("#4a3551"), // plum
    };
    return colors;
}

double contrast(const QColor &one, const QColor &other)
{
    const auto [darker, lighter] = std::minmax({luminance(one), luminance(other)});
    return (lighter + 0.05) / (darker + 0.05);
}

QColor textOn(const QColor &color)
{
    return contrast(color, Qt::white) > contrast(color, Qt::black) ? Qt::white : Qt::black;
}

QColor fieldColor(const QColor &color)
{
    return mixed(color, textOn(color), kField);
}

QPalette palette(const QPalette &app, const QColor &color)
{
    if (!color.isValid())
        return app;
    const QColor text = textOn(color);
    const bool isHighlightSeen =
        contrast(app.color(QPalette::Active, QPalette::Highlight), color) >= kHighlightContrast;
    QPalette result = app;
    for (const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        result.setColor(group, QPalette::Window, color);
        for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
            result.setColor(group, role,
                            group == QPalette::Disabled ? mixed(color, text, kDisabled) : text);
        result.setColor(group, QPalette::PlaceholderText, mixed(color, text, kPlaceholder));
        if (!isHighlightSeen) {
            result.setColor(group, QPalette::Highlight, text);
            result.setColor(group, QPalette::HighlightedText, color);
        }
    }
    return result;
}

void setColor(QWidget *widget, const QColor &color)
{
    widget->setProperty(framedProperty, color.isValid());
    // An empty palette takes each color from the parent again.
    widget->setPalette(color.isValid() ? palette(QApplication::palette(), color) : QPalette());
}

void setGround(QWidget *widget, const QColor &color)
{
    setColor(widget, color);
    if (!color.isValid())
        return;
    QPalette ground = widget->palette();
    const QColor text = textOn(color);
    for (const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        ground.setColor(group, QPalette::Base, color);
        ground.setColor(group, QPalette::AlternateBase, mixed(color, text, kAlternate));
        if (const QColor link = ground.color(group, QPalette::Link);
            contrast(link, color) < kLinkContrast)
            ground.setColor(group, QPalette::Link, mixed(link, text, kLinkInk));
    }
    widget->setPalette(ground);
}

bool isFramed(const QWidget *widget)
{
    for (; widget; widget = widget->isWindow() ? nullptr : widget->parentWidget()) {
        if (const QVariant framed = widget->property(framedProperty); framed.isValid())
            return framed.toBool();
    }
    return false;
}

QIcon tinted(const QIcon &icon, const QSize &size, qreal dpr, const QColor &color)
{
    QPixmap pixmap = icon.pixmap(size, dpr);
    QPainter painter(&pixmap);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(QRect(QPoint(), pixmap.size()), color);
    painter.end();
    return QIcon(pixmap);
}

QIcon readableIcon(const QIcon &icon, const QSize &size, qreal dpr, const QPalette &palette)
{
    if (icon.isNull() || icons::isColorDot(icon))
        return icon;
    const std::optional<QColor> color = singleColor(icon.pixmap(size, dpr));
    if (!color || contrast(*color, palette.color(QPalette::Window)) >= kIconContrast)
        return icon;
    return tinted(icon, size, dpr, palette.color(QPalette::Active, QPalette::WindowText));
}

} // namespace highraven::framecolor
