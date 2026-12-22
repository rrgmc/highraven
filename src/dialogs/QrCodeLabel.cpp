#include "dialogs/QrCodeLabel.h"

#include "qrcode/QrCode.h"

#include <QEvent>
#include <QPainter>
#include <QPixmap>
#include <QtMath>

#include <algorithm>

namespace highraven
{

namespace
{

// About the side of the picture, and the least for one square of it, on a screen at 100%.
constexpr int kSide = 230;
constexpr int kLeastSquare = 3;

} // namespace

QrCodeLabel::QrCodeLabel(QWidget *parent) : QLabel(parent)
{
    setAlignment(Qt::AlignCenter);
}

void QrCodeLabel::setCode(const QString &text)
{
    if (text == m_text)
        return;
    m_text = text;
    draw();
}

bool QrCodeLabel::event(QEvent *event)
{
    if (event->type() == QEvent::DevicePixelRatioChange)
        draw();
    return QLabel::event(event);
}

// Every square takes the same whole number of the screen's own pixels, so that none is blurred or
// wider than the next, at 125% too.
void QrCodeLabel::draw()
{
    const auto code = m_text.isEmpty() ? std::nullopt : QrCode::of(m_text.toUtf8());
    if (!code) {
        setPixmap({});
        return;
    }
    const qreal ratio = devicePixelRatioF();
    const int square =
        std::max(qRound(kSide * ratio / code->fullSize()), qCeil(kLeastSquare * ratio));
    const int side = square * code->fullSize();
    QPixmap picture(side, side);
    picture.fill(Qt::white);
    QPainter painter(&picture);
    for (int y = 0; y < code->size(); ++y) {
        for (int x = 0; x < code->size(); ++x) {
            if (code->isDark(x, y))
                painter.fillRect((x + QrCode::kMargin) * square, (y + QrCode::kMargin) * square,
                                 square, square, Qt::black);
        }
    }
    painter.end();
    picture.setDevicePixelRatio(ratio);
    setPixmap(picture);
}

} // namespace highraven
