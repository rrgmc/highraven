#pragma once

#include <QObject>
#include <QString>

#include <memory>

namespace highraven
{

// Reads what the user types in a terminal, or what a script pipes in, while the event loop goes on:
// the commands for pairing have to hear from the other machine meanwhile.
class LineReader : public QObject
{
    Q_OBJECT

public:
    explicit LineReader(QObject *parent = nullptr);
    ~LineReader() override;

    // Reads the next line of stdin, for one line(). Does nothing while it is reading already.
    void ask();

signals:
    void line(const QString &text); // without the spaces around it
    void ended();                   // there is no more to read

private:
    struct Shared;

    // The thread that reads cannot be stopped, so it may outlive this object.
    std::shared_ptr<Shared> m_shared;
    bool m_isReading = false;
};

} // namespace highraven
