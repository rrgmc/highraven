// Copied from src/layout/CellFrame.cpp of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "ui/layout/CellFrame.h"

#include "dialogs/Colors.h"
#include "dialogs/PlainText.h"
#include "ui/layout/HeaderPill.h"
#include "ui/style/Icons.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>

namespace highraven
{

namespace
{

constexpr int borderWidth = 2; // the widest one, so nothing moves when it changes
constexpr qreal radius = 6;
constexpr qreal headerStrength = 0.12; // how much highlight color is in the header
constexpr qreal colorStrength = 0.3;   // how much of the panel's own color is in its header

QRectF outline(const QWidget *frame)
{
    return QRectF(frame->rect()).adjusted(0.5, 0.5, -0.5, -0.5);
}

// The header of a cell. In edit mode a drag past the drag distance calls onDrag once per press.
class CellHeader : public QWidget
{
public:
    using QWidget::QWidget;

    std::function<void()> onDrag;
    std::function<void()> onDoubleClick;
    bool editMode = false;

protected:
    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            onDoubleClick();
        else
            QWidget::mouseDoubleClickEvent(event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_pressPos = event->position().toPoint();
            m_pressed = true;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const int moved = (event->position().toPoint() - m_pressPos).manhattanLength();
        if (editMode && m_pressed && (event->buttons() & Qt::LeftButton) &&
            moved >= QApplication::startDragDistance()) {
            m_pressed = false;
            onDrag();
            return;
        }
        QWidget::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            m_pressed = false;
        QWidget::mouseReleaseEvent(event);
    }

private:
    QPoint m_pressPos;
    bool m_pressed = false;
};

QToolButton *headerButton(const QString &name, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setObjectName(name);
    button->setAutoRaise(true);
    button->setIconSize(QSize(14, 14));
    // The cell takes the focus, not its buttons.
    button->setFocusPolicy(Qt::TabFocus);
    return button;
}

} // namespace

struct CellFrame::Private {
    bool editMode = false;
    bool focused = false;
    QColor color; // invalid for none

    QVBoxLayout *layout = nullptr;
    CellHeader *header = nullptr;
    QHBoxLayout *headerLayout = nullptr;
    HeaderRow *row = nullptr;
    HeaderPill *type = nullptr;
    HeaderPill *title = nullptr;
    HeaderPill *counts = nullptr;
    std::optional<int> itemCount;
    bool isItemCountWanted = false;
    QPointer<QWidget> headerWidget; // not owned
    QToolButton *menuButton = nullptr;
    QToolButton *maximizeButton = nullptr;
    QPointer<QWidget> body;
};

CellFrame::CellFrame(QWidget *parent) : QFrame(parent), d(std::make_unique<Private>())
{
    // A cell takes the focus when clicked or tabbed to.
    setFocusPolicy(Qt::StrongFocus);

    d->layout = new QVBoxLayout(this);
    d->layout->setContentsMargins(borderWidth, borderWidth, borderWidth, borderWidth);
    d->layout->setSpacing(0);

    d->header = new CellHeader(this);
    d->header->setObjectName(QStringLiteral("cellHeader"));
    d->header->onDrag = [this] { emit dragStarted(); };
    d->header->onDoubleClick = [this] {
        if (!d->maximizeButton->isHidden())
            emit maximizeRequested();
    };
    d->headerLayout = new QHBoxLayout(d->header);
    d->headerLayout->setContentsMargins(6, 1, 2, 1);
    d->headerLayout->setSpacing(4);

    d->type = new HeaderPill;
    d->type->setObjectName(QStringLiteral("cellType"));
    d->title = new HeaderPill;
    d->title->setObjectName(QStringLiteral("cellTitle"));
    d->counts = new HeaderPill;
    d->counts->setObjectName(QStringLiteral("cellCounts"));
    d->counts->setFill(HeaderPill::Fill::Neutral);

    // The title gives way first, then the type's name, and the counts last: they change, and the
    // rest can be read in the tooltip.
    d->row = new HeaderRow(d->header);
    d->row->setParts({d->type, d->title, d->counts});
    d->row->setShrinkOrder({d->title, d->type, d->counts});
    d->headerLayout->addWidget(d->row, 1);

    d->menuButton = headerButton(QStringLiteral("cellMenuButton"), d->header);
    d->menuButton->setIcon(icons::icon(icons::Icon::More));
    d->menuButton->setToolTip(tr("Panel menu"));
    d->menuButton->setAccessibleName(d->menuButton->toolTip());
    connect(d->menuButton, &QToolButton::clicked, this, [this] {
        emit menuRequested(d->menuButton->mapToGlobal(QPoint(0, d->menuButton->height())));
    });
    // Without it the header would change its height.
    QSizePolicy keepsItsPlace = d->menuButton->sizePolicy();
    keepsItsPlace.setRetainSizeWhenHidden(true);
    d->menuButton->setSizePolicy(keepsItsPlace);
    d->headerLayout->addWidget(d->menuButton);

    d->maximizeButton = headerButton(QStringLiteral("maximizeButton"), d->header);
    d->maximizeButton->hide();
    connect(d->maximizeButton, &QToolButton::clicked, this, &CellFrame::maximizeRequested);
    d->headerLayout->addWidget(d->maximizeButton);
    setMaximized(false);

    d->layout->addWidget(d->header);
    setBody(new QWidget);

    // Only the header opens the cell's menu: the body has menus of its own.
    d->header->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(d->header, &QWidget::customContextMenuRequested, this,
            [this](const QPoint &pos) { emit menuRequested(d->header->mapToGlobal(pos)); });
}

CellFrame::~CellFrame()
{
    // The header widget is the body's, so both go while d exists.
    setHeaderWidget(nullptr);
    delete d->body.data();
}

void CellFrame::setType(const QString &typeId, const QString &name, const QIcon &icon, bool known)
{
    d->type->setFill(known ? HeaderPill::Fill::Type : HeaderPill::Fill::Neutral, typeId);
    d->type->setText(name);
    d->type->setIcon(icon);
    d->type->setToolTip(dialogs::plainToolTip(name));
    d->row->refresh();
}

void CellFrame::setTitle(const QString &text, bool named)
{
    // Only the weight is set, so the rest of the font still follows the header's.
    QFont font;
    if (named)
        font.setBold(true);
    d->title->setFont(font);
    d->title->setText(text);
    d->title->setToolTip(dialogs::plainToolTip(text));
    d->row->refresh();
}

QString CellFrame::title() const
{
    return d->title->text();
}

void CellFrame::setCounts(const QString &text)
{
    d->counts->setText(text);
    d->counts->setToolTip(dialogs::plainToolTip(text));
    d->row->refresh();
}

QString CellFrame::counts() const
{
    return d->counts->text();
}

void CellFrame::setItemCount(std::optional<int> count)
{
    if (count == d->itemCount)
        return;
    d->itemCount = count;
    emit itemCountChanged();
}

std::optional<int> CellFrame::itemCount() const
{
    return d->itemCount;
}

void CellFrame::setItemCountWanted(bool isWanted)
{
    if (isWanted == d->isItemCountWanted)
        return;
    d->isItemCountWanted = isWanted;
    emit itemCountWantedChanged(isWanted);
}

bool CellFrame::isItemCountWanted() const
{
    return d->isItemCountWanted;
}

void CellFrame::setEditMode(bool on)
{
    if (d->editMode == on)
        return;
    d->editMode = on;
    d->header->editMode = on;
    if (on)
        d->header->setCursor(Qt::OpenHandCursor);
    else
        d->header->unsetCursor();
    update();
    emit editModeChanged(on);
}

bool CellFrame::editMode() const
{
    return d->editMode;
}

void CellFrame::setCellFocused(bool focused)
{
    d->focused = focused;
    update();
}

bool CellFrame::isCellFocused() const
{
    return d->focused;
}

void CellFrame::setColor(const QColor &color)
{
    if (d->color == color)
        return;
    d->color = color;
    update();
}

QColor CellFrame::color() const
{
    return d->color;
}

void CellFrame::setBody(QWidget *body)
{
    if (!body || body == d->body)
        return;
    delete d->body.data();
    d->body = body;
    body->setAutoFillBackground(true);
    body->setBackgroundRole(QPalette::Base);
    d->layout->addWidget(body, 1);
}

QWidget *CellFrame::body() const
{
    return d->body;
}

void CellFrame::setHeaderWidget(QWidget *widget)
{
    if (widget == d->headerWidget)
        return;
    if (QWidget *old = d->headerWidget) {
        // It belongs to someone else, so it leaves the header but is not deleted.
        d->headerLayout->removeWidget(old);
        old->hide();
        if (old->parentWidget() == d->header)
            old->setParent(nullptr);
    }
    d->headerWidget = widget;
    if (widget) {
        d->headerLayout->insertWidget(1, widget);
        widget->show();
    }
}

void CellFrame::setMaximizeButtonVisible(bool visible)
{
    d->maximizeButton->setVisible(visible);
}

void CellFrame::setMenuButtonVisible(bool visible)
{
    d->menuButton->setVisible(visible);
}

void CellFrame::setMaximized(bool maximized)
{
    const QString key =
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M).toString(QKeySequence::NativeText);
    d->maximizeButton->setIcon(
        icons::icon(maximized ? icons::Icon::Restore : icons::Icon::Maximize));
    d->maximizeButton->setToolTip(maximized ? tr("Restore (%1)").arg(key)
                                            : tr("Maximize (%1)").arg(key));
    d->maximizeButton->setAccessibleName(maximized ? tr("Restore") : tr("Maximize"));
}

void CellFrame::paintEvent(QPaintEvent * /*event*/)
{
    const QPalette &p = palette();
    const QColor window = p.color(QPalette::Window);
    const QColor highlight = p.color(QPalette::Highlight);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    QPainterPath path;
    path.addRoundedRect(outline(this), radius, radius);
    painter.fillPath(path, p.color(QPalette::Base));
    painter.save();
    painter.setClipPath(path);
    painter.fillRect(QRect(0, 0, width(), d->header->geometry().bottom() + 1),
                     d->color.isValid() ? colors::mix(window, d->color, colorStrength)
                                        : colors::mix(window, highlight, headerStrength));
    painter.restore();

    QPen pen(colors::mix(window, p.color(QPalette::WindowText), 0.15), 1);
    if (d->color.isValid())
        pen = QPen(d->color, borderWidth);
    if (d->focused || d->editMode)
        pen = QPen(highlight, d->focused && d->editMode ? 2 : 1,
                   d->editMode && !d->focused ? Qt::DashLine : Qt::SolidLine);
    // A wide border is drawn further in, so that none of it is cut at the edge.
    const qreal inset = pen.widthF() / 2;
    QPainterPath border;
    border.addRoundedRect(QRectF(rect()).adjusted(inset, inset, -inset, -inset),
                          radius - inset + 0.5, radius - inset + 0.5);
    painter.setPen(pen);
    painter.drawPath(border);
}

} // namespace highraven
