#include "secure/Tokens.h"

#include "secure/Hex.h"

#include <QCryptographicHash>

#include <algorithm>

namespace highraven
{

namespace
{

constexpr qsizetype kRandomBytes = 32;
constexpr qsizetype kPrefixSize = 4;
constexpr qsizetype kTextSize = 43; // of the 32 bytes as base64 without padding
constexpr QByteArray::Base64Options kEncoding =
    QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals;

constexpr QLatin1StringView kStoredPrefix("sha256:");

QByteArray prefixOf(TokenKind kind)
{
    switch (kind) {
    case TokenKind::Watcher:
        return "hrr_";
    case TokenKind::Ui:
        return "hru_";
    case TokenKind::Viewer:
        return "hrv_";
    case TokenKind::Collector:
        break;
    }
    return "hrc_";
}

} // namespace

QByteArray newToken(TokenKind kind, const RandomSource &random)
{
    return prefixOf(kind) + random(kRandomBytes).toBase64(kEncoding);
}

std::optional<TokenKind> kindOfToken(const QByteArray &token)
{
    const auto isLetter = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '-' || c == '_';
    };
    if (token.size() != kPrefixSize + kTextSize || !std::ranges::all_of(token, isLetter))
        return std::nullopt;
    for (const TokenKind kind :
         {TokenKind::Watcher, TokenKind::Ui, TokenKind::Collector, TokenKind::Viewer}) {
        if (token.startsWith(prefixOf(kind)))
            return kind;
    }
    return std::nullopt;
}

TokenHash TokenHash::of(const QByteArray &token)
{
    return TokenHash(QCryptographicHash::hash(token, QCryptographicHash::Sha256));
}

std::optional<TokenHash> TokenHash::fromString(QStringView text)
{
    if (!text.startsWith(kStoredPrefix))
        return std::nullopt;
    const std::optional<QByteArray> hash = fromHex(text.sliced(kStoredPrefix.size()), 32);
    if (!hash)
        return std::nullopt;
    return TokenHash(*hash);
}

QString TokenHash::toString() const
{
    return isNull() ? QString() : kStoredPrefix + toHex(m_hash);
}

bool TokenHash::matches(const QByteArray &token) const
{
    return !isNull() && isSameSecret(m_hash, of(token).m_hash);
}

bool isSameSecret(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size())
        return false;
    // Volatile, so that no compiler may stop at the first difference.
    volatile unsigned char difference = 0;
    for (qsizetype i = 0; i < a.size(); ++i)
        difference = static_cast<unsigned char>(difference | (a.at(i) ^ b.at(i)));
    return difference == 0;
}

} // namespace highraven
