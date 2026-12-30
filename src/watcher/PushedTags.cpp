#include "watcher/PushedTags.h"

#include "protocol/TagLink.h"
#include "watcher/OutsideFiles.h"
#include "watcher/Projects.h"
#include "watcher/ShellCommand.h"
#include "watcher/ToolCall.h"
#include "watcher/ToolPaths.h"

#include <QDir>
#include <QRegularExpression>
#include <QUrl>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMaxTags = 5;
constexpr qsizetype kMaxBranches = 5;

// What can stand before the command itself: a shell's own words and variables for it.
bool isPrefix(const QString &word)
{
    static const QStringList words{u"do"_s,    u"then"_s, u"else"_s, u"time"_s, u"env"_s,
                                   u"nohup"_s, u"{"_s,    u"("_s,    u"!"_s,    u"&"_s};
    return words.contains(word) || (word.contains(u'=') && !word.startsWith(u'-'));
}

bool isChangeOfFolder(const QString &name)
{
    return name == u"cd" || name == u"pushd" || name == u"set-location" || name == u"sl" ||
           name == u"chdir";
}

// git push's options that take the next word as their value.
bool takesValue(const QString &option)
{
    static const QStringList options{u"-o"_s, u"--push-option"_s, u"--repo"_s, u"--exec"_s,
                                     u"--receive-pack"_s};
    return options.contains(option);
}

bool isRemoteAddress(const QString &remote)
{
    return remote.contains("://"_L1) || remote.contains(u'@') ||
           (remote.contains(u':') && !remote.contains(u'/'));
}

// The tag's name in a refspec, or nothing for a branch, a deletion or anything else.
QString tagOfRefspec(const QString &refspec)
{
    QString spec = refspec.startsWith(u'+') ? refspec.sliced(1) : refspec;
    if (const qsizetype colon = spec.indexOf(u':'); colon >= 0) {
        if (colon == 0)
            return {}; // :refs/tags/v1 deletes it
        spec = spec.sliced(colon + 1);
    }
    if (spec.startsWith("refs/tags/"_L1))
        return spec.sliced(10);
    if (spec.startsWith("refs/"_L1))
        return {};
    return looksLikeVersion(spec) ? spec : QString();
}

// The branch's name in a refspec, or nothing for a tag, a deletion, HEAD or anything else.
QString branchOfRefspec(const QString &refspec)
{
    QString spec = refspec.startsWith(u'+') ? refspec.sliced(1) : refspec;
    if (const qsizetype colon = spec.indexOf(u':'); colon >= 0) {
        if (colon == 0)
            return {};
        spec = spec.sliced(colon + 1);
    }
    if (spec.startsWith("refs/heads/"_L1))
        return spec.sliced(11);
    return spec.startsWith("refs/"_L1) || spec == u"HEAD" || looksLikeVersion(spec) ? QString()
                                                                                    : spec;
}

// What git push wrote: the address it pushed to, the tags that were new there, and the branches.
// More than one push can have written it.
struct PushOutput {
    QString repo; // the first one's
    struct Tag {
        QString name;
        QString repo; // empty when its push did not say
    };
    struct Branch {
        QString name;
        QString sha;  // empty for a new branch
        QString repo; // as for a tag
    };
    QList<Tag> tags;
    QList<Branch> branches;
    bool hasSeveralRepos = false;
    bool hasFailed = false; // one of the pushes, or a part of it
};

PushOutput readPushOutput(const QStringList &texts)
{
    static const QRegularExpression to(u"^To\\s+(\\S+)\\s*$"_s);
    static const QRegularExpression newTag(
        u"^\\s*[*+]?\\s*\\[new tag\\]\\s+(\\S+)\\s+->\\s+(\\S+)"_s);
    // "   1a2b3c4..5d6e7f8  HEAD -> main", " + 1a2b3c4...5d6e7f8 main -> main (forced update)" and
    // " * [new branch]      cart -> cart".
    static const QRegularExpression branch(
        u"^[*+]?\\s*(?:[0-9a-f]{4,64}\\.{2,3}([0-9a-f]{4,64})|\\[new branch\\])\\s+\\S+\\s+->\\s+(\\S+)(?:\\s|$)"_s);
    PushOutput output;
    for (const QString &text : texts) {
        QString repo;
        bool isFetch = false; // git fetch and git pull write the same lines, below "From"
        for (const QStringView line : QStringView(text).split(u'\n')) {
            const QString plain = line.trimmed().toString();
            if (const auto match = to.match(plain); match.hasMatch()) {
                repo = repositoryFromRemote(match.captured(1));
                isFetch = false;
                if (output.repo.isEmpty())
                    output.repo = repo;
                else if (output.repo != repo)
                    output.hasSeveralRepos = true;
            } else if (plain.startsWith("From "_L1)) {
                isFetch = true;
            } else if (plain.startsWith("! ["_L1) || plain.startsWith("error: failed to push"_L1)) {
                output.hasFailed = true;
            } else if (const auto tag = newTag.match(plain); tag.hasMatch()) {
                output.tags.append({tag.captured(2), repo});
            } else if (const auto pushed = branch.match(plain); pushed.hasMatch() && !isFetch) {
                QString name = pushed.captured(2);
                if (name.startsWith("refs/heads/"_L1))
                    name = name.sliced(11);
                // Where the head of the output was cut off, a fetch still shows by its names.
                if (!name.startsWith("origin/"_L1))
                    output.branches.append({name, pushed.captured(1), repo});
            }
        }
    }
    return output;
}

void add(QList<TagPush> &pushes, const TagPush &push)
{
    if (push.folder.isEmpty() && push.repo.isEmpty())
        return; // nobody knows where it went
    if (isTagName(push.name) && !pushes.contains(push) && pushes.size() < kMaxTags)
        pushes.append(push);
}

// Once for each branch, at the newest of its commits.
void add(QList<PushedBranch> &pushes, const PushedBranch &push)
{
    if ((push.folder.isEmpty() && push.repo.isEmpty()) || !isTagName(push.name))
        return;
    pushes.removeIf([&push](const PushedBranch &known) {
        return known.folder == push.folder && known.repo == push.repo && known.name == push.name;
    });
    if (pushes.size() < kMaxBranches)
        pushes.append(push);
}

// The folder that a command names, seen from `base`. On another server than `cwd` it counts as not
// known: a command can hold text that never ran, such as a file that it writes, and only to look at
// a server signs in to it on Windows.
QString namedFolder(const QString &path, const QString &base, const QString &cwd)
{
    // As it is written too: outside Windows, //server becomes /server when it is resolved.
    const QString folder = resolvedPath(path, base);
    return isElsewhere(path, {cwd}) || isElsewhere(folder, {cwd}) ? QString() : folder;
}

// git [-C folder]… push …, from words[at], which is git. `folder` is empty when it is not known.
void readGitPush(const QStringList &words, qsizetype at, const QString &folder, const QString &cwd,
                 const QStringList &output, Pushes &pushes)
{
    QString where = folder;
    qsizetype i = at + 1;
    while (i < words.size() && words[i].startsWith(u'-')) {
        if (words[i] == u"-C" && i + 1 < words.size()) {
            where = namedFolder(words[i + 1], where, cwd);
            i += 2;
        } else if (words[i] == u"-c" && i + 1 < words.size()) {
            i += 2;
        } else {
            ++i;
        }
    }
    if (i >= words.size() || words[i] != u"push")
        return;
    static const QRegularExpression redirect(u"^[0-9]*[<>]+"_s);
    QStringList positional;
    bool deletes = false;
    bool isQuiet = false;
    for (qsizetype j = i + 1; j < words.size(); ++j) {
        const QString &word = words[j];
        // "2>" is what splitCommand() leaves of "2>&1".
        if (const auto match = redirect.match(word); match.hasMatch()) {
            if (match.capturedLength() == word.size())
                ++j; // its file
        } else if (word == u"--delete" || word == u"-d") {
            deletes = true;
        } else if (word == u"-q" || word == u"--quiet") {
            isQuiet = true;
        } else if (takesValue(word)) {
            ++j;
        } else if (!word.startsWith(u'-')) {
            positional.append(word);
        }
    }
    if (deletes)
        return;
    const PushOutput said = readPushOutput(output);
    // The repository: the folder's own for origin, else only the one that the output names.
    const QString remote = positional.isEmpty() ? QString() : positional.first();
    QString repo;
    bool isOwn = remote.isEmpty() || remote == u"origin";
    if (isRemoteAddress(remote)) {
        repo = repositoryFromRemote(remote);
        isOwn = false;
    } else if (!isOwn) {
        repo = said.repo;
    }
    if (isOwn && where.isEmpty()) {
        // Only what git itself said of a tag tells its repository.
        for (const PushOutput::Tag &tag : said.tags)
            add(pushes.tags, {{}, tag.name, tag.repo});
        for (const PushOutput::Branch &branch : said.branches)
            add(pushes.branches, {{}, branch.name, branch.repo, branch.sha});
        return;
    }
    if (!isOwn && repo.isEmpty())
        return;
    const auto push = [&](const QString &name) {
        add(pushes.tags, isOwn ? TagPush{where, name, {}} : TagPush{{}, name, repo});
    };
    const auto pushBranch = [&](const QString &name, const QString &sha) {
        add(pushes.branches,
            isOwn ? PushedBranch{where, name, {}, sha} : PushedBranch{{}, name, repo, sha});
    };
    for (qsizetype j = 1; j < positional.size(); ++j) {
        if (positional[j] == u"tag" && j + 1 < positional.size()) {
            push(positional[++j]);
        } else if (const QString name = tagOfRefspec(positional[j]); !name.isEmpty()) {
            push(name);
        } else if (const QString branch = branchOfRefspec(positional[j]);
                   isQuiet && !said.hasFailed && !branch.isEmpty()) {
            pushBranch(branch, {}); // it writes nothing
        }
    }
    for (const PushOutput::Tag &tag : said.tags)
        push(tag.name);
    for (const PushOutput::Branch &branch : said.branches) {
        // Of several pushes in one call, each line says itself where it went.
        if (said.hasSeveralRepos)
            add(pushes.branches, {{}, branch.name, branch.repo, branch.sha});
        else
            pushBranch(branch.name, branch.sha);
    }
}

// gh release create <tag> …, or glab's, from words[at].
void readRelease(const QStringList &words, qsizetype at, const QString &folder,
                 const QStringList &output, QList<TagPush> &pushes)
{
    static const QStringList valued{u"-t"_s,
                                    u"--title"_s,
                                    u"-n"_s,
                                    u"--notes"_s,
                                    u"-F"_s,
                                    u"--notes-file"_s,
                                    u"--target"_s,
                                    u"--notes-start-tag"_s,
                                    u"--discussion-category"_s,
                                    u"-R"_s,
                                    u"--repo"_s,
                                    u"-r"_s,
                                    u"--ref"_s,
                                    u"-N"_s,
                                    u"--name"_s,
                                    u"-a"_s,
                                    u"--assets-links"_s,
                                    u"--milestone"_s,
                                    u"-m"_s,
                                    u"--released-at"_s};
    if (at + 2 >= words.size() || words[at + 1] != u"release" || words[at + 2] != u"create")
        return;
    QString name;
    bool namesRepo = false;
    for (qsizetype j = at + 3; j < words.size(); ++j) {
        const QString &word = words[j];
        if (word == u"--draft" || word == u"-d")
            return; // a draft has no tag yet
        if (word == u"-R" || word == u"--repo" || word.startsWith("--repo="_L1))
            namesRepo = true;
        if (valued.contains(word)) {
            ++j;
        } else if (!word.startsWith(u'-') && name.isEmpty()) {
            name = word;
        }
    }
    static const QRegularExpression page(
        u"(https?)://([A-Za-z0-9.-]+(?::[0-9]+)?)/((?:[A-Za-z0-9_.-]+/)+?)(?:-/)?(?:releases/tag|releases)/([^\\s?#]+)"_s);
    for (const QString &text : output) {
        if (const auto match = page.match(text); match.hasMatch()) {
            const QString repo = match.captured(2).toLower() + u'/' + match.captured(3).chopped(1);
            const QString said = QUrl::fromPercentEncoding(match.captured(4).toUtf8());
            add(pushes, {{}, said, repo});
            return;
        }
    }
    if (!name.isEmpty() && !namesRepo)
        add(pushes, {folder, name, {}});
}

} // namespace

bool looksLikeVersion(const QString &name)
{
    static const QRegularExpression version(
        u"^(?:[A-Za-z0-9_.-]+/)*(?:v[0-9]+(?:\\.[0-9]+)*|[0-9]+(?:\\.[0-9]+)+)(?:[-+][0-9A-Za-z.+-]+)?$"_s);
    return version.match(name).hasMatch();
}

Pushes pushesOf(const ToolCall &call, const QString &cwd)
{
    Pushes pushes;
    if (call.command.isEmpty())
        return pushes;
    const QStringList output = call.responseTexts();
    QString folder = QDir::cleanPath(cwd); // empty once it is not known
    ShellVariables variables;
    for (QStringList words : splitCommand(call.command)) {
        variables.read(words);
        for (QString &word : words)
            word = variables.expanded(word);
        for (qsizetype i = 0; i < words.size(); ++i) {
            const QString name = commandName(words[i]);
            if (isChangeOfFolder(name) && i + 1 < words.size() && !cwd.isEmpty()) {
                folder = namedFolder(changedFolder(words.sliced(i + 1)), folder, cwd);
                break;
            }
            if (name == u"git") {
                readGitPush(words, i, folder, cwd, output, pushes);
                break;
            }
            if (name == u"gh" || name == u"glab") {
                readRelease(words, i, folder, output, pushes.tags);
                break;
            }
            if (!isPrefix(words[i]))
                break;
        }
    }
    if (cwd.isEmpty()) {
        pushes.tags.removeIf([](const TagPush &push) { return push.repo.isEmpty(); });
        pushes.branches.removeIf([](const PushedBranch &push) { return push.repo.isEmpty(); });
    }
    return pushes;
}

} // namespace highraven
