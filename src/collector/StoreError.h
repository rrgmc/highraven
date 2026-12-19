#pragma once

#include <QString>

#include <stdexcept>

namespace highraven
{

// The database could not do what was asked: the disk is full, or the file is damaged. The
// collector's own code throws it through Board, and whoever called Board from the event loop
// catches it. Nothing was changed then, so the same request can be sent again.
class StoreError : public std::runtime_error
{
public:
    explicit StoreError(const QString &message) : std::runtime_error(message.toStdString()) {}
    QString message() const { return QString::fromUtf8(what()); }
};

} // namespace highraven
