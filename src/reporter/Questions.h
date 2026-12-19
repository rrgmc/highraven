#pragma once

#include <QString>

namespace highraven
{

// The question that a reply ends with, as one line without local paths, or empty: the last sentence
// of its last line, when that ends in "?". A reply that ends with code asks nothing.
QString replyQuestion(const QString &reply);

} // namespace highraven
