// Which links a session's menu offers, and that only known forms are opened.
#include "InMemoryPanels.h"
#include "protocol/Session.h"
#include "ui/sessions/SessionCommands.h"

#include <QMenu>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

Repo repo(const QString &name)
{
    Repo result;
    result.dir = u"."_s;
    result.repo = name;
    return result;
}

QStringList urlsOf(const Session &session)
{
    QStringList urls;
    for (const auto &page : SessionCommands::repositoryPages(session))
        urls << page.url.toString();
    return urls;
}

} // namespace

class RepositoryPagesTest : public QObject
{
    Q_OBJECT

private slots:
    void eachOnceInOrder()
    {
        Session session;
        session.repos = {repo(u"github.com/example/shop"_s), repo(u"github.com/example/site"_s)};
        session.pulls = {
            PullLink{
                u"https://github.com/example/shop/pull/7"_s, u"github.com/example/shop"_s, 7, {}},
            PullLink{u"https://gitlab.com/group/sub/app/-/merge_requests/3"_s,
                     u"gitlab.com/group/sub/app"_s,
                     3,
                     {}}};
        RepoStatus status;
        status.repo = u"github.com/example/site"_s;
        session.forge = {status};
        QCOMPARE(urlsOf(session), QStringList({u"https://github.com/example/shop"_s,
                                               u"https://github.com/example/site"_s,
                                               u"https://gitlab.com/group/sub/app"_s}));
    }

    void plainHttpOnlyWhereItsPullsAre()
    {
        Session session;
        session.repos = {repo(u"git.example.org:8080/team/app"_s)};
        session.pulls = {PullLink{u"http://git.example.org:8080/team/app/pull/2"_s,
                                  u"git.example.org:8080/team/app"_s,
                                  2,
                                  {}}};
        QCOMPARE(urlsOf(session), QStringList({u"http://git.example.org:8080/team/app"_s}));
    }

    void leavesOutOddForms_data()
    {
        QTest::addColumn<QString>("name");
        QTest::newRow("empty") << "";
        QTest::newRow("no project") << "github.com/example";
        QTest::newRow("a query") << "github.com/example/shop?x=1";
        QTest::newRow("a fragment") << "github.com/example/shop#readme";
        QTest::newRow("up") << "github.com/example/../shop";
        QTest::newRow("a space") << "github.com/example/my shop";
        QTest::newRow("a scheme") << "javascript:alert(1)/a/b";
        QTest::newRow("upper case host") << "GitHub.com/example/shop";
        QTest::newRow("user") << "me@github.com/example/shop";
    }
    void leavesOutOddForms()
    {
        QFETCH(QString, name);
        Session session;
        session.repos = {repo(name)};
        QVERIFY(urlsOf(session).isEmpty());
    }

    void thePagesOfAProject()
    {
        const auto session = [](const QString &id, const QString &project, const QString &name) {
            Session made;
            made.id = id;
            made.project = project;
            if (!name.isEmpty())
                made.repos = {repo(name), repo(u"github.com/example/other"_s)};
            return made;
        };
        InMemoryPanels live;
        QVERIFY(live.connect());
        const auto textsOf = [&](const Session &of) {
            QMenu menu;
            SessionCommands::addProjectPages(&menu, live.data(), of);
            QStringList texts;
            for (const QAction *action : menu.actions())
                texts << action->text() + u' ' + action->toolTip();
            return texts;
        };
        QCOMPARE(textsOf(session(u"a"_s, u"example/shop"_s, u"github.com/example/shop"_s)),
                 QStringList{u"Open shop on GitHub https://github.com/example/shop"_s});
        QCOMPARE(textsOf(session(u"a"_s, u"sub/app"_s, u"gitlab.com/group/sub/app"_s)),
                 QStringList{u"Open app on GitLab https://gitlab.com/group/sub/app"_s});
        QCOMPARE(textsOf(session(u"a"_s, u"team/app"_s, u"git.example.org/team/app"_s)),
                 QStringList{u"Open app on git.example.org https://git.example.org/team/app"_s});
        // A folder without a remote, and a project that no repository is of.
        QCOMPARE(textsOf(session(u"a"_s, u"notes"_s, u"github.com/example/notes"_s)),
                 QStringList());
        QCOMPARE(textsOf(session(u"a"_s, u"example/shop"_s, {})), QStringList());
    }

    void linksAreInOneSubmenu()
    {
        const auto textsOf = [](const Session &session) {
            QMenu menu;
            SessionCommands::addLinks(&menu, session);
            QStringList texts;
            if (const auto *links = menu.findChild<QMenu *>(u"openLinks"_s)) {
                for (const QAction *action : links->actions())
                    texts << (action->isSeparator() ? u"-"_s : action->text());
            }
            // Nothing beside the submenu.
            return menu.actions().size() == (texts.isEmpty() ? 0 : 1) ? texts
                                                                      : QStringList{u"beside"_s};
        };

        Session session;
        QCOMPARE(textsOf(session), QStringList());

        session.repos = {repo(u"github.com/example/shop"_s)};
        QCOMPARE(textsOf(session), QStringList({u"example/shop"_s}));

        session.pulls = {
            PullLink{
                u"https://github.com/example/shop/pull/8"_s, u"github.com/example/shop"_s, 8, {}},
            PullLink{u"javascript:alert(1)"_s, u"github.com/example/shop"_s, 9, {}},
            PullLink{
                u"https://github.com/example/shop/pull/7"_s, u"github.com/example/shop"_s, 7, {}}};
        QCOMPARE(textsOf(session), QStringList({u"#8"_s, u"#7"_s, u"-"_s, u"example/shop"_s}));

        // The host only where the names alone are the same.
        session.pulls.clear();
        session.repos << repo(u"gitlab.com/example/shop"_s) << repo(u"github.com/example/site"_s);
        QCOMPARE(textsOf(session), QStringList({u"github.com/example/shop"_s,
                                                u"gitlab.com/example/shop"_s, u"example/site"_s}));
    }
};

QTEST_MAIN(RepositoryPagesTest)
#include "tst_repositorypages.moc"
