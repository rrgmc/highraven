#include "ui/sessions/SessionCommands.h"

#include "platform/gui/Desktop.h"
#include "protocol/PullRequestUrl.h"
#include "ui/data/CollectorChoice.h"
#include "ui/data/Texts.h"
#include "ui/sessions/AccountsDialog.h"
#include "ui/sessions/CategoriesDialog.h"
#include "ui/style/Icons.h"

#include <QAction>
#include <QActionGroup>
#include <QDesktopServices>
#include <QMenu>
#include <QPointer>
#include <QUrl>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// A menu's text, in which "&" would underline the next letter.
QString asItem(QString text)
{
    return text.replace(u'&', u"&&"_s);
}

QAction *addChoice(QMenu *menu, QActionGroup *group, const QString &text, bool isChosen)
{
    QAction *action = menu->addAction(asItem(text));
    action->setCheckable(true);
    action->setChecked(isChosen);
    group->addAction(action);
    return action;
}

} // namespace

void SessionCommands::addArchive(QMenu *menu, CollectorData &data,
                                 const QList<SessionPointer> &sessions)
{
    QStringList open;
    QStringList archived;
    for (const SessionPointer &known : sessions)
        (known->session.archived ? archived : open) << known->session.id;
    const auto add = [&](const QString &text, const QStringList &ids, bool isArchived) {
        if (ids.isEmpty())
            return;
        QAction *action = menu->addAction(text, &data, [&data, ids, isArchived] {
            for (const QString &id : ids)
                data.setArchived(id, isArchived);
        });
        action->setObjectName(isArchived ? u"archive"_s : u"bringBack"_s);
        action->setEnabled(data.isLive());
    };
    add(tr("Archive"), open, true);
    add(tr("Bring Back from the Archive"), archived, false);
}

void SessionCommands::addCategory(QMenu *menu, CollectorData &data,
                                  const QList<SessionPointer> &sessions)
{
    if (sessions.isEmpty())
        return;
    QStringList ids;
    for (const SessionPointer &known : sessions)
        ids << known->session.id;
    const SessionCategory first = sessions.first()->session.category;
    const bool isSame = std::ranges::all_of(sessions, [&first](const SessionPointer &known) {
        return known->session.category.id == first.id &&
               known->session.category.source == first.source;
    });
    const bool isManual = first.source == SessionCategory::Source::Manual;

    QMenu *choices = menu->addMenu(tr("Category"));
    choices->setObjectName(u"categoryMenu"_s);
    choices->setEnabled(data.isLive());
    auto *group = new QActionGroup(choices);
    const auto set = [&data, ids](std::optional<qint64> category) {
        for (const QString &id : ids)
            data.setCategory(id, category);
    };
    for (const Category &category : data.categories().categories) {
        QAction *action =
            addChoice(choices, group, category.name, isSame && isManual && first.id == category.id);
        action->setIcon(icons::colourDot(QColor(category.colour)));
        QObject::connect(action, &QAction::triggered, &data, [set, id = category.id] { set(id); });
    }
    QAction *none =
        addChoice(choices, group, texts::uncategorized(), isSame && isManual && first.id == 0);
    QObject::connect(none, &QAction::triggered, &data, [set] { set(0); });
    choices->addSeparator();
    QAction *follow = addChoice(choices, group, tr("The Project's Default"), isSame && !isManual);
    follow->setObjectName(u"followProject"_s);
    QObject::connect(follow, &QAction::triggered, &data, [set] { set(std::nullopt); });
}

void SessionCommands::addProjectCategory(QMenu *menu, CollectorData &data, const QString &project)
{
    if (project.isEmpty())
        return;
    QMenu *choices = menu->addMenu(tr("Default Category of %1").arg(asItem(project)));
    choices->setObjectName(u"projectCategoryMenu"_s);
    choices->setEnabled(data.isLive());
    // A secondary shows the default that it copied, and where it is changed.
    const bool isCopy = data.isCopy();
    if (isCopy) {
        QAction *why = choices->addAction(asItem(data.whyCopied()));
        why->setObjectName(u"copied"_s);
        why->setEnabled(false);
        choices->addSeparator();
    }
    auto *group = new QActionGroup(choices);
    const qint64 chosen = data.categories().projects.value(project, 0);
    for (const Category &category : data.categories().categories) {
        QAction *action = addChoice(choices, group, category.name, chosen == category.id);
        action->setIcon(icons::colourDot(QColor(category.colour)));
        QObject::connect(action, &QAction::triggered, &data, [&data, project, id = category.id] {
            data.setProjectCategory(project, id);
        });
    }
    if (!data.categories().categories.isEmpty())
        choices->addSeparator();
    QAction *none = addChoice(choices, group, tr("None"), chosen == 0);
    QObject::connect(none, &QAction::triggered, &data,
                     [&data, project] { data.setProjectCategory(project, std::nullopt); });
    group->setEnabled(!isCopy);
}

OpenPlan SessionCommands::openPlan(CollectorData &data, const Session &session)
{
    return OpenPlan::of(session, data.choice().machine(), desktop::hasProgramFor);
}

QString SessionCommands::openText(CollectorData &data, const Session &session)
{
    const QString app = texts::app(session.agent);
    const bool hasOthers =
        std::ranges::any_of(data.sessions(), [&session](const SessionPointer &known) {
            const Session &other = known->session;
            return other.agent == session.agent && !other.account.isEmpty() &&
                   other.account != session.account;
        });
    return hasOthers && !session.account.isEmpty() ? tr("Open in %1 (%2)").arg(app, session.account)
                                                   : tr("Open in %1").arg(app);
}

QString SessionCommands::openPageText()
{
    return tr("Open in the Browser");
}

void SessionCommands::openLink(CollectorData &data, const QString &link)
{
    if (!QDesktopServices::openUrl(QUrl(link, QUrl::StrictMode)))
        emit data.commandFailed(tr("This computer could not open %1").arg(link));
}

void SessionCommands::addOpen(QMenu *menu, CollectorData &data, const Session &session)
{
    const OpenPlan plan = openPlan(data, session);
    if (plan.isEmpty())
        return;
    const auto add = [&](const QString &text, const QString &name, const QString &link) {
        QAction *action =
            menu->addAction(asItem(text), &data, [&data, link] { openLink(data, link); });
        action->setObjectName(name);
    };
    add(openText(data, session), u"openInApp"_s, plan.link);
    if (!plan.page.isEmpty())
        add(openPageText(), u"openPage"_s, plan.page);
}

bool SessionCommands::openAtMiddleClick(CollectorData &data, const QString &session,
                                        Qt::KeyboardModifiers modifiers)
{
    const SessionPointer known = data.find(session);
    if (!known)
        return false;
    const QString &page = known->session.open.web;
    QString link = page;
    if (!modifiers.testFlag(Qt::ShiftModifier)) {
        link = openPlan(data, known->session).link;
        if (link == page) // what the plan has without an app
            return false;
    }
    if (link.isEmpty())
        return false;
    openLink(data, link);
    return true;
}

void SessionCommands::addPulls(QMenu *menu, const Session &session)
{
    constexpr qsizetype most = 5;
    for (const PullLink &pull : session.pulls.first(std::min(most, session.pulls.size()))) {
        if (!PullRequestUrl::parse(pull.url))
            continue;
        const QUrl url(pull.url, QUrl::StrictMode);
        menu->addAction(tr("Open #%1 in the Browser").arg(pull.number), menu,
                        [url] { QDesktopServices::openUrl(url); });
    }
}

void SessionCommands::addManage(QMenu *menu, CollectorData &data)
{
    const QPointer<QWidget> parent = menu->parentWidget();
    const auto add = [&](const QString &text, const QString &name,
                         void (*open)(CollectorData &, QWidget *)) {
        QAction *action = menu->addAction(text, &data, [&data, parent, open] {
            open(data, parent ? parent->window() : nullptr);
        });
        action->setObjectName(name);
        action->setMenuRole(QAction::NoRole);
    };
    add(tr("Manage Categories..."), u"manageCategories"_s, &SessionCommands::manageCategories);
    add(tr("Name Accounts..."), u"nameAccounts"_s, &SessionCommands::manageAccounts);
}

void SessionCommands::manageCategories(CollectorData &data, QWidget *parent)
{
    CategoriesDialog(data, parent).exec();
}

void SessionCommands::manageAccounts(CollectorData &data, QWidget *parent)
{
    AccountsDialog(data, parent).exec();
}

} // namespace highraven
