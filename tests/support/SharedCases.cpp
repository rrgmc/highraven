#include "support/SharedCases.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QTest>

#include <algorithm>
#include <functional>

namespace highraven::testing
{

using namespace Qt::StringLiterals;

namespace
{

QString textOf(const QJsonValue &value)
{
    if (value.isUndefined())
        return u"nothing"_s;
    // Only an array or an object can be a document.
    const QByteArray text = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(text.sliced(1, text.size() - 2));
}

// What is wrong with the keys of `object`, or nothing.
QString wrongKeys(const QJsonObject &object, const QStringList &keys, const QStringList &optional)
{
    for (const QString &key : keys) {
        if (!object.contains(key))
            return u"\"%1\" is missing"_s.arg(key);
    }
    const QStringList found = object.keys();
    for (const QString &key : found) {
        if (!keys.contains(key) && !optional.contains(key))
            return u"\"%1\" is not known"_s.arg(key);
    }
    return {};
}

// What is wrong with an input, or nothing.
using Check = std::function<QString(const QJsonObject &input)>;

QString addRows(const QString &name, const Check &check)
{
    QFile file(QStringLiteral(HIGHRAVEN_SHARED_CASES "/") + name);
    if (!file.open(QIODevice::ReadOnly))
        return file.errorString();
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError)
        return u"at byte %1: %2"_s.arg(error.offset).arg(error.errorString());
    if (const QString wrong = wrongKeys(document.object(), {u"cases"_s}, {u"about"_s});
        !wrong.isEmpty())
        return wrong;
    const QJsonArray cases = document.object().value("cases"_L1).toArray();
    if (cases.isEmpty())
        return u"it has no case"_s;

    QTest::addColumn<QJsonObject>("input");
    QTest::addColumn<QJsonValue>("expected");
    QSet<QString> names;
    for (const auto &value : cases) {
        const QJsonObject one = value.toObject();
        const QString called = one.value("name"_L1).toString();
        const auto wrong = [&called](const QString &what) {
            return u"the case \"%1\": %2"_s.arg(called, what);
        };
        if (const QString keys = wrongKeys(one, {u"name"_s, u"input"_s, u"expected"_s}, {u"why"_s});
            !keys.isEmpty())
            return wrong(keys);
        if (called.isEmpty() || names.contains(called))
            return wrong(u"it needs a name of its own"_s);
        names.insert(called);
        const QJsonObject input = one.value("input"_L1).toObject();
        if (const QString what = check(input); !what.isEmpty())
            return wrong(u"input: "_s + what);
        QTest::newRow(qUtf8Printable(called)) << input << one.value("expected"_L1);
    }
    return {};
}

bool add(const QString &name, const Check &check)
{
    const QString wrong = addRows(name, check);
    return QTest::qVerify(wrong.isEmpty(), "addSharedCases()",
                          qUtf8Printable(u"tests/cases/%1: %2"_s.arg(name, wrong)), __FILE__,
                          __LINE__);
}

} // namespace

bool addSharedCases(const QString &file, const QStringList &keys, const QStringList &optional)
{
    return add(file, [&](const QJsonObject &input) { return wrongKeys(input, keys, optional); });
}

bool addSharedCases(const QString &file, const QString &selector,
                    const QHash<QString, QStringList> &keysByValue)
{
    return add(file, [&](const QJsonObject &input) {
        const QString value = input.value(selector).toString();
        if (!keysByValue.contains(value))
            return u"no \"%1\" is called \"%2\""_s.arg(selector, value);
        return wrongKeys(input, keysByValue.value(value) + QStringList{selector}, {});
    });
}

QJsonObject caseInput()
{
    QFETCH(QJsonObject, input);
    return input;
}

QJsonValue caseExpected()
{
    QFETCH(QJsonValue, expected);
    return expected;
}

QString differenceFrom(const QJsonValue &expected, const QJsonValue &actual)
{
    if (expected == actual)
        return {};
    const auto inside = [](const QString &place, const QString &difference) {
        const bool isDeeper = difference.startsWith(u'[');
        const bool isHere = difference.startsWith(u':');
        return place + (isDeeper || isHere ? QString() : u"."_s) + difference;
    };
    if (expected.isObject() && actual.isObject()) {
        const QJsonObject wanted = expected.toObject();
        const QJsonObject found = actual.toObject();
        QStringList keys = wanted.keys() + found.keys();
        keys.sort();
        for (const QString &key : std::as_const(keys)) {
            const QString difference = differenceFrom(wanted.value(key), found.value(key));
            if (!difference.isEmpty())
                return inside(key, difference);
        }
    }
    if (expected.isArray() && actual.isArray()) {
        const QJsonArray wanted = expected.toArray();
        const QJsonArray found = actual.toArray();
        for (qsizetype i = 0; i < std::max(wanted.size(), found.size()); ++i) {
            const QString difference = differenceFrom(wanted.at(i), found.at(i));
            if (!difference.isEmpty())
                return inside(u"[%1]"_s.arg(i), difference);
        }
    }
    return u": %1, expected %2"_s.arg(textOf(actual), textOf(expected));
}

} // namespace highraven::testing
