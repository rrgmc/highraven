#include "ui/rows/NoticeStrip.h"

#include "protocol/NoticeText.h"
#include "ui/data/Texts.h"
#include "ui/rows/FieldPills.h"
#include "ui/rows/RowDrawing.h"

#include <QDir>
#include <QPainter>
#include <QPalette>
#include <QSaveFile>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kMargin = 2; // around the parts, so that no edge is cut

// What the parts are painted against. The fills of the badges are mixed with the base, so it is
// near the colour of the notification itself.
QPalette paletteOf(bool dark)
{
    const QColor base = dark ? QColor(0x2c, 0x2c, 0x2c) : QColor(0xf9, 0xf9, 0xf9);
    const QColor text = dark ? QColor(Qt::white) : QColor(Qt::black);
    QPalette palette(base, base);
    for (const auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText})
        palette.setColor(role, text);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::PlaceholderText,
                     dark ? QColor(0x9a, 0x9a, 0x9a) : QColor(0x70, 0x70, 0x70));
    return palette;
}

void addParts(RowLine &line, const Notice &notice, const PillLooks &looks)
{
    using Kind = SessionStatus::Kind;
    const Kind kind = notice.status.kind;
    if (kind != Kind::Unknown) {
        if (RowPart *badge = line.badge(texts::status(kind), colourOf(kind)))
            badge->isGuess = notice.kind == "may_need_input"_L1;
    } else if (const QString heading = noticeHeading(notice.kind); !heading.isEmpty()) {
        line.badge(heading, colourOf(Kind::Unknown));
    }
    std::vector<SessionField> fields;
    if (!notice.project.isEmpty())
        fields.push_back({GroupLevel::Project, notice.project});
    if (!notice.machine.isEmpty())
        fields.push_back({GroupLevel::Machine, notice.machine});
    FieldPills::add(line, fields, looks);
}

} // namespace

QImage NoticeStrip::draw(const Notice &notice, const Look &look)
{
    const RowStyle style(look.font, paletteOf(look.dark));
    RowDrawing drawing;
    drawing.hasLine = false;
    const int height = style.lineHeight() + 2 * kMargin;
    RowLine line(drawing, style, kMargin, look.width - kMargin, kMargin, style.lineHeight());
    addParts(line, notice, look.looks);
    if (drawing.parts.empty())
        return {};
    QImage image(QSize(look.width, height) * look.scale, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(look.scale);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::TextAntialiasing);
    paintRow(painter, drawing, QPoint(0, 0), style);
    return image;
}

QString NoticeStrip::write(const QString &folder, const Notice &notice, const Look &look)
{
    const QImage image = draw(notice, look);
    if (image.isNull() || !QDir().mkpath(folder))
        return {};
    const QString file = QDir(folder).filePath(u"strip-%1.png"_s.arg(qAbs(notice.id) % kFiles));
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly) || !image.save(&out, "PNG") || !out.commit())
        return {};
    return file;
}

} // namespace highraven
