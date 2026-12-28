#include "platform/notify/ToastSetup.h"

#include "platform/channel/SessionLink.h"
#include "protocol/NoticeText.h"

#include <QCryptographicHash>
#include <QUrl>

namespace highraven::toast
{

using namespace Qt::StringLiterals;

const QString kAppId = u"RangelReale.HighRaven"_s;
const QString kGroup = u"notices"_s;

namespace
{

// As a text of XML. That has no place for most control characters, escaped or not: Windows would
// refuse the whole toast for one.
QString escaped(const QString &text)
{
    QString kept;
    const QList<uint> characters = text.toUcs4(); // which replaces half a pair of surrogates
    for (const uint c : characters) {
        const bool isXml =
            c < 0x20 ? c == '\t' || c == '\n' || c == '\r' : c != 0xfffe && c != 0xffff;
        if (isXml)
            kept += QChar::fromUcs4(c);
    }
    return kept.toHtmlEscaped();
}

// A toast that says nothing of it makes the usual sound.
QString audio(const QString &sound)
{
    const QString name = knownSound(sound);
    if (name.isEmpty())
        return u"<audio silent=\"true\"/>"_s;
    return name == kDefaultSound ? QString() : u"<audio src=\"ms-winsoundevent:%1\"/>"_s.arg(name);
}

} // namespace

QString tag(const QString &name)
{
    const QByteArray hash = QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Sha256);
    return QString::fromLatin1(hash.toHex().first(16));
}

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

QString xml(const Notice &notice, const NoticeAction &action, const QString &picture,
            const QString &sound)
{
    const NoticeLines lines = noticeLines(notice, !picture.isEmpty());
    QString parts;
    for (const QString &line : {lines.title, lines.subtitle, lines.text}) {
        if (!line.isEmpty())
            parts += u"<text>%1</text>"_s.arg(escaped(line));
    }
    if (!picture.isEmpty()) {
        parts += u"<image placement=\"appLogoOverride\" src=\"%1\"/>"_s.arg(
            QUrl::fromLocalFile(picture).toString(QUrl::FullyEncoded).toHtmlEscaped());
    }
    QString actions;
    if (!action.isEmpty()) {
        actions = u"<actions><action placement=\"contextMenu\" activationType=\"protocol\" "
                  "content=\"%1\" arguments=\"%2\"/></actions>"_s.arg(escaped(action.text),
                                                                      escaped(action.link));
    }
    return u"<toast activationType=\"protocol\" launch=\"%1\"><visual>"
           "<binding template=\"ToastGeneric\">%2</binding></visual>%3%4</toast>"_s.arg(
               sessionLink(notice.sessionId).toHtmlEscaped(), parts, audio(sound), actions);
}

} // namespace highraven::toast
