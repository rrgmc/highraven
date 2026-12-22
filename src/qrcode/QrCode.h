#pragma once

#include <QByteArray>
#include <QList>
#include <QStringList>

#include <optional>

namespace highraven
{

// A QR code, as the squares that it is made of.
class QrCode
{
public:
    // The light squares that a code needs on each side, or a camera may not find it.
    static constexpr int kMargin = 4;

    // The smallest code that holds the text. Nothing when it is too long for any, over 2,953 bytes.
    static std::optional<QrCode> of(const QByteArray &text);

    // Squares on a side, without the margin.
    int size() const { return m_size; }
    // With the margin on both sides.
    int fullSize() const { return m_size + 2 * kMargin; }
    // Outside the code every square is light.
    bool isDark(int x, int y) const;

    // For a terminal, with the margin: each character is two squares, one above the other. The
    // colours are set with ANSI codes, as the terminal's own may be light on dark, which not every
    // camera reads. Every line is fullSize() characters wide.
    QStringList terminalLines() const;

private:
    QrCode() = default;

    int m_size = 0;
    QList<bool> m_dark; // row by row
};

} // namespace highraven
