// Copied from tools/make_icons.cpp of favdir (https://github.com/rrgmc/favdir), and adapted.
//
// Writes an .ico (Windows) and an .icns (macOS) for each program with a window or a tray into the
// folder given, under the program's name, from the drawings in src/platform/gui/AppPicture.cpp.
// Both are written by hand with PNG entries: Qt writes neither format with several sizes.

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

QByteArray icns(App app)
{
    struct Entry {
        const char *type;
        int size;
    };
    constexpr Entry entries[] = {
        {"icp4", 16},  {"ic11", 32},  {"icp5", 32},  {"ic12", 64},  {"ic07", 128},
        {"ic13", 256}, {"ic08", 256}, {"ic14", 512}, {"ic09", 512}, {"ic10", 1024},
    };
    QByteArray body;
    for (const Entry &entry : entries) {
        const QByteArray data = png(app, entry.size, IconGrid::Mac);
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

} // namespace

int main(int argc, char *argv[])
{
    if (argc != 2) {
        std::fprintf(stderr, "usage: highraven_make_icons <folder>\n");
        return 1;
    }
    const QDir folder(QString::fromLocal8Bit(argv[1]));
    const std::pair<App, QString> programs[] = {
        {App::Ui, QStringLiteral("highraven")},
        {App::Reporter, QStringLiteral("highraven-reporter-tray")},
        {App::Collector, QStringLiteral("highraven-collector-tray")},
    };
    for (const auto &[app, name] : programs) {
        if (!write(folder.filePath(name + QStringLiteral(".ico")), ico(app)) ||
            !write(folder.filePath(name + QStringLiteral(".icns")), icns(app)))
            return 1;
    }
    return 0;
}
