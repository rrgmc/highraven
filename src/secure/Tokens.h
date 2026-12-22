#pragma once

#include "secure/SecureRandom.h"

#include <QByteArray>
#include <QString>

#include <optional>

namespace highraven
{

// A paired machine has two tokens for its collector. Watcher's sends events and reads notices,
// which includes asking whether to show one, and the UI's reads and edits everything
// (docs/protocol.md, "Tokens"). A machine whose collector is a secondary of that one has a third,
// for its collector, which reads only what a secondary copies (docs/protocol.md, "A secondary's
// token"). A viewer, a phone or tablet, has one token alone, of a kind of its own
// (docs/protocol.md, "A viewer's token").
enum class TokenKind { Watcher, Ui, Collector, Viewer };

// 32 secure random bytes as base64url text, after "hrr_", "hru_", "hrc_" or "hrv_" for the kind.
QByteArray newToken(TokenKind kind, const RandomSource &random = secureRandom);

// What a text says it is. Nothing when it does not have a token's form. Proves nothing: only the
// hash that the collector keeps does.
std::optional<TokenKind> kindOfToken(const QByteArray &token);

// What a collector keeps of a token: enough to know it again, not to use it. A token is random and
// long, so a plain hash cannot be guessed back, and needs no salt and no slow function.
class TokenHash
{
public:
    // Of no token. Matches none.
    TokenHash() = default;

    static TokenHash of(const QByteArray &token);
    // The stored form, "sha256:" and 64 lower-case hexadecimal digits. Nothing for any other text.
    static std::optional<TokenHash> fromString(QStringView text);
    QString toString() const;

    bool isNull() const { return m_hash.isEmpty(); }
    // Takes as long whatever differs.
    bool matches(const QByteArray &token) const;

    friend bool operator==(const TokenHash &, const TokenHash &) = default;

private:
    explicit TokenHash(const QByteArray &hash) : m_hash(hash) {}

    QByteArray m_hash; // 32 bytes, or none
};

// Compares two secrets in a time that only depends on their size.
bool isSameSecret(const QByteArray &a, const QByteArray &b);

} // namespace highraven
