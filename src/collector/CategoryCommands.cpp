#include "collector/CategoryCommands.h"

#include "collector/OwnerConnection.h"
#include "platform/core/Console.h"
#include "protocol/Category.h"

#include <QJsonArray>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

const char *const kCategoryUsage =
    "categories [add <name> [<#rrggbb>]|rename <name> <new name>|colour <name> <#rrggbb>|"
    "move <name> <place>|remove <name>]";

namespace
{

int failed(const QString &why)
{
    printErrorLine(why);
    return 1;
}

// 0 when the collector did what was asked, and otherwise says why not.
int resultOf(const OwnerConnection &collector, const PinnedAnswer &answer)
{
    if (answer.status == 0)
        return failed(u"the collector does not answer: %1"_s.arg(collector.error()));
    if (answer.status >= 300) {
        return failed(answer.json()
                          .value_or(QJsonObject())
                          .value("message"_L1)
                          .toString(u"the collector refused it"_s));
    }
    return 0;
}

void print(const QList<Category> &categories)
{
    if (categories.isEmpty())
        printLine(u"there is no category"_s);
    for (qsizetype i = 0; i < categories.size(); ++i) {
        printLine(
            u"%1  %2  %3"_s.arg(i + 1, 3).arg(categories.at(i).colour, categories.at(i).name));
    }
}

} // namespace

bool isCategoryCommand(const QStringList &arguments)
{
    if (arguments.value(0) != "categories"_L1)
        return false;
    const qsizetype count = arguments.size();
    const QString what = arguments.value(1);
    if (count == 1)
        return true;
    if (what == "add"_L1)
        return count == 3 || count == 4;
    if (what == "remove"_L1)
        return count == 3;
    return count == 4 && (what == "rename"_L1 || what == "colour"_L1 || what == "move"_L1);
}

int runCategoryCommand(const AppPaths &paths, const QStringList &arguments)
{
    OwnerConnection collector(paths);
    const auto list = [&collector](QList<Category> &categories) {
        const PinnedAnswer answer = collector.ask("GET", "/categories");
        const int code = resultOf(collector, answer);
        if (code == 0)
            categories = Categories::fromJson(answer.json().value_or(QJsonObject())).categories;
        return code;
    };
    QList<Category> categories;
    if (const int code = list(categories))
        return code;
    const QString what = arguments.value(1);
    if (what.isEmpty()) {
        print(categories);
        return 0;
    }

    const QString name = arguments.value(2);
    const QString value = arguments.value(3);
    PinnedAnswer answer;
    if (what == "add"_L1) {
        answer = collector.ask("POST", "/categories", {{"name"_L1, name}, {"colour"_L1, value}});
    } else {
        // Their names are unique whatever their case.
        const auto found = std::ranges::find_if(categories, [&name](const Category &category) {
            return category.name.compare(name, Qt::CaseInsensitive) == 0;
        });
        if (found == categories.end())
            return failed(u"no category is called \"%1\""_s.arg(name));
        const QByteArray path = "/categories/" + QByteArray::number(found->id);
        if (what == "remove"_L1) {
            answer = collector.ask("DELETE", path);
        } else if (what == "rename"_L1) {
            answer = collector.ask("PATCH", path, {{"name"_L1, value}});
        } else if (what == "colour"_L1) {
            answer = collector.ask("PATCH", path, {{"colour"_L1, value}});
        } else {
            bool isNumber = false;
            const qsizetype place = value.toInt(&isNumber);
            if (!isNumber || place < 1 || place > categories.size())
                return failed(u"the place is a number from 1 to %1"_s.arg(categories.size()));
            categories.move(found - categories.begin(), place - 1);
            QJsonArray ids;
            for (const Category &category : std::as_const(categories))
                ids.append(category.id);
            answer = collector.ask("PUT", "/categories/order", {{"ids"_L1, ids}});
        }
    }
    if (const int code = resultOf(collector, answer))
        return code;
    if (const int code = list(categories))
        return code;
    print(categories);
    return 0;
}

} // namespace highraven
