#include "support/VirtualTime.h"
#include "support/Wait.h"
#include "ui/ReleaseNotesView.h"
#include "ui/UpdateNotifier.h"

#include <highraven/Version.h>

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QWidget>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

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
        const QDialog *notice = box("updateNotice");
        const QString text = notice->findChild<QLabel *>("updateText")->text();
        QVERIFY(text.contains(newer));
        QVERIFY(text.contains(ownVersion));
        // There is no changelog, so the notes of the manifest stand in for it.
        QVERIFY(notes("updateNotice").contains("A new pill."));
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
        QCOMPARE(answer()->icon(), QMessageBox::Information);
        QVERIFY(answer()->text().contains(ownVersion));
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
        QCOMPARE(answer()->icon(), QMessageBox::Warning);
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
        const QDialog *first = box("updateNotice");
        store({});
        notifier->checkNow();
        QTRY_VERIFY(stored("lastCheck").isValid());
        QCOMPARE(box("updateNotice"), first);
    }

    void theAddresses()
    {
        qunsetenv("HIGHRAVEN_CHANGELOG_URL");
        QCOMPARE(UpdateNotifier::changelogUrl(),
                 QUrl("https://raw.githubusercontent.com/rrgmc/highraven/HEAD/CHANGELOG.md"));
        qputenv("HIGHRAVEN_CHANGELOG_URL", folder->filePath("CHANGELOG.md").toUtf8());
        QCOMPARE(UpdateNotifier::changelogUrl(),
                 QUrl::fromLocalFile(folder->filePath("CHANGELOG.md")));
        qunsetenv("HIGHRAVEN_CHANGELOG_URL");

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

    // Every version since the running one, and not only the newest, whose notes are in the
    // manifest.
    void hasTheNotesOfTheVersionsBetween()
    {
        publish(newer);
        writeChangelog({newer, "998.0.0", ownVersion, "0.0.1"});
        make().checkNow();
        QTRY_VERIFY(box("updateNotice"));
        const QString text = notes("updateNotice");
        QVERIFY2(text.contains("Notes of " + newer), qPrintable(text));
        QVERIFY(text.contains("Notes of 998.0.0"));
        QVERIFY(!text.contains("Notes of " + ownVersion));
        QVERIFY(!text.contains("A new pill."));
        QVERIFY(!olderButton("updateNotice")->isVisible());
    }

    void withoutNotes()
    {
        write(folder->filePath("up.json"),
              {{"schema", 1}, {"version", newer}, {"notes", ""}, {"url", page}});
        make().checkNow();
        QTRY_VERIFY(box("updateNotice"));
        QVERIFY(!box("updateNotice")->findChild<ReleaseNotesView *>());
        press("updateDownload");
        QCOMPARE(opened, QList<QUrl>{QUrl(page)});
    }

    void theChangelog()
    {
        QStringList versions{ownVersion};
        for (int minor = 24; minor >= 0; --minor)
            versions << u"0.%1.0"_s.arg(minor);
        writeChangelog(versions);
        make().showChangelog();
        QTRY_VERIFY(!notes("changelogDialog").isEmpty());
        const QPointer<QDialog> dialog = box("changelogDialog");
        QVERIFY(!dialog->isModal());
        QCOMPARE(notes("changelogDialog").count("installed"), 1);
        QScrollBar *bar = dialog->findChild<QTextBrowser *>()->verticalScrollBar();
        QTRY_VERIFY(bar->maximum() > 0);
        QCOMPARE(bar->value(), 0); // starts with the newest
        QVERIFY(notes("changelogDialog").contains("Notes of 0.16.0"));
        QVERIFY(!notes("changelogDialog").contains("Notes of 0.15.0")); // the 11th
        const int place = bar->maximum();
        bar->setValue(place);
        olderButton("changelogDialog")->click();
        QVERIFY(bar->maximum() > place);
        QCOMPARE(bar->value(), place);
        QVERIFY(notes("changelogDialog").contains("Notes of 0.6.0"));
        QVERIFY(!notes("changelogDialog").contains("Notes of 0.5.0"));
        olderButton("changelogDialog")->click();
        QVERIFY(notes("changelogDialog").contains("Notes of 0.0.0"));
        QVERIFY(!olderButton("changelogDialog")->isVisible());

        notifier->showChangelog(); // the same window
        QCOMPARE(box("changelogDialog"), dialog.data());
        dialog->findChild<QPushButton *>("releasesPage")->click();
        QCOMPARE(opened, QList<QUrl>{QUrl("https://github.com/rrgmc/highraven/releases")});
        dialog->close();
        QTRY_VERIFY(!dialog);
    }

    void triesTheChangelogAgain()
    {
        make().showChangelog();
        QTRY_VERIFY(box("changelogDialog")->findChild<QPushButton *>("tryAgain"));
        writeChangelog({ownVersion});
        box("changelogDialog")->findChild<QPushButton *>("tryAgain")->click();
        QTRY_VERIFY(notes("changelogDialog").contains("Notes of " + ownVersion));
        QTRY_VERIFY(!box("changelogDialog")->findChild<QPushButton *>("tryAgain"));
    }

    void notesFromTheNetworkAreHarmless()
    {
        ReleaseNotesView view([this](const QUrl &url) { opened << url; });
        view.setReleases({{"1.0.0", QDate(2026, 1, 2),
                           "- <b>raw</b> **bold** [page](https://example.com)\n\n"
                           "![picture](file:///etc/hosts)"}});
        QVERIFY(view.text().contains("<b>raw</b> bold page"));
        auto *browser = view.findChild<QTextBrowser *>();
        QVERIFY(browser->loadResource(QTextDocument::ImageResource, QUrl("file:///etc/hosts"))
                    .isNull());
        emit browser->anchorClicked(QUrl("file:///etc/hosts"));
        QVERIFY(opened.isEmpty());
        emit browser->anchorClicked(QUrl("https://example.com"));
        QCOMPARE(opened, QList<QUrl>{QUrl("https://example.com")});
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
                                    .changelog = QUrl::fromLocalFile(changelogFile()),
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

    QString changelogFile() const { return folder->filePath("CHANGELOG.md"); }

    void writeChangelog(const QStringList &versions) const
    {
        QByteArray text = "# Changelog\n";
        for (const QString &version : versions)
            text += u"\n## [%1] - 2026-01-02\n\n- Notes of %1.\n"_s.arg(version).toUtf8();
        QFile file(changelogFile());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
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
    QDialog *box(const char *name) const
    {
        const auto all = window->findChildren<QDialog *>(QLatin1String(name));
        for (QDialog *one : all) {
            if (one->isVisible())
                return one;
        }
        return nullptr;
    }

    QMessageBox *answer() const { return qobject_cast<QMessageBox *>(box("updateAnswer")); }

    QString notes(const char *name) const
    {
        const QDialog *dialog = box(name);
        const auto *view = dialog ? dialog->findChild<ReleaseNotesView *>() : nullptr;
        return view ? view->text() : QString();
    }

    QPushButton *olderButton(const char *name) const
    {
        return box(name)->findChild<QPushButton *>("olderVersions");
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
