// What Windows gets of a notice. It shows none: that needs a person to look.
#include "platform/core/AppPaths.h"
#include "platform/notify/Notifier.h"
#include "platform/notify/ToastSetup.h"

#include <QMap>
#include <QTest>
#include <QXmlStreamReader>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

class FakeRegistry : public UserRegistry
{
public:
    QString text(const QString &key, const QString &name) const override
    {
        return values.value(key + u'|' + name);
    }
    QByteArray binary(const QString &, const QString &) const override { return {}; }
    bool setText(const QString &key, const QString &name, const QString &value, QString *) override
    {
        values.insert(key + u'|' + name, value);
        return true;
    }
    bool remove(const QString &, const QString &, QString *) override { return true; }

    QMap<QString, QString> values;
};

} // namespace

class ToastSetupTest : public QObject
{
    Q_OBJECT

private slots:
    void registersTheApp();
    void writesTheToast();
    void offersTheActionInItsMenu();
    void leavesOutWhatXmlCannotHold();
    void leavesOutWhatIsMissing();
    void tagsAreShort();
    void testsShowNone();
};

void ToastSetupTest::registersTheApp()
{
    FakeRegistry registry;
    QString error;
    QVERIFY(toast::registerApp(registry, u"C:/My Apps/highraven.exe"_s, &error));
    const QString classes = u"Software\\Classes\\"_s;
    QCOMPARE(
        registry.values.value(classes + u"AppUserModelId\\RangelReale.HighRaven|DisplayName"_s),
        u"High Raven"_s);
    QVERIFY(registry.values.contains(classes + u"highraven|URL Protocol"_s));
    QCOMPARE(registry.values.value(classes + u"highraven\\shell\\open\\command|"_s),
             u"\"C:\\My Apps\\highraven.exe\" \"%1\""_s);
    QCOMPARE(registry.values.size(), 4);
}

void ToastSetupTest::writesTheToast()
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.sessionId = u"claude:0f&\"1"_s;
    notice.title = u"<b>Fix & \"finish\"</b>"_s;
    notice.question = u"Merge %1 & go? <yes>"_s;
    notice.project = u"example/shop"_s;
    notice.machine = u"laptop"_s;
    QXmlStreamReader xml(toast::xml(notice, {}, u"C:/Cache 1/notices/strip-3.png"_s));
    QString launch;
    QString picture;
    QStringList texts;
    QString foot;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement() && xml.name() == "toast"_L1)
            launch = xml.attributes().value("launch"_L1).toString();
        if (xml.isStartElement() && xml.name() == "image"_L1) {
            QVERIFY(!xml.attributes().hasAttribute("placement"_L1)); // inline, below the text
            picture = xml.attributes().value("src"_L1).toString();
        }
        if (xml.isStartElement() && xml.name() == "text"_L1) {
            const bool atFoot = xml.attributes().value("placement"_L1) == "attribution"_L1;
            (atFoot ? foot : texts.emplaceBack()) = xml.readElementText();
        }
    }
    QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
    QCOMPARE(launch, u"highraven:session/claude%3A0f%26%221"_s);
    QCOMPARE(picture, u"file:///C:/Cache%201/notices/strip-3.png"_s);
    QCOMPARE(texts.size(), 2);
    QVERIFY2(texts[0].contains("<b>Fix & \"finish\"</b>"_L1), qPrintable(texts[0]));
    QCOMPARE(texts[1], u"Merge %1 & go? <yes>"_s);
    QVERIFY2(foot.isEmpty(), qPrintable(foot)); // the strip's pills name the place
    QVERIFY(toast::xml(notice).contains("placement=\"attribution\">example/shop, laptop<"_L1));
}

void ToastSetupTest::offersTheActionInItsMenu()
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.sessionId = u"claude:1"_s;
    const NoticeAction action{u"Open in <Claude>"_s, u"program://open?a=1&url=claude%3A%2F%2Fb"_s};
    QXmlStreamReader xml(toast::xml(notice, action));
    int count = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement() || xml.name() != "action"_L1)
            continue;
        ++count;
        const auto attributes = xml.attributes();
        QCOMPARE(attributes.value("placement"_L1), "contextMenu"_L1); // no button, which has a row
        QCOMPARE(attributes.value("activationType"_L1), "protocol"_L1);
        QCOMPARE(attributes.value("content"_L1), action.text);
        QCOMPARE(attributes.value("arguments"_L1), action.link);
    }
    QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
    QCOMPARE(count, 1);
    QVERIFY(!toast::xml(notice).contains("<action"_L1));
}

void ToastSetupTest::leavesOutWhatXmlCannotHold()
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.sessionId = u"claude:1"_s;
    notice.title = u"a\x1b[31mb"_s + QChar(0) + QChar(0xffff) + u"c \U0001f426"_s;
    notice.question = u"one\x7\ttwo"_s + QChar(0xd83d); // half a character
    notice.machine = u"lap\x1top"_s;
    const QString text = toast::xml(notice);
    QXmlStreamReader xml(text);
    while (!xml.atEnd())
        xml.readNext();
    QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
    QVERIFY2(text.contains(u"a[31mbc \U0001f426<"_s), qPrintable(text));
    QVERIFY2(text.contains(u"one\ttwo\ufffd<"_s), qPrintable(text));
    QVERIFY2(text.contains(u">laptop<"_s), qPrintable(text));
}

void ToastSetupTest::leavesOutWhatIsMissing()
{
    Notice notice;
    notice.kind = u"stuck"_s;
    notice.sessionId = u"claude:1"_s;
    const QString text = toast::xml(notice);
    QVERIFY2(!text.contains("<image"_L1), qPrintable(text));
    QVERIFY2(!text.contains("attribution"_L1), qPrintable(text));
    QCOMPARE(text.count("<text>"_L1), 1);
}

void ToastSetupTest::tagsAreShort()
{
    const QString name = QString(64, u'a') + u"#1"_s;
    QCOMPARE(toast::tag(name).size(), 16);
    QCOMPARE(toast::tag(name), toast::tag(name));
    QVERIFY(toast::tag(name) != toast::tag(QString(64, u'a') + u"#2"_s));
}

void ToastSetupTest::testsShowNone()
{
    QString why;
    QVERIFY(!systemNotifier(AppPaths(), &why));
    QVERIFY(!why.isEmpty());
}

QTEST_GUILESS_MAIN(ToastSetupTest)
#include "tst_toastsetup.moc"
