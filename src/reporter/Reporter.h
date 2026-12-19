#pragma once

#include "platform/core/InstanceLock.h"
#include "reporter/Intake.h"

#include <QObject>

#include <memory>

namespace highraven
{

// The resident app of every machine, with or without an icon.
class Reporter : public QObject
{
    Q_OBJECT

public:
    // `sink` handles the events, and must outlive this. Without one, Reporter takes none: the hooks
    // spool them until a version that can handle them runs.
    explicit Reporter(const AppPaths &paths, HandOverSink *sink = nullptr,
                      QObject *parent = nullptr);

    // Takes the lock of the data folder, then starts the work. Without the lock it does nothing.
    InstanceLock::Result start();
    QString errorString() const { return m_error; }

    // Where the events come in; null before start(), and without a sink.
    Intake *intake() const { return m_intake.get(); }

private:
    AppPaths m_paths;
    HandOverSink *m_sink;
    QString m_error;
    InstanceLock m_lock;
    std::unique_ptr<Intake> m_intake; // ends before the lock is given back
};

} // namespace highraven
