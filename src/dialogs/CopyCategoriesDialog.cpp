#include "dialogs/CopyCategoriesDialog.h"

#include "dialogs/DialogParts.h"
#include "mirante/look/ColorDot.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

bool CopyCategoriesDialog::isPossible(const AppPaths &paths)
{
    QString error;
    const auto list = PairedList(paths).load(&error);
    return list && std::ranges::any_of(list->collectors, [](const KnownCollector &collector) {
               return !collector.isLocal;
           });
}

CopyCategoriesDialog::CopyCategoriesDialog(PinnedClient *client, const AppPaths &paths,
                                           const QString &name, const QList<Category> &own,
                                           QWidget *parent)
    : QDialog(parent), m_client(client), m_own(own), m_watch(paths, TokenKind::Ui)
{
    setObjectName(u"copyCategoriesDialog"_s);
    setWindowTitle(tr("Copy categories"));
    m_collectors = new QComboBox(this);
    m_collectors->setObjectName(u"collectors"_s);
    m_collectors->setAttribute(Qt::WA_LayoutUsesWidgetRect); // or macOS cuts it
    // A long name must not make the dialog wide.
    m_collectors->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_collectors->setMinimumContentsLength(20);
    m_watch.start(); // a list that cannot be read has no collectors
    for (const auto &link : m_watch.links()) {
        if (!link->collector().isLocal)
            m_collectors->addItem(link->name(), link->id().toString());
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
        tr("Copies the names and colors to \"%1\", once. The two stay apart after that.")
            .arg(dialogs::shortName(this, name))));
    layout->addLayout(form);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);

    connect(m_collectors, &QComboBox::currentIndexChanged, this, [this] {
        m_isLoaded = false;
        load();
    });
    connect(&m_watch, &CollectorWatch::stateChanged, this, [this] {
        if (!m_isLoaded && !m_reply)
            load();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        m_left.clear();
        for (const Category &category : std::as_const(m_from)) {
            if (!hasAlready(category))
                m_left.append(category);
        }
        m_isCopying = true;
        copyNext();
    });
    load();
    resize(400, 360);
}

CopyCategoriesDialog::~CopyCategoriesDialog()
{
    if (m_reply)
        m_reply->disconnect(this);
    if (m_client)
        m_client->stopTelling(this);
}

CollectorLink *CopyCategoriesDialog::chosen() const
{
    const auto id = Fingerprint::fromString(m_collectors->currentData().toString());
    return id ? m_watch.link(*id) : nullptr;
}

void CopyCategoriesDialog::load()
{
    if (m_reply)
        m_reply->disconnect(this);
    m_reply = nullptr;
    showCategories({});
    say({});
    CollectorLink *link = chosen();
    if (!link)
        return;
    if (!link->isAnswering()) {
        // It is told when that changes.
        if (link->state() != CollectorLink::State::Looking)
            say(tr("That collector does not answer, or does not let us in."));
        return;
    }
    m_reply = link->client().send("GET", "/categories");
    connect(m_reply, &PinnedReply::finished, this, [this](const PinnedAnswer &answer) {
        m_reply = nullptr;
        const auto json = answer.json();
        if (answer.result != PinnedAnswer::Result::Answered || answer.status != 200 || !json) {
            say(tr("That collector does not answer, or does not let us in."));
            return;
        }
        m_isLoaded = true;
        showCategories(Categories::fromJson(*json).categories);
        if (m_from.isEmpty())
            say(tr("That collector has no categories."));
        else if (!m_copy->isEnabled())
            say(tr("Everything there is here already."));
    });
}

bool CopyCategoriesDialog::hasAlready(const Category &category) const
{
    return std::ranges::any_of(m_own, [&](const Category &own) {
        return own.name.compare(category.name, Qt::CaseInsensitive) == 0;
    });
}

void CopyCategoriesDialog::showCategories(const QList<Category> &categories)
{
    m_from = categories;
    m_list->clear();
    bool isAnyNew = false;
    for (const Category &category : std::as_const(m_from)) {
        const bool isHere = hasAlready(category);
        isAnyNew = isAnyNew || !isHere;
        auto *item = new QListWidgetItem(
            mirante::icons::colorDot(QColor(category.color)),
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
    if (!m_client) {
        failed(tr("This computer does not know that collector any more."));
        return;
    }
    const Category next = m_left.takeFirst();
    connect(m_client->send("POST", "/categories",
                           {{"name"_L1, next.name}, {"colour"_L1, next.color}}, 10s),
            &PinnedReply::finished, this, [this, next](const PinnedAnswer &answer) {
                if (!isVisible())
                    return;
                if (answer.result != PinnedAnswer::Result::Answered) {
                    failed(tr("The collector does not answer."));
                } else if (answer.status >= 300) {
                    failed(answer.json()
                               .value_or(QJsonObject())
                               .value("message"_L1)
                               .toString(tr("The collector refused it.")));
                } else {
                    m_own.append(next);
                    copyNext();
                }
            });
}

void CopyCategoriesDialog::failed(const QString &problem)
{
    m_isCopying = false;
    m_collectors->setEnabled(true);
    showCategories(QList(m_from));
    say(problem);
}

void CopyCategoriesDialog::say(const QString &problem)
{
    m_problem->setText(problem);
    m_problem->setVisible(!problem.isEmpty());
    dialogs::fit(this);
}

} // namespace highraven
