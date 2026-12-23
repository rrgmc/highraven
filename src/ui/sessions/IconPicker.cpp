// Copied from src/ui/ActionIconDialog.cpp of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "ui/sessions/IconPicker.h"

#include "ui/style/IconLibrary.h"

#include <QAbstractListModel>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kIcon = 24;
constexpr int kCell = 44;
constexpr int kRadius = 6;
constexpr int kIdRole = Qt::UserRole;

// The icon in the middle of its cell, on a tint of the accent colour when it is chosen. The default
// delegate leaves room for a text under it.
class IconDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const bool isChosen = option.state & QStyle::State_Selected;
        if (isChosen || option.state & QStyle::State_MouseOver) {
            const QColor accent = option.palette.color(QPalette::Active, QPalette::Highlight);
            QColor tint = accent;
            tint.setAlphaF(isChosen ? 0.25f : 0.1f);
            painter->setPen(isChosen ? QPen(accent, 1.5) : QPen(Qt::NoPen));
            painter->setBrush(tint);
            painter->drawRoundedRect(QRectF(option.rect).adjusted(2, 2, -2, -2), kRadius, kRadius);
        }
        const QRect place =
            QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, QSize(kIcon, kIcon), option.rect);
        iconlibrary::paint(*painter, place, index.data(kIdRole).toString(),
                           option.palette.color(QPalette::Text),
                           option.palette.color(QPalette::Base));
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem & /*option*/,
                   const QModelIndex & /*index*/) const override
    {
        return {kCell, kCell};
    }
};

} // namespace

// The icons that the search found.
class IconListModel : public QAbstractListModel
{
public:
    explicit IconListModel(QObject *parent)
        : QAbstractListModel(parent), m_icons(iconlibrary::search({}))
    {
    }

    void search(const QString &text)
    {
        beginResetModel();
        m_icons = iconlibrary::search(text);
        endResetModel();
    }

    const iconlibrary::Icon *at(const QModelIndex &index) const
    {
        return index.isValid() ? m_icons.value(index.row()) : nullptr;
    }

    int rowOf(const QString &id) const
    {
        const auto found = std::ranges::find(m_icons, id, &iconlibrary::Icon::id);
        return found == m_icons.end() ? -1 : int(found - m_icons.begin());
    }

    int rowCount(const QModelIndex &parent = {}) const override
    {
        return parent.isValid() ? 0 : int(m_icons.size());
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        const iconlibrary::Icon *icon = at(index);
        if (!icon)
            return {};
        switch (role) {
        case kIdRole:
            return icon->id;
        case Qt::ToolTipRole:
        case Qt::AccessibleTextRole:
            return icon->title;
        default:
            return {};
        }
    }

private:
    QList<const iconlibrary::Icon *> m_icons;
};

IconPicker::IconPicker(const QString &current, QWidget *parent) : QDialog(parent), m_icon(current)
{
    setObjectName(u"iconPicker"_s);
    setWindowTitle(tr("Choose an Icon"));
    m_search = new QLineEdit(this);
    m_search->setObjectName(u"search"_s);
    m_search->setPlaceholderText(tr("Search, such as laptop, home or Claude"));
    m_search->setClearButtonEnabled(true);

    m_model = new IconListModel(this);
    m_list = new QListView(this);
    m_list->setObjectName(u"icons"_s);
    m_list->setAccessibleName(tr("Icons"));
    m_list->setModel(m_model);
    m_list->setItemDelegate(new IconDelegate(m_list));
    m_list->setMouseTracking(true); // for the one under the mouse
    m_list->setViewMode(QListView::IconMode);
    m_list->setMovement(QListView::Static);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setUniformItemSizes(true);
    m_list->setGridSize(QSize(kCell, kCell));

    m_title = new QLabel(this);
    m_title->setObjectName(u"title"_s);
    m_title->setTextFormat(Qt::PlainText);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);

    connect(m_search, &QLineEdit::textChanged, this, &IconPicker::search);
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this,
            &IconPicker::showCurrent);
    connect(m_list, &QListView::doubleClicked, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_search);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_title);
    layout->addWidget(buttons);
    resize(560, 480);
    search({});
    m_search->setFocus();
}

void IconPicker::search(const QString &text)
{
    m_model->search(text);
    // The one that was chosen, where the search has it, else the best that it found.
    const QModelIndex index = m_model->index(std::max(0, m_model->rowOf(m_icon)));
    m_list->setCurrentIndex(index);
    if (index.isValid())
        m_list->scrollTo(index);
    showCurrent();
}

void IconPicker::showCurrent()
{
    const iconlibrary::Icon *icon = m_model->at(m_list->currentIndex());
    m_ok->setEnabled(icon);
    m_title->setText(icon ? icon->title : tr("No icon matches."));
    if (icon)
        m_icon = icon->id;
}

} // namespace highraven
