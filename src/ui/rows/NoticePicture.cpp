#include "ui/rows/NoticePicture.h"

#include "protocol/Event.h"
#include "protocol/NoticeText.h"
#include "ui/rows/RowDrawing.h"
#include "ui/style/IconLibrary.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSaveFile>

#include <iterator>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qreal kSide = NoticePicture::kSide;
constexpr qreal kRound = 0.22; // of a tile's side
constexpr QRectF kWhole(0, 0, kSide, kSide);
// The project leaves room at its lower right for the badge, which covers a corner of it.
constexpr QRectF kProject(4, 4, 216, 216);
constexpr QRectF kBadge(164, 164, 84, 84);
constexpr qreal kGapAround = 8; // of the badge

struct Sign {
    QColor color;
    QString text; // or
    QString icon; // of the icon library
    bool isGuess = false;
};

Sign signOf(const QString &kind, const QString &reason)
{
    using namespace rowcolors;
    if (kind == "needs_input"_L1 && reason == QLatin1String(kReasonApproval))
        return {attention, {}, u"lucide:lock"_s};
    if (kind == "needs_input"_L1)
        return {attention, u"?"_s, {}};
    if (kind == "may_need_input"_L1)
        return {attention, u"?"_s, {}, true};
    if (kind == "stuck"_L1)
        return {attention, {}, u"lucide:hourglass"_s};
    if (kind == "error"_L1)
        return {bad, u"!"_s, {}};
    if (kind == "ci_failed"_L1)
        return {bad, {}, u"lucide:x"_s};
    if (kind == "pr_blocked"_L1)
        return {bad, {}, u"lucide:minus"_s};
    if (kind == "ready_to_merge"_L1)
        return {good, {}, u"lucide:git-pull-request"_s};
    if (kind == "turn_finished"_L1)
        return {good, {}, u"lucide:check"_s};
    if (kind == "pr_merged"_L1)
        return {merged, {}, u"lucide:git-merge"_s};
    if (kind == "all_merged"_L1)
        return {merged, {}, u"lucide:check-check"_s};
    if (kind == "tag_passed"_L1)
        return {good, {}, u"lucide:tag"_s};
    if (kind == "pushed"_L1)
        return {merged, {}, u"lucide:arrow-up-to-line"_s};
    if (kind == "not_landed"_L1)
        return {unlanded, {}, u"lucide:arrow-up"_s};
    if (kind == "main_away"_L1)
        return {neutral, {}, u"lucide:unplug"_s};
    return {neutral, u"i"_s, {}}; // one that this version does not know
}

QRectF middle(const QRectF &rect, qreal part)
{
    QRectF inner(0, 0, rect.width() * part, rect.height() * part);
    inner.moveCenter(rect.center());
    return inner;
}

void tile(QPainter &painter, const QRectF &rect, const QColor &color)
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawRoundedRect(rect, rect.width() * kRound, rect.width() * kRound);
}

// By its own outline, so that it stands in the middle whatever the font leaves around it.
void letters(QPainter &painter, const QRectF &rect, const QString &text, const QColor &color)
{
    QFont font = QGuiApplication::font();
    font.setPixelSize(100);
    font.setWeight(QFont::Bold);
    QPainterPath path;
    path.setFillRule(Qt::WindingFill); // the strokes of a letter may overlap
    path.addText(0, 0, font, text);
    const QRectF bounds = path.boundingRect();
    if (bounds.isEmpty())
        return;
    const qreal scale = std::min(rect.width() / bounds.width(), rect.height() / bounds.height());
    painter.save();
    painter.translate(rect.center());
    painter.scale(scale, scale);
    painter.translate(-bounds.center());
    painter.fillPath(path, color);
    painter.restore();
}

void drawSign(QPainter &painter, const QRectF &rect, const Sign &sign)
{
    tile(painter, rect, sign.color);
    if (sign.isGuess)
        tile(painter, middle(rect, 0.82), Qt::white);
    const QColor ink = sign.isGuess ? sign.color : QColor(Qt::white);
    if (sign.icon.isEmpty())
        letters(painter, middle(rect, 0.56), sign.text, ink);
    else
        iconlibrary::paint(painter, middle(rect, 0.74), sign.icon, ink, sign.color);
}

// A tile in `rect`, with the icon or the initials in the places for them.
void drawProject(QPainter &painter, const QRectF &rect, const QRectF &iconPlace,
                 const QRectF &initialsPlace, const QString &project, const QString &chosen)
{
    if (const QImage image = iconlibrary::imageOf(chosen); !image.isNull()) {
        // It has its own shape, and only loses its corners where it fills the square.
        QPainterPath shape;
        shape.addRoundedRect(rect, rect.width() * kRound, rect.width() * kRound);
        painter.save();
        painter.setClipPath(shape, Qt::IntersectClip);
        iconlibrary::paint(painter, rect, chosen, {}, {});
        painter.restore();
        return;
    }
    // A logo has its own color for the tile, as its app's icon mostly has.
    const iconlibrary::Icon *icon = chosen.isEmpty() ? nullptr : iconlibrary::find(chosen);
    const QColor color =
        icon && icon->color.isValid() ? icon->color : NoticePicture::projectColor(project);
    const QColor ink = qGray(color.rgb()) > 170 ? QColor(Qt::black) : QColor(Qt::white);
    tile(painter, rect, color);
    if (icon)
        iconlibrary::paint(painter, iconPlace, chosen, ink, color);
    else
        letters(painter, initialsPlace, NoticePicture::initials(project), ink);
}

} // namespace

QString NoticePicture::initials(const QString &project)
{
    static const QRegularExpression between(u"[^\\p{L}\\p{N}]+"_s);
    const QStringList words = projectShortName(project).split(between, Qt::SkipEmptyParts);
    if (words.isEmpty())
        return u"?"_s;
    // Whole characters, also those outside of the basic plane.
    const auto first = [](const QString &word, qsizetype count) {
        const QList<uint> characters = word.toUcs4().first(std::min(count, word.toUcs4().size()));
        return QString::fromUcs4(reinterpret_cast<const char32_t *>(characters.constData()),
                                 characters.size());
    };
    const QString two =
        words.size() > 1 ? first(words[0], 1) + first(words[1], 1) : first(words[0], 2);
    return two.toUpper();
}

QColor NoticePicture::projectColor(const QString &project)
{
    // Dark enough for white letters, and told apart from each other. Never changed: a project keeps
    // the one that it has.
    static constexpr QRgb kColors[] = {
        0xff3730a3, // indigo
        0xff0f766e, // teal
        0xff9d174d, // raspberry
        0xff1d4ed8, // blue
        0xff4d7c0f, // olive
        0xff6b21a8, // violet
        0xff9a3412, // rust
        0xff155e75, // petrol
        0xff334155, // slate
        0xff166534, // forest
        0xffa21caf, // magenta
        0xff713f12, // brown
    };
    // Not qHash(), which may differ between versions of Qt.
    const QByteArray hash =
        QCryptographicHash::hash(project.toLower().toUtf8(), QCryptographicHash::Sha256);
    return QColor::fromRgb(kColors[uchar(hash[0]) % std::size(kColors)]);
}

void NoticePicture::paintProject(QPainter &painter, const QRectF &rect, const QString &project,
                                 const QString &icon)
{
    QRectF initialsPlace(0, 0, rect.width() * 0.72, rect.height() * 0.42);
    initialsPlace.moveCenter(rect.center());
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    drawProject(painter, rect, middle(rect, 0.7), initialsPlace, project, icon);
    painter.restore();
}

QImage NoticePicture::draw(const Notice &notice, const PillLooks &looks)
{
    QImage image(NoticePicture::kSide, NoticePicture::kSide, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    const Sign sign = signOf(notice.kind, notice.reason);
    if (notice.project.isEmpty()) {
        drawSign(painter, middle(kWhole, 0.94), sign);
        return image;
    }
    // The icon and the initials are up and to the left, away from the badge.
    drawProject(painter, kProject, {kProject.x() + 26, kProject.y() + 22, 136, 136},
                {kProject.x() + 22, kProject.y() + 32, 156, 80}, notice.project,
                looks.of(u"project"_s, notice.project).icon);
    // A gap between the two, through which the notification shows.
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    tile(painter, kBadge.adjusted(-kGapAround, -kGapAround, kGapAround, kGapAround), Qt::black);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    drawSign(painter, kBadge, sign);
    return image;
}

QString NoticePicture::write(const QString &folder, const Notice &notice, const PillLooks &looks)
{
    if (!QDir().mkpath(folder))
        return {};
    const QString file = QDir(folder).filePath(u"project-%1.png"_s.arg(qAbs(notice.id) % kFiles));
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly) || !draw(notice, looks).save(&out, "PNG") || !out.commit())
        return {};
    return file;
}

} // namespace highraven
