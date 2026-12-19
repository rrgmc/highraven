// Native notifications, for the M0 tray probe. A click must name the session it was shown for.
#pragma once
#include <QString>
#include <functional>
#include <memory>

class Notifier {
public:
    virtual ~Notifier() = default;
    virtual void show(const QString &session, const QString &title, const QString &body) = 0;
    virtual QString status() = 0;               // whether the system lets them show
    std::function<void(const QString &)> clicked; // the session, when the click comes to this process
    std::function<void(const QString &)> log;
};
std::unique_ptr<Notifier> makeNotifier();
#ifdef __APPLE__
void makeAccessoryApp(); // gives a program without a GUI an NSApplication with no icon
#endif
void allowForeground(qint64 pid); // lets another process of ours come to the front
