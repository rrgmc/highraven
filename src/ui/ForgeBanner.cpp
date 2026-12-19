#include "ui/ForgeBanner.h"

#include "ui/CollectorCommands.h"
#include "ui/data/CollectorData.h"
#include "ui/data/Texts.h"

#include <QPushButton>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Each time that the collector tries a token again, the time of the next one changes.
bool isSameTrouble(const ForgeTrouble &one, const ForgeTrouble &other)
{
    return one.host == other.host && one.kind == other.kind && one.owners == other.owners &&
           one.trouble == other.trouble;
}

bool holds(const QList<ForgeTrouble> &all, const ForgeTrouble &trouble)
{
    return std::ranges::any_of(
        all, [&trouble](const ForgeTrouble &one) { return isSameTrouble(one, trouble); });
}

} // namespace

ForgeBanner::ForgeBanner(CollectorData &data, QWidget *parent) : Banner(parent), m_data(data)
{
    setObjectName(u"forgeBanner"_s);
    m_tokens = addButton(tr("Tokens..."));
    m_tokens->setObjectName(u"forgeTokens"_s);
    connect(m_tokens, &QPushButton::clicked, this,
            [this] { CollectorCommands::showForgeTokens(m_data, window()); });
    connect(&data, &CollectorData::forgeTroublesChanged, this, &ForgeBanner::refresh);
    connect(&data, &CollectorData::stateChanged, this, &ForgeBanner::refresh);
    connect(&data, &CollectorData::clockTicked, this, &ForgeBanner::refresh);
    connect(this, &Banner::dismissed, this, [this] { m_dismissed = m_data.forgeTroubles(); });
    refresh();
}

void ForgeBanner::refresh()
{
    // Without the collector nobody knows, and its button says what is wrong.
    if (!m_data.isLive()) {
        hide();
        return;
    }
    const QList<ForgeTrouble> &troubles = m_data.forgeTroubles();
    // What is over can be told again.
    m_dismissed.removeIf([&troubles](const ForgeTrouble &one) { return !holds(troubles, one); });
    QStringList lines;
    for (const ForgeTrouble &trouble : troubles) {
        if (!holds(m_dismissed, trouble))
            lines << texts::forgeTrouble(trouble, currentTime());
    }
    if (lines.isEmpty()) {
        hide();
        return;
    }
    const bool isRejected = std::ranges::any_of(
        troubles, [](const ForgeTrouble &one) { return one.trouble == "rejected"_L1; });
    m_tokens->setVisible(isRejected);
    say(lines.join(u'\n'));
}

} // namespace highraven
