#include "support/VirtualTime.h"
#include "support/Wait.h"
#include "ui/UpdateNotifier.h"

#include <highraven/Version.h>

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QWidget>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

namespace
{

const QString ownVersion = QString::fromLatin1(kVersion);
const QString newer = QStringLiteral("999.1.0");
const QString page = QStringLiteral("https://example.com/releases/v999.1.0");
const QString setup = QStringLiteral("https://example.com/highraven.exe");

} // namespace

// Telling of a newer version (docs/design.md, "Updates"). A file stands in for the update.json of
// the latest release. The rules themselves are tested in personal-ai-shared.
class UpdateNotifierTest : public QObject
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::installForGui(); }

private slots:
    void init()
    {
        folder = std::make_unique<QTemporaryDir>();
        window = std::make_unique<QWidget>();
        window->show();
        isOn = true;
        opened.clear();
    }

    void cleanup()
    {
        notifier.reset();
        window.reset();
    }

    void tellsOfANewerVersion()
    {
        publish(newer);
        make().start();
        QTRY_VERIFY(box("updateNotice"));
        const QMessageBox *notice = box("updateNotice");
        QVERIFY(notice->text().contains(newer));
        QVERIFY(notice->text().contains(ownVersion));
        QCOMPARE(notice->detailedText(), QStringLiteral("Added\n\n• A new pill."));
        QVERIFY(!notice->isModal());
        QVERIFY(stored("lastCheck").isValid());
        press("updateDownload");
        QCOMPARE(opened, QList<QUrl>{QUrl(setup)});
        QTRY_VERIFY(!box("updateNotice"));
        QVERIFY(stored("skippedVersion").toString().isEmpty());
    }

    void opensThePageWithoutADownloadForThisSystem()
    {
        publish(newer);
        make({.os = "plan9", .arch = "x86_64"}).checkNow();
        QTRY_VERIFY(box("updateNotice"));
        press("updateDownload");
        QCOMPARE(opened, QList<QUrl>{QUrl(page)});
    }

    void asksOnlyOnceADay()
    {
        publish(ownVersion);
        make().start();
        QTRY_VERIFY(stored("lastCheck").isValid());
        QVERIFY(!box("updateAnswer"));
        publish(newer);
        make().start(); // the next start of the program
        m_time.advance(200ms);
        QVERIFY(!box("updateNotice"));

        store({{"lastCheck", QDateTime::currentDateTimeUtc().addDays(-2).toString(Qt::ISODate)}});
        make().start();
        QTRY_VERIFY(box("updateNotice"));
    }

    void leavesASkippedVersion()
    {
        publish(newer);
        make().start();
        QTRY_VERIFY(box("updateNotice"));
        press("updateSkip");
        QCOMPARE(stored("skippedVersion").toString(), newer);
        QVERIFY(opened.isEmpty());

        store({{"skippedVersion", newer}});
        make().start();
        QTRY_VERIFY(stored("lastCheck").isValid());
        QVERIFY(!box("updateNotice"));
        QCOMPARE(stored("skippedVersion").toString(), newer);
        // Asked for, it tells of that one too.
        notifier->checkNow();
        QTRY_VERIFY(box("updateNotice"));
    }

    void isSilentWhenOff()
    {
        isOn = false;
        publish(newer);
        make().start();
        m_time.advance(200ms);
        QVERIFY(!box("updateNotice"));
        QVERIFY(!stored("lastCheck").isValid());
        notifier->checkNow();
        QTRY_VERIFY(box("updateNotice"));
    }

    void answersWhenAsked()
    {
        publish(ownVersion);
        make().checkNow();
        QTRY_VERIFY(box("updateAnswer"));
        QCOMPARE(box("updateAnswer")->icon(), QMessageBox::Information);
        QVERIFY(box("updateAnswer")->text().contains(ownVersion));
    }

    // Asked while an automatic check runs, which finds that it is not due.
    void answersBesideAnAutomaticCheck()
    {
        publish(newer);
        store({{"lastCheck", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}});
        UpdateNotifier &made = make({}, 0ms);
        made.start();
        QTimer::singleShot(0, &made, &UpdateNotifier::checkNow);
        QTRY_VERIFY(box("updateNotice"));
        QVERIFY(!box("updateAnswer"));
    }

    // A failure shows only to who asked, and the next look tries again.
    void failures()
    {
        make().start();
        m_time.advance(200ms);
        QVERIFY(!box("updateAnswer"));
        QVERIFY(!stored("lastCheck").isValid());
        notifier->checkNow();
        QTRY_VERIFY(box("updateAnswer"));
        QCOMPARE(box("updateAnswer")->icon(), QMessageBox::Warning);
        publish(newer);
        notifier->checkNow();
        QTRY_VERIFY(box("updateNotice"));
        QVERIFY(!box("updateAnswer")); // one at a time
    }

    void waitsForTheWindow()
    {
        window->hide();
        publish(newer);
        make().start();
        QTRY_VERIFY(stored("lastCheck").isValid());
        QVERIFY(!box("updateNotice"));
        window->showMinimized();
        m_time.advance(50ms);
        QVERIFY(!box("updateNotice"));
        window->showNormal();
        QTRY_VERIFY(box("updateNotice"));
    }

    void looksAgainWhileItRuns()
    {
        make({}, 0ms, 1h).start(); // no manifest yet
        m_time.advance(59min);
        QVERIFY(!box("updateNotice"));
        publish(newer);
        m_time.advance(59s);
        QVERIFY(!box("updateNotice"));
        m_time.advance(1s);
        QTRY_VERIFY(box("updateNotice"));
    }

    void keepsTheNoticeThatIsOpen()
    {
        publish(newer);
        make().checkNow();
        QTRY_VERIFY(box("updateNotice"));
        const QMessageBox *first = box("updateNotice");
        store({});
        notifier->checkNow();
        QTRY_VERIFY(stored("lastCheck").isValid());
        QCOMPARE(box("updateNotice"), first);
    }

    void theAddress()
    {
        qunsetenv("HIGHRAVEN_UPDATE_URL");
        QCOMPARE(UpdateNotifier::manifestUrl(),
                 QUrl("https://github.com/rrgmc/highraven/releases/latest/download/update.json"));
        qputenv("HIGHRAVEN_UPDATE_URL", "http://127.0.0.1:8000/update.json");
        QCOMPARE(UpdateNotifier::manifestUrl(), QUrl("http://127.0.0.1:8000/update.json"));
        qputenv("HIGHRAVEN_UPDATE_URL", folder->filePath("update.json").toUtf8());
        QCOMPARE(UpdateNotifier::manifestUrl(),
                 QUrl::fromLocalFile(folder->filePath("update.json")));
        qunsetenv("HIGHRAVEN_UPDATE_URL");
    }

    void notesAreReadAsText()
    {
        QCOMPARE(UpdateNotifier::plainNotes("### Fixed\r\n\r\n- **File > Settings…** has `ui` and "
                                            "[a page](https://example.com).\n- Two\n"),
                 QStringLiteral("Fixed\n\n• File > Settings… has ui and a page.\n• Two"));
        QCOMPARE(UpdateNotifier::plainNotes({}), QString());
    }

private:
    UpdateNotifier &make(shared::update_check::Platform platform = {},
                         std::chrono::milliseconds delay = 0ms,
                         std::chrono::milliseconds interval = 1h)
    {
        if (platform.os.isEmpty())
            platform = {.os = "windows", .arch = "x86_64"};
        notifier.reset();
        notifier = std::make_unique<UpdateNotifier>(
            UpdateNotifier::Options{.file = folder->filePath("ui/updates.json"),
                                    .isOn = [this] { return isOn; },
                                    .manifest = QUrl::fromLocalFile(folder->filePath("up.json")),
                                    .delay = delay,
                                    .interval = interval,
                                    .openUrl = [this](const QUrl &url) { opened << url; },
                                    .platform = platform},
            window.get());
        return *notifier;
    }

    void publish(const QString &version)
    {
        const QJsonObject json{
            {"schema", 1},
            {"version", version},
            {"notes", "### Added\n\n- A new pill.\n"},
            {"url", page},
            {"assets", QJsonObject{{"windows-x86_64", QJsonObject{{"url", setup}}}}}};
        write(folder->filePath("up.json"), json);
    }

    void store(const QJsonObject &json) { write(folder->filePath("ui/updates.json"), json); }

    QVariant stored(const char *key) const
    {
        QFile file(folder->filePath("ui/updates.json"));
        if (!file.open(QIODevice::ReadOnly))
            return {};
        const QJsonValue value =
            QJsonDocument::fromJson(file.readAll()).object().value(QLatin1String(key));
        return value.isUndefined() ? QVariant() : value.toVariant();
    }

    static void write(const QString &path, const QJsonObject &json)
    {
        QVERIFY(QDir().mkpath(QFileInfo(path).path()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(json).toJson());
    }

    // The one that shows. A closed one is deleted a little later.
    QMessageBox *box(const char *name) const
    {
        const auto all = window->findChildren<QMessageBox *>(QLatin1String(name));
        for (QMessageBox *one : all) {
            if (one->isVisible())
                return one;
        }
        return nullptr;
    }

    void press(const char *button)
    {
        auto *found = box("updateNotice")->findChild<QAbstractButton *>(QLatin1String(button));
        QVERIFY(found);
        found->click();
    }

    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<QWidget> window;
    std::unique_ptr<UpdateNotifier> notifier;
    QList<QUrl> opened;
    bool isOn = true;
    VirtualTime &m_time = VirtualTime::get();
};

QTEST_MAIN(UpdateNotifierTest)
#include "tst_updatenotifier.moc"
