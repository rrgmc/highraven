#include "dialogs/PagedDialog.h"

#include "dialogs/DialogParts.h"
#include "dialogs/SettingsPage.h"
#include "mirante/look/Card.h"
#include "mirante/look/Colors.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPageRole = Qt::UserRole; // of an item in the list: its page's name; a heading: none
constexpr int kPageWidth = 540;
constexpr int kLeastHeight = 380;
constexpr int kMostHeight = 640;

// The names of the pages, with the same rounded fill in the highlight color as a tab in front has
// (AppStyle), and the headings over them small and dim.
class PageDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const QFontMetrics metrics(fontOf(option, index));
        const QString text = index.data().toString();
        const int above = isHeading(index) && index.row() > 0 ? 12 : 0;
        return {metrics.horizontalAdvance(text) + 2 * (kMargin + kPadding),
                metrics.height() + 10 + above};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        const QPalette &palette = option.palette;
        QColor ink = palette.color(QPalette::Active, QPalette::WindowText);
        const QRect fill = option.rect.adjusted(kMargin, 1, -kMargin, -1);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        if (isHeading(index)) {
            ink = mirante::colors::mix(palette.color(QPalette::Active, QPalette::Window), ink, 0.6);
        } else if (option.state.testFlag(QStyle::State_Selected)) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(palette.color(QPalette::Active, QPalette::Highlight));
            painter->drawRoundedRect(fill, 6, 6);
            ink = palette.color(QPalette::Active, QPalette::HighlightedText);
        } else if (option.state.testFlag(QStyle::State_MouseOver)) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(
                mirante::colors::mix(palette.color(QPalette::Active, QPalette::Window), ink, 0.08));
            painter->drawRoundedRect(fill, 6, 6);
        }
        painter->setFont(fontOf(option, index));
        painter->setPen(ink);
        const int place = isHeading(index) ? Qt::AlignBottom : Qt::AlignVCenter;
        painter->drawText(fill.adjusted(kPadding, 0, -kPadding, isHeading(index) ? -3 : 0),
                          Qt::AlignLeft | place | Qt::TextSingleLine, index.data().toString());
        painter->restore();
    }

private:
    static constexpr int kMargin = 8;
    static constexpr int kPadding = 9;

    static bool isHeading(const QModelIndex &index) { return !index.data(kPageRole).isValid(); }

    static QFont fontOf(const QStyleOptionViewItem &option, const QModelIndex &index)
    {
        QFont font = option.font;
        if (isHeading(index))
            font.setPointSizeF(font.pointSizeF() * 0.88);
        return font;
    }
};

} // namespace

PagedDialog::PagedDialog(QWidget *parent) : QDialog(parent)
{
    m_list = new QListWidget(this);
    m_list->setObjectName(u"pageList"_s);
    m_list->setAccessibleName(tr("Pages"));
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setItemDelegate(new PageDelegate(m_list));
    m_list->setMouseTracking(true);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setBackgroundRole(QPalette::Window);
    m_list->viewport()->setAutoFillBackground(false);
    m_pages = new QStackedWidget(this);
    m_pages->setObjectName(u"pages"_s);
    connect(m_list, &QListWidget::currentItemChanged, this, [this](const QListWidgetItem *item) {
        if (!item)
            return;
        for (int i = 0; i < m_pages->count(); ++i) {
            if (m_pages->widget(i)->objectName() == item->data(kPageRole).toString())
                m_pages->setCurrentIndex(i);
        }
    });
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();
    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    okButton()->setObjectName(u"ok"_s);
    connect(m_buttons, &QDialogButtonBox::accepted, this, [this] {
        okButton()->setEnabled(false);
        applyThen([dialog = QPointer<PagedDialog>(this)](const QString &problem) {
            if (!dialog)
                return;
            dialog->okButton()->setEnabled(true);
            dialog->say(problem);
            if (problem.isEmpty())
                dialog->accept();
        });
    });
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *both = new QHBoxLayout;
    both->setSpacing(0);
    both->addWidget(m_list);
    both->addWidget(m_pages, 1);
    auto *foot = new QVBoxLayout;
    foot->setContentsMargins(16, 12, 16, 12);
    foot->setSpacing(10);
    foot->addWidget(m_problem);
    foot->addWidget(m_buttons);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 8, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(both, 1);
    layout->addWidget(new mirante::Hairline(this));
    layout->addLayout(foot);
}

QPushButton *PagedDialog::okButton() const
{
    return m_buttons->button(QDialogButtonBox::Ok);
}

void PagedDialog::showPage(const QString &name)
{
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem *item = m_list->item(i);
        if (item->data(kPageRole).isValid() && item->data(kPageRole).toString() == name)
            m_list->setCurrentItem(item);
    }
}

void PagedDialog::showField(QWidget *field)
{
    for (int i = 0; i < m_pages->count(); ++i) {
        QWidget *page = m_pages->widget(i);
        if (!page->isAncestorOf(field))
            continue;
        showPage(page->objectName());
        if (auto *cards = page->findChild<SettingsPage *>()) {
            cards->reveal(field);
            // The row has its place only once what was folded is laid out.
            cards->layout()->activate();
            qobject_cast<QScrollArea *>(page)->ensureWidgetVisible(field);
        }
    }
    field->setFocus();
}

QString PagedDialog::currentPage() const
{
    return m_pages->currentWidget() ? m_pages->currentWidget()->objectName() : QString();
}

void PagedDialog::addHeading(const QString &text)
{
    auto *item = new QListWidgetItem(text, m_list);
    item->setFlags(Qt::NoItemFlags); // the arrow keys pass over it
}

void PagedDialog::add(QWidget *page, const QString &name, const QString &title)
{
    page->setObjectName(name);
    m_pages->addWidget(page);
    auto *item = new QListWidgetItem(title, m_list);
    item->setData(kPageRole, name);
    if (!m_list->currentItem())
        m_list->setCurrentItem(item);
    // As wide as its longest name, with room for the scroll bar of a low window.
    m_list->setFixedWidth(m_list->sizeHintForColumn(0) + 12);
}

SettingsPage *PagedDialog::addPage(const QString &name, const QString &title, const QString &about)
{
    auto *scroll = new QScrollArea(m_pages);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFocusPolicy(Qt::NoFocus);
    auto *page = new SettingsPage(about, scroll);
    scroll->setWidget(page);
    // Both draw nothing of their own, so that the window shows behind the cards.
    scroll->viewport()->setAutoFillBackground(false);
    page->setAutoFillBackground(false);
    add(scroll, name, title);
    return page;
}

void PagedDialog::addDialog(QDialog *page)
{
    page->setParent(m_pages, Qt::Widget);
    page->setAttribute(Qt::WA_Moved); // or it centers itself on its parent when it shows
    if (const auto *box = page->findChild<QDialogButtonBox *>()) {
        if (QPushButton *close = box->button(QDialogButtonBox::Close))
            close->hide();
    }
    page->installEventFilter(this);
    add(page, page->objectName(), page->windowTitle());
}

// Escape closes a dialog, and would leave an empty page.
bool PagedDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(event)->matches(QKeySequence::Cancel)) {
        reject();
        return true;
    }
    return QDialog::eventFilter(watched, event);
}

void PagedDialog::say(const QString &problem)
{
    m_problem->setText(problem);
    m_problem->setVisible(!problem.isEmpty());
    dialogs::fit(this);
}

// As high as its highest page needs, within limits: a page that is longer scrolls.
void PagedDialog::fitPages()
{
    // What has not been shown yet has the sizes from before its style and its texts were set.
    for (SettingsPage *page : findChildren<SettingsPage *>()) {
        for (QWidget *part : page->findChildren<QWidget *>()) {
            part->ensurePolished();
            part->updateGeometry();
        }
        for (QLayout *part : page->findChildren<QLayout *>())
            part->invalidate();
        page->layout()->activate();
    }
    int width = kPageWidth;
    for (const SettingsPage *page : findChildren<SettingsPage *>())
        width = std::max(width, page->minimumSizeHint().width() + 20); // the scroll bar's
    int height = kLeastHeight;
    for (const SettingsPage *page : findChildren<SettingsPage *>()) {
        const QLayout *cards = page->layout();
        height = std::max(height, cards->hasHeightForWidth() ? cards->totalHeightForWidth(width)
                                                             : cards->totalSizeHint().height());
    }
    const int rest = layout()->totalSizeHint().height() -
                     std::max(m_pages->sizeHint().height(), m_list->sizeHint().height());
    const QSize room = screen()->availableGeometry().size();
    resize(std::min(m_list->width() + width, room.width() * 95 / 100),
           std::min(std::min(height, kMostHeight) + rest, room.height() * 9 / 10));
}

void PagedDialog::showEvent(QShowEvent *event)
{
    if (!m_wasShown) {
        m_wasShown = true;
        fitPages();
    }
    QDialog::showEvent(event);
    dialogs::fit(this);
}

} // namespace highraven
