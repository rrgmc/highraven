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
    QXmlStreamReader xml(toast::xml(notice));
    QString launch;
    QStringList texts;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement() && xml.name() == "toast"_L1)
            launch = xml.attributes().value("launch"_L1).toString();
        if (xml.isStartElement() && xml.name() == "text"_L1)
            texts << xml.readElementText();
    }
    QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
    QCOMPARE(launch, u"highraven:session/claude%3A0f%26%221"_s);
    QCOMPARE(texts.size(), 2);
    QVERIFY2(texts[0].contains("<b>Fix & \"finish\"</b>"_L1), qPrintable(texts[0]));
    QVERIFY2(texts[1].startsWith("Merge %1 & go? <yes>"_L1), qPrintable(texts[1]));
}

void ToastSetupTest::testsShowNone()
{
    QString why;
    QVERIFY(!systemNotifier(AppPaths(), true, &why));
    QVERIFY(!why.isEmpty());
}

QTEST_GUILESS_MAIN(ToastSetupTest)
#include "tst_toastsetup.moc"
