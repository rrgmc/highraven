#pragma once

// A long test program that ctest runs in parts, side by side (PARTS of highraven_add_test): each
// has HIGHRAVEN_TEST_PART, such as "2/3", and runs every third function. Without it, all run.
#include <QByteArray>
#include <QList>
#include <QMetaMethod>
#include <QStringList>
#include <QTest>

namespace highraven::testing
{

// `arguments` with the functions of this process's part.
inline QStringList withPart(const QMetaObject &test, QStringList arguments)
{
    const QList<QByteArray> part = qgetenv("HIGHRAVEN_TEST_PART").split('/');
    if (part.size() != 2)
        return arguments;
    const int number = part[0].toInt();
    const int parts = part[1].toInt();
    if (number < 1 || parts < number)
        qFatal("no such part of a test: %s", qgetenv("HIGHRAVEN_TEST_PART").constData());
    static const QList<QByteArray> kNone{"initTestCase", "cleanupTestCase", "init", "cleanup"};
    int index = 0;
    for (int at = test.methodOffset(); at < test.methodCount(); ++at) {
        const QMetaMethod method = test.method(at);
        // As Qt Test itself chooses them.
        if (method.methodType() != QMetaMethod::Slot || method.access() != QMetaMethod::Private ||
            method.parameterCount() > 0 || method.returnMetaType() != QMetaType::fromType<void>() ||
            method.name().endsWith("_data") || kNone.contains(method.name()))
            continue;
        if (index++ % parts == number - 1)
            arguments.append(QString::fromLatin1(method.name()));
    }
    return arguments;
}

} // namespace highraven::testing
