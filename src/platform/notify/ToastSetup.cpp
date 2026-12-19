#include "platform/notify/ToastSetup.h"

#include "platform/channel/SessionLink.h"
#include "protocol/NoticeText.h"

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

QString xml(const Notice &notice)
{
    return u"<toast activationType=\"protocol\" launch=\"%1\"><visual>"
           "<binding template=\"ToastGeneric\"><text>%2</text><text>%3</text></binding>"
           "</visual></toast>"_s.arg(sessionLink(notice.sessionId).toHtmlEscaped(),
                                     noticeTitle(notice).toHtmlEscaped(),
                                     noticeBody(notice).toHtmlEscaped());
}

} // namespace highraven::toast
