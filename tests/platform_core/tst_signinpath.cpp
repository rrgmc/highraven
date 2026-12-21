#include "platform/core/SessionVariables.h"
#include "platform/core/SignInPath.h"

#include <QDir>
#include <QTest>

using namespace highraven;

// The PATH of a new sign-in, for programs started at sign-in (docs/platforms.md, "From the Qt 6
// guide").
class SignInPathTest : public QObject
{
    Q_OBJECT

private slots:
    void merging_data()
    {
        QTest::addColumn<QString>("current");
        QTest::addColumn<QString>("fresh");
        QTest::addColumn<QString>("merged");
        QTest::newRow("nothing new") << "C:\\a;C:\\b" << "C:\\b;C:\\a" << "C:\\a;C:\\b";
        QTest::newRow("added after") << "C:\\a" << "C:\\a;C:\\Git\\cmd" << "C:\\a;C:\\Git\\cmd";
        QTest::newRow("in its own order")
            << "C:\\b" << "C:\\new;C:\\b;C:\\later" << "C:\\b;C:\\new;C:\\later";
        QTest::newRow("no case") << "C:\\Windows" << "c:\\windows" << "C:\\Windows";
        QTest::newRow("a closing slash") << "C:\\a\\" << "C:\\a;C:\\b\\" << "C:\\a\\;C:\\b\\";
        QTest::newRow("empty folders") << ";C:\\a;;" << ";C:\\b;" << "C:\\a;C:\\b";
        QTest::newRow("no current") << "" << "C:\\a" << "C:\\a";
        QTest::newRow("no fresh") << "C:\\a" << "" << "C:\\a";
        QTest::newRow("twice in fresh") << "" << "C:\\a;C:\\a\\" << "C:\\a";
    }

    void merging()
    {
        QFETCH(QString, current);
        QFETCH(QString, fresh);
        QFETCH(QString, merged);
        QCOMPARE(mergedPath(current, fresh, u';', Qt::CaseInsensitive), merged);
    }

    void caseCountsWhereAskedTo()
    {
        QCOMPARE(mergedPath("/usr/bin", "/USR/BIN:/opt/bin", u':', Qt::CaseSensitive),
                 QStringLiteral("/usr/bin:/USR/BIN:/opt/bin"));
    }

    // What this program has stays, in its order, ahead of anything else.
    void keepsTheCurrentOne()
    {
        const QString current = qEnvironmentVariable("PATH");
        const QString path = withSignInPath(current);
#ifdef Q_OS_WIN
        QVERIFY(path.startsWith(current.split(u';', Qt::SkipEmptyParts).join(u';')));
        // The system's own folder is on the PATH of every sign-in, read from the registry.
        const QString fresh = withSignInPath(QString());
        const QString system = QDir::toNativeSeparators(qEnvironmentVariable("SystemRoot")) +
                               QStringLiteral("\\system32");
        QVERIFY2(fresh.split(u';').contains(system, Qt::CaseInsensitive), qPrintable(fresh));
#else
        QCOMPARE(path, current);
#endif
    }

    void theEnvironmentOfChildren()
    {
        QCOMPARE(environmentWithoutSession().value(QStringLiteral("PATH")),
                 withSignInPath(qEnvironmentVariable("PATH")));
    }
};

QTEST_GUILESS_MAIN(SignInPathTest)
#include "tst_signinpath.moc"
