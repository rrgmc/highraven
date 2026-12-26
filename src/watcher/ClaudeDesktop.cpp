#include "watcher/ClaudeDesktop.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr auto kLink = "claude://claude.ai/epitaxy/"_L1;
constexpr double kLatest = 1e15; // far beyond any time in milliseconds

QStringList foldersIn(const QString &folder, const QStringList &names = {})
{
    QStringList folders = QDir(folder).entryList(
        names, QDir::Dirs | QDir::NoDotAndDotDot | QDir::CaseSensitive, QDir::NoSort);
    for (QString &name : folders)
        name.prepend(folder + u'/');
    return folders;
}

} // namespace

QString claudeAppLink(const QString &appSession)
{
    static const QRegularExpression known(
        QRegularExpression::anchoredPattern(u"local_[A-Za-z0-9-]+"_s));
    return known.match(appSession).hasMatch() ? kLink + appSession : QString();
}

QStringList claudeAppFiles(const QStringList &places, const QString &link)
{
    const QString id = link.startsWith(kLink) ? link.sliced(kLink.size()) : QString();
    if (claudeAppLink(id).isEmpty())
        return {};
    QStringList files;
    for (const QString &place : places) {
        // Another copy of the app can have a data folder of its own beside the usual one.
        for (const QString &data : foldersIn(place, {u"Claude"_s, u"Claude-*"_s})) {
            for (const QString &outer : foldersIn(data + u"/claude-code-sessions"_s)) {
                for (const QString &inner : foldersIn(outer)) {
                    const QString file = inner + u'/' + id + u".json"_s;
                    if (QFileInfo(file).isFile())
                        files.append(file);
                }
            }
        }
    }
    return files;
}

std::optional<Agent::Selection> claudeSelectionIn(const QByteArray &text)
{
    const QJsonDocument json = QJsonDocument::fromJson(text);
    if (!json.isObject())
        return std::nullopt;
    Agent::Selection selection;
    selection.session = json["cliSessionId"_L1].toString();
    const double at = json["lastFocusedAt"_L1].toDouble();
    if (at > 0 && at < kLatest)
        selection.at = Time(std::chrono::milliseconds(qint64(at)));
    return selection;
}

} // namespace highraven
