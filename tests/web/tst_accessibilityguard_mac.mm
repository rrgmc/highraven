// Copied from tests/platform/tst_accessibility_guard_macos.cpp of Mirante Pages, the author's own,
// and adapted. Copyright (c) 2026 rrgmc, MIT license: licenses/mirante-pages.txt
//
// Tests that on macOS the accessibility guard stops Qt's Cocoa plugin from
// crashing on a table cell without its table, as Qt WebEngine can give, or
// outside it, and leaves other elements to Qt. The tests run under the
// offscreen platform, so they load the Cocoa plugin's library themselves for
// its classes.
#include "web/AccessibilityGuard.h"

#include <QAccessible>
#include <QLibrary>
#include <QLibraryInfo>
#include <QScopeGuard>
#include <QTest>

#include <objc/message.h>
#include <objc/runtime.h>

using namespace highraven;

namespace
{

// A plain interface, such as a button's.
class FakeInterface : public QAccessibleInterface
{
public:
    explicit FakeInterface(QAccessible::Role role) : m_role(role) {}

    bool isValid() const override { return true; }
    QObject *object() const override { return nullptr; }
    QAccessibleInterface *childAt(int, int) const override { return nullptr; }
    QAccessibleInterface *parent() const override { return nullptr; }
    QAccessibleInterface *child(int) const override { return nullptr; }
    int childCount() const override { return 0; }
    int indexOfChild(const QAccessibleInterface *) const override { return -1; }
    QString text(QAccessible::Text) const override { return QString(); }
    void setText(QAccessible::Text, const QString &) override {}
    QRect rect() const override { return QRect(); }
    QAccessible::Role role() const override { return m_role; }
    QAccessible::State state() const override { return QAccessible::State(); }

private:
    QAccessible::Role m_role;
};

// A table of one row and one column. Only its counts matter here.
class FakeTable : public FakeInterface, public QAccessibleTableInterface
{
public:
    FakeTable() : FakeInterface(QAccessible::Table) {}

    void *interface_cast(QAccessible::InterfaceType type) override
    {
        if (type == QAccessible::TableInterface)
            return static_cast<QAccessibleTableInterface *>(this);
        return nullptr;
    }

    QAccessibleInterface *caption() const override { return nullptr; }
    QAccessibleInterface *summary() const override { return nullptr; }
    QAccessibleInterface *cellAt(int, int) const override { return nullptr; }
    int selectedCellCount() const override { return 0; }
    QList<QAccessibleInterface *> selectedCells() const override { return {}; }
    QString columnDescription(int) const override { return QString(); }
    QString rowDescription(int) const override { return QString(); }
    int selectedColumnCount() const override { return 0; }
    int selectedRowCount() const override { return 0; }
    int columnCount() const override { return 1; }
    int rowCount() const override { return 1; }
    QList<int> selectedColumns() const override { return {}; }
    QList<int> selectedRows() const override { return {}; }
    bool isColumnSelected(int) const override { return false; }
    bool isRowSelected(int) const override { return false; }
    bool selectRow(int) override { return false; }
    bool selectColumn(int) override { return false; }
    bool unselectRow(int) override { return false; }
    bool unselectColumn(int) override { return false; }
    void modelChange(QAccessibleTableModelChangeEvent *) override {}
};

// A table cell at the given position of the given table, which may be null,
// as Qt WebEngine's table() is while the page removes the table.
class FakeCell : public FakeInterface, public QAccessibleTableCellInterface
{
public:
    FakeCell(QAccessibleInterface *table, int row, int column)
        : FakeInterface(QAccessible::Cell), m_table(table), m_row(row), m_column(column)
    {
    }

    void *interface_cast(QAccessible::InterfaceType type) override
    {
        if (type == QAccessible::TableCellInterface)
            return static_cast<QAccessibleTableCellInterface *>(this);
        return nullptr;
    }

    bool isSelected() const override { return false; }
    QList<QAccessibleInterface *> columnHeaderCells() const override { return {}; }
    QList<QAccessibleInterface *> rowHeaderCells() const override { return {}; }
    int columnIndex() const override { return m_column; }
    int rowIndex() const override { return m_row; }
    int columnExtent() const override { return 1; }
    int rowExtent() const override { return 1; }
    QAccessibleInterface *table() const override { return m_table; }

private:
    QAccessibleInterface *m_table;
    int m_row;
    int m_column;
};

Class elementClass()
{
    return objc_getClass("QMacAccessibilityElement");
}

// +[QMacAccessibilityElement elementWithId:], as AppKit's questions reach it.
id elementWithId(QAccessible::Id axid)
{
    using Send = id (*)(Class, SEL, QAccessible::Id);
    return reinterpret_cast<Send>(objc_msgSend)(elementClass(), sel_registerName("elementWithId:"),
                                                axid);
}

} // namespace

class AccessibilityGuardTest : public QObject
{
    Q_OBJECT

private slots:
    // Under the offscreen platform the Cocoa plugin is not loaded, so there
    // is nothing to guard until the test loads it.
    void initTestCase()
    {
        QVERIFY(!elementClass());
        QVERIFY(!installAccessibilityGuard());

        const QString path = QLibraryInfo::path(QLibraryInfo::PluginsPath) +
                             QStringLiteral("/platforms/libqcocoa.dylib");
        QLibrary plugin(path);
        QVERIFY2(plugin.load(), qPrintable(plugin.errorString()));
        QVERIFY(elementClass());
        QVERIFY(installAccessibilityGuard());
        QVERIFY(installAccessibilityGuard());
    }

    // Without the guard, Qt reads through the null table and the test
    // crashes.
    void givesNoElementForACellWithoutItsTable()
    {
        const QAccessible::Id axid =
            QAccessible::registerAccessibleInterface(new FakeCell(nullptr, 0, 0));
        const auto cleanup = qScopeGuard([axid] { QAccessible::deleteAccessibleInterface(axid); });
        QVERIFY(elementWithId(axid) == nil);
    }

    // Without the guard, Qt indexes its arrays outside their bounds: a row of
    // -1 or 1 throws NSRangeException, and a column of 1 adds a cell to the
    // row.
    void givesNoElementForACellOutsideItsTable_data()
    {
        QTest::addColumn<int>("row");
        QTest::addColumn<int>("column");
        QTest::newRow("collapsed") << -1 << -1;
        QTest::newRow("row after the last") << 1 << 0;
        QTest::newRow("column after the last") << 0 << 1;
    }

    void givesNoElementForACellOutsideItsTable()
    {
        QFETCH(int, row);
        QFETCH(int, column);
        auto *table = new FakeTable;
        const QAccessible::Id tableId = QAccessible::registerAccessibleInterface(table);
        const auto cleanupTable =
            qScopeGuard([tableId] { QAccessible::deleteAccessibleInterface(tableId); });
        const QAccessible::Id axid =
            QAccessible::registerAccessibleInterface(new FakeCell(table, row, column));
        const auto cleanupCell =
            qScopeGuard([axid] { QAccessible::deleteAccessibleInterface(axid); });
        QVERIFY(elementWithId(axid) == nil);
    }

    void leavesOtherElementsToQt()
    {
        const QAccessible::Id axid =
            QAccessible::registerAccessibleInterface(new FakeInterface(QAccessible::Button));
        const auto cleanup = qScopeGuard([axid] { QAccessible::deleteAccessibleInterface(axid); });
        const id element = elementWithId(axid);
        QVERIFY(element != nil);
        QVERIFY(elementWithId(axid) == element);
    }
};

QTEST_MAIN(AccessibilityGuardTest)
#include "tst_accessibilityguard_mac.moc"
