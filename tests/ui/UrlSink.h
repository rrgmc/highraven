#pragma once

#include <QDesktopServices>
#include <QObject>
#include <QUrl>

namespace highraven::testing
{

// Takes the links that the program opens, so that a test starts no browser and no app.
class UrlSink : public QObject
{
    Q_OBJECT

public:
    UrlSink()
    {
        for (const char *scheme : {"https", "claude"})
            QDesktopServices::setUrlHandler(scheme, this, "take");
    }
    ~UrlSink() override
    {
        for (const char *scheme : {"https", "claude"})
            QDesktopServices::unsetUrlHandler(scheme);
    }

    QUrl opened;

public slots:
    void take(const QUrl &url) { opened = url; }
};

} // namespace highraven::testing
