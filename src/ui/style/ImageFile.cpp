#include "ui/style/ImageFile.h"

#include <QFile>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qint64 kMaxSvg = 16 << 20;

QByteArray contentOf(const QString &path)
{
    QFile file(path);
    if (file.size() > kMaxSvg || !file.open(QIODevice::ReadOnly))
        return {};
    return file.read(kMaxSvg);
}

// "image" of "svg:image".
QStringView localName(QStringView name)
{
    return name.sliced(name.lastIndexOf(u':') + 1);
}

// A picture that the SVG holds itself. Not another SVG, which could name files in its turn.
bool isOwnPicture(QStringView link)
{
    const qsizetype start = link.indexOf("base64,"_L1);
    if (!link.startsWith("data:"_L1) || start < 0)
        return false;
    QByteArray data = QByteArray::fromBase64(link.sliced(start + 7).toLatin1());
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    const QByteArray format = QImageReader::imageFormat(&buffer);
    return !format.isEmpty() && !format.startsWith("svg");
}

} // namespace

ImageFile::ImageFile(const QString &path) : m_reader(path)
{
    // By its content, as an SVG can have any name. One that Qt does not know by its first bytes it
    // may still read as an SVG, by its name.
    const QByteArray format = m_reader.format();
    if (!format.isEmpty() && !format.startsWith("svg"))
        return;
    m_buffer.setData(svgAlone(contentOf(path)));
    m_buffer.open(QIODevice::ReadOnly);
    m_reader.setDevice(&m_buffer);
    m_reader.setFormat("svg");
}

QByteArray svgAlone(const QByteArray &svg)
{
    QXmlStreamReader reader(svg);
    reader.setNamespaceProcessing(false); // every name and prefix stays as it is written
    QByteArray result;
    QXmlStreamWriter writer(&result);
    bool isSvg = false;
    while (!reader.atEnd()) {
        switch (reader.readNext()) {
        case QXmlStreamReader::StartElement: {
            const QStringView name = localName(reader.qualifiedName());
            if (!isSvg && name != "svg"_L1)
                return {};
            isSvg = true;
            const QXmlStreamAttributes attributes = reader.attributes();
            const auto isLink = [](const QXmlStreamAttribute &attribute) {
                return localName(attribute.qualifiedName()) == "href"_L1;
            };
            const bool isPicture = name == "image"_L1;
            if (isPicture && !std::ranges::all_of(attributes, [&](const auto &attribute) {
                    return !isLink(attribute) || isOwnPicture(attribute.value());
                })) {
                reader.skipCurrentElement();
                break;
            }
            writer.writeStartElement(reader.qualifiedName());
            for (const QXmlStreamAttribute &attribute : attributes) {
                if (isPicture || !isLink(attribute) || attribute.value().startsWith(u'#'))
                    writer.writeAttribute(attribute.qualifiedName(), attribute.value());
            }
            break;
        }
        case QXmlStreamReader::EndElement:
            writer.writeEndElement();
            break;
        case QXmlStreamReader::Characters:
            writer.writeCharacters(reader.text());
            break;
        default: // also a style sheet of another file, and what declares entities, which are
                 // resolved
            break;
        }
    }
    return reader.hasError() ? QByteArray() : result;
}

} // namespace highraven
