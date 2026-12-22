#include "qrcode/QrCode.h"

#include <qrcodegen.hpp>

#include <vector>

namespace highraven
{

using namespace Qt::StringLiterals;

std::optional<QrCode> QrCode::of(const QByteArray &text)
{
    const std::vector<std::uint8_t> bytes(text.begin(), text.end());
    try {
        // At least the lowest correction of errors, and more where it fits the same size: a screen
        // has no dirt or creases, and larger squares help a camera more.
        const qrcodegen::QrCode made =
            qrcodegen::QrCode::encodeBinary(bytes, qrcodegen::QrCode::Ecc::LOW);
        QrCode code;
        code.m_size = made.getSize();
        code.m_dark.reserve(code.m_size * code.m_size);
        for (int y = 0; y < code.m_size; ++y) {
            for (int x = 0; x < code.m_size; ++x)
                code.m_dark.append(made.getModule(x, y));
        }
        return code;
    } catch (const qrcodegen::data_too_long &) {
        return std::nullopt;
    }
}

bool QrCode::isDark(int x, int y) const
{
    return x >= 0 && y >= 0 && x < m_size && y < m_size && m_dark.at(y * m_size + x);
}

QStringList QrCode::terminalLines() const
{
    // Black on white, from the 256 colours: a theme changes the first 16.
    const QString begin = u"\x1b[38;5;16;48;5;231m"_s;
    const QString end = u"\x1b[0m"_s;
    QStringList lines;
    // The size is odd, so the last line has a light half more.
    for (int y = -kMargin; y < m_size + kMargin; y += 2) {
        QString line = begin;
        for (int x = -kMargin; x < m_size + kMargin; ++x) {
            const bool upper = isDark(x, y);
            const bool lower = isDark(x, y + 1);
            line += upper && lower ? QChar(0x2588) // full block
                    : upper        ? QChar(0x2580) // upper half
                    : lower        ? QChar(0x2584) // lower half
                                   : QChar(u' ');
        }
        lines.append(line + end);
    }
    return lines;
}

} // namespace highraven
