#include "collector/Access.h"

#include <QCryptographicHash>

namespace highraven
{

namespace
{

QByteArray hashOf(const QByteArray &token)
{
    return QCryptographicHash::hash(token, QCryptographicHash::Sha256);
}

// Takes as long whatever differs, so that the time says nothing about the token.
bool isSame(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size())
        return false;
    unsigned char difference = 0;
    for (qsizetype i = 0; i < a.size(); ++i)
        difference = static_cast<unsigned char>(difference | (a[i] ^ b[i]));
    return difference == 0;
}

} // namespace

AccessList::AccessList(const QString &token)
    : m_hash(token.isEmpty() ? QByteArray() : hashOf(token.toUtf8()))
{
}

Access AccessList::accessOf(const QByteArray &authorization) const
{
    constexpr QByteArrayView kScheme = "Bearer ";
    if (m_hash.isEmpty() || !authorization.startsWith(kScheme) ||
        !isSame(hashOf(authorization.sliced(kScheme.size())), m_hash))
        return {};
    return {true, true, true};
}

} // namespace highraven
