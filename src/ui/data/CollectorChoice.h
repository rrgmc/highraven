#pragma once

#include <QList>
#include <QObject>
#include <QString>

#include <optional>

namespace highraven
{

class CollectorWatch;
class PinnedClient;

// One collector that the UI can show.
struct CollectorEntry {
    QString id;      // fixed, also when its name or address changes
    QString name;    // for the user
    QString address; // "192.0.2.7:47611", where it answered last; empty when nobody knows
    bool isAnswering = false;
    QString problem; // in words, when it does not answer, or does not let us in
    bool isMain = false;

    bool operator==(const CollectorEntry &) const = default;
};

// Which collector the UI shows, and how to reach it (docs/design.md, "The main collector"). The
// whole UI shows one at a time.
class CollectorChoice : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // Those that can be chosen, the main one first.
    virtual QList<CollectorEntry> collectors() const = 0;
    // The one in use. None while there is nothing to connect to: see problem(). It may be one that
    // does not answer, when none does.
    virtual std::optional<CollectorEntry> current() const = 0;

    // The one that could be used while the main one is away, once the user says so. None while
    // there is nothing to ask.
    virtual std::optional<CollectorEntry> offered() const { return std::nullopt; }
    // The user's yes, for all programs of this computer, until the main one is back. Gives what
    // went wrong, or nothing.
    virtual QString useInstead(const QString &id) = 0;
    // Back to the main one, whether it answers or not. Takes back the two others.
    virtual QString useMain() = 0;
    // Only for this program, until it ends, while the main one goes on for the others.
    virtual void choose(const QString &id) = 0;
    // Whether none is chosen like that.
    virtual bool isAutomatic() const = 0;

    // In words, why there is none, or what is wrong with the list. Empty when all is well.
    virtual QString problem() const = 0;

    // Sends requests to one of them, with the address, the token and the check of its key. Null
    // when it is not known. Only for now: do not keep it.
    virtual PinnedClient *client(const QString &id) = 0;
    PinnedClient *client()
    {
        const auto now = current();
        return now ? client(now->id) : nullptr;
    }

    // The paired collectors behind it, for the dialogs that change them. Null when there are none
    // of that kind, as in tests.
    virtual CollectorWatch *watch() { return nullptr; }

    // What this computer calls itself to a collector. Empty when not known, as in tests.
    virtual QString machine() const { return {}; }

    // The user asks: look now who answers.
    virtual void lookNow() {}
    // While paused nothing looks, and none is offered.
    virtual void setPaused(bool /*paused*/) {}
    // The connection to the current one was lost, or refused.
    virtual void failed() {}

signals:
    void changed(); // anything above
    // Another collector, or another token for the same one: connect again.
    void currentChanged();
    // The current one is found, after it was not: no need to wait for the next attempt.
    void currentAnswers();
};

} // namespace highraven
