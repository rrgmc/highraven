// Our mod in a config folder, always a scratch one: never in a real config folder.
#include "watcher/ClaudeMod.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;
using State = AgentHooks::State;

class ClaudeModTest : public QObject
{
    Q_OBJECT

private slots:
    void init() { m_folder = std::make_unique<QTemporaryDir>(); }

    void comesAndGoes();
    void isPutRight();
    void leavesAnothersAlone();
    void leavesOtherFiles();
    void writesTheCommands();

private:
    QString at(const QString &name) const { return m_folder->filePath(name); }
    static QByteArray read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    static void write(const QString &path, const QByteArray &text)
    {
        QVERIFY(QDir().mkpath(QFileInfo(path).path()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(text), text.size());
    }

    const AgentHooks::Setup m_setup{.hook = u"/opt/high raven/highraven-hook"_s,
                                    .dataOption = {},
                                    .collector = u"/opt/high raven/highraven-collector"_s};
    std::unique_ptr<QTemporaryDir> m_folder;
};

void ClaudeModTest::comesAndGoes()
{
    QCOMPARE(claudeModState(m_folder->path(), m_setup), State::Absent);
    QVERIFY(!uninstallClaudeMod(m_folder->path(), m_setup).changed);

    const FileChange first = installClaudeMod(m_folder->path(), m_setup);
    QVERIFY2(first.changed && first.error.isEmpty(), qPrintable(first.error));
    QCOMPARE(claudeModState(m_folder->path(), m_setup), State::Installed);
    QVERIFY(!installClaudeMod(m_folder->path(), m_setup).changed);
    for (const ClaudeModFile &file : claudeModFiles(m_folder->path(), m_setup)) {
        QCOMPARE(read(file.path), file.text);
        static const QRegularExpression mark(u"%[A-Z]+%"_s);
        QVERIFY(!QString::fromUtf8(file.text).contains(mark));
        if (file.path.endsWith("register.ts"_L1)) {
            QVERIFY(file.text.contains(kModProgress.toUtf8()));
            QVERIFY(file.text.contains(kModSummary.toUtf8()));
            QVERIFY(file.text.contains(kModState.toUtf8()));
            QVERIFY(file.text.contains(kModDetails.toUtf8()));
        }
        if (file.path.endsWith(".json"_L1))
            QVERIFY(QJsonDocument::fromJson(file.text).isObject());
    }

    const FileChange last = uninstallClaudeMod(m_folder->path(), m_setup);
    QVERIFY2(last.changed && last.error.isEmpty(), qPrintable(last.error));
    QCOMPARE(claudeModState(m_folder->path(), m_setup), State::Absent);
    QVERIFY(!QFileInfo::exists(at(u"skills/highraven"_s)));
}

void ClaudeModTest::isPutRight()
{
    QVERIFY(installClaudeMod(m_folder->path(), {.hook = u"/old/highraven-hook"_s, .dataOption = {}})
                .changed);
    QCOMPARE(claudeModState(m_folder->path(), m_setup), State::Outdated);
    QVERIFY(installClaudeMod(m_folder->path(), m_setup).changed);
    QCOMPARE(claudeModState(m_folder->path(), m_setup), State::Installed);
    QVERIFY(QFile::remove(at(u"skills/highraven/hooks/hooks.json"_s)));
    QCOMPARE(claudeModState(m_folder->path(), m_setup), State::Outdated);
}

void ClaudeModTest::leavesAnothersAlone()
{
    const QString manifest = at(u"skills/highraven/.claude-plugin/plugin.json"_s);
    const QByteArray theirs = R"({"name": "highraven"})";
    write(manifest, theirs);
    QCOMPARE(claudeModState(m_folder->path(), m_setup), State::Unreadable);
    const FileChange change = installClaudeMod(m_folder->path(), m_setup);
    QVERIFY(!change.changed && change.error.contains("someone else"_L1));
    QVERIFY(!uninstallClaudeMod(m_folder->path(), m_setup).changed);
    QCOMPARE(read(manifest), theirs);
    QVERIFY(!QFileInfo::exists(at(u"skills/highraven/hooks"_s)));
}

void ClaudeModTest::leavesOtherFiles()
{
    QVERIFY(installClaudeMod(m_folder->path(), m_setup).changed);
    const QString notes = at(u"skills/highraven/hooks/notes.txt"_s);
    write(notes, "mine");
    QVERIFY(uninstallClaudeMod(m_folder->path(), m_setup).error.isEmpty());
    QCOMPARE(read(notes), QByteArray("mine"));
    QCOMPARE(claudeModState(m_folder->path(), m_setup), State::Absent);
}

// Whatever the paths have in them.
void ClaudeModTest::writesTheCommands()
{
    const QString data = u"/it's \"mine\" \\ %STATE% %COMMANDS%"_s;
    const QByteArray module = claudeModFiles(m_folder->path(), {.hook = m_setup.hook,
                                                                .dataOption = {u"--data"_s, data},
                                                                .collector = m_setup.collector})
                                  .first()
                                  .text;
    const auto words = [&module](const QByteArray &name) {
        const QByteArray start = "const " + name + " = ";
        const qsizetype begin = module.indexOf(start) + start.size();
        return QJsonDocument::fromJson(module.sliced(begin, module.indexOf('\n', begin) - begin))
            .array()
            .toVariantList();
    };
    QCOMPARE(words("HOOK"), (QVariantList{QDir::toNativeSeparators(m_setup.hook), u"--agent"_s,
                                          u"claude"_s, u"--live-only"_s, u"--data"_s, data}));
    QCOMPARE(words("OPEN"), (QVariantList{QDir::toNativeSeparators(m_setup.collector), u"--data"_s,
                                          data, u"open"_s, u"--agent"_s, u"claude"_s}));
}

QTEST_GUILESS_MAIN(ClaudeModTest)
#include "tst_claudemod.moc"
