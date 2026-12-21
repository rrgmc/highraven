#include "platform/notify/ToastSetup.h"

#include "platform/channel/SessionLink.h"
#include "protocol/NoticeText.h"

#include <QUrl>

namespace highraven::toast
{

using namespace Qt::StringLiterals;

const QString kAppId = u"RangelReale.HighRaven"_s;

bool registerApp(UserRegistry &registry, const QString &uiProgram, QString *error)
{
    const QString classes = u"Software\\Classes\\"_s;
    const QString link = classes + u"highraven"_s;
    const QString program = QString(uiProgram).replace(u'/', u'\\');
    return registry.setText(classes + u"AppUserModelId\\"_s + kAppId, u"DisplayName"_s,
                            u"High Raven"_s, error) &&
           registry.setText(link, {}, u"URL:High Raven"_s, error) &&
           registry.setText(link, u"URL Protocol"_s, u""_s, error) &&
           registry.setText(link + u"\\shell\\open\\command"_s, {},
                            u"\"%1\" \"%2\""_s.arg(program, u"%1"_s), error);
}

QString xml(const Notice &notice, const QString &strip)
{
    QString parts = u"<text>%1</text>"_s.arg(noticeTitle(notice).toHtmlEscaped());
    if (const QString about = noticeAbout(notice); !about.isEmpty())
        parts += u"<text>%1</text>"_s.arg(about.toHtmlEscaped());
    if (!strip.isEmpty()) {
        // Below the text, as wide as the toast. Its pills name the place.
        parts += u"<image src=\"%1\"/>"_s.arg(
            QUrl::fromLocalFile(strip).toString(QUrl::FullyEncoded).toHtmlEscaped());
    } else if (const QString place = noticePlace(notice); !place.isEmpty()) {
        parts += u"<text placement=\"attribution\">%1</text>"_s.arg(place.toHtmlEscaped());
    }
    return u"<toast activationType=\"protocol\" launch=\"%1\"><visual>"
           "<binding template=\"ToastGeneric\">%2</binding></visual></toast>"_s.arg(
               sessionLink(notice.sessionId).toHtmlEscaped(), parts);
}

} // namespace highraven::toast
