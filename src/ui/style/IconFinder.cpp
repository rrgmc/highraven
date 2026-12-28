// Copied from src/model/IconFinder.cpp of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "ui/style/IconFinder.h"

#include "ui/style/AndroidIcon.h"
#include "ui/style/ImageFile.h"

#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QQueue>
#include <QRegularExpression>
#include <QSet>
#include <QSysInfo>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kMaxDepth = 6;             // folder levels below the root that are searched
constexpr int kMaxEntries = 20000;       // files and folders looked at, at most
constexpr qint64 kMaxFileSize = 4 << 20; // bigger images are pictures, not icons

// Folders that hold build output, dependencies or caches: never where a project keeps its icon,
// and often the largest part of a folder.
bool isSkippedFolder(const QString &name)
{
    static const QSet<QString> names{
        u"node_modules"_s,  u"bower_components"_s,
        u"vendor"_s,        u"build"_s,
        u"builds"_s,        u"dist"_s,
        u"out"_s,           u"target"_s,
        u"bin"_s,           u"obj"_s,
        u"venv"_s,          u"env"_s,
        u"__pycache__"_s,   u"pods"_s,
        u"deriveddata"_s,   u"third_party"_s,
        u"thirdparty"_s,    u"external"_s,
        u"_deps"_s,         u"deps"_s,
        u"site-packages"_s, u"coverage"_s,
        u"tmp"_s,           u"temp"_s,
        u"cache"_s,
    };
    const QString lower = name.toLower();
    if (lower.startsWith(u'.'))
        return lower != ".github"_L1;
    return names.contains(lower) || lower.startsWith("cmake-build"_L1) ||
           lower.startsWith("build-"_L1);
}

// Lower case, letters and digits only: "App_Icon" and "app-icon" both become "appicon".
QString key(const QString &text)
{
    QString result;
    for (const QChar c : text.toLower()) {
        if (c.isLetterOrNumber())
            result.append(c);
    }
    return result;
}

// The file name without its size suffix: "icon-256", "icon_512x512@2x" and "logo.32" give "icon"
// and "logo".
QString stem(const QString &completeBaseName)
{
    static const QRegularExpression sizeSuffix(u"[-_.@ ]?(\\d+x\\d+|\\d+|\\d+x)$"_s,
                                               QRegularExpression::CaseInsensitiveOption);
    QString s = completeBaseName;
    for (int i = 0; i < 3; ++i) {
        const QString shorter = QString(s).remove(sizeSuffix);
        if (shorter == s || shorter.isEmpty())
            break;
        s = shorter;
    }
    return key(s);
}

int nameScore(const QString &name, const QString &folderKey)
{
    if (name == "icon"_L1 || name == "appicon"_L1 || name == "applicationicon"_L1)
        return 100;
    // Android's launcher icon: ic_launcher, in res/mipmap-*.
    if (name == "iclauncher"_L1 || name == "launcher"_L1 || name == "launchericon"_L1)
        return 95;
    if (!folderKey.isEmpty() && name == folderKey)
        return 90;
    if (name == "logo"_L1 || name == "applogo"_L1)
        return 85;
    if (name == "favicon"_L1)
        return 70;
    if (name.contains("icon"_L1) || name.contains("launcher"_L1))
        return 60;
    if (name.contains("logo"_L1))
        return 55;
    return 0;
}

bool hasWordToAvoid(const QString &name)
{
    // Images whose names say they are not the icon itself, or only a layer or variant of it.
    static const QStringList words{
        u"screenshot"_s, u"banner"_s,     u"background"_s, u"splash"_s,
        u"foreground"_s, u"monochrome"_s, u"tray"_s,       u"badge"_s,
        u"social"_s,     u"preview"_s,    u"header"_s,     u"cover"_s,
    };
    return std::any_of(words.cbegin(), words.cend(),
                       [&name](const QString &w) { return name.contains(w); });
}

bool isTestFolder(const QString &name)
{
    static const QSet<QString> names{
        u"test"_s,     u"tests"_s,  u"testdata"_s, u"fixtures"_s, u"example"_s,
        u"examples"_s, u"sample"_s, u"samples"_s,  u"demo"_s,
    };
    return names.contains(name.toLower());
}

// Android vector drawables and adaptive icons (XML), which AndroidIcon draws: scalable, but
// drawn by our own reading of the format, so below a large bitmap of the same icon.
constexpr int kAndroidXmlScore = 12;

// The icon format of the system that this runs on comes before the other one, so a project with
// both shows its .ico on Windows and its .icns on macOS.
int formatScore(const QString &suffix)
{
    static const bool macOS = QSysInfo::productType() == "macos"_L1;
    if (suffix == "ico"_L1)
        return macOS ? 8 : 10;
    if (suffix == "icns"_L1)
        return macOS ? 10 : 8;
    if (suffix == "svg"_L1)
        return 10;
    if (suffix == "png"_L1)
        return 6;
    return 0;
}

// By the largest image in the file: an .ico or .icns holds several sizes.
int sizeScore(const QString &path)
{
    QSize size;
    for (const QSize &s : iconfinder::imageSizes(path)) {
        if (std::min(s.width(), s.height()) > std::min(size.width(), size.height()))
            size = s;
    }
    if (!size.isValid() || size.isEmpty())
        return 0;
    const int small = std::min(size.width(), size.height());
    const int large = std::max(size.width(), size.height());
    int score = 0;
    if (large * 4 > small * 5) // wider or taller than 5:4: a banner or a picture
        score -= 30;
    if (small >= 128)
        score += 12;
    else if (small >= 64)
        score += 8;
    else if (small >= 32)
        score += 2;
    else
        score -= 10;
    return score;
}

struct Candidate {
    QString path;
    int score = 0;
    int depth = 0;
};

} // namespace

QList<QSize> iconfinder::imageSizes(const QString &path)
{
    const int count = std::max(ImageFile(path).reader().imageCount(), 1);
    QList<QSize> sizes;
    for (int i = 0; i < count; ++i) {
        ImageFile file(path);
        QImageReader &one = file.reader();
        if (i > 0 && !one.jumpToImage(i)) {
            sizes.append(QSize());
            continue;
        }
        QSize size = one.size();
        if (!size.isValid()) // ICNS tells the size only by decoding the image
            size = one.read().size();
        sizes.append(size);
    }
    return sizes;
}

QStringList iconfinder::readableSuffixes()
{
    static const QStringList iconFormats{
        u"png"_s, u"svg"_s, u"ico"_s, u"icns"_s, u"webp"_s, u"jpg"_s, u"jpeg"_s, u"gif"_s, u"bmp"_s,
    };
    QSet<QString> supported;
    for (const QByteArray &format : QImageReader::supportedImageFormats())
        supported.insert(QString::fromLatin1(format).toLower());
    QStringList result;
    for (const QString &suffix : iconFormats) {
        if (supported.contains(suffix))
            result.append(suffix);
    }
    return result;
}

QStringList iconfinder::find(const QString &folder, int limit)
{
    const QFileInfo rootInfo(folder);
    if (!rootInfo.isDir())
        return {};
    const QString root = rootInfo.absoluteFilePath();
    const QString folderKey = key(rootInfo.fileName());
    const QSet<QString> suffixes = [] {
        const QStringList list = readableSuffixes();
        return QSet<QString>(list.cbegin(), list.cend());
    }();

    struct Pending {
        QString path;
        int depth;
        bool iconFolder; // an ancestor below the root is named like icon or logo
        bool testFolder; // an ancestor below the root holds tests or examples
    };
    QQueue<Pending> queue;
    queue.enqueue({root, 0, false, false});
    QList<Candidate> candidates;
    int seen = 0;

    // Breadth first, so the limit on work cuts the deepest folders first.
    while (!queue.isEmpty() && seen < kMaxEntries) {
        const Pending dir = queue.dequeue();
        const QFileInfoList entries = QDir(dir.path).entryInfoList(
            QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden | QDir::NoSymLinks,
            QDir::Name);
        for (const QFileInfo &entry : entries) {
            if (++seen > kMaxEntries)
                break;
            if (entry.isDir()) {
                if (dir.depth >= kMaxDepth || entry.isJunction() ||
                    isSkippedFolder(entry.fileName()))
                    continue;
                const QString name = key(entry.fileName());
                queue.enqueue({entry.absoluteFilePath(), dir.depth + 1,
                               dir.iconFolder || name.contains("icon"_L1) ||
                                   name.contains("logo"_L1) || name == "branding"_L1 ||
                                   name.startsWith("mipmap"_L1),
                               dir.testFolder || isTestFolder(entry.fileName())});
                continue;
            }
            const QString suffix = entry.suffix().toLower();
            const bool androidXml = suffix == "xml"_L1;
            if ((!androidXml && !suffixes.contains(suffix)) || entry.fileName().startsWith(u'.') ||
                entry.size() > kMaxFileSize || entry.size() == 0)
                continue;

            const QString name = stem(entry.completeBaseName());
            int score = nameScore(name, folderKey);
            if (dir.iconFolder)
                score = score > 0 ? score + 25 : 35;
            if (score <= 0)
                continue;
            if (hasWordToAvoid(name))
                score -= 30;
            if (dir.testFolder)
                score -= 20;
            score -= 4 * dir.depth;
            if (androidXml) {
                // Checked last: most XML files are not drawables.
                if (!androidicon::isIconXml(entry.absoluteFilePath()))
                    continue;
                score += kAndroidXmlScore;
            } else {
                score += formatScore(suffix);
                score += sizeScore(entry.absoluteFilePath());
            }
            if (score > 0)
                candidates.append({entry.absoluteFilePath(), score, dir.depth});
        }
    }

    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate &a, const Candidate &b) {
                         if (a.score != b.score)
                             return a.score > b.score;
                         return a.depth < b.depth;
                     });
    QStringList result;
    for (const Candidate &c : candidates) {
        if (result.size() >= limit)
            break;
        result.append(c.path);
    }
    return result;
}

} // namespace highraven
