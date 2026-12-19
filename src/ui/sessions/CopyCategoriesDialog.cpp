#include "ui/sessions/CopyCategoriesDialog.h"

#include "dialogs/DialogParts.h"
#include "ui/data/CollectorChoice.h"
#include "ui/style/Icons.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

bool CopyCategoriesDialog::isPossible(CollectorData &collector)
{
    return collector.isLive() && collector.choice().collectors().size() > 1;
}

CopyCategoriesDialog::CopyCategoriesDialog(CollectorData &collector, QWidget *parent)
    : QDialog(parent),
      m_data(collector),
      m_to(collector.choice().current() ? collector.choice().current()->id : QString())
{
    setObjectName(u"copyCategoriesDialog"_s);
    setWindowTitle(tr("Copy categories"));
    m_collectors = new QComboBox(this);
    m_collectors->setObjectName(u"collectors"_s);
    m_collectors->setAttribute(Qt::WA_LayoutUsesWidgetRect); // or macOS cuts it
    // A long name must not make the dialog wide.
    m_collectors->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_collectors->setMinimumContentsLength(20);
    const QList<CollectorEntry> all = collector.choice().collectors();
    for (const CollectorEntry &one : all) {
        if (one.id != m_to)
            m_collectors->addItem(one.name, one.id);
    }
    m_list = new QListWidget(this);
    m_list->setObjectName(u"categories"_s);
    m_list->setIconSize(QSize(16, 16));
    m_list->setSelectionMode(QAbstractItemView::NoSelection);
    m_problem = dialogs::makeText(this, u"problem"_s);
    m_problem->hide();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_copy = buttons->addButton(tr("Copy"), QDialogButtonBox::AcceptRole);
    m_copy->setObjectName(u"copy"_s);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->addRow(tr("&From:"), m_collectors);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(dialogs::makeText(
        this, u"intro"_s,
        tr("Copies the names and colours to \"%1\", once. The two stay apart after that.")
            .arg(dialogs::shortName(this, collector.collectorName()))));
    layout->addLayout(form);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    connect(m_collectors, &QComboBox::currentIndexChanged, this, &CopyCategoriesDialog::load);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        m_left.clear();
        for (const Category &category : std::as_const(m_from.categories)) {
            if (!hasAlready(category))
                m_left.append(category);
        }
        m_isCopying = true;
        copyNext();
    });
    connect(&collector, &CollectorData::categoriesChanged, this, [this] {
        if (!m_isCopying)
            showCategories(m_from);
    });
    connect(&collector.choice(), &CollectorChoice::currentChanged, this, &QDialog::reject);
    load();
    resize(400, 360);
}

void CopyCategoriesDialog::load()
{
    if (m_reply)
        m_reply->disconnect(this);
    showCategories({});
    say({});
    PinnedClient *client = m_data.choice().client(m_collectors->currentData().toString());
    if (!client)
        return;
    m_reply = client->send("GET", "/categories");
    connect(m_reply, &PinnedReply::finished, this, [this](const PinnedAnswer &answer) {
        m_reply = nullptr;
        const auto json = answer.json();
        if (answer.result != PinnedAnswer::Result::Answered || answer.status != 200 || !json) {
            say(tr("That collector does not answer, or does not let us in."));
            return;
        }
        showCategories(Categories::fromJson(*json));
        if (m_from.categories.isEmpty())
            say(tr("That collector has no categories."));
        else if (!m_copy->isEnabled())
            say(tr("Everything there is here already."));
    });
}

bool CopyCategoriesDialog::hasAlready(const Category &category) const
{
    return std::ranges::any_of(m_data.categories().categories, [&](const Category &own) {
        return own.name.compare(category.name, Qt::CaseInsensitive) == 0;
    });
}

void CopyCategoriesDialog::showCategories(const Categories &categories)
{
    m_from = categories;
    m_list->clear();
    bool isAnyNew = false;
    for (const Category &category : std::as_const(m_from.categories)) {
        const bool isHere = hasAlready(category);
        isAnyNew = isAnyNew || !isHere;
        auto *item = new QListWidgetItem(
            icons::colourDot(QColor(category.colour)),
            isHere ? tr("%1 (already here)").arg(category.name) : category.name, m_list);
        if (isHere)
            item->setFlags(Qt::NoItemFlags);
    }
    m_copy->setEnabled(isAnyNew && !m_isCopying);
}

// One after the other, so that they keep their order.
void CopyCategoriesDialog::copyNext()
{
    m_copy->setEnabled(false);
    m_collectors->setEnabled(false);
    if (m_left.isEmpty()) {
        accept();
        return;
    }
    const Category next = m_left.takeFirst();
    m_data.addCategory(next.name, next.colour,
                       [self = QPointer(this)](const CollectorClient::Answer &answer) {
                           if (!self || !self->isVisible())
                               return;
                           if (answer.ok()) {
                               self->copyNext();
                               return;
                           }
                           self->m_isCopying = false;
                           self->m_collectors->setEnabled(true);
                           self->showCategories(self->m_from);
                           self->say(answer.error);
                       });
}

void CopyCategoriesDialog::say(const QString &problem)
{
    m_problem->setText(problem);
    m_problem->setVisible(!problem.isEmpty());
    dialogs::fit(this);
}

} // namespace highraven
