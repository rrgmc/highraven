#include "dialogs/PlainText.h"

#include <QTextDocument> // Qt::mightBeRichText()

namespace highraven::dialogs
{

QString plainToolTip(const QString &text)
{
    if (!Qt::mightBeRichText(text))
        return text;
    // As <br>, because a line break at the start or the end of the paragraph would be lost.
    return QStringLiteral("<p style=\"margin:0; white-space:pre-wrap\">%1</p>")
        .arg(text.toHtmlEscaped().replace(QLatin1Char('\n'), QLatin1String("<br>")));
}

} // namespace highraven::dialogs
