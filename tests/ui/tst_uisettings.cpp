#include "platform/core/EcAppLog.h"
#include "ui/UiSettings.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

class UiSettingsTest : public QObject
{
    Q_OBJECT

private slots:
    void staysInTheTrayAtFirst()
    {
        const QTemporaryDir folder;
        const UiSettings settings = UiSettings::load(folder.filePath("none.json"));
        QCOMPARE(settings, UiSettings());
        QVERIFY(settings.closeToTray);
        QVERIFY(settings.needsTray());
        QVERIFY(settings.checkForUpdates);
        QVERIFY(settings.confirmCloseTab);
        QVERIFY(settings.middleClickCustom);
        QCOMPARE(settings.pages.loaded, 5);
        QCOMPARE(settings.pages.unloadAfter, std::chrono::minutes(5));
    }

    void comesBack()
    {
        const QTemporaryDir folder;
        const QString file = folder.filePath("ui/config.json");
        UiSettings settings{true, true, QKeySequence("Ctrl+Alt+H"), QKeySequence("Ctrl+Alt+N")};
        settings.checkForUpdates = false;
        settings.confirmCloseTab = false;
        settings.middleClickCustom = false;
        settings.groupColors.choose(GroupLevel::Project, "example/shop", "#112233");
        settings.groupColors.give(GroupLevel::Machine, "laptop");
        settings.linkTemplates.set("0a1b", "switcher://open/work/{link}");
        settings.pages = {.loaded = 3, .unloadAfter = std::chrono::minutes(20)};
        settings.windowColor = QColor("#2c3b57");
        settings.dock.left.isOn = true;
        settings.dock.right.filter.machine.include = {"laptop"};
        QString error;
        QVERIFY2(settings.save(file, &error), qPrintable(error));
        QCOMPARE(UiSettings::load(file), settings);
    }

    // What an older version had for every session list. It stays there, for that version.
    void looksOfAnOlderVersion()
    {
        const QTemporaryDir folder;
        const QString path = folder.filePath("config.json");
        QCOMPARE(UiSettings::oldSessionLook(path), SessionLook());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"stateAsCircle": true, "statusAsSquare": false, "titlesBelow": true})");
        file.close();
        const SessionLook look{.state = SessionLook::Mark::Symbol,
                               .title = SessionLook::Title::Below};
        QCOMPARE(UiSettings::oldSessionLook(path), look);
        QVERIFY(UiSettings::load(path).save(path));
        QCOMPARE(UiSettings::oldSessionLook(path), look);
    }

    void eachNeedsTheTray()
    {
        QVERIFY(!UiSettings{.closeToTray = false}.needsTray());
        QVERIFY((UiSettings{.closeToTray = true}.needsTray()));
        QVERIFY((UiSettings{.closeToTray = false, .minimizeToTray = true}.needsTray()));
        QVERIFY((UiSettings{.closeToTray = false, .globalKey = QKeySequence("F9")}.needsTray()));
        QVERIFY(!(UiSettings{.closeToTray = false, .nextKey = QKeySequence("F9")}.needsTray()));
    }

    void keepsWhatItDoesNotKnow()
    {
        const QTemporaryDir folder;
        const QString path = folder.filePath("config.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"later": 5, "ecapplog": true, "closeToTray": "not a switch"})");
        file.close();
        UiSettings settings = UiSettings::load(path);
        QVERIFY(settings.closeToTray);
        settings.closeToTray = false;
        settings.minimizeToTray = true;
        QVERIFY(settings.save(path));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
        QCOMPARE(json.value("later").toInt(), 5);
        QCOMPARE(json.value("ecapplog").toBool(), true);
        QCOMPARE(json.value("minimiseToTray").toBool(), true);
        QVERIFY(!UiSettings::load(path).closeToTray); // the user's word
        QString error;
        const auto ecapplog = EcAppLogSettings::loadFile(path, error);
        QVERIFY2(ecapplog, qPrintable(error));
        QVERIFY(ecapplog->enabled);
    }
};

QTEST_MAIN(UiSettingsTest)
#include "tst_uisettings.moc"
