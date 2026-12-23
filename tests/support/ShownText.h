#pragma once

#include <QString>
#include <QTextDocument>

namespace highraven::testing
{

// What a tooltip or a label that looks for HTML shows of a text. A character that is no text, such
// as an image, stays in it as one that the text did not have.
inline QString shownBy(const QString &text)
{
    if (!Qt::mightBeRichText(text))
        return text;
    QTextDocument document;
    document.setHtml(text);
    return document.toPlainText();
}

} // namespace highraven::testing
