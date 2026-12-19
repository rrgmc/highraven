#include "ui/OfferBanner.h"

#include "ui/data/CollectorChoice.h"

#include <QPushButton>

namespace highraven
{

using namespace Qt::StringLiterals;

OfferBanner::OfferBanner(CollectorChoice &choice, QWidget *parent)
    : Banner(parent), m_choice(choice)
{
    setObjectName(u"offerBanner"_s);
    QPushButton *use = addButton(tr("Use It Meanwhile"));
    use->setObjectName(u"useOffered"_s);
    connect(use, &QPushButton::clicked, this, [this] {
        // The line can be about one that is gone by now, so only for the one that it names.
        if (const QString error = m_choice.useInstead(m_offered); !error.isEmpty())
            say(tr("That could not be saved: %1").arg(error));
    });
    connect(&choice, &CollectorChoice::changed, this, &OfferBanner::refresh);
    connect(&choice, &CollectorChoice::currentChanged, this, &OfferBanner::refresh);
    connect(this, &Banner::dismissed, this, [this] { m_dismissed = m_offered; });
    refresh();
}

void OfferBanner::refresh()
{
    const auto offered = m_choice.offered();
    m_offered = offered ? offered->id : QString();
    if (m_dismissed != m_offered)
        m_dismissed.clear();
    if (!offered || !m_dismissed.isEmpty()) {
        hide();
        return;
    }
    say(tr("The main collector, \"%1\", does not answer. Use \"%2\" until it is back?")
            .arg(m_choice.collectors().constFirst().name, offered->name));
}

} // namespace highraven
