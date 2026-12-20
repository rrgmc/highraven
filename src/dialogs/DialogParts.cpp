#include "dialogs/DialogParts.h"

#include <QDialog>
#include <QFontDatabase>
#include <QHeaderView>
#include <QLabel>
#include <QLayout>
#include <QTreeWidget>

namespace highraven::dialogs
{

QLabel *makeText(QWidget *parent, const QString &name, const QString &text)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

QTreeWidget *makeList(QWidget *parent, const QString &name, const QStringList &columns)
{
    auto *list = new QTreeWidget(parent);
    list->setObjectName(name);
    list->setHeaderLabels(columns);
    list->setRootIsDecorated(false);
    list->setUniformRowHeights(true);
    list->setAllColumnsShowFocus(true);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->header()->setStretchLastSection(false);
    list->header()->setSectionsMovable(false);
    list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column < columns.size(); ++column)
        list->header()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    return list;
}

QLabel *makeNumber(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(QStringLiteral("number"));
    label->setTextFormat(Qt::PlainText);
    label->setAlignment(Qt::AlignCenter);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSizeF(parent->font().pointSizeF() * 3);
    font.setLetterSpacing(QFont::PercentageSpacing, 110);
    label->setFont(font);
    label->setMargin(8);
    return label;
}

QString shortName(const QWidget *widget, const QString &name)
{
    return widget->fontMetrics().elidedText(name, Qt::ElideMiddle, 260);
}

void fit(QDialog *dialog)
{
    QLayout *layout = dialog->layout();
    layout->activate();
    if (!dialog->isWindow()) { // a page of another one (PagedDialog)
        if (auto *window = qobject_cast<QDialog *>(dialog->window()))
            fit(window);
        return;
    }
    const int width = qMax(dialog->width(), layout->totalMinimumSize().width());
    const int height =
        layout->hasHeightForWidth() ? layout->totalHeightForWidth(width) : dialog->height();
    if (height > dialog->height() || width > dialog->width())
        dialog->resize(width, qMax(height, dialog->height()));
}

} // namespace highraven::dialogs
