// Which repository pages a session's menu offers, and that only known forms are opened.
#include "protocol/Session.h"
#include "ui/sessions/SessionCommands.h"

#include <QMenu>
#include <QTest>

using namespace highraven;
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

    void menuHasOneItemOrASubmenu()
    {
        Session session;
        session.repos = {repo(u"github.com/example/shop"_s)};
        QMenu one;
        SessionCommands::addRepositories(&one, session);
        QCOMPARE(one.actions().size(), 1);
        QCOMPARE(one.actions().first()->text(), u"Open example/shop in the Browser"_s);

        session.repos << repo(u"gitlab.com/example/shop"_s) << repo(u"github.com/example/site"_s);
        QMenu several;
        SessionCommands::addRepositories(&several, session);
        auto *choices = several.findChild<QMenu *>(u"openRepositories"_s);
        QVERIFY(choices);
        QStringList names;
        for (const QAction *action : choices->actions())
            names << action->text();
        // The host only where the names alone are the same.
        QCOMPARE(names, QStringList({u"github.com/example/shop"_s, u"gitlab.com/example/shop"_s,
                                     u"example/site"_s}));

        QMenu none;
        SessionCommands::addRepositories(&none, Session());
        QVERIFY(none.actions().isEmpty());
    }
};

QTEST_MAIN(RepositoryPagesTest)
#include "tst_repositorypages.moc"
