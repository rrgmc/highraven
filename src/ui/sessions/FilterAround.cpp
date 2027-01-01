#include "ui/sessions/FilterAround.h"

#include "mirante/look/Card.h"
#include "ui/sessions/FilterBand.h"

#include <QComboBox>
#include <QLabel>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

FilterAroundParts::FilterAroundParts(FilterAround around, bool usesDashboard, QString hint,
                                     QString about, QObject *parent)
    : QObject(parent),
      m_around(std::move(around)),
      m_hint(std::move(hint)),
      m_about(std::move(about)),
      m_usesDashboard(usesDashboard)
{
}

void FilterAroundParts::addChoice(mirante::CardForm *form)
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
    const auto addBand = [column](const QString &name) {
        auto *band = new FilterBand(column->parentWidget());
        band->setObjectName(name);
        column->addWidget(band);
        return band;
    };
    if (!m_around.dashboard.isEmpty()) {
        FilterBand *band = addBand(u"dashboardFilterBand"_s);
        band->setFilter(tr("Dashboard's filter"), m_around.dashboard, m_around.faceOf);
        band->addSwitch(u"usesDashboardFilter"_s, m_about);
        connect(band, &FilterBand::toggled, this, [this](bool isOn) {
            m_usesDashboard = isOn;
            show();
        });
        m_dashboardBands << band;
    }
    if (!m_around.sources.isEmpty())
        m_sourceBands << addBand(u"sourceFilterBand"_s);
    auto *hint = new QLabel(column->parentWidget());
    hint->setObjectName(u"filterHint"_s);
    hint->setTextFormat(Qt::PlainText); // it has names from other computers
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    column->addWidget(hint);
    m_hints << hint;
    show();
}

void FilterAroundParts::addOwn(QWidget *part)
{
    m_own << part;
    show();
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
        : from->filter.isEmpty()
            ? tr("This panel uses the filter of \"%1\", which lets everything in. Its own is kept "
                 "for later.")
                  .arg(from->name)
            : tr("This panel uses the filter of \"%1\". Its own is kept for later.")
                  .arg(from->name);
    for (QLabel *label : std::as_const(m_hints))
        label->setText(hint);
    // With another panel's filter it is as in that panel.
    for (FilterBand *band : std::as_const(m_dashboardBands)) {
        band->setOn(from ? from->usesDashboardFilter : m_usesDashboard);
        band->setSwitchEnabled(!from);
    }
    for (FilterBand *band : std::as_const(m_sourceBands)) {
        if (from)
            band->setFilter(tr("Filter of \"%1\"").arg(from->name), from->filter, m_around.faceOf);
        band->setVisible(from && !from->filter.isEmpty());
    }
    for (QWidget *part : std::as_const(m_own))
        part->setEnabled(!from);
    emit changed();
}

} // namespace highraven
