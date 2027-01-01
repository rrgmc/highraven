// Names that look like HTML, in the widgets that would take them for it.
#include "mirante/dashboard/Dashboard.h"
#include "mirante/dashboard/DashboardStore.h"
#include "mirante/dashboard/DashboardTabBar.h"
#include "mirante/look/MessageView.h"
#include "platform/core/PrivateFiles.h"
#include "support/ShownText.h"
#include "support/Wait.h"
#include "ui/dashboard/DashboardsDialog.h"
#include "ui/dashboard/SessionDashboardRules.h"
#include "ui/rows/PartsWidget.h"

#include <QHelpEvent>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QToolTip>

using namespace highraven;
using namespace highraven::testing;

namespace
{

const QString kName = QStringLiteral("<img src=\"//server.invalid/x\">");

} // namespace

class PlainNamesTest : public QObject
{
    Q_OBJECT

private slots:
    void messageView();
    void part();
    void dashboardTab();
    void questionToDelete();
};

void PlainNamesTest::messageView()
{
    const mirante::MessageView view(QIcon(), kName, kName);
    const auto labels = view.findChildren<QLabel *>();
    QCOMPARE(labels.size(), 2);
    for (const QLabel *label : labels) {
        QCOMPARE(label->text(), kName);
        QCOMPARE(label->textFormat(), Qt::PlainText);
    }
}

void PlainNamesTest::part()
{
    PartsWidget widget;
    widget.setArrange([](int width, const RowStyle &) {
        RowPart part;
        part.rect = QRect(0, 0, width, 20);
        part.toolTip = kName;
        RowDrawing drawing;
        drawing.height = 20;
        drawing.parts.push_back(part);
        return drawing;
    });
    widget.resize(200, 20);
    widget.show();
    const QPoint at = widget.rect().center();
    QHelpEvent help(QEvent::ToolTip, at, widget.mapToGlobal(at));
    QCoreApplication::sendEvent(&widget, &help);
    QVERIFY(QToolTip::isVisible());
    QCOMPARE(shownBy(QToolTip::text()), kName);
    QToolTip::hideText();
}

void PlainNamesTest::dashboardTab()
{
    mirante::DashboardTabBar bar;
    mirante::Dashboard dashboard;
    dashboard.id = QStringLiteral("a");
    dashboard.name = kName;
    const int index = bar.insertDashboard(0, dashboard);
    QCOMPARE(shownBy(bar.tabToolTip(index)), kName);
}

void PlainNamesTest::questionToDelete()
{
    const QTemporaryDir folder;
    mirante::DashboardStore store(folder.path(), sessionDashboardRules(), ensurePrivateFolder);
    store.load();
    mirante::Dashboard dashboard;
    dashboard.name = kName;
    store.add(dashboard);
    DashboardsDialog dialog(store, nullptr, [](const QString &) { return true; });
    bool isAsked = false;
    onDialogShown(QStringLiteral("confirmDelete"), [&](QWidget *widget) {
        auto *box = qobject_cast<QMessageBox *>(widget);
        QVERIFY(box);
        isAsked = box->text().contains(kName) && box->textFormat() == Qt::PlainText;
        box->reject();
    });
    dialog.findChild<QPushButton *>(QStringLiteral("deleteButton"))->click();
    QVERIFY(isAsked);
}

QTEST_MAIN(PlainNamesTest)
#include "tst_plainnames.moc"
