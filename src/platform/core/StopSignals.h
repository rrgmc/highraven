#pragma once

#include <QObject>

#include <memory>

namespace highraven
{

// Tells when the system or a terminal asks the program to stop: SIGTERM, SIGINT or SIGHUP, or on
// Windows Ctrl+C, Ctrl+Break and the closing of the console. Qt does not turn any of them into a
// clean exit. The same signal a second time, while the program is still stopping, ends it at once
// (not on Windows). Make one at most, in the main thread, after the application object.
class StopSignals : public QObject
{
    Q_OBJECT

public:
    explicit StopSignals(QObject *parent = nullptr);
    ~StopSignals() override;

signals:
    void stopRequested();

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace highraven
