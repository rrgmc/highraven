#pragma once

namespace highraven
{

struct Event;

// Where the finished events go: the queues of the collectors.
class EventSink
{
public:
    virtual ~EventSink() = default;

    // Takes an event to send. True once it is safe, which is when it is on disk for every
    // collector.
    virtual bool send(const Event &event) = 0;
};

} // namespace highraven
