#include "ui/UsagePopup.h"

#include "mirante/dashboard/panels/PanelRegistry.h"
#include "ui/panels/UsagePanel.h"

#include <QLayout>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr auto kPanel = "usage"_L1;
constexpr int kWidth = 520;
constexpr int kHighest = 560;
constexpr int kEmpty = 220; // for the text that says why there is nothing

} // namespace

bool UsagePopup::isPossible(const mirante::PanelRegistry &registry)
{
    return registry.contains(kPanel);
}

UsagePopup::UsagePopup(const mirante::PanelRegistry &registry, QWidget *button)
    : PanelPopup(registry.type(kPanel), button), m_usage(qobject_cast<UsagePanel *>(panel()))
{
    setObjectName(u"usagePopup"_s);
    if (m_usage)
        connect(m_usage, &UsagePanel::changed, this, &UsagePopup::fit);
}

void UsagePopup::open()
{
    openWith({kWidth, isVisible() ? height() : kEmpty});
    fit(); // the panel reads its lines as it is shown
}

void UsagePopup::fit()
{
    if (!m_usage || !isVisible())
        return;
    layout()->activate();
    const int needed = m_usage->heightForAll();
    const int high =
        needed > 0 ? std::min(height() - m_usage->height() + needed, kHighest) : kEmpty;
    if (high != height())
        openWith({kWidth, high});
}

} // namespace highraven
