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
    explicit DotIcon(const QColor &color, bool hasEdge = false) : m_color(color), m_hasEdge(hasEdge)
    {
    }

    QString iconName() override { return dotName; }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode,
               QIcon::State /*state*/) override
    {
        const qreal side = std::min(rect.width(), rect.height());
        const qreal radius = side * (m_hasEdge ? 0.42 : 0.3);
        const QColor ring =
            QGuiApplication::palette().color(QPalette::Active, QPalette::HighlightedText);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(mode == QIcon::Selected ? QPen(ring, side / 11.0)
                        : m_hasEdge             ? QPen(edge(), 1.25)
                                                : QPen(Qt::NoPen));
        painter->setBrush(m_color);
        painter->drawEllipse(QRectF(rect).center(), radius, radius);
        painter->restore();
    }

    QIconEngine *clone() const override { return new DotIcon(*this); }

private:
    // Half of the way to the text's color.
    QColor edge() const
    {
        const QColor text =
            QGuiApplication::palette().color(QPalette::Active, QPalette::WindowText);
        return QColor((m_color.red() + text.red()) / 2, (m_color.green() + text.green()) / 2,
                      (m_color.blue() + text.blue()) / 2);
    }

    QColor m_color;
    bool m_hasEdge = false;
};

} // namespace

QIcon colorDot(const QColor &color)
{
    return color.isValid() ? QIcon(new DotIcon(color)) : QIcon();
}

QIcon outlinedColorDot(const QColor &color)
{
    return color.isValid() ? QIcon(new DotIcon(color, true)) : QIcon();
}

bool isColorDot(const QIcon &icon)
{
    return icon.name() == dotName;
}

} // namespace highraven::icons
