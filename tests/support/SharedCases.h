#pragma once

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

// The cases that every language runs, from the files of tests/cases (its README.md has the format).
//
//     void reads_data() { QVERIFY(addSharedCases("session.json", {"session"})); }
//     void reads() { COMPARE_WITH_CASE(resultOf(caseInput())); }
namespace highraven::testing
{

// A row for each case of the file, for a test's _data function. False, with the reason as the
// test's failure, when the file is not as it should be. `keys` are those of each input: every one
// has to be there, but for those in `optional`, and no other.
bool addSharedCases(const QString &file, const QStringList &keys, const QStringList &optional = {});
// The same for a file whose inputs have keys that depend on the value of one of them.
bool addSharedCases(const QString &file, const QString &selector,
                    const QHash<QString, QStringList> &keysByValue);

// Of the row that runs now.
QJsonObject caseInput();
QJsonValue caseExpected();

// Where the two differ first, such as "list[1].count: 2, expected 3", or nothing.
QString differenceFrom(const QJsonValue &expected, const QJsonValue &actual);

} // namespace highraven::testing

#define COMPARE_WITH_CASE(actual)                                                                  \
    do {                                                                                           \
        const QString difference = highraven::testing::differenceFrom(                             \
            highraven::testing::caseExpected(), QJsonValue(actual));                               \
        QVERIFY2(difference.isEmpty(), qPrintable(difference));                                    \
    } while (false)
