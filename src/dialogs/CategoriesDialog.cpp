#include "dialogs/CategoriesDialog.h"

#include "dialogs/CategoryDialog.h"
#include "dialogs/ColourDot.h"
#include "dialogs/CopyCategoriesDialog.h"
#include "dialogs/DialogParts.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

CategoriesDialog::CategoriesDialog(PinnedClient *client, const AppPaths &paths,
                                   const QString &collector, QWidget *parent)
    : QDialog(parent), m_client(client), m_paths(paths), m_collector(collector)
{
    setObjectName(u"categoriesDialog"_s);
    setWindowTitle(tr("Categories"));

    auto *intro = dialogs::makeText(
        this, u"intro"_s,
        tr("Your own labels for sessions, on every computer that shows the collector \"%1\". A "
           "session or a project gets one in High Raven.")
            .arg(dialogs::shortName(this, collector)));
    m_list = new QListWidget(this);
    m_list->setObjectName(u"categories"_s);
    m_list->setIconSize(QSize(16, 16));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();
    m_copied = dialogs::makeText(this, u"copied"_s);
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
    const auto editCurrent = [this] {
        if (const Category *category = current(); category && !m_isCopy)
            edit(*category);
    };
    m_new = add(tr("New..."), u"newCategory"_s, [this] { edit({}); });
    m_edit = add(tr("Edit..."), u"editCategory"_s, editCurrent);
    m_delete = add(tr("Delete..."), u"deleteCategory"_s, [this] { remove(); });
    side->addSpacing(12);
    m_up = add(tr("Move Up"), u"moveUp"_s, [this] { move(-1); });
    m_down = add(tr("Move Down"), u"moveDown"_s, [this] { move(1); });
    side->addSpacing(12);
    m_copy = add(tr("Copy..."), u"copyCategories"_s, [this] { copy(); });
    m_copy->setToolTip(tr("Copy categories from another collector"));
    side->addStretch(1);

    auto *row = new QHBoxLayout;
    row->addWidget(m_list, 1);
    row->addLayout(side);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addWidget(m_copied);
    layout->addLayout(row, 1);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    connect(m_list, &QListWidget::currentRowChanged, this, &CategoriesDialog::update);
    connect(m_list, &QListWidget::itemDoubleClicked, this, editCurrent);
    m_refresh.setSingleShot(true);
    connect(&m_refresh, &QTimer::timeout, this, [this] { ask("GET", "/categories"); });
    update();
    resize(460, 340);
}

CategoriesDialog::~CategoriesDialog()
{
    if (m_client) // it may be a child of this
        m_client->stopTelling(this);
}

void CategoriesDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    dialogs::fit(this);
    if (!event->spontaneous()) {
        m_refresh.start(0ms);
        askRole();
        update(); // another collector may have been paired since
    }
}

void CategoriesDialog::askRole()
{
    if (!m_client)
        return;
    connect(m_client->send("GET", "/settings", {}, 10s), &PinnedReply::finished, this,
            [this](const PinnedAnswer &answer) {
                // One too old to know it is no secondary.
                if (answer.result != PinnedAnswer::Result::Answered || answer.status != 200)
                    return;
                const QJsonObject json = answer.json().value_or(QJsonObject());
                if (json.value("role"_L1) == "secondary"_L1)
                    showCopiedFrom(json.value("primary"_L1)["name"_L1].toString());
            });
}

void CategoriesDialog::showCopiedFrom(const QString &primary)
{
    m_isCopy = true;
    m_copied->setText(tr("This collector is a secondary: it copies these from the primary, "
                         "\"%1\", where they are changed.")
                          .arg(dialogs::shortName(this, primary)));
    m_copied->show();
    update();
    dialogs::fit(this);
}

void CategoriesDialog::ask(const QByteArray &method, const QByteArray &path,
                           const QJsonObject &body)
{
    if (!m_client) {
        say(tr("This computer does not know that collector any more."));
        return;
    }
    const bool isList = method == "GET";
    const int asked = ++m_asked;
    m_refresh.stop();
    connect(m_client->send(method, path, body, 10s), &PinnedReply::finished, this,
            [this, isList, asked](const PinnedAnswer &answer) {
                const QJsonObject json = answer.json().value_or(QJsonObject());
                const bool isDone =
                    answer.result == PinnedAnswer::Result::Answered && answer.status < 300;
                if (answer.result != PinnedAnswer::Result::Answered)
                    say(tr("The collector does not answer."));
                else if (!isDone)
                    say(json.value("message"_L1).toString(tr("The collector refused it.")));
                else if (!isList || m_isListProblem)
                    say({}); // what a change could not do stays until the next one
                m_isListProblem = isList && !isDone;
                if (asked != m_asked)
                    return;
                if (isDone && isList)
                    showCategories(Categories::fromJson(json).categories);
                m_refresh.start(isList ? 5s : 0s);
            });
}

void CategoriesDialog::showCategories(const QList<Category> &categories)
{
    if (m_isKnown && categories == m_categories)
        return;
    const qint64 chosen = current() ? current()->id : 0;
    m_isKnown = true;
    m_categories = categories;
    {
        const QSignalBlocker quiet(m_list);
        m_list->clear();
        for (const Category &category : categories) {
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
    const bool can = m_isKnown && !m_isCopy;
    m_new->setEnabled(can);
    m_copy->setVisible(CopyCategoriesDialog::isPossible(m_paths));
    m_copy->setEnabled(can);
    m_edit->setEnabled(can && row >= 0);
    m_delete->setEnabled(can && row >= 0);
    m_up->setEnabled(can && row > 0);
    m_down->setEnabled(can && row >= 0 && row + 1 < m_list->count());
}

const Category *CategoriesDialog::current() const
{
    const int row = m_list->currentRow();
    return row >= 0 && row < m_categories.size() ? &m_categories.at(row) : nullptr;
}

void CategoriesDialog::say(const QString &problem)
{
    if (m_problem->text() == problem && m_problem->isHidden() == problem.isEmpty())
        return;
    m_problem->setText(problem);
    m_problem->setVisible(!problem.isEmpty());
    dialogs::fit(this);
}

void CategoriesDialog::edit(const Category &category)
{
    auto *dialog = new CategoryDialog(m_client, category, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this] {
        say({});
        ask("GET", "/categories");
    });
    dialog->open();
}

void CategoriesDialog::remove()
{
    const Category *found = current();
    if (!found)
        return;
    // The list can change while the question is open.
    auto *question = new QMessageBox(QMessageBox::Question, tr("Delete category"),
                                     tr("Delete the category \"%1\"?").arg(found->name),
                                     QMessageBox::Cancel, this);
    question->setObjectName(u"confirmDelete"_s);
    question->setAttribute(Qt::WA_DeleteOnClose);
    question->setTextFormat(Qt::PlainText);
    question->setInformativeText(tr("Its sessions stay, without a category. Projects that have it "
                                    "as their default lose that too."));
    auto *yes = question->addButton(tr("Delete"), QMessageBox::DestructiveRole);
    question->setDefaultButton(QMessageBox::Cancel);
    connect(yes, &QAbstractButton::clicked, this,
            [this, id = found->id] { ask("DELETE", "/categories/" + QByteArray::number(id)); });
    question->open();
}

void CategoriesDialog::move(int by)
{
    const int from = m_list->currentRow();
    const int to = from + by;
    if (from < 0 || to < 0 || from >= m_categories.size() || to >= m_categories.size())
        return;
    // Shown at once, so that a second click moves it on from there.
    QList<Category> moved = m_categories;
    moved.move(from, to);
    QJsonArray ids;
    for (const Category &category : std::as_const(moved))
        ids.append(category.id);
    showCategories(moved);
    ask("PUT", "/categories/order", {{"ids"_L1, ids}});
}

void CategoriesDialog::copy()
{
    auto *dialog = new CopyCategoriesDialog(m_client, m_paths, m_collector, m_categories, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    // Also when it was closed half-way.
    connect(dialog, &QDialog::finished, this, [this] { ask("GET", "/categories"); });
    dialog->open();
}

} // namespace highraven
