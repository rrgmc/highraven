// Whose account a config folder has, with a program in the place of claude.
#include "QueueFixture.h"
#include "support/TestGuard.h"
#include "support/Wait.h"
#include "watcher/AgentEvent.h"
#include "watcher/AgentFolders.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSignalSpy>

#include <algorithm>
#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

const QString kClaude = u"claude"_s;
const QString kEmail = u"someone@example.com"_s;
const QString kOrganization = u"1a-2b"_s;
const QByteArray kSignedIn =
    R"({"loggedIn": true, "email": "someone@example.com", "orgId": "1a-2b"})";
const QByteArray kSignedOut = R"({"loggedIn": false, "authMethod": "none"})";

AgentEvent eventIn(const QString &configFolder = {}, EventType type = EventType::TurnStart,
                   const QString &agent = kClaude)
{
    AgentEvent read;
    read.event.agent = agent;
    read.event.type = type;
    read.configFolder = configFolder;
    return read;
}

// A folder as people are shown it: the test's may be below the home folder or not.
QString shown(const QString &folder)
{
    const QString home = QDir::homePath() + u'/';
    const QString path = QDir::cleanPath(folder);
    return path.startsWith(home) ? u"~/"_s + path.sliced(home.size()) : path;
}

} // namespace

class AccountIdsTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup() { m_accounts.reset(); } // before the folder goes
    void saysNothingByItself();
    void asksClaude();
    void asksForTheFoldersWithHooks();
    void asksOnlyForThose();
    void noticesAnotherSignIn();
    void keepsTheAccountOfWhoSignedOut();
    void theFolderStandsForIt_data();
    void theFolderStandsForIt();
    void anAnswerThatIsNone_data();
    void anAnswerThatIsNone();
    void theApp();

private:
    void start(AccountIds::Options options = {});
    void answer(const QByteArray &text) { m_fixture->write(u"claude/answer"_s, text); }
    QList<QJsonObject> calls() const;
    QString folder(const QString &name)
    {
        const QString path = m_fixture->at(name);
        QDir().mkpath(path);
        return path;
    }

    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<AccountIds> m_accounts;
};

void AccountIdsTest::init()
{
    testing::guardPrograms();
    m_accounts.reset();
    m_fixture = std::make_unique<QueueFixture>();
    answer(kSignedIn);
#ifdef Q_OS_WIN
    const QString program = u"/fake_claude.exe"_s;
#else
    const QString program = u"/fake_claude"_s;
#endif
    m_fixture->config.summaries.claude = QCoreApplication::applicationDirPath() + program;
    QVERIFY(QDir().mkpath(m_fixture->paths.dataFolder(App::Watcher)));
    start();
}

void AccountIdsTest::start(AccountIds::Options options)
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"FAKE_CLAUDE_FOLDER"_s, m_fixture->at(u"claude"_s));
    environment.insert(u"CLAUDE_CONFIG_DIR"_s, u"/somebody/else"_s);
    options.environment = environment;
    m_accounts = std::make_unique<AccountIds>(m_fixture->paths, m_fixture->config, options);
}

QList<QJsonObject> AccountIdsTest::calls() const
{
    QList<QJsonObject> calls;
    const QDir folder(m_fixture->at(u"claude"_s));
    for (const QString &name : folder.entryList({u"*.json"_s}, QDir::Files)) {
        QFile file(folder.filePath(name));
        if (file.open(QIODevice::ReadOnly))
            calls.append(QJsonDocument::fromJson(file.readAll()).object());
    }
    return calls;
}

void AccountIdsTest::saysNothingByItself()
{
    const QString id = accountId(kClaude, kEmail, kOrganization);
    QVERIFY(QRegularExpression(u"^[0-9a-f]{32}$"_s).match(id).hasMatch());
    QCOMPARE(accountId(kClaude, u" Someone@Example.com"_s, u"1A-2B"_s), id);
    // One person's own account and their company's can share the address.
    QVERIFY(accountId(kClaude, kEmail, u"3c-4d"_s) != id);
    QVERIFY(accountId(kClaude, u"another@example.com"_s, kOrganization) != id);
}

void AccountIdsTest::asksClaude()
{
    const QSignalSpy answered(m_accounts.get(), &AccountIds::answered);
    const AccountIds::Known before = m_accounts->of(eventIn());
    QCOMPARE(before.id, QString()); // nothing waits for the answer
    QCOMPARE(before.place, QString());
    m_accounts->of(eventIn());
    QTRY_COMPARE(answered.size(), 1);
    const AccountIds::Known known = m_accounts->of(eventIn());
    QCOMPARE(known.id, accountId(kClaude, kEmail, kOrganization));
    QCOMPARE(known.place, u"~/.claude"_s);
    m_accounts->of(eventIn({}, EventType::SessionStart)); // which was asked just now

    const QList<QJsonObject> calls = this->calls();
    QCOMPARE(calls.size(), 1);
    const QJsonArray arguments = calls[0]["arguments"_L1].toArray();
    QCOMPARE(arguments.size(), 4);
    QCOMPARE(arguments[1].toString(), u"auth"_s);
    QCOMPARE(arguments[2].toString(), u"status"_s);
    QCOMPARE(arguments[3].toString(), u"--json"_s);
    QVERIFY(!calls[0]["environment"_L1].toObject().contains("CLAUDE_CONFIG_DIR"_L1));

    // A session that names that folder has its sign-in in another file.
    m_accounts->of(eventIn(QDir::homePath() + u"/.claude"_s));
    QTRY_COMPARE(answered.size(), 2);
    const QList<QJsonObject> both = this->calls();
    QCOMPARE(std::count_if(both.begin(), both.end(),
                           [](const QJsonObject &call) {
                               return call["environment"_L1].toObject().contains(
                                   "CLAUDE_CONFIG_DIR"_L1);
                           }),
             1);
}

void AccountIdsTest::asksForTheFoldersWithHooks()
{
    const QString work = folder(u"config work"_s);
    QString error;
    QVERIFY(noteAgentFolder(m_fixture->paths, {kClaude, work}, &error));
    QVERIFY(noteAgentFolder(m_fixture->paths, {kClaude, m_fixture->at(u"gone"_s)}, &error));
    QVERIFY(noteAgentFolder(m_fixture->paths, {u"codex"_s, folder(u"codex"_s)}, &error));
    const QSignalSpy answered(m_accounts.get(), &AccountIds::answered);
    m_accounts->start();
    QTRY_COMPARE(answered.size(), 1);
    // The first event has it, however its hook writes the folder.
    const AccountIds::Known known = m_accounts->of(eventIn(QDir::toNativeSeparators(work + u'/')));
    QCOMPARE(known.id, accountId(kClaude, kEmail, kOrganization));
    QCOMPARE(known.place, shown(work));
    const QList<QJsonObject> calls = this->calls();
    QCOMPARE(calls.size(), 1);
    const QString asked = calls[0]["environment"_L1]["CLAUDE_CONFIG_DIR"_L1].toString();
    QCOMPARE(QDir::cleanPath(QDir::fromNativeSeparators(asked)), QDir::cleanPath(work));
}

// A hook's event can name any folder, and a program runs for none of them.
void AccountIdsTest::asksOnlyForThose()
{
    const QString strange = folder(u"strange"_s);
    const AccountIds::Known known = m_accounts->of(eventIn(strange));
    QVERIFY(!known.id.isEmpty());
    QCOMPARE(known.place, shown(strange));
    QVERIFY(m_accounts->of(eventIn(folder(u"another"_s))).id != known.id);
    QCOMPARE(m_accounts->of(eventIn(strange)).id, known.id);
    QTest::qWait(50);
    QCOMPARE(calls().size(), 0);
}

void AccountIdsTest::noticesAnotherSignIn()
{
    start({.oldAtStart = 0ms});
    const QSignalSpy answered(m_accounts.get(), &AccountIds::answered);
    m_accounts->of(eventIn());
    QTRY_COMPARE(answered.size(), 1);
    answer(QByteArray(kSignedIn).replace("someone", "another"));
    QTest::qWait(5);
    QCOMPARE(m_accounts->of(eventIn()).id, accountId(kClaude, kEmail, kOrganization));
    QTest::qWait(50);
    QCOMPARE(answered.size(), 1); // only a new session asks so soon
    m_accounts->of(eventIn({}, EventType::SessionStart));
    QTRY_COMPARE(answered.size(), 2);
    QCOMPARE(m_accounts->of(eventIn()).id,
             accountId(kClaude, u"another@example.com"_s, kOrganization));
}

void AccountIdsTest::keepsTheAccountOfWhoSignedOut()
{
    start({.old = 0ms});
    const QSignalSpy answered(m_accounts.get(), &AccountIds::answered);
    m_accounts->of(eventIn());
    QTRY_COMPARE(answered.size(), 1);
    answer(kSignedOut);
    QTest::qWait(5);
    m_accounts->of(eventIn());
    QTRY_COMPARE(answered.size(), 2);
    QCOMPARE(m_accounts->of(eventIn()).id, accountId(kClaude, kEmail, kOrganization));
}

void AccountIdsTest::theFolderStandsForIt_data()
{
    QTest::addColumn<QByteArray>("says");
    QTest::addColumn<QString>("agent");
    QTest::newRow("a key in place of an account")
        << QByteArray(R"({"loggedIn": true, "authMethod": "api_key"})") << kClaude;
    QTest::newRow("nobody") << kSignedOut << kClaude;
    QTest::newRow("an agent that does not say") << kSignedIn << u"codex"_s;
}

void AccountIdsTest::theFolderStandsForIt()
{
    QFETCH(QByteArray, says);
    QFETCH(QString, agent);
    answer(says);
    const AgentEvent read = eventIn({}, EventType::TurnStart, agent);
    QTRY_VERIFY(!m_accounts->of(read).id.isEmpty());
    const AccountIds::Known known = m_accounts->of(read);
    QCOMPARE(known.place, u"~/."_s + agent);
    QVERIFY(known.id != accountId(agent, {}, {}));
    // The folder of that name on another machine may have another account.
    m_fixture->config.machine = u"desktop"_s;
    start();
    QTRY_VERIFY(!m_accounts->of(read).id.isEmpty());
    QVERIFY(m_accounts->of(read).id != known.id);
}

void AccountIdsTest::anAnswerThatIsNone_data()
{
    QTest::addColumn<QByteArray>("says");
    QTest::newRow("no such command") << QByteArray("error: unknown command 'auth'\n");
    QTest::newRow("another name for loggedIn") << QByteArray(R"({"signedIn": true})");
    // Neither passes for a key or for another account.
    QTest::newRow("another name for the address") << QByteArray(
        R"({"loggedIn": true, "authMethod": "claude.ai", "mail": "a@example.com", "orgId": "1"})");
    QTest::newRow("another name for the organization") << QByteArray(
        R"({"loggedIn": true, "authMethod": "claude.ai", "email": "a@example.com", "org": "1"})");
}

void AccountIdsTest::anAnswerThatIsNone()
{
    QFETCH(QByteArray, says);
    start({.oldAtStart = 0ms});
    answer(says);
    const QSignalSpy answered(m_accounts.get(), &AccountIds::answered);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"did not say which account"_s));
    m_accounts->of(eventIn());
    QTRY_COMPARE(answered.size(), 1);
    const AccountIds::Known unknown = m_accounts->of(eventIn());
    QCOMPARE(unknown.id, QString());
    QCOMPARE(calls().size(), 1); // not again at every event
    QVERIFY(!unknown.check.results().value(Reading::Account).isEmpty());

    answer(kSignedIn); // one that can be read again
    QTest::qWait(5);
    m_accounts->of(eventIn({}, EventType::SessionStart));
    QTRY_COMPARE(answered.size(), 2);
    const AccountIds::Known known = m_accounts->of(eventIn());
    QCOMPARE(known.id, accountId(kClaude, kEmail, kOrganization));
    QVERIFY(known.check.has(Reading::Account));
    QVERIFY(known.check.results().value(Reading::Account).isEmpty());
}

void AccountIdsTest::theApp()
{
    AgentEvent read = eventIn();
    read.appAccount = AgentEvent::AppAccount{kEmail, kOrganization, u"Claude Desktop"_s};
    const AccountIds::Known known = m_accounts->of(read);
    QCOMPARE(known.id, accountId(kClaude, kEmail, kOrganization)); // the same as a folder's
    QCOMPARE(known.place, u"Claude Desktop"_s);
    QTest::qWait(50);
    QCOMPARE(calls().size(), 0);
}

QTEST_GUILESS_MAIN(AccountIdsTest)
#include "tst_accountids.moc"
