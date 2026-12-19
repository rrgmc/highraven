#pragma once

#include "ui/Banner.h"

namespace highraven
{

class CollectorChoice;

// Asks whether to use another collector while the main one is away (docs/design.md, "The main
// collector"). Nothing moves without a yes. Once dismissed, it asks again when the main one has
// been back meanwhile, or for another collector; the menu of the collector's button has them all.
class OfferBanner : public Banner
{
    Q_OBJECT

public:
    // The choice must outlive it.
    explicit OfferBanner(CollectorChoice &choice, QWidget *parent = nullptr);

private:
    void refresh();

    CollectorChoice &m_choice;
    QString m_offered; // the ID of the one that the line is about
    QString m_dismissed;
};

} // namespace highraven
