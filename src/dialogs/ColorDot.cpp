#include "dialogs/ColorDot.h"

#include "dialogs/PaintedIconEngine.h"

#include <QGuiApplication>
#include <QPalette>

#include <algorithm>

namespace highraven::icons
{

namespace
{

const QString dotName = QStringLiteral("highraven-color-dot");

class DotIcon : public PaintedIconEngine
{
public:
    explicit DotIcon(const QColor &color) : m_color(color) {}

    QString iconName() override { return dotName; }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode,
               QIcon::State /*state*/) override
    {
        const qreal side = std::min(rect.width(), rect.height());
        const qreal radius = side * 0.3;
        const QColor ring =
            QGuiApplication::palette().color(QPalette::Active, QPalette::HighlightedText);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(mode == QIcon::Selected ? QPen(ring, side / 11.0) : QPen(Qt::NoPen));
        painter->setBrush(m_color);
        painter->drawEllipse(QRectF(rect).center(), radius, radius);
        painter->restore();
    }

    QIconEngine *clone() const override { return new DotIcon(*this); }

private:
    QColor m_color;
};

} // namespace

QIcon colorDot(const QColor &color)
{
    return color.isValid() ? QIcon(new DotIcon(color)) : QIcon();
}

bool isColorDot(const QIcon &icon)
{
    return icon.name() == dotName;
}

} // namespace highraven::icons
