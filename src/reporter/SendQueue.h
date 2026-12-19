#pragma once

#include <QDateTime>
#include <QFile>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <chrono>

namespace highraven
{

// The events that wait for one collector, on disk, oldest first. They outlive Reporter, however it
// ends.
//
// They are lines of JSON in numbered files, and a small file says how far they were sent. A file
// goes when all of it was. What a crash leaves behind can be sent twice, which a collector does not
// count twice, but is never lost.
class SendQueue
{
public:
    struct Limits {
        // Past either one the oldest events go first (docs/reporter.md, "Sending").
        qint64 bytes = 256 * 1024 * 1024;
        std::chrono::milliseconds age = std::chrono::days(30);
        qint64 fileBytes = 4 * 1024 * 1024;
    };

    // `folder` is the queue's own.
    SendQueue(const QString &folder, const Limits &limits);

    // Makes the folder, and finds what an earlier run left. Call it before the rest.
    bool open(QString *error);

    // True once the event is in the file.
    bool append(const QJsonObject &event, QString *error);

    // After the last event that was sent.
    struct Place {
        qint64 file = 0;
        qint64 offset = 0;
        qint64 lines = 0; // before it, in that file

        bool isAfter(const Place &other) const
        {
            return file > other.file || (file == other.file && offset > other.offset);
        }
    };
    struct Batch {
        QList<QJsonObject> events; // oldest first
        Place end;
        qsizetype lines = 0; // with those that are broken
    };
    // The oldest events, without taking them out. Empty when there are none.
    Batch next(qsizetype maxEvents, qint64 maxBytes);
    // Takes out a batch, the last one that next() gave.
    void remove(const Batch &batch);

    // Drops what is older than the limit. `now` is this machine's time.
    void dropOld(const QDateTime &now);

    // The events and bytes that wait.
    qint64 count() const;
    qint64 bytes() const;
    // How many were dropped, unsent, since open().
    qint64 dropped() const { return m_dropped; }

private:
    struct Part {
        qint64 number = 0;
        qint64 size = 0;
        qint64 lines = 0;
    };

    QString fileOf(qint64 number) const;
    bool startPart(QString *error);
    void dropTooMany();
    void removeFirstPart();
    void advance(const Place &place);
    void readPlace();
    void writePlace();

    QString m_folder;
    Limits m_limits;
    QList<Part> m_parts; // oldest first; the last one is being written
    QFile m_last;
    QFile m_placeFile;
    Place m_place;
    qint64 m_dropped = 0;
};

} // namespace highraven
