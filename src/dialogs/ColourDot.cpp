#include "dialogs/ColourDot.h"

#include "dialogs/PaintedIconEngine.h"

#include <QGuiApplication>
#include <QPalette>

#include <algorithm>

namespace highraven::icons
{

namespace
{

const QString dotName = QStringLiteral("highraven-colour-dot");

class DotIcon : public PaintedIconEngine
{
public:
    explicit DotIcon(const QColor &colour) : m_colour(colour) {}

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
        painter->setBrush(m_colour);
        painter->drawEllipse(QRectF(rect).center(), radius, radius);
        painter->restore();
    }

    QIconEngine *clone() const override { return new DotIcon(*this); }

private:
    QColor m_colour;
};

} // namespace

QIcon colourDot(const QColor &colour)
{
    return colour.isValid() ? QIcon(new DotIcon(colour)) : QIcon();
}

bool isColourDot(const QIcon &icon)
{
    return icon.name() == dotName;
}

} // namespace highraven::icons
