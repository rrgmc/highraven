// Copied from src/model/AndroidIcon.cpp of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "ui/style/AndroidIcon.h"

#include "ui/style/ImageFile.h"

#include <QBuffer>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QRectF>
#include <QXmlStreamReader>

#include <optional>
#include <vector>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qint64 kMaxXmlSize = 1 << 20; // resource files are small; bigger ones are not icons
constexpr int kMaxReferenceDepth = 8;   // nested @color and @drawable references followed
constexpr double kAdaptiveSize = 108;   // an adaptive icon layer, in dp
constexpr double kAdaptiveVisible = 72; // the part of it a launcher shows
constexpr double kAdaptiveRadius = 16;  // corner radius of the shape it is shown in

// One XML element, with its attributes by local name ("android:fillColor" is "fillColor").
struct Node {
    QString name;
    QHash<QString, QString> attrs;
    std::vector<Node> children;
    QString text;

    QString attr(const QString &key) const { return attrs.value(key); }
};

// Reads the element the reader stands on, up to its end.
bool readNode(QXmlStreamReader &xml, Node &node)
{
    node.name = xml.name().toString();
    for (const QXmlStreamAttribute &a : xml.attributes())
        node.attrs.insert(a.name().toString(), a.value().toString());
    while (!xml.atEnd()) {
        switch (xml.readNext()) {
        case QXmlStreamReader::StartElement:
            node.children.emplace_back();
            if (!readNode(xml, node.children.back()))
                return false;
            break;
        case QXmlStreamReader::Characters:
            node.text += xml.text();
            break;
        case QXmlStreamReader::EndElement:
            return true;
        default:
            break;
        }
    }
    return false;
}

std::optional<Node> readXml(const QString &path)
{
    QFile file(path);
    if (file.size() > kMaxXmlSize || !file.open(QIODevice::ReadOnly))
        return std::nullopt;
    QXmlStreamReader xml(&file);
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement) {
            Node root;
            if (readNode(xml, root) && !xml.hasError())
                return root;
            return std::nullopt;
        }
    }
    return std::nullopt;
}

QString number(double value)
{
    return QString::number(value, 'g', 6);
}

// "108dp", "24", "1.5" and the like; `fallback` for anything else, such as @dimen references.
double dimension(const QString &text, double fallback)
{
    QString s = text.trimmed();
    while (!s.isEmpty() && s.back().isLetter())
        s.chop(1);
    bool ok = false;
    const double value = s.toDouble(&ok);
    return ok ? value : fallback;
}

double attrNumber(const Node &node, const QString &key, double fallback)
{
    return dimension(node.attr(key), fallback);
}

// #RGB, #ARGB, #RRGGBB and #AARRGGBB.
QColor hexColor(const QString &text)
{
    const QString s = text.trimmed();
    if (!s.startsWith(u'#'))
        return {};
    const QString hex = s.mid(1);
    bool ok = false;
    const quint32 v = hex.toUInt(&ok, 16);
    if (!ok)
        return {};
    const auto nibble = [v](int shift) { return int((v >> shift) & 0xF) * 17; };
    const auto byte = [v](int shift) { return int((v >> shift) & 0xFF); };
    switch (hex.size()) {
    case 3:
        return QColor(nibble(8), nibble(4), nibble(0));
    case 4:
        return QColor(nibble(8), nibble(4), nibble(0), nibble(12));
    case 6:
        return QColor(byte(16), byte(8), byte(0));
    case 8:
        return QColor(byte(16), byte(8), byte(0), byte(24));
    default:
        return {};
    }
}

QString svgColor(const QColor &color)
{
    return color.name(QColor::HexRgb);
}

// What a fill or stroke attribute of the SVG says: a colour or a gradient, and its opacity.
struct Paint {
    QString value = u"none"_s;
    double opacity = 1;
    bool isNone() const { return value == "none"_L1; }
};

class Converter
{
public:
    explicit Converter(const QString &path)
        : m_res(QFileInfo(path).absoluteDir().absoluteFilePath(u".."_s))
    {
    }

    QByteArray document(const QString &path)
    {
        const std::optional<Node> root = readXml(path);
        if (!root)
            return {};
        QString body;
        double width = 0;
        double height = 0;
        QString viewBox;
        if (root->name == "adaptive-icon"_L1) {
            const QRectF full(0, 0, kAdaptiveSize, kAdaptiveSize);
            const QString foreground = layer(*root, u"foreground"_s, full);
            if (foreground.isEmpty())
                return {};
            const double inset = (kAdaptiveSize - kAdaptiveVisible) / 2;
            m_defs += QStringLiteral("<clipPath id=\"launcher-shape\"><rect x=\"%1\" y=\"%1\" "
                                     "width=\"%2\" height=\"%2\" rx=\"%3\" ry=\"%3\"/></clipPath>")
                          .arg(number(inset), number(kAdaptiveVisible), number(kAdaptiveRadius));
            body = QStringLiteral("<g clip-path=\"url(#launcher-shape)\">%1%2</g>")
                       .arg(layer(*root, u"background"_s, full), foreground);
            width = height = kAdaptiveVisible;
            viewBox = u"%1 %1 %2 %2"_s.arg(number(inset), number(kAdaptiveVisible));
        } else if (root->name == "vector"_L1) {
            const double vw = attrNumber(*root, u"viewportWidth"_s, 0);
            const double vh = attrNumber(*root, u"viewportHeight"_s, 0);
            body = vector(*root, QRectF(0, 0, vw, vh));
            width = attrNumber(*root, u"width"_s, vw);
            height = attrNumber(*root, u"height"_s, vh);
            viewBox = u"0 0 %1 %2"_s.arg(number(vw), number(vh));
        }
        if (body.isEmpty() || width <= 0 || height <= 0)
            return {};
        return QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" "
                              "xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"%1\" "
                              "height=\"%2\" viewBox=\"%3\"><defs>%4</defs>%5</svg>")
            .arg(number(width), number(height), viewBox, m_defs, body)
            .toUtf8();
    }

private:
    // The background or foreground of an adaptive icon: a reference or an element inside it.
    QString layer(const Node &icon, const QString &name, const QRectF &box)
    {
        for (const Node &child : icon.children) {
            if (child.name != name)
                continue;
            if (!child.attr(u"drawable"_s).isEmpty())
                return reference(child.attr(u"drawable"_s), box);
            if (!child.children.empty())
                return element(child.children.front(), box);
        }
        return {};
    }

    // A drawable or colour reference drawn into `box`.
    QString reference(const QString &ref, const QRectF &box)
    {
        const QColor c = color(ref);
        if (c.isValid())
            return rect(box, c);
        for (const QString &type : {u"drawable"_s, u"mipmap"_s}) {
            const QString prefix = u'@' + type + u'/';
            if (ref.startsWith(prefix))
                return file(resourceFile(type, ref.mid(prefix.size())), box);
        }
        return {};
    }

    QString file(const QString &path, const QRectF &box)
    {
        if (path.isEmpty() || m_depth >= kMaxReferenceDepth)
            return {};
        if (QFileInfo(path).suffix().compare("xml"_L1, Qt::CaseInsensitive) != 0)
            return image(path, box);
        const std::optional<Node> root = readXml(path);
        if (!root)
            return {};
        ++m_depth;
        const QString result = element(*root, box);
        --m_depth;
        return result;
    }

    // A drawable element: the kinds a launcher icon layer is made of.
    QString element(const Node &node, const QRectF &box)
    {
        if (node.name == "vector"_L1)
            return vector(node, box);
        if (node.name == "inset"_L1)
            return inset(node, box);
        if (node.name == "shape"_L1)
            return shape(node, box);
        if (node.name == "color"_L1)
            return rect(box, color(node.attr(u"color"_s)));
        if (node.name == "bitmap"_L1)
            return reference(node.attr(u"src"_s), box);
        if (node.name == "layer-list"_L1) {
            QString result;
            for (const Node &item : node.children) {
                if (item.name != "item"_L1)
                    continue;
                const QRectF inner = box.adjusted(
                    attrNumber(item, u"left"_s, 0), attrNumber(item, u"top"_s, 0),
                    -attrNumber(item, u"right"_s, 0), -attrNumber(item, u"bottom"_s, 0));
                if (!item.attr(u"drawable"_s).isEmpty())
                    result += reference(item.attr(u"drawable"_s), inner);
                else if (!item.children.empty())
                    result += element(item.children.front(), inner);
            }
            return result;
        }
        return {};
    }

    QString rect(const QRectF &box, const QColor &c, double radius = 0)
    {
        if (!c.isValid() || c.alpha() == 0)
            return {};
        QString corners;
        if (radius > 0)
            corners = QStringLiteral(" rx=\"%1\" ry=\"%1\"").arg(number(radius));
        return QStringLiteral("<rect x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\"%5 fill=\"%6\" "
                              "fill-opacity=\"%7\"/>")
            .arg(number(box.x()), number(box.y()), number(box.width()), number(box.height()),
                 corners, svgColor(c), number(c.alphaF()));
    }

    // A PNG, WebP or JPEG layer, embedded as PNG.
    QString image(const QString &path, const QRectF &box)
    {
        const QImage img = ImageFile(path).reader().read();
        if (img.isNull())
            return {};
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        if (!img.save(&buffer, "PNG"))
            return {};
        return QStringLiteral("<image x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\" "
                              "preserveAspectRatio=\"none\" "
                              "xlink:href=\"data:image/png;base64,%5\"/>")
            .arg(number(box.x()), number(box.y()), number(box.width()), number(box.height()),
                 QString::fromLatin1(png.toBase64()));
    }

    // Insets are a fraction ("16%") or a size in the units of the box.
    QString inset(const Node &node, const QRectF &box)
    {
        const auto side = [&node](const QString &key, double size) {
            QString text = node.attr(key);
            if (text.isEmpty())
                text = node.attr(u"inset"_s);
            if (text.trimmed().endsWith(u'%'))
                return dimension(text.trimmed().chopped(1), 0) / 100 * size;
            return dimension(text, 0);
        };
        const QRectF inner = box.adjusted(
            side(u"insetLeft"_s, box.width()), side(u"insetTop"_s, box.height()),
            -side(u"insetRight"_s, box.width()), -side(u"insetBottom"_s, box.height()));
        if (!node.attr(u"drawable"_s).isEmpty())
            return reference(node.attr(u"drawable"_s), inner);
        if (!node.children.empty())
            return element(node.children.front(), inner);
        return {};
    }

    // A solid rectangle or oval.
    QString shape(const Node &node, const QRectF &box)
    {
        QColor fill;
        double radius = 0;
        for (const Node &child : node.children) {
            if (child.name == "solid"_L1)
                fill = color(child.attr(u"color"_s));
            else if (child.name == "corners"_L1)
                radius = attrNumber(child, u"radius"_s, 0);
        }
        if (!fill.isValid() || fill.alpha() == 0)
            return {};
        if (node.attr(u"shape"_s) == "oval"_L1) {
            return QStringLiteral("<ellipse cx=\"%1\" cy=\"%2\" rx=\"%3\" ry=\"%4\" fill=\"%5\" "
                                  "fill-opacity=\"%6\"/>")
                .arg(number(box.center().x()), number(box.center().y()), number(box.width() / 2),
                     number(box.height() / 2), svgColor(fill), number(fill.alphaF()));
        }
        return rect(box, fill, radius);
    }

    QString vector(const Node &node, const QRectF &box)
    {
        const double vw = attrNumber(node, u"viewportWidth"_s, 0);
        const double vh = attrNumber(node, u"viewportHeight"_s, 0);
        if (vw <= 0 || vh <= 0 || box.isEmpty())
            return {};
        const QColor savedTint = m_tint;
        m_tint = color(node.attr(u"tint"_s));
        const QString content = children(node.children);
        m_tint = savedTint;
        if (content.isEmpty())
            return {};
        QString opacity;
        const double alpha = attrNumber(node, u"alpha"_s, 1);
        if (alpha < 1)
            opacity = QStringLiteral(" opacity=\"%1\"").arg(number(alpha));
        return QStringLiteral("<g transform=\"translate(%1 %2) scale(%3 %4)\"%5>%6</g>")
            .arg(number(box.x()), number(box.y()), number(box.width() / vw),
                 number(box.height() / vh), opacity, content);
    }

    // The paths and groups of a vector or group. A clip-path clips what follows it.
    QString children(const std::vector<Node> &nodes)
    {
        QString result;
        int clips = 0;
        for (const Node &child : nodes) {
            if (child.name == "path"_L1) {
                result += path(child);
            } else if (child.name == "group"_L1) {
                const QString content = children(child.children);
                if (!content.isEmpty())
                    result += QStringLiteral("<g transform=\"%1\">%2</g>")
                                  .arg(groupTransform(child), content);
            } else if (child.name == "clip-path"_L1) {
                const QString d = child.attr(u"pathData"_s).toHtmlEscaped();
                if (d.isEmpty())
                    continue;
                const QString id = newId(u"clip"_s);
                m_defs +=
                    QStringLiteral("<clipPath id=\"%1\"><path d=\"%2\"/></clipPath>").arg(id, d);
                result += QStringLiteral("<g clip-path=\"url(#%1)\">").arg(id);
                ++clips;
            }
        }
        for (int i = 0; i < clips; ++i)
            result += u"</g>"_s;
        return result;
    }

    // Android scales, then rotates about the pivot, then translates.
    static QString groupTransform(const Node &group)
    {
        const double px = attrNumber(group, u"pivotX"_s, 0);
        const double py = attrNumber(group, u"pivotY"_s, 0);
        const double tx = attrNumber(group, u"translateX"_s, 0);
        const double ty = attrNumber(group, u"translateY"_s, 0);
        return u"translate(%1 %2) rotate(%3) scale(%4 %5) translate(%6 %7)"_s.arg(
            number(tx + px), number(ty + py), number(attrNumber(group, u"rotation"_s, 0)),
            number(attrNumber(group, u"scaleX"_s, 1)), number(attrNumber(group, u"scaleY"_s, 1)),
            number(-px), number(-py));
    }

    QString path(const Node &node)
    {
        const QString d = node.attr(u"pathData"_s).toHtmlEscaped();
        if (d.isEmpty())
            return {};
        const Paint fill = paint(node, u"fillColor"_s, u"fillAlpha"_s);
        Paint stroke = paint(node, u"strokeColor"_s, u"strokeAlpha"_s);
        const double strokeWidth = attrNumber(node, u"strokeWidth"_s, 0);
        if (strokeWidth <= 0)
            stroke = Paint();
        if (fill.isNone() && stroke.isNone())
            return {};

        QString result = QStringLiteral("<path d=\"%1\" fill=\"%2\"").arg(d, fill.value);
        if (!fill.isNone()) {
            result += QStringLiteral(" fill-opacity=\"%1\"").arg(number(fill.opacity));
            if (node.attr(u"fillType"_s) == "evenOdd"_L1)
                result += QStringLiteral(" fill-rule=\"evenodd\"");
        }
        if (!stroke.isNone()) {
            result += QStringLiteral(" stroke=\"%1\" stroke-opacity=\"%2\" stroke-width=\"%3\" "
                                     "stroke-miterlimit=\"%4\"")
                          .arg(stroke.value, number(stroke.opacity), number(strokeWidth),
                               number(attrNumber(node, u"strokeMiterLimit"_s, 4)));
            const QString cap = node.attr(u"strokeLineCap"_s);
            if (cap == "round"_L1 || cap == "square"_L1)
                result += QStringLiteral(" stroke-linecap=\"%1\"").arg(cap);
            const QString join = node.attr(u"strokeLineJoin"_s);
            if (join == "round"_L1 || join == "bevel"_L1)
                result += QStringLiteral(" stroke-linejoin=\"%1\"").arg(join);
        }
        return result + u"/>"_s;
    }

    // A fill or stroke: an attribute colour, or a gradient in an <aapt:attr> child. A tint on
    // the vector replaces the colour and keeps its alpha, as Android's default SRC_IN does.
    Paint paint(const Node &node, const QString &colorKey, const QString &alphaKey)
    {
        const double alpha = attrNumber(node, alphaKey, 1);
        const Node *gradientNode = nullptr;
        for (const Node &child : node.children) {
            if (child.name == "attr"_L1 && child.attr(u"name"_s).endsWith(u':' + colorKey)) {
                for (const Node &g : child.children) {
                    if (g.name == "gradient"_L1)
                        gradientNode = &g;
                }
            }
        }
        Paint result;
        if (gradientNode) {
            if (m_tint.isValid()) {
                result.value = svgColor(m_tint);
                result.opacity = m_tint.alphaF() * alpha;
                return result;
            }
            QColor first;
            const QString id = gradient(*gradientNode, &first);
            if (!id.isEmpty()) {
                result.value = u"url(#%1)"_s.arg(id);
                result.opacity = alpha;
            } else if (first.isValid()) {
                result.value = svgColor(first);
                result.opacity = first.alphaF() * alpha;
            }
            return result;
        }
        const QString text = node.attr(colorKey);
        if (text.isEmpty())
            return result;
        QColor c = color(text);
        if (!c.isValid())
            c = Qt::black; // a theme attribute such as ?attr/colorPrimary
        if (m_tint.isValid())
            c = QColor(m_tint.red(), m_tint.green(), m_tint.blue(),
                       qRound(c.alpha() * m_tint.alphaF()));
        if (c.alpha() == 0)
            return result;
        result.value = svgColor(c);
        result.opacity = c.alphaF() * alpha;
        return result;
    }

    // A linear or radial gradient as an SVG definition; its id, or empty for a sweep gradient,
    // which SVG has not, with its first colour in `first`.
    QString gradient(const Node &node, QColor *first)
    {
        QList<QPair<double, QColor>> stops;
        for (const Node &item : node.children) {
            if (item.name == "item"_L1)
                stops.append({attrNumber(item, u"offset"_s, 0), color(item.attr(u"color"_s))});
        }
        if (stops.isEmpty()) {
            stops.append({0, color(node.attr(u"startColor"_s))});
            if (!node.attr(u"centerColor"_s).isEmpty())
                stops.append({0.5, color(node.attr(u"centerColor"_s))});
            stops.append({1, color(node.attr(u"endColor"_s))});
        }
        *first = stops.front().second;
        const QString type = node.attr(u"type"_s);
        QString spread = u"pad"_s;
        if (node.attr(u"tileMode"_s) == "repeat"_L1)
            spread = u"repeat"_s;
        else if (node.attr(u"tileMode"_s) == "mirror"_L1)
            spread = u"reflect"_s;

        QString stopText;
        for (const auto &[offset, c] : stops) {
            const QColor stopColor = c.isValid() ? c : QColor(Qt::black);
            stopText += QStringLiteral("<stop offset=\"%1\" stop-color=\"%2\" "
                                       "stop-opacity=\"%3\"/>")
                            .arg(number(offset), svgColor(stopColor), number(stopColor.alphaF()));
        }
        const QString id = newId(u"gradient"_s);
        if (type.isEmpty() || type == "linear"_L1) {
            m_defs += QStringLiteral("<linearGradient id=\"%1\" gradientUnits=\"userSpaceOnUse\" "
                                     "x1=\"%2\" y1=\"%3\" x2=\"%4\" y2=\"%5\" "
                                     "spreadMethod=\"%6\">%7</linearGradient>")
                          .arg(id, number(attrNumber(node, u"startX"_s, 0)),
                               number(attrNumber(node, u"startY"_s, 0)),
                               number(attrNumber(node, u"endX"_s, 0)),
                               number(attrNumber(node, u"endY"_s, 0)), spread, stopText);
            return id;
        }
        if (type == "radial"_L1) {
            m_defs += QStringLiteral("<radialGradient id=\"%1\" gradientUnits=\"userSpaceOnUse\" "
                                     "cx=\"%2\" cy=\"%3\" r=\"%4\" spreadMethod=\"%5\">%6"
                                     "</radialGradient>")
                          .arg(id, number(attrNumber(node, u"centerX"_s, 0)),
                               number(attrNumber(node, u"centerY"_s, 0)),
                               number(attrNumber(node, u"gradientRadius"_s, 0)), spread, stopText);
            return id;
        }
        return {};
    }

    QString newId(const QString &kind) { return u"%1-%2"_s.arg(kind).arg(++m_ids); }

    // A literal colour, @android:color/…, or @color/… from res/values*/ or res/color*/.
    QColor color(const QString &text, int depth = 0)
    {
        const QString s = text.trimmed();
        if (s.startsWith(u'#'))
            return hexColor(s);
        if (s.startsWith("@android:color/"_L1)) {
            const QString name = s.mid(15);
            if (name == "white"_L1)
                return Qt::white;
            if (name == "black"_L1)
                return Qt::black;
            if (name == "transparent"_L1)
                return Qt::transparent;
            return {};
        }
        if (!s.startsWith("@color/"_L1) || depth >= kMaxReferenceDepth)
            return {};
        const QString name = s.mid(7);
        readColors();
        if (m_colors.contains(name))
            return color(m_colors.value(name), depth + 1);
        // A colour state list: the item for the default state, which comes last.
        const std::optional<Node> list = readXml(resourceFile(u"color"_s, name));
        if (list && list->name == "selector"_L1 && !list->children.empty())
            return color(list->children.back().attr(u"color"_s), depth + 1);
        return {};
    }

    void readColors()
    {
        if (m_colorsRead)
            return;
        m_colorsRead = true;
        // "values" first, so its colours win over qualified folders such as values-night.
        for (const QString &dir : resourceFolders(u"values"_s)) {
            const QFileInfoList files =
                QDir(dir).entryInfoList({u"*.xml"_s}, QDir::Files, QDir::Name);
            for (const QFileInfo &file : files) {
                const std::optional<Node> root = readXml(file.absoluteFilePath());
                if (!root || root->name != "resources"_L1)
                    continue;
                for (const Node &item : root->children) {
                    const QString name = item.attr(u"name"_s);
                    if (item.name == "color"_L1 && !m_colors.contains(name))
                        m_colors.insert(name, item.text.trimmed());
                }
            }
        }
    }

    // The folders of res for a resource type: the plain one first, then the qualified ones,
    // night mode last.
    QStringList resourceFolders(const QString &type) const
    {
        QStringList plain;
        QStringList qualified;
        QStringList night;
        const QFileInfoList dirs =
            QDir(m_res).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &dir : dirs) {
            const QString name = dir.fileName();
            if (name == type)
                plain.append(dir.absoluteFilePath());
            else if (name.startsWith(type + u'-'))
                (name.contains("night"_L1) ? night : qualified).append(dir.absoluteFilePath());
        }
        return plain + qualified + night;
    }

    // The file for @type/name: XML first, then the densest bitmap.
    QString resourceFile(const QString &type, const QString &name) const
    {
        static const QStringList densities{
            u"xxxhdpi"_s, u"xxhdpi"_s, u"xhdpi"_s, u"hdpi"_s, u"mdpi"_s, u"ldpi"_s,
        };
        QString best;
        int bestRank = -1;
        for (const QString &dir : resourceFolders(type)) {
            const QString folder = QFileInfo(dir).fileName();
            int densityRank = 0;
            for (int i = 0; i < densities.size(); ++i) {
                if (folder.contains(u'-' + densities.at(i))) {
                    densityRank = int(densities.size()) - i;
                    break;
                }
            }
            for (const QString &suffix : {u"xml"_s, u"png"_s, u"webp"_s, u"jpg"_s}) {
                const QString candidate = dir + u'/' + name + u'.' + suffix;
                if (!QFileInfo::exists(candidate))
                    continue;
                const int rank = suffix == "xml"_L1 ? 100 : densityRank;
                if (rank > bestRank) {
                    best = candidate;
                    bestRank = rank;
                }
            }
        }
        return best;
    }

    QString m_res;
    QString m_defs;
    int m_ids = 0;
    int m_depth = 0;
    QColor m_tint;
    QHash<QString, QString> m_colors;
    bool m_colorsRead = false;
};

} // namespace

namespace
{
// The name of the document's root element, reading no further.
QString rootElement(const QString &path)
{
    QFile file(path);
    if (file.size() > kMaxXmlSize || !file.open(QIODevice::ReadOnly))
        return {};
    QXmlStreamReader xml(&file);
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement)
            return xml.name().toString();
    }
    return {};
}
} // namespace

bool androidicon::isIconXml(const QString &path)
{
    const QString root = rootElement(path);
    return root == "vector"_L1 || root == "adaptive-icon"_L1;
}

QByteArray androidicon::toSvg(const QString &path)
{
    return Converter(path).document(path);
}

QImage androidicon::render(const QString &path, int pixels)
{
    if (pixels <= 0)
        return {};
    QByteArray svg = toSvg(path);
    if (svg.isEmpty())
        return {};
    QBuffer buffer(&svg);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "svg");
    const QSize natural = reader.size();
    if (!natural.isValid() || natural.isEmpty())
        return {};
    reader.setScaledSize(natural.scaled(pixels, pixels, Qt::KeepAspectRatio));
    QImage image = reader.read();
    if (image.isNull() || rootElement(path) != "adaptive-icon"_L1)
        return image;
    // Qt's SVG reader (6.10) ignores the clip-path that rounds the corners: round them here.
    image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainterPath shape;
    const double radius = kAdaptiveRadius / kAdaptiveVisible * image.width();
    shape.addRoundedRect(QRectF(image.rect()), radius, radius);
    QPainterPath outside;
    outside.addRect(QRectF(image.rect()));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.fillPath(outside.subtracted(shape), Qt::transparent);
    painter.end();
    return image;
}

} // namespace highraven
