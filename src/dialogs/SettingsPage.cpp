#include "dialogs/SettingsPage.h"

#include "dialogs/DialogParts.h"
#include "mirante/look/Card.h"
#include "mirante/look/SwitchBox.h"

#include <QAbstractSpinBox>
#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kRowHeight = 28;

QLabel *dimText(QWidget *parent, const QString &name, const QString &text)
{
    QLabel *label = dialogs::makeText(parent, name, text);
    label->setForegroundRole(QPalette::PlaceholderText);
    return label;
}

// "More options" with a thin arrow, in the font of the other texts: a tool button of the system has
// a small one, a heavy arrow, and a fill for as long as it is on.
class MoreButton : public QToolButton
{
public:
    explicit MoreButton(QWidget *parent) : QToolButton(parent)
    {
        setObjectName(u"more"_s);
        setCheckable(true);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
    }

    QSize sizeHint() const override
    {
        const QFontMetrics metrics(parentWidget()->font());
        return {kTextAt + metrics.horizontalAdvance(text()) + 6, metrics.height() + 8};
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setFont(parentWidget()->font()); // macOS gives a tool button a smaller one
        painter.setRenderHint(QPainter::Antialiasing);
        if (hasFocus()) {
            painter.setPen(palette().color(QPalette::Highlight));
            painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
        }
        QPen pen(palette().color(QPalette::WindowText), 1.5);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen);
        painter.save();
        painter.translate(9, height() / 2.0);
        if (isChecked())
            painter.rotate(90);
        const QPointF arrow[] = {{-1.8, -3.6}, {1.8, 0}, {-1.8, 3.6}};
        painter.drawPolyline(arrow, 3);
        painter.restore();
        painter.drawText(rect().adjusted(kTextAt, 0, 0, 0),
                         Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, text());
    }

private:
    static constexpr int kTextAt = 19;
};

} // namespace

SettingsPage::SettingsPage(const QString &about, QWidget *parent) : QWidget(parent)
{
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(16, 14, 16, 16);
    column->setSpacing(14);
    m_cards = new QVBoxLayout;
    m_cards->setSpacing(14);
    column->addLayout(m_cards);
    column->addStretch(1);
    if (!about.isEmpty())
        addText(u"about"_s, about);
}

QLabel *SettingsPage::addText(const QString &name, const QString &text)
{
    QLabel *label = dimText(this, name, text);
    m_cards->addWidget(label);
    return label;
}

SettingsCard *SettingsPage::makeCard(QWidget *parent, QVBoxLayout *column, const QString &heading,
                                     const QString &about)
{
    auto *card = new SettingsCard(heading, about, parent);
    column->addWidget(card);
    return card;
}

SettingsCard *SettingsPage::addCard(const QString &heading, const QString &about)
{
    return makeCard(this, m_cards, heading, about);
}

SettingsCard *SettingsPage::addMore(const QString &heading, const QString &about)
{
    if (!m_more) {
        m_moreButton = new MoreButton(this);
        m_more = new QWidget(this);
        m_moreCards = new QVBoxLayout(m_more);
        m_moreCards->setContentsMargins(0, 0, 0, 0);
        m_moreCards->setSpacing(14);
        auto *column = qobject_cast<QVBoxLayout *>(layout());
        const int end = column->count() - 1; // before the stretch
        column->insertWidget(end, m_moreButton, 0, Qt::AlignLeft);
        column->insertWidget(end + 1, m_more);
        connect(m_moreButton, &QToolButton::toggled, this, &SettingsPage::openMore);
        openMore(false);
    }
    return makeCard(m_more, m_moreCards, heading, about);
}

void SettingsPage::countChanges()
{
    if (!m_more)
        return;
    const auto count =
        std::ranges::count_if(m_changes, [](const auto &isChanged) { return isChanged(); });
    // Open, they are all in sight, and the count would have to follow each of them.
    m_moreButton->setText(isMoreOpen() || count == 0 ? tr("More options")
                                                     : tr("More options (%1 changed)").arg(count));
    m_moreButton->updateGeometry(); // its own size hint
}

bool SettingsPage::isMoreOpen() const
{
    return m_more && !m_more->isHidden();
}

void SettingsPage::openMore(bool isOpen)
{
    if (!m_more)
        return;
    m_more->setVisible(isOpen);
    m_moreButton->setChecked(isOpen);
    countChanges();
}

void SettingsPage::reveal(const QWidget *field)
{
    if (m_more && m_more->isAncestorOf(field))
        openMore(true);
}

SettingsCard::SettingsCard(const QString &heading, const QString &about, QWidget *parent)
    : QWidget(parent)
{
    auto *all = new QVBoxLayout(this);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(5);
    if (!heading.isEmpty())
        all->addWidget(mirante::Card::makeHeading(heading, this));
    if (!about.isEmpty())
        all->addWidget(dimText(this, u"about"_s, about));
    m_card = new mirante::Card(this);
    m_card->setAccessibleName(heading);
    m_column = new QVBoxLayout(m_card);
    m_column->setContentsMargins(14, 6, 14, 6);
    m_column->setSpacing(5);
    all->addWidget(m_card);
}

QLabel *SettingsCard::addRow(const QString &name, QWidget *field)
{
    auto *whole = new QWidget(m_card);
    auto *row = new QHBoxLayout(whole);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(12);
    auto *label = new QLabel(name, whole);
    label->setTextFormat(Qt::PlainText);
    label->setBuddy(field);
    row->addWidget(label);
    if (field->sizePolicy().expandingDirections().testFlag(Qt::Horizontal)) {
        row->addWidget(field, 1);
    } else {
        row->addStretch(1);
        row->addWidget(field);
    }
    addRow(whole);
    return label;
}

void SettingsCard::addRow(QWidget *whole)
{
    whole->setMinimumHeight(kRowHeight);
    auto *line = new mirante::Hairline(m_card);
    m_column->addWidget(line);
    m_column->addWidget(whole);
    m_rows.append({whole, line});
    whole->installEventFilter(this);
    // The page scrolls, and the wheel would change a field that comes under the pointer.
    QList<QWidget *> fields = whole->findChildren<QWidget *>();
    fields.append(whole);
    for (QWidget *field : std::as_const(fields)) {
        if (qobject_cast<QComboBox *>(field) || qobject_cast<QAbstractSpinBox *>(field)) {
            field->setFocusPolicy(Qt::StrongFocus);
            field->installEventFilter(this);
        }
    }
    showLines();
}

QCheckBox *SettingsCard::addSwitch(const QString &name, const QString &text, bool isOn)
{
    auto *box = new mirante::SwitchBox(text, m_card);
    box->setObjectName(name);
    box->setChecked(isOn);
    // macOS lets a check box stand out of its place, and this one draws all of it itself.
    box->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    addRow(box);
    return box;
}

QComboBox *SettingsCard::addChoice(const QString &name, const QString &text)
{
    auto *box = new QComboBox(m_card);
    box->setObjectName(name);
    box->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    addRow(text, box);
    return box;
}

QLabel *SettingsCard::addText(const QString &name, const QString &text)
{
    QLabel *label = dimText(m_card, name, text);
    addRow(label);
    return label;
}

void SettingsCard::setRowVisible(QWidget *field, bool isVisible)
{
    for (const Row &row : std::as_const(m_rows)) {
        if (row.whole == field || row.whole->isAncestorOf(field))
            row.whole->setVisible(isVisible);
    }
}

bool SettingsCard::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ShowToParent || event->type() == QEvent::HideToParent)
        showLines();
    if (event->type() == QEvent::Wheel) {
        event->ignore(); // so that the page gets it
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void SettingsCard::showLines()
{
    bool isFirst = true;
    for (const Row &row : std::as_const(m_rows)) {
        const bool isHidden = row.whole->isHidden();
        row.line->setVisible(!isHidden && !isFirst);
        isFirst = isFirst && isHidden;
    }
    setVisible(!isFirst);
}

} // namespace highraven
