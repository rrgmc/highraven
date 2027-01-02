#include "ui/sessions/FilterBand.h"

#include "mirante/look/Card.h"
#include "mirante/look/Colors.h"
#include "mirante/look/PlainText.h"
#include "mirante/look/SwitchBox.h"
#include "ui/rows/FilterIcons.h"
#include "ui/rows/RowDrawing.h"
#include "ui/style/Icons.h"

#include <QPainter>
#include <QSignalBlocker>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPadding = 10;
constexpr int kIcon = 16;
constexpr int kGap = 6;
constexpr int kSwitch = 40;
constexpr int kChipPadding = 7;
constexpr int kIconGap = 4; // between the icon of a value and its text
constexpr int kWidestChip = 180;

} // namespace

FilterBand::FilterBand(QWidget *parent) : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void FilterBand::setFilter(const QString &name, const QList<texts::FilterPart> &parts,
                           const FaceOf &faceOf)
{
    m_name = name;
    m_parts = parts;
    m_faces.clear();
    for (const texts::FilterPart &part : parts)
        m_faces.append(faceOf ? faceOf(part) : PillFace{});
    describe();
    update();
}

void FilterBand::addSwitch(const QString &name, const QString &toolTip)
{
    m_switch = new mirante::SwitchBox(QString(), this);
    m_switch->setObjectName(name);
    m_switch->setAccessibleName(tr("Use the dashboard's filter"));
    m_switch->setToolTip(toolTip);
    m_switch->setChecked(m_isOn);
    connect(m_switch, &QCheckBox::toggled, this, [this](bool isOn) {
        setOn(isOn);
        emit toggled(isOn);
    });
}

void FilterBand::setOn(bool isOn)
{
    m_isOn = isOn;
    if (m_switch) {
        const QSignalBlocker quiet(m_switch);
        m_switch->setChecked(isOn);
        m_switch->update();
    }
    describe();
    update();
}

void FilterBand::setSwitchEnabled(bool isEnabled)
{
    if (m_switch)
        m_switch->setEnabled(isEnabled);
}

void FilterBand::describe()
{
    const QString all = tr("%1: %2").arg(m_name, texts::joined(m_parts));
    const QString text = m_isOn ? all : tr("%1 (not used here)").arg(all);
    setAccessibleName(text);
    setToolTip(mirante::plainToolTip(text));
}

QSize FilterBand::sizeHint() const
{
    return {320, std::max(fontMetrics().height() + 16, 32)};
}

QSize FilterBand::minimumSizeHint() const
{
    return {160, sizeHint().height()};
}

void FilterBand::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_switch) {
        const int high = m_switch->sizeHint().height();
        m_switch->setGeometry(width() - kPadding - kSwitch, (height() - high) / 2, kSwitch, high);
    }
}

void FilterBand::paintEvent(QPaintEvent * /*event*/)
{
    const QColor surface = mirante::Card::fillOf(palette());
    const QColor ink = palette().color(QPalette::Active, QPalette::WindowText);
    const QColor accent = palette().color(QPalette::Active, QPalette::Accent);
    const RowStyle style(font(), palette());
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(m_isOn ? mirante::colors::mix(surface, accent, 0.5)
                          : mirante::colors::mix(surface, ink, 0.14));
    const QColor fill = m_isOn ? mirante::colors::mix(surface, accent, 0.14) : surface;
    painter.setBrush(fill);
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 7, 7);

    int x = kPadding;
    painter.setOpacity(m_isOn ? 1 : 0.5);
    icons::icon(icons::Icon::FilterOn)
        .paint(&painter, QRect(x, (height() - kIcon) / 2, kIcon, kIcon));
    painter.setOpacity(1);
    x += kIcon + kGap;
    const int end = width() - kPadding - (m_switch ? kSwitch + kGap : 0);

    QFont bold = font();
    bold.setWeight(QFont::DemiBold);
    painter.setFont(bold);
    painter.setPen(m_isOn ? ink : mirante::colors::mix(surface, ink, 0.55));
    // At most half, so that the values have room beside the name of a panel.
    const QFontMetrics boldMetrics(bold);
    const QString name = boldMetrics.elidedText(m_name, Qt::ElideRight, (end - x) / 2);
    painter.drawText(QRect(x, 0, end - x, height()), Qt::AlignVCenter | Qt::TextSingleLine, name);
    x += boldMetrics.horizontalAdvance(name) + kGap + 2;

    painter.setFont(font());
    const QFontMetrics metrics = fontMetrics();
    const int high = metrics.height() + 4;
    const int side = metrics.ascent();
    const auto iconRoomOf = [&](qsizetype i) {
        return filtericons::hasIcon(m_faces.at(i)) ? side + kIconGap : 0;
    };
    const auto widthOf = [&](const QString &text, int iconRoom = 0) {
        return std::min(metrics.horizontalAdvance(text) + iconRoom + 2 * kChipPadding, kWidestChip);
    };
    const auto more = [](qsizetype count) { return u"+%1"_s.arg(count); };
    for (qsizetype i = 0; i < m_parts.size(); ++i) {
        const texts::FilterPart &part = m_parts.at(i);
        const qsizetype after = m_parts.size() - i - 1;
        const int iconRoom = iconRoomOf(i);
        int wide = widthOf(part.text, iconRoom);
        // The number of those that have no room needs some itself.
        const int room = end - x - (after > 0 ? kGap + widthOf(more(after)) : 0);
        if (wide > room) {
            if (i > 0 || room < 40) {
                painter.setPen(mirante::colors::mix(surface, ink, m_isOn ? 0.75 : 0.5));
                painter.drawText(QRect(x, 0, end - x, height()),
                                 Qt::AlignVCenter | Qt::TextSingleLine, more(after + 1));
                break;
            }
            wide = room;
        }
        const QRectF chip =
            QRectF(x, (height() - high) / 2.0, wide, high).adjusted(0.5, 0, -0.5, 0);
        const QColor tone = part.isLeftOut ? rowcolors::bad : rowcolors::busy;
        painter.setPen(m_isOn ? mirante::colors::mix(surface, tone, 0.55)
                              : mirante::colors::mix(surface, ink, 0.2));
        painter.setBrush(m_isOn ? mirante::colors::mix(surface, tone, 0.13)
                                : QColor(Qt::transparent));
        painter.drawRoundedRect(chip, chip.height() / 2, chip.height() / 2);
        QFont text = font();
        text.setStrikeOut(part.isLeftOut);
        painter.setFont(text);
        const QColor shade = m_isOn ? style.inked(tone) : mirante::colors::mix(surface, ink, 0.5);
        if (iconRoom > 0) {
            painter.setOpacity(m_isOn ? 1 : 0.5);
            filtericons::paint(painter,
                               QRectF(x + kChipPadding, (height() - side) / 2.0, side, side),
                               m_faces.at(i), shade, style);
            painter.setOpacity(1);
        }
        painter.setPen(shade);
        painter.drawText(
            chip.adjusted(kChipPadding + iconRoom, 0, -kChipPadding + 1, 0),
            Qt::AlignVCenter | Qt::TextSingleLine,
            metrics.elidedText(part.text, Qt::ElideMiddle, wide - iconRoom - 2 * kChipPadding + 1));
        painter.setFont(font());
        x += wide + kGap;
    }
}

} // namespace highraven
