#include "ui/sessions/SessionCommands.h"

#include "mirante/look/PlainText.h"
#include "platform/gui/Desktop.h"
#include "protocol/NoticeText.h"
#include "protocol/PullRequestUrl.h"
#include "ui/data/CollectorChoice.h"
#include "ui/data/Texts.h"
#include "ui/sessions/AccountsDialog.h"
#include "ui/sessions/AttentionNoteDialog.h"
#include "ui/sessions/PillsDialog.h"
#include "ui/sessions/TitleDialog.h"
#include "ui/style/Icons.h"

#include <QAction>
#include <QActionGroup>
#include <QColorDialog>
#include <QDesktopServices>
#include <QMenu>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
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

// "github.com/example/shop", or a GitLab project in its groups: a host, with a port maybe, and at
// least two plain names. What comes from another computer is opened only in this form.
bool isRepository(const QString &repo)
{
    static const QRegularExpression form(
        uR"(^[a-z0-9]([a-z0-9.-]*[a-z0-9])?(:[0-9]{1,5})?(/[A-Za-z0-9_][A-Za-z0-9._-]*){2,}$)"_s);
    return form.match(repo).hasMatch() && !repo.contains(u".."_s);
}

// "example/shop": the repository without its host, which the menu needs no more.
QString shortName(const QString &repo)
{
    return repo.mid(repo.indexOf(u'/') + 1);
}

// A project is named by the last two parts of its remote (watcher/Projects.h).
bool isOfProject(const SessionCommands::RepositoryPage &page, const QString &project)
{
    return project.contains(u'/') && page.repo.endsWith(u'/' + project);
}

// Any other host by its name, as nothing says what runs there.
QString siteOf(const QString &repo)
{
    const QString host = repo.section(u'/', 0, 0);
    return host == "github.com"_L1 ? u"GitHub"_s : host == "gitlab.com"_L1 ? u"GitLab"_s : host;
}

void addPages(QMenu *menu, const QList<SessionCommands::RepositoryPage> &pages)
{
    for (const SessionCommands::RepositoryPage &page : pages) {
        QAction *action =
            menu->addAction(asItem(SessionCommands::tr("Open %1 on %2", "a project, GitHub")
                                       .arg(projectShortName(page.repo), siteOf(page.repo))),
                            menu, [url = page.url] { QDesktopServices::openUrl(url); });
        action->setObjectName(u"openProject"_s);
        action->setToolTip(mirante::plainToolTip(page.url.toString()));
        menu->setToolTipsVisible(true);
    }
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
        QAction *action = menu->addAction(
            text, &data, [&data, ids, isArchived] { data.setArchived(ids, isArchived); });
        action->setObjectName(isArchived ? u"archive"_s : u"bringBack"_s);
        action->setToolTip(hideToolTip(isArchived));
        action->setEnabled(data.isLive());
    };
    add(hideText(), open, true);
    add(unhideText(), archived, false);
}

QString SessionCommands::hideText()
{
    return tr("Hide");
}

QString SessionCommands::unhideText()
{
    return tr("Unhide");
}

QString SessionCommands::hideToolTip(bool hides)
{
    return hides ? tr("The session leaves the lists of High Raven, until something new happens in "
                      "it. Nothing changes in its agent's app.")
                 : tr("The session shows in the lists again.");
}

bool SessionCommands::canSetAside(const Session &session)
{
    return !session.wait.isEmpty() && dependsOnMe(session);
}

QString SessionCommands::asideText()
{
    return tr("Set Aside");
}

QString SessionCommands::takeBackText()
{
    return tr("Take Back");
}

QString SessionCommands::asideToolTip(bool isSetAside)
{
    return isSetAside
               ? tr("The session counts again as one that needs you.")
               : tr("For later: the session no longer counts as one that needs you, until it asks "
                    "something new. Nothing is sent to its agent, so you can still answer.");
}

void SessionCommands::addAside(QMenu *menu, CollectorData &data,
                               const QList<SessionPointer> &sessions)
{
    QList<SessionPointer> open;
    QList<SessionPointer> aside;
    for (const SessionPointer &known : sessions) {
        if (known->session.isSetAside())
            aside << known;
        else if (canSetAside(known->session))
            open << known;
    }
    const auto add = [&](const QString &text, const QList<SessionPointer> &of, bool isAside) {
        if (of.isEmpty())
            return;
        QAction *action = menu->addAction(text, &data, [&data, of, isAside] {
            for (const SessionPointer &known : of)
                data.setAside(known->session.id, isAside ? known->session.wait : QString());
        });
        action->setObjectName(isAside ? u"setAside"_s : u"takeBack"_s);
        action->setToolTip(asideToolTip(!isAside));
        menu->setToolTipsVisible(true);
        action->setEnabled(data.isLive());
    };
    add(asideText(), open, true);
    add(takeBackText(), aside, false);
}

QString SessionCommands::attentionText()
{
    return tr("Attention");
}

void SessionCommands::addAttention(QMenu *menu, CollectorData &data,
                                   const QList<SessionPointer> &sessions)
{
    if (sessions.isEmpty())
        return;
    if (!data.attention().levels.isEmpty()) {
        QMenu *levels = menu->addMenu(attentionText());
        levels->setObjectName(u"attentionMenu"_s);
        levels->setEnabled(data.isLive());
        addLevels(levels, data, sessions);
    }
    addSwitches(menu, data, sessions);
}

void SessionCommands::addLevels(QMenu *menu, CollectorData &data,
                                const QList<SessionPointer> &sessions)
{
    const AttentionChoices &choices = data.attention();
    if (choices.levels.isEmpty())
        return;
    menu->setToolTipsVisible(true); // what each does
    auto *group = new QActionGroup(menu);
    for (const AttentionChoice &level : choices.levels) {
        // Those that have it already keep their note and their time.
        QStringList others;
        for (const SessionPointer &known : sessions) {
            if (choices.levelOf(known->session.attention) != &level)
                others << known->session.id;
        }
        const QString id = level.isDefault ? QString() : level.id;
        QAction *action = addChoice(menu, group, texts::level(choices, id), others.isEmpty());
        action->setObjectName(u"level-"_s + level.id);
        action->setIcon(icons::chosenIcon(level.icon, icons::Icon::Level));
        action->setToolTip(mirante::plainToolTip(level.about));
        action->setEnabled(data.isLive());
        QObject::connect(action, &QAction::triggered, &data, [&data, others, id = level.id] {
            for (const QString &session : others)
                data.setAttention(session, id);
        });
    }
    menu->addSeparator();
    const QPointer<QWidget> parent = menu->parentWidget();
    QAction *note = menu->addAction(tr("Note..."), &data, [&data, sessions, parent] {
        AttentionNoteDialog::edit(data, sessions, parent ? parent->window() : nullptr);
    });
    note->setObjectName(u"attentionNote"_s);
    note->setMenuRole(QAction::NoRole);
    note->setToolTip(tr("One line on why, which shows in the session's line."));
    // The default level has none.
    note->setEnabled(data.isLive() &&
                     std::ranges::all_of(sessions, [](const SessionPointer &known) {
                         return known->session.attention.has_value();
                     }));
}

void SessionCommands::addSwitches(QMenu *menu, CollectorData &data,
                                  const QList<SessionPointer> &sessions)
{
    const AttentionChoices &choices = data.attention();
    if (choices.switches.isEmpty())
        return;
    menu->setToolTipsVisible(true);
    for (const AttentionChoice &one : choices.switches) {
        QStringList off;
        QStringList on;
        for (const SessionPointer &known : sessions)
            (known->session.switches.contains(one.id) ? on : off) << known->session.id;
        // Where only some have it, a click gives it to all.
        const bool turnsOn = !off.isEmpty();
        QAction *action = menu->addAction(asItem(texts::switchName(choices, one.id)));
        action->setObjectName(u"switch-"_s + one.id);
        action->setCheckable(true);
        action->setChecked(!turnsOn);
        action->setIcon(icons::chosenIcon(one.icon, icons::Icon::Level));
        action->setToolTip(mirante::plainToolTip(one.about));
        action->setEnabled(data.isLive());
        QObject::connect(action, &QAction::triggered, &data,
                         [&data, ids = turnsOn ? off : on, turnsOn, id = one.id] {
                             for (const QString &session : ids)
                                 data.setSwitch(session, id, turnsOn);
                         });
    }
}

void SessionCommands::addTitle(QMenu *menu, CollectorData &data,
                               const QList<SessionPointer> &sessions)
{
    menu->setToolTipsVisible(true);
    if (sessions.size() == 1) {
        const QPointer<QWidget> parent = menu->parentWidget();
        QAction *rename =
            menu->addAction(tr("Rename..."), &data, [&data, known = sessions.first(), parent] {
                TitleDialog::edit(data, known, parent ? parent->window() : nullptr);
            });
        rename->setObjectName(u"renameSession"_s);
        rename->setMenuRole(QAction::NoRole);
        rename->setToolTip(tr("Only High Raven shows the new title. Its agent keeps its own."));
        rename->setEnabled(data.isLive());
    }
    QStringList renamed;
    QString original; // of the last one
    for (const SessionPointer &known : sessions) {
        if (known->session.isRenamed) {
            renamed << known->session.id;
            original = known->session.originalTitle;
        }
    }
    if (renamed.isEmpty())
        return;
    QAction *restore = menu->addAction(renamed.size() == 1 ? tr("Restore Original Title")
                                                           : tr("Restore Original Titles"),
                                       &data, [&data, renamed] {
                                           for (const QString &id : renamed)
                                               data.setTitle(id, {});
                                       });
    restore->setObjectName(u"restoreTitle"_s);
    if (renamed.size() == 1 && !original.isEmpty())
        restore->setToolTip(mirante::plainToolTip(original));
    restore->setEnabled(data.isLive());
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
        action->setIcon(mirante::icons::colorDot(QColor(category.color)));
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
    QMenu *choices =
        menu->addMenu(tr("Default Category of %1").arg(asItem(projectShortName(project))));
    menu->setToolTipsVisible(true);
    choices->menuAction()->setToolTip(mirante::plainToolTip(project));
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
        action->setIcon(mirante::icons::colorDot(QColor(category.color)));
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

void SessionCommands::addGroup(QMenu *menu, CollectorData &data, const SessionRow &group)
{
    if (group.level == GroupLevel::Project) {
        addProjectPages(menu, data, group.value);
        addProjectCategory(menu, data, group.value);
    }
    if (!group.value.isEmpty() && isPillLevel(group.level))
        addLooks(menu, data, {{group.level, group.value}});
    addGroupColor(menu, data, group.level, group.value);
}

void SessionCommands::addGroupColor(QMenu *menu, CollectorData &data, GroupLevel level,
                                    const QString &value)
{
    QMenu *choices = menu->addMenu(tr("Group Color"));
    choices->setObjectName(u"groupColorMenu"_s);
    auto *group = new QActionGroup(choices);
    const QString chosen = data.groupColors().chosen(level, value);
    const auto choose = [&data, level, value](const QString &color) {
        data.chooseGroupColor(level, value, color);
    };
    QAction *none = addChoice(choices, group, tr("As the List Has It"), chosen.isEmpty());
    none->setObjectName(u"noGroupColor"_s);
    QObject::connect(none, &QAction::triggered, &data, [choose] { choose({}); });
    choices->addSeparator();
    bool isKnown = chosen.isEmpty();
    for (const auto &[text, name] : kGroupPalette) {
        const QString color = QString::fromLatin1(text);
        const bool isChosen = color == chosen;
        isKnown = isKnown || isChosen;
        QAction *action = addChoice(choices, group, tr(name), isChosen);
        action->setIcon(mirante::icons::colorDot(QColor(color)));
        QObject::connect(action, &QAction::triggered, &data, [choose, color] { choose(color); });
    }
    choices->addSeparator();
    QAction *other = addChoice(choices, group, tr("Other..."), !isKnown);
    if (!isKnown)
        other->setIcon(mirante::icons::colorDot(QColor(chosen)));
    const QPointer<QWidget> parent = menu->parentWidget();
    QObject::connect(other, &QAction::triggered, &data, [choose, chosen, parent] {
        const QColor picked = QColorDialog::getColor(
            QColor(chosen.isEmpty() ? QString::fromLatin1(kGroupPalette.front().color) : chosen),
            parent ? parent->window() : nullptr, tr("Group color"));
        if (picked.isValid())
            choose(picked.name());
    });
}

void SessionCommands::addLooks(QMenu *menu, CollectorData &data,
                               const std::vector<SessionField> &fields)
{
    if (!data.hasLooks() || fields.empty())
        return;
    const QPointer<QWidget> parent = menu->parentWidget();
    QAction *pills = menu->addAction(tr("Customize Pills..."), &data, [&data, parent, fields] {
        customizePills(data, parent ? parent->window() : nullptr, fields);
    });
    pills->setObjectName(u"customizePills"_s);
    pills->setMenuRole(QAction::NoRole);
}

OpenPlan SessionCommands::openPlan(CollectorData &data, const Session &session)
{
    return OpenPlan::of(session, data.choice().machine(), data.linkTemplates(),
                        desktop::hasProgramFor);
}

QString SessionCommands::openShortText(const Session &session)
{
    return tr("Open in %1").arg(texts::app(session.agent));
}

QString SessionCommands::openText(CollectorData &data, const Session &session)
{
    const bool hasOthers =
        std::ranges::any_of(data.sessions(), [&session](const SessionPointer &known) {
            const Session &other = known->session;
            return other.agent == session.agent && !other.account.isEmpty() &&
                   other.account != session.account;
        });
    return hasOthers && !session.account.isEmpty()
               ? tr("Open in %1 (%2)").arg(texts::app(session.agent), session.account)
               : openShortText(session);
}

QString SessionCommands::openCustomText(CollectorData &data, const Session &session)
{
    return tr("%1 with the Custom Link", "Open in Claude").arg(openText(data, session));
}

QString SessionCommands::openPageText()
{
    return tr("Open in the Browser");
}

QString SessionCommands::openHereText()
{
    return tr("Open in the Built-in Browser");
}

bool SessionCommands::canOpenHere(const CollectorData &data, const Session &session)
{
    return data.showsPages() && !session.open.web.isEmpty();
}

QString SessionCommands::terminalText()
{
    return tr("Show the Terminal");
}

void SessionCommands::openLink(CollectorData &data, const QString &session, const QString &link)
{
    if (QDesktopServices::openUrl(QUrl(link, QUrl::StrictMode)))
        emit data.sessionOpened(session);
    else
        emit data.commandFailed(tr("This computer could not open %1").arg(link));
}

void SessionCommands::addOpen(QMenu *menu, CollectorData &data, const Session &session)
{
    const OpenPlan plan = openPlan(data, session);
    const auto add = [&](const QString &text, const QString &name, const QString &link) {
        QAction *action = menu->addAction(
            asItem(text), &data, [&data, id = session.id, link] { openLink(data, id, link); });
        action->setObjectName(name);
    };
    const bool hasBoth = !plan.defaultLink.isEmpty();
    if (plan.hasLink()) {
        add(hasBoth ? openCustomText(data, session) : openText(data, session), u"openInApp"_s,
            plan.link);
    }
    if (hasBoth)
        add(openText(data, session), u"openDefault"_s, plan.defaultLink);
    if (canOpenHere(data, session)) {
        QAction *action = menu->addAction(openHereText(), &data,
                                          [&data, session] { emit data.pageWanted(session); });
        action->setObjectName(u"openHere"_s);
    }
    if (!plan.page.isEmpty())
        add(openPageText(), u"openPage"_s, plan.page);
    if (plan.terminal) {
        QAction *action = menu->addAction(
            terminalText(), &data, [&data, id = session.id] { emit data.terminalWanted(id); });
        action->setObjectName(u"showTerminal"_s);
    }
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
        const OpenPlan plan = openPlan(data, known->session);
        link = plan.link;
        if (link == page) { // what the plan has without an app
            if (plan.terminal)
                emit data.terminalWanted(session);
            return plan.terminal;
        }
        if (!data.isMiddleClickCustom() && !plan.defaultLink.isEmpty())
            link = plan.defaultLink;
    }
    if (link.isEmpty())
        return false;
    openLink(data, session, link);
    return true;
}

QList<SessionCommands::RepositoryPage> SessionCommands::repositoryPages(const Session &session)
{
    QStringList repos;
    for (const Repo &repo : session.repos)
        repos << repo.repo;
    for (const PullLink &pull : session.pulls)
        repos << pull.repo;
    for (const RepoStatus &status : session.forge)
        repos << status.repo;

    QList<RepositoryPage> pages;
    QSet<QString> seen;
    for (const QString &repo : std::as_const(repos)) {
        if (seen.contains(repo) || !isRepository(repo))
            continue;
        seen.insert(repo);
        // Over plain http only when its pull requests are: a server of one's own.
        QString scheme = u"https"_s;
        for (const PullLink &pull : session.pulls) {
            if (pull.repo == repo && pull.url.startsWith(u"http://"_s))
                scheme = u"http"_s;
        }
        const QUrl url(scheme + u"://"_s + repo, QUrl::StrictMode);
        if (url.isValid())
            pages << RepositoryPage{repo, url};
    }
    return pages;
}

QList<SessionCommands::RepositoryPage> SessionCommands::projectPages(const CollectorData &data,
                                                                     const QString &project)
{
    QList<RepositoryPage> pages;
    for (const SessionPointer &known : data.sessions()) {
        if (known->session.project != project)
            continue;
        for (const RepositoryPage &page : repositoryPages(known->session)) {
            const bool isKnown = std::ranges::any_of(
                pages, [&page](const RepositoryPage &other) { return other.repo == page.repo; });
            if (!isKnown && isOfProject(page, project))
                pages << page;
        }
    }
    std::ranges::sort(pages, {}, &RepositoryPage::repo); // the sessions are in no certain order
    return pages;
}

void SessionCommands::addProjectPages(QMenu *menu, const CollectorData &data,
                                      const Session &session)
{
    // Its own say which host it is. Another session can know it when this one does not yet.
    QList<RepositoryPage> own = repositoryPages(session);
    own.removeIf(
        [&session](const RepositoryPage &page) { return !isOfProject(page, session.project); });
    addPages(menu, own.isEmpty() ? projectPages(data, session.project) : own);
}

void SessionCommands::addProjectPages(QMenu *menu, const CollectorData &data,
                                      const QString &project)
{
    addPages(menu, projectPages(data, project));
}

void SessionCommands::addLinks(QMenu *menu, const Session &session)
{
    constexpr qsizetype mostPulls = 5;
    QList<PullLink> pulls = session.pulls.first(std::min(mostPulls, session.pulls.size()));
    pulls.removeIf([](const PullLink &pull) { return !PullRequestUrl::parse(pull.url); });
    const QList<RepositoryPage> pages = repositoryPages(session);
    if (pulls.isEmpty() && pages.isEmpty())
        return;

    QMenu *links = menu->addMenu(tr("Open Link in the Browser"));
    links->setObjectName(u"openLinks"_s);
    const auto add = [links](const QString &text, const QUrl &url) {
        links->addAction(text, links, [url] { QDesktopServices::openUrl(url); });
    };
    for (const PullLink &pull : std::as_const(pulls))
        add(u"#%1"_s.arg(pull.number), QUrl(pull.url, QUrl::StrictMode));
    if (!pulls.isEmpty() && !pages.isEmpty())
        links->addSeparator();
    // The host only where two of them have the same name elsewhere.
    QStringList names;
    for (const RepositoryPage &page : pages)
        names << shortName(page.repo);
    for (qsizetype i = 0; i < pages.size(); ++i)
        add(asItem(names.count(names.at(i)) > 1 ? pages.at(i).repo : names.at(i)), pages.at(i).url);
}

void SessionCommands::manageAccounts(CollectorData &data, QWidget *parent)
{
    AccountsDialog(data, parent).exec();
}

void SessionCommands::customizePills(CollectorData &data, QWidget *parent,
                                     const std::vector<SessionField> &fields)
{
    PillsDialog(data, fields, parent).exec();
}

} // namespace highraven
