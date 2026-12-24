// Copied from src/platform/AccessibilityGuard_macos.cpp of Mirante Pages, the author's own, and
// adapted. Copyright (c) 2026 rrgmc, MIT license: licenses/mirante-pages.txt
//
// It replaces +[QMacAccessibilityElement elementWithId:] of Qt's plugin with a method that first
// checks what -initWithId:role: uses unchecked for a table's cell (qcocoaaccessibilityelement.mm,
// Qt 6.10.3): the cell's table, which can be null, and its row and column as places in arrays. Qt has
// only a Q_ASSERT there, which does nothing in a release.
#include "web/AccessibilityGuard.h"

#include <QAccessible>
#include <QtLogging>

#include <objc/runtime.h>

#include <cstdlib>
#include <cstring>
#include <type_traits>

namespace highraven
{

namespace
{

using ElementWithId = id (*)(id, SEL, QAccessible::Id);

ElementWithId qtElementWithId = nullptr; // Qt's own, once the guard is there

// In the order in which Qt looks at them, and no more than it does.
bool qtWouldCrash(QAccessible::Id which)
{
    QAccessibleInterface *element = QAccessible::accessibleInterface(which);
    if (!element || element->tableInterface())
        return false;
    QAccessibleTableCellInterface *cell = element->tableCellInterface();
    if (!cell)
        return false;
    QAccessibleInterface *table = cell->table();
    if (!table)
        return true;
    QAccessibleTableInterface *cells = table->tableInterface();
    if (!cells)
        return false;
    const int row = cell->rowIndex();
    const int column = cell->columnIndex();
    return row < 0 || column < 0 || row >= cells->rowCount() || column >= cells->columnCount();
}

id guardedElementWithId(id self, SEL command, QAccessible::Id which)
{
    // Qt and AppKit take a missing element as the end of the tree.
    if (which && qtWouldCrash(which))
        return nil;
    return qtElementWithId(self, command, which);
}

// Whether the method takes and gives what guardedElementWithId() does.
bool isAsExpected(Method method)
{
    if (method_getNumberOfArguments(method) != 3)
        return false;
    char *argument = method_copyArgumentType(method, 2);
    const bool takesId = argument && std::strcmp(argument, "I") == 0;
    std::free(argument);
    char *result = method_copyReturnType(method);
    const bool givesObject = result && std::strcmp(result, "@") == 0;
    std::free(result);
    return takesId && givesObject;
}

} // namespace

bool installAccessibilityGuard()
{
    static_assert(std::is_same_v<QAccessible::Id, unsigned int>);
    if (qtElementWithId)
        return true;
    Class elements = objc_getClass("QMacAccessibilityElement");
    if (!elements)
        return false;
    Method method = class_getClassMethod(elements, sel_registerName("elementWithId:"));
    if (!method || !isAsExpected(method)) {
        qWarning("web: Qt's QMacAccessibilityElement has changed: no accessibility guard");
        return false;
    }
    qtElementWithId = reinterpret_cast<ElementWithId>(method_getImplementation(method));
    method_setImplementation(method, reinterpret_cast<IMP>(&guardedElementWithId));
    return true;
}

} // namespace highraven
