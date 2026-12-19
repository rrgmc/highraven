#include "platform/core/LineReader.h"

#include <QFile>
#include <QMutex>

#include <optional>
#include <thread>

namespace highraven
{

struct LineReader::Shared {
    QMutex mutex;
    LineReader *reader = nullptr; // null once it is gone
};

namespace
{

constexpr int kStdin = 0;
constexpr qsizetype kLongest = 4096;

// Nothing at the end of stdin.
std::optional<QString> readLine()
{
    QFile input;
    // Unbuffered, so that nothing of the next line is taken.
    if (!input.open(kStdin, QIODevice::ReadOnly | QIODevice::Unbuffered))
        return std::nullopt;
    QByteArray text;
    char c = 0;
    while (text.size() < kLongest) {
        if (input.read(&c, 1) != 1) {
            if (text.isEmpty())
                return std::nullopt;
            break;
        }
        if (c == '\n')
            break;
        text += c;
    }
    return QString::fromUtf8(text).trimmed();
}

} // namespace

LineReader::LineReader(QObject *parent) : QObject(parent), m_shared(std::make_shared<Shared>())
{
    m_shared->reader = this;
}

LineReader::~LineReader()
{
    const QMutexLocker lock(&m_shared->mutex);
    m_shared->reader = nullptr;
}

void LineReader::ask()
{
    if (m_isReading)
        return;
    m_isReading = true;
    std::thread([shared = m_shared] {
        const std::optional<QString> text = readLine();
        const QMutexLocker lock(&shared->mutex);
        LineReader *reader = shared->reader;
        if (!reader)
            return;
        QMetaObject::invokeMethod(
            reader,
            [reader, text] {
                reader->m_isReading = false;
                if (text)
                    emit reader->line(*text);
                else
                    emit reader->ended();
            },
            Qt::QueuedConnection);
    }).detach();
}

} // namespace highraven
