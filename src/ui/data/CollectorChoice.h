#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

#include <optional>

class QNetworkReply;
class QNetworkRequest;

namespace highraven
{

// One collector that the UI can show.
struct CollectorEntry {
    QString id;   // fixed, also when its name or address changes
    QString name; // for the user
    QUrl address; // "http://127.0.0.1:47611"

    bool operator==(const CollectorEntry &) const = default;
};

// Which collector the UI shows, and how to be let in (docs/design.md, "Finding and preferring").
// The whole UI shows one at a time. The client asks this for everything that depends on which
// collector it is, so several paired ones, over HTTPS, are another class behind this interface (M4)
// and nothing else changes.
class CollectorChoice : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // Those that can be chosen, the preferred one first.
    virtual QList<CollectorEntry> collectors() const = 0;
    // The one in use. None while there is nothing to connect to: see problem().
    virtual std::optional<CollectorEntry> current() const = 0;

    // Whether the best one that answers is used, or one chosen by hand.
    virtual bool isAutomatic() const = 0;
    virtual void choose(const QString &id) = 0;
    virtual void chooseAutomatically() = 0;

    // In words, why there is none, or what is wrong with the settings. Empty when all is well.
    virtual QString problem() const = 0;

    // Called before each new connection: the place to read the settings again, or to look for
    // another address.
    virtual void refresh() = 0;
    // How the connection to the current one went, for moving to another.
    virtual void reached() {}
    virtual void failed() {}

    // Puts what the current collector asks for into a request: the token, and its TLS settings.
    virtual void authorise(QNetworkRequest &request) const = 0;
    // A request that has just been sent, to check whom it reaches: connect to its sslErrors().
    virtual void watch(QNetworkReply * /*reply*/) const {}

signals:
    void changed(); // anything above, but for the connection
    // Another collector, or another address or token for the same one: connect again.
    void currentChanged();
};

} // namespace highraven
