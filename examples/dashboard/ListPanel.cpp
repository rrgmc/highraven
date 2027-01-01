#include "ListPanel.h"

#include "ExampleIcons.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace example
{

namespace
{

const QString entriesKey = QStringLiteral("entries");

} // namespace

QString ListPanelType::id() const
{
    return QStringLiteral("list");
}

QString ListPanelType::name() const
{
    return QCoreApplication::translate("ListPanelType", "List");
}

QString ListPanelType::description() const
{
    return QCoreApplication::translate("ListPanelType", "Entries, and how many there are");
}

QIcon ListPanelType::icon() const
{
    return listIcon();
}

QJsonObject ListPanelType::defaultSettings() const
{
    return {{entriesKey, QJsonArray{QCoreApplication::translate("ListPanelType", "First entry")}}};
}

highraven::PanelWidget *ListPanelType::createWidget(QWidget *parent) const
{
    return new ListPanel(parent);
}

ListPanel::ListPanel(QWidget *parent)
    : PanelWidget(parent),
      m_list(new QListWidget(this)),
      m_new(new QLineEdit(this)),
      m_remove(new QPushButton(tr("Remove"), this))
{
    m_list->setFrameShape(QFrame::NoFrame);
    m_new->setPlaceholderText(tr("New entry"));
    auto *add = new QPushButton(tr("Add"), this);
    add->setObjectName(QStringLiteral("addEntry"));
    m_remove->setObjectName(QStringLiteral("removeEntry"));
    m_remove->setEnabled(false);

    auto *row = new QHBoxLayout;
    row->setContentsMargins(8, 0, 8, 8);
    row->addWidget(m_new, 1);
    row->addWidget(add);
    row->addWidget(m_remove);
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->addWidget(m_list, 1);
    column->addLayout(row);

    connect(m_new, &QLineEdit::returnPressed, this, &ListPanel::addEntry);
    connect(add, &QPushButton::clicked, this, &ListPanel::addEntry);
    connect(m_remove, &QPushButton::clicked, this, &ListPanel::removeEntry);
    connect(m_list, &QListWidget::currentRowChanged, this,
            [this](int row) { m_remove->setEnabled(row >= 0); });
}

void ListPanel::setSettings(const QJsonObject &settings)
{
    m_settings = settings;
    m_list->clear();
    const QJsonArray entries = settings.value(entriesKey).toArray();
    for (const QJsonValue &entry : entries)
        m_list->addItem(entry.toString());
    emit countsChanged();
}

QString ListPanel::counts() const
{
    const int count = m_list->count();
    return count == 1 ? tr("1 entry") : tr("%1 entries").arg(count);
}

std::optional<int> ListPanel::itemCount() const
{
    return m_list->count();
}

bool ListPanel::hasItem(const QString &item) const
{
    return !m_list->findItems(item, Qt::MatchExactly).isEmpty();
}

void ListPanel::showItem(const QString &item)
{
    const QList<QListWidgetItem *> found = m_list->findItems(item, Qt::MatchExactly);
    if (!found.isEmpty())
        m_list->setCurrentItem(found.first()); // also scrolls to it
}

void ListPanel::addEntry()
{
    const QString text = m_new->text().trimmed();
    if (text.isEmpty())
        return;
    m_list->addItem(text);
    m_new->clear();
    entriesChanged();
}

void ListPanel::removeEntry()
{
    delete m_list->currentItem();
    entriesChanged();
}

void ListPanel::entriesChanged()
{
    QJsonArray entries;
    for (int row = 0; row < m_list->count(); ++row)
        entries.append(m_list->item(row)->text());
    m_settings.insert(entriesKey, entries);
    emit settingsChanged();
    emit countsChanged();
}

} // namespace example
