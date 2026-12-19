#include "secure/Der.h"

#include <QByteArrayList>

#include <initializer_list>

namespace highraven
{

namespace
{

enum class Tag : quint8 {
    Integer = 0x02,
    BitString = 0x03,
    Null = 0x05,
    ObjectId = 0x06,
    Utf8String = 0x0c,
    UtcTime = 0x17,
    GeneralizedTime = 0x18,
    Sequence = 0x30,
    Set = 0x31,
    Version = 0xa0
};

QByteArray tagged(Tag tag, const QByteArray &content)
{
    QByteArray size;
    if (content.size() < 0x80) {
        size.append(static_cast<char>(content.size()));
    } else {
        for (qsizetype rest = content.size(); rest > 0; rest >>= 8)
            size.prepend(static_cast<char>(rest & 0xff));
        size.prepend(static_cast<char>(0x80 | size.size()));
    }
    return QByteArray(1, static_cast<char>(tag)) + size + content;
}

QByteArray sequence(std::initializer_list<QByteArray> parts)
{
    return tagged(Tag::Sequence, QByteArrayList(parts).join());
}

// A number is written as short as it can be, and starts with a zero where it would seem negative.
QByteArray integer(QByteArray number)
{
    qsizetype zeros = 0;
    while (zeros < number.size() && number.at(zeros) == 0)
        ++zeros;
    number.remove(0, zeros);
    if (number.isEmpty() || (number.front() & 0x80))
        number.prepend('\0');
    return tagged(Tag::Integer, number);
}

QByteArray bitString(const QByteArray &bytes)
{
    return tagged(Tag::BitString, QByteArray(1, '\0') + bytes); // no bits unused
}

QByteArray algorithm(const char *idInHex)
{
    return sequence({tagged(Tag::ObjectId, QByteArray::fromHex(idInHex)), tagged(Tag::Null, {})});
}

QByteArray rsaEncryption()
{
    return algorithm("2a864886f70d010101"); // 1.2.840.113549.1.1.1
}

QByteArray sha256WithRsa()
{
    return algorithm("2a864886f70d01010b"); // 1.2.840.113549.1.1.11
}

// Takes one element after the other off the front.
class Reader
{
public:
    explicit Reader(const QByteArray &data) : m_data(data) {}

    bool atEnd() const { return m_at == m_data.size(); }

    // The content of the next element, and all of it, tag and size included, in `whole` when asked
    // for. Nothing when it has another tag or goes beyond the data.
    std::optional<QByteArray> take(Tag tag, QByteArray *whole = nullptr)
    {
        const qsizetype start = m_at;
        if (m_data.size() - m_at < 2 || m_data.at(m_at) != static_cast<char>(tag))
            return std::nullopt;
        qsizetype size = static_cast<uchar>(m_data.at(m_at + 1));
        m_at += 2;
        if (size >= 0x80) {
            const qsizetype count = size & 0x7f;
            if (count < 1 || count > 4 || m_data.size() - m_at < count)
                return std::nullopt;
            size = 0;
            for (qsizetype i = 0; i < count; ++i)
                size = (size << 8) | static_cast<uchar>(m_data.at(m_at++));
        }
        if (m_data.size() - m_at < size)
            return std::nullopt;
        const QByteArray content = m_data.mid(m_at, size);
        m_at += size;
        if (whole)
            *whole = m_data.mid(start, m_at - start);
        return content;
    }

    // An INTEGER without the zero that only marks it as positive.
    std::optional<QByteArray> takeNumber()
    {
        std::optional<QByteArray> number = take(Tag::Integer);
        if (!number || number->isEmpty() || (number->front() & 0x80))
            return std::nullopt;
        if (number->size() > 1 && number->front() == 0)
            number->remove(0, 1);
        return number;
    }

private:
    QByteArray m_data;
    qsizetype m_at = 0;
};

} // namespace

QByteArray rsaPrivateKeyDer(const RsaNumbers &numbers)
{
    return sequence({integer({}), integer(numbers.modulus), integer(numbers.publicExponent),
                     integer(numbers.privateExponent), integer(numbers.prime1),
                     integer(numbers.prime2), integer(numbers.exponent1),
                     integer(numbers.exponent2), integer(numbers.coefficient)});
}

std::optional<RsaNumbers> readRsaPrivateKey(const QByteArray &der)
{
    Reader outer(der);
    const std::optional<QByteArray> content = outer.take(Tag::Sequence);
    if (!content || !outer.atEnd())
        return std::nullopt;
    Reader reader(*content);
    if (reader.takeNumber() != QByteArray(1, '\0')) // the version of a key with two primes
        return std::nullopt;
    RsaNumbers numbers;
    for (QByteArray *number :
         {&numbers.modulus, &numbers.publicExponent, &numbers.privateExponent, &numbers.prime1,
          &numbers.prime2, &numbers.exponent1, &numbers.exponent2, &numbers.coefficient}) {
        const std::optional<QByteArray> next = reader.takeNumber();
        if (!next)
            return std::nullopt;
        *number = *next;
    }
    if (!reader.atEnd())
        return std::nullopt;
    return numbers;
}

QByteArray subjectPublicKeyInfo(const RsaNumbers &numbers)
{
    return sequence({rsaEncryption(), bitString(sequence({integer(numbers.modulus),
                                                          integer(numbers.publicExponent)}))});
}

QByteArray certificateBody(const QByteArray &serial, const QByteArray &commonName,
                           const QByteArray &subjectPublicKeyInfo)
{
    const QByteArray name = sequence(
        {tagged(Tag::Set, sequence({tagged(Tag::ObjectId, QByteArray::fromHex("550403")), // 2.5.4.3
                                    tagged(Tag::Utf8String, commonName)}))});
    const QByteArray validity = sequence(
        {tagged(Tag::UtcTime, "200101000000Z"), tagged(Tag::GeneralizedTime, "20991231235959Z")});
    return sequence({tagged(Tag::Version, integer(QByteArray(1, '\2'))), integer(serial),
                     sha256WithRsa(), name, validity, name, subjectPublicKeyInfo});
}

QByteArray signedCertificate(const QByteArray &body, const QByteArray &signature)
{
    return sequence({body, sha256WithRsa(), bitString(signature)});
}

std::optional<CertificateParts> readCertificate(const QByteArray &der)
{
    Reader outer(der);
    const std::optional<QByteArray> content = outer.take(Tag::Sequence);
    if (!content || !outer.atEnd())
        return std::nullopt;
    Reader reader(*content);
    CertificateParts parts;
    if (!reader.take(Tag::Sequence, &parts.body) || !reader.take(Tag::Sequence))
        return std::nullopt;
    const std::optional<QByteArray> bits = reader.take(Tag::BitString);
    if (!bits || bits->isEmpty() || bits->front() != 0 || !reader.atEnd())
        return std::nullopt;
    parts.signature = bits->sliced(1);
    return parts;
}

} // namespace highraven
