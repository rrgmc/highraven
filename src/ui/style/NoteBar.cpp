#include "ui/style/NoteBar.h"

#include "mirante/look/Colors.h"

#include <QPainter>

namespace highraven
{

NoteBar::NoteBar(int sideMargin, QWidget *parent) : QLabel(parent)
{
    setObjectName(QStringLiteral("panelNote"));
    setTextFormat(Qt::PlainText);
    setWordWrap(true);
    setContentsMargins(sideMargin, 4, sideMargin, 4);
    hide();
}

void NoteBar::paintEvent(QPaintEvent *event)
{
    // Mixed here: the alternate base of the dark theme of macOS is too light for the text.
    QPainter(this).fillRect(rect(), mirante::colors::mix(palette().color(QPalette::Base),
                                                         palette().color(QPalette::Text), 0.08));
    QLabel::paintEvent(event);
}

} // namespace highraven
