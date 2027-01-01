// The import of a dashboard. What it does with the layouts of the session lists is in
// tst_listlayouts.
#include "FakePanels.h"
#include "mirante/dashboard/DashboardStore.h"
#include "platform/core/PrivateFiles.h"
#include "ui/dashboard/DashboardFiles.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

class DashboardFilesTest : public QObject
{
    Q_OBJECT

private slots:
    // It goes by the rules of the store. High Raven may have nothing to convert, so with others.
    void importConverts()
    {
        const QTemporaryDir folder;
        QFile file(folder.filePath("old.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{\"version\":1,\"name\":\"N\",\"filter\":{\"was\":1},"
                   "\"layout\":{\"type\":\"split\",\"children\":["
                   "{\"type\":\"cell\",\"panel\":{\"id\":\"a\",\"type\":\"alpha\","
                   "\"settings\":{\"was\":2}}},"
                   "{\"type\":\"cell\",\"panel\":{\"id\":\"b\",\"type\":\"alpha\","
                   "\"settings\":{\"follows\":\"a\"}}}]}}");
        file.close();
        mirante::DashboardStore store(folder.filePath("dashboards"), fakeRules(),
                                      ensurePrivateFolder);
        QString error;
        const QString id = dashboardfiles::read(store, nullptr, file.fileName(), &error);
        QVERIFY2(!id.isEmpty(), qPrintable(error));
        const mirante::Dashboard *found = store.find(id);
        QVERIFY(found);
        QCOMPARE(found->filter, (QJsonObject{{"is", 1}}));
        const mirante::Panel &first = *found->layout.children[0].panel;
        const mirante::Panel &second = *found->layout.children[1].panel;
        QCOMPARE(first.settings, (QJsonObject{{"is", 2}}));
        QVERIFY(first.id != QStringLiteral("a"));
        QCOMPARE(second.settings, (QJsonObject{{"follows", first.id}}));
    }
};

QTEST_GUILESS_MAIN(DashboardFilesTest)
#include "tst_dashboardfiles.moc"
