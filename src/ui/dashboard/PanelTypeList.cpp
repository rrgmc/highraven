#include "ui/dashboard/PanelTypeList.h"

#include "ui/panels/PanelRegistry.h"
#include "ui/style/Colours.h"

#include <QAbstractButton>
#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QVBoxLayout>

#include <functional>

namespace highraven
{

namespace
{

constexpr int iconSide = 20;
constexpr int margin = 8;

// One type: its icon, its name, and what it shows.
class TypeRow : public QAbstractButton
{
public:
    TypeRow(const PanelType &type, QWidget *parent)
        : QAbstractButton(parent), m_description(type.description())
    {
        setText(type.name());
        setIcon(type.icon());
        setObjectName(QStringLiteral("panelType_") + type.id());
        setAccessibleDescription(m_description);
        setToolTip(m_description);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_Hover);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    std::function<void()> onDrag;

    QSize sizeHint() const override
    {
        const int text = qMax(QFontMetrics(nameFont()).horizontalAdvance(this->text()),
                              fontMetrics().horizontalAdvance(m_description));
        return {text + iconSide + 3 * margin, 2 * fontMetrics().height() + margin + 4};
    }
    QSize minimumSizeHint() const override { return {iconSide + 8 * margin, sizeHint().height()}; }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        m_press = event->position().toPoint();
        QAbstractButton::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (isDown() && (event->buttons() & Qt::LeftButton) &&
            (event->position().toPoint() - m_press).manhattanLength() >=
                QApplication::startDragDistance()) {
            setDown(false); // so the release is no click
            onDrag();
            return;
        }
        QAbstractButton::mouseMoveEvent(event);
    }

    void paintEvent(QPaintEvent * /*event*/) override
    {
        const QPalette &p = palette();
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QColor fill = p.color(QPalette::WindowText);
        fill.setAlphaF(isDown() ? 0.16F : underMouse() || hasFocus() ? 0.08F : 0.0F);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(rect(), 5, 5);

        icon().paint(&painter, QRect(margin, (height() - iconSide) / 2, iconSide, iconSide));
        const QRect text = rect().adjusted(iconSide + 2 * margin, 0, -margin, 0);
        const int line = fontMetrics().height();
        const QRect name(text.left(), (height() - 2 * line) / 2, text.width(), line);
        const QFont normal = font();
        painter.setFont(nameFont());
        painter.setPen(p.color(QPalette::WindowText));
        painter.drawText(
            name, Qt::AlignLeft | Qt::AlignVCenter,
            painter.fontMetrics().elidedText(this->text(), Qt::ElideRight, name.width()));
        painter.setFont(normal);
        painter.setPen(
            colours::mix(p.color(QPalette::WindowText), p.color(QPalette::Window), 0.35));
        painter.drawText(
            name.translated(0, line), Qt::AlignLeft | Qt::AlignVCenter,
            painter.fontMetrics().elidedText(m_description, Qt::ElideRight, name.width()));
    }

private:
    QFont nameFont() const
    {
        QFont bold = font();
        bold.setWeight(QFont::DemiBold);
        return bold;
    }

    QString m_description;
    QPoint m_press;
};

} // namespace

PanelTypeList::PanelTypeList(const PanelRegistry &registry, QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    for (const PanelType *type : registry.types()) {
        auto *row = new TypeRow(*type, this);
        const QString id = type->id();
        connect(row, &QAbstractButton::clicked, this, [this, id] { emit picked(id); });
        row->onDrag = [this, id] { emit dragStarted(id); };
        layout->addWidget(row);
    }
}

PanelTypePopup::PanelTypePopup(const PanelRegistry &registry, QWidget *parent)
    : QWidget(parent, Qt::Popup)
{
    setObjectName(QStringLiteral("panelTypePopup"));
    setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    auto *list = new PanelTypeList(registry, this);
    layout->addWidget(list);
    // Closed first: what follows may open a menu or run a drag, which the popup would swallow.
    connect(list, &PanelTypeList::picked, this, [this](const QString &type) {
        hide();
        emit picked(type);
        close();
        deleteLater();
    });
    connect(list, &PanelTypeList::dragStarted, this, [this](const QString &type) {
        hide();
        emit dragStarted(type);
        close();
        deleteLater();
    });
}

void PanelTypePopup::showUnder(const QWidget *button)
{
    adjustSize();
    const QRect area = button->screen()->availableGeometry();
    QPoint at = button->mapToGlobal(QPoint(0, button->height() + 2));
    at.setX(qBound(area.left(), at.x(), qMax(area.left(), area.right() - width())));
    move(at);
    show();
    if (auto *first = findChild<QAbstractButton *>())
        first->setFocus(Qt::PopupFocusReason);
}

void PanelTypePopup::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    painter.fillRect(rect(), palette().color(QPalette::Window));
    painter.setPen(colours::mix(palette().color(QPalette::Window),
                                palette().color(QPalette::WindowText), 0.25));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
}

} // namespace highraven
