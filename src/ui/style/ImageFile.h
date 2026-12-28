#pragma once

#include <QBuffer>
#include <QByteArray>
#include <QImageReader>
#include <QString>

namespace highraven
{

// Reads an image file that may be a stranger's, such as one of a project that was cloned. An SVG
// can name other files, and Qt would open them just to show it. On Windows one of them can be on a
// server, which gets a sign-in then. So an SVG is read without what it names outside of itself.
class ImageFile
{
public:
    explicit ImageFile(const QString &path);
    ImageFile(const ImageFile &) = delete;
    ImageFile &operator=(const ImageFile &) = delete;

    // Of nothing when the file is no image that can be read.
    QImageReader &reader() { return m_reader; }

private:
    QBuffer m_buffer; // outlives the reader
    QImageReader m_reader;
};

// `svg` with the pictures that it holds itself, and without other files. Empty when it is no SVG.
QByteArray svgAlone(const QByteArray &svg);

} // namespace highraven
