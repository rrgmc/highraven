// Copied from tools/make_icons.cpp of favdir (https://github.com/rrgmc/favdir), and adapted.
//
// Writes an .ico (Windows) and an .icns (macOS) for each program with a window or a tray into the
// folder given, under the program's name, from the drawings in src/platform/gui/AppPicture.cpp.
// With --png it writes PNG files instead, in the folders of an icon theme, for Linux.
// Both are written by hand, as Qt writes neither format with several sizes. The entries are PNG,
// except the two smallest of the .icns.

#include "platform/gui/AppPicture.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QtEndian>

#include <cstdio>
#include <utility>

using namespace highraven;

namespace
{

QByteArray png(App app, int size, IconGrid grid)
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    appPicture(app, size, grid).save(&buffer, "PNG");
    return data;
}

template <typename T>
void appendLittle(QByteArray &out, T value)
{
    char bytes[sizeof(T)];
    qToLittleEndian(value, bytes);
    out.append(bytes, sizeof(T));
}

void appendBig(QByteArray &out, quint32 value)
{
    char bytes[sizeof(value)];
    qToBigEndian(value, bytes);
    out.append(bytes, sizeof(value));
}

QByteArray ico(App app)
{
    constexpr int sizes[] = {16, 20, 24, 32, 40, 48, 64, 128, 256};
    constexpr quint16 count = std::size(sizes);

    QByteArray header;
    appendLittle<quint16>(header, 0); // reserved
    appendLittle<quint16>(header, 1); // an icon
    appendLittle<quint16>(header, count);
    QByteArray images;
    for (const int size : sizes) {
        const QByteArray data = png(app, size, IconGrid::Full);
        const char side = char(size >= 256 ? 0 : size); // 0 means 256
        header.append(side);
        header.append(side);
        header.append(2, char(0));         // no palette, reserved
        appendLittle<quint16>(header, 1);  // colour planes
        appendLittle<quint16>(header, 32); // bits for a pixel
        appendLittle<quint32>(header, quint32(data.size()));
        appendLittle<quint32>(header, quint32(6 + 16 * count + images.size()));
        images.append(data);
    }
    return header + images;
}

// The four channels one after the other, each packed: a byte up to 127 says that its number plus
// one plain bytes follow, and one from 128 that the next byte repeats its number minus 125 times.
QByteArray packedArgb(App app, int size)
{
    const QImage image =
        appPicture(app, size, IconGrid::Mac).convertToFormat(QImage::Format_ARGB32);
    QByteArray out("ARGB", 4);
    for (const int shift : {24, 16, 8, 0}) {
        QByteArray channel;
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                channel.append(char(image.pixel(x, y) >> shift & 0xff));
        const auto runAt = [&channel](qsizetype at) {
            qsizetype end = at;
            while (end < channel.size() && end - at < 130 && channel[end] == channel[at])
                ++end;
            return end - at;
        };
        for (qsizetype at = 0; at < channel.size();) {
            if (const qsizetype run = runAt(at); run >= 3) {
                out.append(char(run + 125));
                out.append(channel[at]);
                at += run;
                continue;
            }
            const qsizetype start = at;
            while (at < channel.size() && at - start < 128 && runAt(at) < 3)
                ++at;
            out.append(char(at - start - 1));
            out.append(channel.constData() + start, at - start);
        }
    }
    return out;
}

QByteArray icns(App app)
{
    struct Entry {
        const char *type;
        int size;
    };
    constexpr Entry entries[] = {
        {"ic04", 16},  {"ic11", 32},  {"ic05", 32},  {"ic12", 64},  {"ic07", 128},
        {"ic13", 256}, {"ic08", 256}, {"ic14", 512}, {"ic09", 512}, {"ic10", 1024},
    };
    QByteArray body;
    for (const Entry &entry : entries) {
        // macOS shows noise for a PNG at 16 and 32 pixels, and wants packed channels there.
        const bool isPacked =
            entry.type[2] == '0' && (entry.type[3] == '4' || entry.type[3] == '5');
        const QByteArray data =
            isPacked ? packedArgb(app, entry.size) : png(app, entry.size, IconGrid::Mac);
        body.append(entry.type, 4);
        appendBig(body, quint32(8 + data.size()));
        body.append(data);
    }
    QByteArray out("icns", 4);
    appendBig(out, quint32(8 + body.size()));
    return out + body;
}

bool write(const QString &path, const QByteArray &data)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
        std::fprintf(stderr, "cannot write %s\n", qPrintable(path));
        return false;
    }
    return true;
}

bool writeTheme(const QDir &folder, App app, const QString &name)
{
    for (const int size : {16, 24, 32, 48, 64, 128, 256, 512}) {
        const QString apps = QStringLiteral("hicolor/%1x%1/apps").arg(size);
        const QString file = apps + QLatin1Char('/') + name + QStringLiteral(".png");
        if (!folder.mkpath(apps) ||
            !write(folder.filePath(file), png(app, size, IconGrid::Full)))
            return false;
    }
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    const bool isTheme = argc == 3 && qstrcmp(argv[1], "--png") == 0;
    if (argc != 2 && !isTheme) {
        std::fprintf(stderr, "usage: highraven_make_icons [--png] <folder>\n");
        return 1;
    }
    const QDir folder(QString::fromLocal8Bit(argv[argc - 1]));
    const std::pair<App, QString> programs[] = {
        {App::Ui, QStringLiteral("highraven")},
        {App::Reporter, QStringLiteral("highraven-reporter-tray")},
        {App::Collector, QStringLiteral("highraven-collector-tray")},
    };
    for (const auto &[app, name] : programs) {
        if (isTheme) {
            if (!writeTheme(folder, app, name))
                return 1;
            continue;
        }
        if (!write(folder.filePath(name + QStringLiteral(".ico")), ico(app)) ||
            !write(folder.filePath(name + QStringLiteral(".icns")), icns(app)))
            return 1;
    }
    return 0;
}
