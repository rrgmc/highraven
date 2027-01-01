// Copied from src/layout/CellFrame.cpp of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "dashboard/layout/CellFrame.h"

#include "dashboard/layout/HeaderPill.h"
#include "look/Colors.h"
#include "look/FrameColor.h"
#include "look/LineIcons.h"
#include "look/PlainText.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <chrono>
#include <functional>

namespace highraven
{

namespace
{

using namespace std::chrono_literals;

constexpr int borderWidth = 2; // the widest one, so nothing moves when it changes
constexpr qreal radius = 6;
constexpr qreal headerStrength = 0.12; // how much highlight color is in the header
constexpr qreal colorStrength = 0.3;   // how much of the panel's own color is in its header

// Of a hidden header: the height at the top edge that asks for it, how long the mouse rests there,
// so that it does not flash as the mouse goes by, and how long it stays when the mouse has left.
constexpr int edgeHeight = 8;
constexpr auto showDelay = 250ms;
constexpr auto hideDelay = 400ms;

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
    std::function<QColor()> fill; // set while it is over the body

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        if (!fill)
            return; // the frame paints it
        QPainter painter(this);
        painter.fillRect(rect(), fill());
        painter.fillRect(QRect(0, height() - 1, width(), 1),
                         colors::mix(palette().color(QPalette::Window),
                                     palette().color(QPalette::WindowText), 0.15));
    }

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
    QString background;
    QColor frameColor; // invalid for the system's
    bool isHeaderHidden = false;
    bool isHeaderShownInEditMode = true;
    bool isMaximized = false;
    bool isHeaderInPlace = true;
    QWidget *edge = nullptr; // at the top, over the body, while the header is hidden
    QTimer showHeader;
    QTimer hideHeader;

    QVBoxLayout *layout = nullptr;
    CellHeader *header = nullptr;
    QHBoxLayout *headerLayout = nullptr;
    HeaderRow *row = nullptr;
    HeaderPill *type = nullptr;
    QString typeName;
    HeaderPill *title = nullptr;
    QString titleText;
    bool isNamed = false;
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
    d->header->onDrag = [this] {
        const QPointer<CellFrame> self(this); // the drop can replace this cell
        emit dragStarted();
        // No Leave may come when a drag ends elsewhere.
        if (self && !d->isHeaderInPlace)
            d->hideHeader.start();
    };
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
    d->menuButton->setIcon(icons::icon(icons::LineIcon::Menu));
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
    d->header->installEventFilter(this);
    d->edge = new QWidget(this);
    d->edge->setObjectName(QStringLiteral("headerEdge"));
    d->edge->installEventFilter(this);
    d->edge->hide();
    d->showHeader.setSingleShot(true);
    d->showHeader.setInterval(showDelay);
    connect(&d->showHeader, &QTimer::timeout, this, &CellFrame::showHeaderOverBody);
    d->hideHeader.setSingleShot(true);
    d->hideHeader.setInterval(hideDelay);
    connect(&d->hideHeader, &QTimer::timeout, this, &CellFrame::hideHeaderOverBody);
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

void CellFrame::setType(const QString &name, const QIcon &icon, std::optional<int> hue)
{
    d->type->setFill(hue ? HeaderPill::Fill::Type : HeaderPill::Fill::Neutral, hue.value_or(0));
    d->type->setIcon(icon);
    d->typeName = name;
    showTitle();
}

void CellFrame::setTitle(const QString &text, bool named)
{
    d->titleText = text;
    d->isNamed = named;
    showTitle();
}

void CellFrame::showTitle()
{
    // The icon and the color of the pill still tell the type, and its tooltip says it.
    const bool isInPill = d->isNamed && !d->titleText.isEmpty() && !d->typeName.isEmpty();
    d->type->setText(isInPill ? d->titleText : d->typeName);
    d->type->setToolTip(dialogs::plainToolTip(
        isInPill ? d->titleText + QLatin1Char('\n') + d->typeName : d->typeName));
    const QString beside = isInPill ? QString() : d->titleText;
    d->title->setText(beside);
    d->title->setToolTip(dialogs::plainToolTip(beside));
    d->row->refresh();
}

QString CellFrame::title() const
{
    return d->titleText;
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
    placeHeader();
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

void CellFrame::setBackground(const QString &background)
{
    if (d->background == background)
        return;
    d->background = background;
    showBackground();
}

void CellFrame::setFrameColor(const QColor &color)
{
    if (d->frameColor == color)
        return;
    d->frameColor = color;
    if (d->background == framecolor::kOfWindow)
        showBackground();
}

QColor CellFrame::backgroundColor() const
{
    if (d->background != framecolor::kOfWindow)
        return QColor(d->background);
    return d->frameColor.isValid() ? d->frameColor : palette().color(QPalette::Window);
}

void CellFrame::showBackground()
{
    framecolor::setGround(d->body, backgroundColor());
    update();
}

void CellFrame::changeEvent(QEvent *event)
{
    QFrame::changeEvent(event);
    // The system turned light or dark, and the body has a palette of its own.
    if (event->type() == QEvent::PaletteChange && !d->background.isEmpty())
        showBackground();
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
    if (!d->background.isEmpty())
        showBackground();
    placeOverBody();
}

void CellFrame::setHeaderHidden(bool hidden)
{
    d->isHeaderHidden = hidden;
    placeHeader();
}

bool CellFrame::isHeaderHidden() const
{
    return d->isHeaderHidden;
}

void CellFrame::setHeaderShownInEditMode(bool shown)
{
    d->isHeaderShownInEditMode = shown;
    placeHeader();
}

void CellFrame::placeHeader()
{
    const bool isInPlace =
        !d->isHeaderHidden || d->isMaximized || (d->editMode && d->isHeaderShownInEditMode);
    if (isInPlace == d->isHeaderInPlace)
        return;
    d->isHeaderInPlace = isInPlace;
    d->showHeader.stop();
    d->hideHeader.stop();
    d->edge->setVisible(!isInPlace);
    if (isInPlace) {
        d->header->fill = nullptr;
        d->layout->insertWidget(0, d->header);
        d->header->show();
    } else {
        d->layout->removeWidget(d->header);
        d->header->fill = [this] { return headerColor(); };
        hideHeader();
        placeOverBody();
    }
    update();
}

// The header and the edge that asks for it, which no layout places.
void CellFrame::placeOverBody()
{
    if (d->isHeaderInPlace)
        return;
    const int width = this->width() - 2 * borderWidth;
    d->edge->setGeometry(borderWidth, 0, width, edgeHeight);
    d->edge->raise();
    d->header->setGeometry(borderWidth, borderWidth, width, d->header->sizeHint().height());
    d->header->raise();
}

void CellFrame::showHeaderOverBody()
{
    if (d->isHeaderInPlace)
        return;
    d->showHeader.stop();
    placeOverBody();
    d->header->show();
}

void CellFrame::hideHeaderOverBody()
{
    if (d->isHeaderInPlace)
        return;
    // Its menu is open, or that of a button in it.
    if (QApplication::activePopupWidget()) {
        d->hideHeader.start();
        return;
    }
    hideHeader();
}

void CellFrame::hideHeader()
{
    // Else the focus would go to some other widget.
    if (d->header->isAncestorOf(QApplication::focusWidget()))
        setFocus();
    d->header->hide();
}

void CellFrame::resizeEvent(QResizeEvent *event)
{
    QFrame::resizeEvent(event);
    placeOverBody();
}

bool CellFrame::eventFilter(QObject *watched, QEvent *event)
{
    if (!d->isHeaderInPlace) {
        switch (event->type()) {
        case QEvent::Enter:
            d->hideHeader.stop();
            if (watched == d->edge && d->header->isHidden())
                d->showHeader.start();
            break;
        case QEvent::Leave:
            d->showHeader.stop();
            if (!d->header->isHidden())
                d->hideHeader.start();
            break;
        case QEvent::MouseButtonPress:
            if (watched == d->edge)
                showHeaderOverBody();
            break;
        default:
            break;
        }
    }
    return QFrame::eventFilter(watched, event);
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
    d->isMaximized = maximized;
    placeHeader();
    const QString key =
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M).toString(QKeySequence::NativeText);
    d->maximizeButton->setIcon(
        icons::icon(maximized ? icons::LineIcon::Restore : icons::LineIcon::Maximize));
    d->maximizeButton->setToolTip(maximized ? tr("Restore (%1)").arg(key)
                                            : tr("Maximize (%1)").arg(key));
    d->maximizeButton->setAccessibleName(maximized ? tr("Restore") : tr("Maximize"));
}

QColor CellFrame::headerColor() const
{
    const QColor window = palette().color(QPalette::Window);
    return d->color.isValid()
               ? colors::mix(window, d->color, colorStrength)
               : colors::mix(window, palette().color(QPalette::Highlight), headerStrength);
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
    const QColor background = backgroundColor();
    painter.fillPath(path, background.isValid() ? background : p.color(QPalette::Base));
    if (d->isHeaderInPlace) {
        painter.save();
        painter.setClipPath(path);
        painter.fillRect(QRect(0, 0, width(), d->header->geometry().bottom() + 1), headerColor());
        painter.restore();
    }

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
