// What an account's links to its app become.
#include "ui/data/LinkTemplates.h"

#include <QTest>
#include <QUrl>

using namespace highraven;
using namespace Qt::StringLiterals;

class LinkTemplatesTest : public QObject
{
    Q_OBJECT

private slots:
    void putsTheLinkIn_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("opened");
        QTest::newRow("as it is") << "switcher://open/work/{link}"
                                  << "switcher://open/work/claude://claude.ai/code/session_01AB";
        QTest::newRow("in a query")
            << "other://open?url={link_encoded}&new=1"
            << "other://open?url=claude%3A%2F%2Fclaude.ai%2Fcode%2Fsession_01AB&new=1";
    }

    void putsTheLinkIn()
    {
        QFETCH(QString, text);
        QFETCH(QString, opened);
        QVERIFY(LinkTemplates::isValid(text));
        LinkTemplates templates;
        templates.set(u"0a1b"_s, text);
        const QString link =
            templates.applied(u"0a1b"_s, u"claude://claude.ai/code/session_01AB"_s);
        QCOMPARE(link, opened);
        // The system gets the same characters.
        QCOMPARE(QUrl(link, QUrl::StrictMode).toEncoded(), opened.toLatin1());
        QCOMPARE(templates.applied(u"2c3d"_s, u"claude://claude.ai/code/session_01AB"_s),
                 QString());
    }

    void knowsWhatCannotBeOpened_data()
    {
        QTest::addColumn<QString>("text");
        QTest::newRow("empty") << "";
        QTest::newRow("no place for the link") << "switcher://open/work";
        QTest::newRow("only the link") << "{link}";
        QTest::newRow("no program") << "open/work/{link}";
        QTest::newRow("a drive") << "C:/tools/{link}";
        QTest::newRow("a typing error") << "switcher://open/{lnk}/{link}";
        QTest::newRow("a brace too many") << "switcher://open/{{link}";
        QTest::newRow("a space") << "switcher://open/my work/{link}";
        QTest::newRow("too long") << u"switcher://open/"_s + QString(500, u'a') + u"/{link}"_s;
    }

    void knowsWhatCannotBeOpened()
    {
        QFETCH(QString, text);
        QVERIFY(!LinkTemplates::isValid(text));
        // Nor does it come back from a file.
        QCOMPARE(LinkTemplates::fromJson({{"0a1b", text}}), LinkTemplates());
    }

    void comesBack()
    {
        LinkTemplates templates;
        templates.set(u"0a1b"_s, u"switcher://open/work/{link}"_s);
        templates.set(u"2c3d"_s, u"switcher://open/home/{link}"_s);
        templates.set(u"2c3d"_s, {});
        QCOMPARE(templates.toJson().size(), 1);
        QCOMPARE(LinkTemplates::fromJson(templates.toJson()), templates);
    }
};

QTEST_GUILESS_MAIN(LinkTemplatesTest)
#include "tst_linktemplates.moc"
