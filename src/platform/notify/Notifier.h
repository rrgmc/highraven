#pragma once

#include "protocol/Notice.h"

#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

namespace highraven
{

class AppPaths;

// What a notification offers beside its click, such as "Open in Claude". With no link there is
// none.
struct NoticeAction {
    QString text;
    QString link; // that this computer opens as it is

    bool isEmpty() const { return text.isEmpty() || link.isEmpty(); }
    bool operator==(const NoticeAction &) const = default;
};

// Shows notices the way the system does (docs/platforms.md, "Notifications"). Made in the main
// thread before its event loop runs; show(), withdraw() and setting() are then called from one
// other thread, since the system can take its time.
class Notifier
{
public:
    // What the user told the system about our notifications.
    enum class Setting {
        Unknown, // nothing yet, or it cannot be asked
        On,
        Off
    };
    using Clicked = std::function<void(const QString &sessionId)>;
    using Acted = std::function<void(const QString &sessionId, const QString &link)>;
    using Dismissed = std::function<void(const QString &name)>;
    // What a system has room for.
    enum class PictureShape {
        Strip, // as wide as the notification, below its text
        Square // small, beside its text
    };
    // The file of a picture to show with a notice, or nothing. Called in the thread of show(). The
    // system may take the file away, so each needs one of its own.
    using Picture = std::function<QString(const Notice &notice, PictureShape shape)>;

    virtual ~Notifier() = default;

    // The notice comes as it is, and is made into text here, at the last moment. On failure gives
    // false and says why in `error`. `name` is for withdraw(), and of none that shows now. The
    // action takes no room where the system has a place for it that is out of sight.
    virtual bool show(const Notice &notice, const NoticeAction &action, const QString &name,
                      QString *error) = 0;
    // Takes away those that still show, on the screen or in the system's list. Also those of an
    // earlier run, but not on Linux.
    virtual void withdraw(const QStringList &names) = 0;
    virtual Setting setting() = 0;

    // Called from any thread when the user clicks one. To be set before the event loop runs. Not
    // called on Windows, where a click opens the UI directly (SessionLink.h).
    void setClicked(Clicked clicked) { m_clicked = std::move(clicked); }
    // Called from any thread when the user chooses the action of one. To be set before the event
    // loop runs. Not called on Windows, which opens the link itself.
    void setActed(Acted acted) { m_acted = std::move(acted); }
    // Called from any thread when the user closes one, as far as the system tells: not when its
    // time is over, nor after withdraw(). To be set before the event loop runs.
    void setDismissed(Dismissed dismissed) { m_dismissed = std::move(dismissed); }
    // To be set before the event loop runs. Not called on Linux.
    void setPicture(Picture picture) { m_picture = std::move(picture); }

protected:
    void clicked(const QString &sessionId) const
    {
        if (m_clicked)
            m_clicked(sessionId);
    }
    void acted(const QString &sessionId, const QString &link) const
    {
        if (m_acted)
            m_acted(sessionId, link);
    }
    void dismissed(const QString &name) const
    {
        if (m_dismissed)
            m_dismissed(name);
    }
    QString picture(const Notice &notice, PictureShape shape) const
    {
        return m_picture ? m_picture(notice, shape) : QString();
    }

private:
    Clicked m_clicked;
    Acted m_acted;
    Dismissed m_dismissed;
    Picture m_picture;
};

// The system's own, for the UI: macOS wants the main program of an app bundle. Null when this copy
// shows none, and `whyNot` then says why.
std::unique_ptr<Notifier> systemNotifier(const AppPaths &paths, QString *whyNot);

// One per system; systemNotifier() calls it.
std::unique_ptr<Notifier> makeNotifier();

} // namespace highraven
