#include "ui/sessions/CategoriesDialog.h"

#include "ui/data/CollectorChoice.h"
#include "ui/sessions/CategoryDialog.h"
#include "ui/sessions/CopyCategoriesDialog.h"
#include "ui/style/Icons.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSignalBlocker>

namespace highraven
{

using namespace Qt::StringLiterals;

CategoriesDialog::CategoriesDialog(CollectorData &collector, QWidget *parent)
    : QDialog(parent), m_data(collector)
{
    setObjectName(u"categoriesDialog"_s);
    setWindowTitle(tr("Categories"));

    m_list = new QListWidget(this);
    m_list->setObjectName(u"categories"_s);
    m_list->setIconSize(QSize(16, 16));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_problem = new QLabel(this);
    m_problem->setObjectName(u"problem"_s);
    m_problem->setTextFormat(Qt::PlainText);
    m_problem->setWordWrap(true);
    m_problem->hide();
    m_copied = new QLabel(this);
    m_copied->setObjectName(u"copied"_s);
    m_copied->setTextFormat(Qt::PlainText);
    m_copied->setWordWrap(true);
    m_copied->hide();

    auto *side = new QVBoxLayout;
    const auto add = [&](const QString &text, const QString &name, auto command) {
        auto *button = new QPushButton(text, this);
        button->setObjectName(name);
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, command);
        side->addWidget(button);
        return button;
    };
    m_new = add(tr("New..."), u"newCategory"_s, [this] { CategoryDialog(m_data, this).exec(); });
    m_edit = add(tr("Edit..."), u"editCategory"_s, [this] { edit(); });
    m_delete = add(tr("Delete..."), u"deleteCategory"_s, [this] { remove(); });
    side->addSpacing(12);
    m_up = add(tr("Move Up"), u"moveUp"_s, [this] { move(-1); });
    m_down = add(tr("Move Down"), u"moveDown"_s, [this] { move(1); });
    side->addSpacing(12);
    m_copy = add(tr("Copy..."), u"copyCategories"_s,
                 [this] { CopyCategoriesDialog(m_data, this).exec(); });
    m_copy->setToolTip(tr("Copy categories from another collector"));
    side->addStretch(1);

    auto *row = new QHBoxLayout;
    row->addWidget(m_list, 1);
    row->addLayout(side);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_copied);
    layout->addLayout(row, 1);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    connect(m_list, &QListWidget::currentRowChanged, this, &CategoriesDialog::update);
    connect(m_list, &QListWidget::itemDoubleClicked, this, &CategoriesDialog::edit);
    connect(&collector, &CollectorData::categoriesChanged, this, &CategoriesDialog::refresh);
    connect(&collector, &CollectorData::reloaded, this, &CategoriesDialog::refresh);
    connect(&collector, &CollectorData::stateChanged, this, &CategoriesDialog::update);
    connect(&collector, &CollectorData::copiedFromChanged, this, &CategoriesDialog::update);
    refresh();
    resize(420, 320);
}

void CategoriesDialog::refresh()
{
    const qint64 chosen =
        m_list->currentItem() ? m_list->currentItem()->data(Qt::UserRole).toLongLong() : 0;
    {
        const QSignalBlocker quiet(m_list);
        m_list->clear();
        for (const Category &category : m_data.categories().categories) {
            auto *item =
                new QListWidgetItem(icons::colourDot(QColor(category.colour)), category.name);
            item->setData(Qt::UserRole, category.id);
            m_list->addItem(item);
            if (category.id == chosen)
                m_list->setCurrentItem(item);
        }
        if (!m_list->currentItem() && m_list->count() > 0)
            m_list->setCurrentRow(0);
    }
    update();
}

void CategoriesDialog::update()
{
    const int row = m_list->currentRow();
    const bool can = m_data.canChangeSettings();
    m_new->setEnabled(can);
    m_copy->setVisible(m_data.choice().collectors().size() > 1);
    m_copy->setEnabled(can && CopyCategoriesDialog::isPossible(m_data));
    m_edit->setEnabled(can && row >= 0);
    m_delete->setEnabled(can && row >= 0);
    m_up->setEnabled(can && row > 0);
    m_down->setEnabled(can && row >= 0 && row + 1 < m_list->count());
    m_copied->setText(m_data.whyCopied());
    m_copied->setVisible(m_data.isCopy());
}

const Category *CategoriesDialog::current() const
{
    const QListWidgetItem *item = m_list->currentItem();
    if (!item)
        return nullptr;
    for (const Category &category : m_data.categories().categories) {
        if (category.id == item->data(Qt::UserRole).toLongLong())
            return &category;
    }
    return nullptr;
}

CollectorData::Done CategoriesDialog::answered()
{
    return [self = QPointer(this)](const CollectorClient::Answer &answer) {
        if (!self)
            return;
        self->m_problem->setText(answer.error);
        self->m_problem->setVisible(!answer.ok());
    };
}

void CategoriesDialog::edit()
{
    if (const Category *category = current(); category && m_data.canChangeSettings())
        CategoryDialog(m_data, *category, this).exec();
}

void CategoriesDialog::remove()
{
    const Category *found = current();
    if (!found)
        return;
    const Category category = *found; // the list can change while the question is open
    QMessageBox question(QMessageBox::Question, tr("Delete category"),
                         tr("Delete the category \"%1\"?").arg(category.name), QMessageBox::Cancel,
                         this);
    question.setObjectName(u"confirmDelete"_s);
    question.setInformativeText(tr("Its sessions stay, without a category. Projects that have it "
                                   "as their default lose that too."));
    auto *yes = question.addButton(tr("Delete"), QMessageBox::DestructiveRole);
    question.setDefaultButton(QMessageBox::Cancel);
    question.exec();
    if (question.clickedButton() == yes)
        m_data.deleteCategory(category.id, answered());
}

void CategoriesDialog::move(int by)
{
    QList<qint64> ids;
    for (const Category &category : m_data.categories().categories)
        ids << category.id;
    const int from = m_list->currentRow();
    const int to = from + by;
    if (from < 0 || to < 0 || from >= ids.size() || to >= ids.size())
        return;
    ids.move(from, to);
    m_data.orderCategories(ids, answered());
}

} // namespace highraven
