#include "ui/sessions/FilterAround.h"

#include "dialogs/Card.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

FilterAroundParts::FilterAroundParts(FilterAround around, QString hint, QObject *parent)
    : QObject(parent), m_around(std::move(around)), m_hint(std::move(hint))
{
}

void FilterAroundParts::addChoice(CardForm *form)
{
    if (m_around.sources.isEmpty())
        return;
    m_choice = new QComboBox(form);
    m_choice->setObjectName(u"filterFrom"_s);
    m_choice->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    m_choice->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_choice->addItem(tr("Its own"), QString());
    for (const FilterAround::Source &source : m_around.sources)
        m_choice->addItem(tr("That of \"%1\"").arg(source.name), source.id);
    m_before = std::max(0, m_choice->findData(m_around.chosen));
    m_choice->setCurrentIndex(m_before);
    m_choice->setToolTip(tr("This panel can use the filter of another panel of this dashboard, "
                            "and follow its changes. Its own filter is kept for later."));
    connect(m_choice, &QComboBox::currentIndexChanged, this, &FilterAroundParts::show);
    form->addRow(tr("Filter"), m_choice);
}

void FilterAroundParts::addTexts(QVBoxLayout *column)
{
    const auto add = [column](const QString &name) {
        auto *label = new QLabel(column->parentWidget());
        label->setObjectName(name);
        label->setTextFormat(Qt::PlainText); // it has names from other computers
        label->setWordWrap(true);
        label->setForegroundRole(QPalette::PlaceholderText);
        column->addWidget(label);
        return label;
    };
    m_hints << add(u"filterHint"_s);
    if (!m_around.dashboard.isEmpty())
        m_dashboardTexts << add(u"dashboardFilterText"_s);
    show();
}

void FilterAroundParts::addOwn(QWidget *part)
{
    m_own << part;
    show();
}

void FilterAroundParts::addSwitch(QCheckBox *ignoresDashboard)
{
    m_ignoresDashboard = ignoresDashboard;
    connect(ignoresDashboard, &QCheckBox::toggled, this, &FilterAroundParts::show);
    addOwn(ignoresDashboard);
}

const FilterAround::Source *FilterAroundParts::source() const
{
    // The first choice is its own.
    const int at = m_choice ? m_choice->currentIndex() - 1 : -1;
    return at >= 0 ? &m_around.sources.at(at) : nullptr;
}

QString FilterAroundParts::chosen() const
{
    // Unchanged, a panel that is gone stays chosen, for when Undo brings it back.
    return m_choice && m_choice->currentIndex() != m_before ? m_choice->currentData().toString()
                                                            : m_around.chosen;
}

void FilterAroundParts::show()
{
    const FilterAround::Source *from = source();
    const QString hint =
        !from ? m_hint
        : from->text.isEmpty()
            ? tr("This panel uses the filter of \"%1\", which lets everything in. Its own is kept "
                 "for later.")
                  .arg(from->name)
            : tr("This panel uses the filter of \"%1\": %2. Its own is kept for later.")
                  .arg(from->name, from->text);
    for (QLabel *label : std::as_const(m_hints))
        label->setText(hint);
    const bool usesDashboard =
        from ? from->usesDashboardFilter : !m_ignoresDashboard || !m_ignoresDashboard->isChecked();
    for (QLabel *label : std::as_const(m_dashboardTexts))
        label->setText((usesDashboard ? tr("The dashboard's filter counts too: %1")
                                      : tr("The dashboard's filter is ignored here: %1"))
                           .arg(m_around.dashboard));
    for (QWidget *part : std::as_const(m_own))
        part->setEnabled(!from);
    emit changed();
}

} // namespace highraven
