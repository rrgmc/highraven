#include "ui/CollectorButton.h"

#include "dialogs/DialogParts.h"
#include "dialogs/PlainText.h"
#include "ui/CollectorCommands.h"
#include "ui/data/CollectorChoice.h"
#include "ui/data/CollectorData.h"
#include "ui/data/Texts.h"
#include "ui/rows/RowDrawing.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/style/Icons.h"

#include <QActionGroup>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kWidestName = 140;

QColor colourOf(CollectorClient::State state, bool isLive)
{
    switch (state) {
    case CollectorClient::State::Connected:
        return isLive ? rowcolours::good : rowcolours::attention;
    case CollectorClient::State::Connecting:
        return rowcolours::attention;
    case CollectorClient::State::Offline:
    case CollectorClient::State::Refused:
        return rowcolours::bad;
    case CollectorClient::State::Paused:
    case CollectorClient::State::NoCollector:
        break;
    }
    return rowcolours::neutral;
}

} // namespace

CollectorButton::CollectorButton(CollectorData &collector, QWidget *parent)
    : QToolButton(parent), m_data(collector)
{
    setObjectName(u"collectorButton"_s);
    setAutoRaise(true);
    setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    setIconSize(QSize(14, 14));
    setFocusPolicy(Qt::TabFocus);
    setPopupMode(QToolButton::InstantPopup);
    setMenu(new QMenu(this));
    connect(menu(), &QMenu::aboutToShow, this, &CollectorButton::fillMenu);
    connect(&collector, &CollectorData::stateChanged, this, &CollectorButton::refresh);
    connect(&collector, &CollectorData::forgeTroublesChanged, this, &CollectorButton::refresh);
    refresh();
}

QString CollectorButton::stateText() const
{
    const CollectorClient &client = m_data.client();
    switch (client.state()) {
    case CollectorClient::State::Connected:
        return m_data.isLive() ? tr("Connected") : tr("Loading...");
    case CollectorClient::State::Connecting:
        return tr("Connecting...");
    case CollectorClient::State::Paused:
        return tr("Paused");
    case CollectorClient::State::Offline:
        return tr("Does not answer: %1").arg(client.problem());
    case CollectorClient::State::Refused:
        return tr("Does not let us in: %1").arg(client.problem());
    case CollectorClient::State::NoCollector:
        break;
    }
    return client.problem().isEmpty() ? tr("None") : client.problem();
}

void CollectorButton::refresh()
{
    const CollectorChoice &choice = m_data.choice();
    const auto current = choice.current();
    const QString name = current ? current->name : tr("No collector");
    const QString shown =
        fontMetrics().elidedText(name, Qt::ElideRight, kWidestName).replace(u'&', u"&&"_s);
    setText(m_data.isPaused() ? tr("%1 (paused)").arg(shown) : shown);
    setIcon(icons::colourDot(colourOf(m_data.client().state(), m_data.isLive())));

    QStringList lines{current ? tr("Collector: %1").arg(name) : name, stateText()};
    if (current) {
        const QList<CollectorEntry> all = choice.collectors();
        if (current->isMain)
            lines << tr("The main collector");
        else if (!choice.isAutomatic())
            lines << tr("Only here, until you choose the main collector again");
        else if (!all.isEmpty())
            lines << tr("Used until \"%1\" is back").arg(all.constFirst().name);
        lines << current->address;
    }
    if (m_data.isLoaded() && !m_data.isLive())
        lines << tr("What is shown is from %1").arg(texts::moment(m_data.asOf(), currentTime()));
    if (m_data.isLive()) {
        for (const ForgeTrouble &trouble : m_data.forgeTroubles())
            lines << texts::forgeTrouble(trouble, currentTime());
    }
    setToolTip(dialogs::plainToolTip(lines.join(u'\n')));
    setAccessibleName(lines.first() + ", "_L1 + lines.at(1));
}

void CollectorButton::fillMenu()
{
    CollectorChoice &choice = m_data.choice();
    QMenu *menu = this->menu();
    menu->clear();
    // A problem can be a sentence, which the tooltip has whole.
    QAction *state = menu->addAction(
        fontMetrics().elidedText(stateText(), Qt::ElideRight, 360).replace(u'&', u"&&"_s));
    state->setEnabled(false);
    menu->addSeparator();

    auto *group = new QActionGroup(menu);
    const auto add = [&](const QString &text, bool isChosen) {
        QAction *action = menu->addAction(QString(text).replace(u'&', u"&&"_s));
        action->setCheckable(true);
        action->setChecked(isChosen);
        group->addAction(action);
        return action;
    };
    const QList<CollectorEntry> collectors = choice.collectors();
    const auto current = choice.current();
    for (const CollectorEntry &collector : collectors) {
        const bool isCurrent = current && current->id == collector.id;
        // Names can be long. What one does not say for itself goes after it.
        const QString name = fontMetrics().elidedText(collector.name, Qt::ElideMiddle, 260);
        QStringList notes;
        if (collector.isMain && collectors.size() > 1)
            notes << tr("main");
        if (!m_data.isPaused() && !collector.isAnswering && !collector.problem.isEmpty())
            notes << collector.problem;
        QAction *action =
            add(notes.isEmpty() ? name : tr("%1 (%2)").arg(name, notes.join(", "_L1)), isCurrent);
        // Who answers is not known while paused, and so not what a pick would mean.
        action->setEnabled(!m_data.isPaused());
        connect(action, &QAction::triggered, this, [this, id = collector.id] { pick(id); });
    }
    menu->addSeparator();
    QAction *pause = menu->addAction(CollectorCommands::pauseText(m_data.isPaused()), &m_data,
                                     [this] { m_data.setPaused(!m_data.isPaused()); });
    pause->setObjectName(u"pause"_s);
    if (!m_data.isLive() && !m_data.isPaused()) {
        QAction *retry = menu->addAction(tr("Try Again Now"), &m_data, [this] {
            m_data.choice().lookNow();
            m_data.client().reconnect();
        });
        retry->setObjectName(u"reconnect"_s);
    }
    CollectorCommands::fill(menu, m_data);
    menu->addSeparator();
    QAction *accounts = menu->addAction(tr("Name Accounts..."), &m_data, [this] {
        SessionCommands::manageAccounts(m_data, window());
    });
    accounts->setObjectName(u"nameAccounts"_s);
    accounts->setMenuRole(QAction::NoRole);
    if (m_data.hasLooks()) {
        QAction *pills = menu->addAction(tr("Customize Pills..."), &m_data, [this] {
            SessionCommands::customizePills(m_data, window());
        });
        pills->setObjectName(u"customizePills"_s);
        pills->setMenuRole(QAction::NoRole);
    }
}

// Going to the main collector needs no question. While that is away, the pick is the user's yes.
void CollectorButton::pick(const QString &id)
{
    CollectorChoice &choice = m_data.choice();
    const QList<CollectorEntry> all = choice.collectors();
    const auto picked = std::ranges::find(all, id, &CollectorEntry::id);
    const auto current = choice.current();
    if (picked == all.end() || (current && current->id == id))
        return;
    const CollectorEntry &main = all.constFirst();
    QString error;
    if (picked->isMain) {
        error = choice.useMain();
    } else if (!main.isAnswering) {
        error = choice.useInstead(id);
    } else {
        QMessageBox question(QMessageBox::Question, tr("Show another collector"),
                             tr("Show \"%1\" here, instead of the main collector?")
                                 .arg(dialogs::shortName(this, picked->name)),
                             QMessageBox::Cancel, window());
        question.setObjectName(u"confirmOther"_s);
        question.setTextFormat(Qt::PlainText);
        question.setInformativeText(
            tr("\"%1\" answers. High Raven shows the other one, and its notifications, until you "
               "choose the main collector again, or until you quit High Raven.")
                .arg(dialogs::shortName(this, main.name)));
        const auto *yes = question.addButton(tr("Show It"), QMessageBox::AcceptRole);
        question.setDefaultButton(QMessageBox::Cancel);
        question.exec();
        if (question.clickedButton() == yes)
            choice.choose(id);
    }
    if (!error.isEmpty())
        emit m_data.commandFailed(error);
}

} // namespace highraven
