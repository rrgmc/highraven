#pragma once

#include "protocol/ForgeTrouble.h"
#include "ui/Banner.h"

#include <QList>

class QPushButton;

namespace highraven
{

class CollectorData;

// Says which token for GitHub or GitLab the collector cannot use now, so that nobody takes old pull
// requests and checks for new ones. It goes when the token works again. Once dismissed, it comes
// back only for another trouble.
class ForgeBanner : public Banner
{
    Q_OBJECT

public:
    // The data must outlive it.
    explicit ForgeBanner(CollectorData &data, QWidget *parent = nullptr);

private:
    void refresh();

    CollectorData &m_data;
    QPushButton *m_tokens = nullptr; // where a rejected one is replaced
    QList<ForgeTrouble> m_dismissed;
};

} // namespace highraven
