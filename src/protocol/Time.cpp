#include "protocol/Time.h"

#include <optional>

namespace highraven
{

using namespace std::chrono;

namespace
{

// Takes `digits` digits from the front of `text`.
std::optional<int> takeNumber(QStringView &text, int digits)
{
    if (text.size() < digits)
        return std::nullopt;
    int value = 0;
    for (int i = 0; i < digits; ++i) {
        const char16_t c = text[i].unicode();
        if (c < u'0' || c > u'9')
            return std::nullopt;
        value = value * 10 + (c - u'0');
    }
    text = text.sliced(digits);
    return value;
}

bool takeOneOf(QStringView &text, QStringView allowed)
{
    if (text.isEmpty() || !allowed.contains(text.front()))
        return false;
    text = text.sliced(1);
    return true;
}

// Two numbers with `between` between them, such as "10:30".
bool takePair(QStringView &text, QStringView between, int &first, int &second)
{
    const auto a = takeNumber(text, 2);
    if (!a || !takeOneOf(text, between))
        return false;
    const auto b = takeNumber(text, 2);
    if (!b)
        return false;
    first = *a;
    second = *b;
    return true;
}

} // namespace

QString timeToText(Time time)
{
    if (!isSet(time))
        return {};
    const auto midnight = floor<days>(time);
    const year_month_day date(midnight);
    const hh_mm_ss clock(time - midnight);
    return QString::asprintf(
        "%04d-%02u-%02uT%02d:%02d:%02d.%03dZ", static_cast<int>(date.year()),
        static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()),
        static_cast<int>(clock.hours().count()), static_cast<int>(clock.minutes().count()),
        static_cast<int>(clock.seconds().count()), static_cast<int>(clock.subseconds().count()));
}

Time timeFromText(QStringView text)
{
    int monthNumber = 0;
    int dayNumber = 0;
    int hour = 0;
    int minute = 0;
    const auto yearNumber = takeNumber(text, 4);
    if (!yearNumber || !takeOneOf(text, u"-") || !takePair(text, u"-", monthNumber, dayNumber) ||
        !takeOneOf(text, u"Tt ") || !takePair(text, u":", hour, minute) || !takeOneOf(text, u":"))
        return kNoTime;
    const auto second = takeNumber(text, 2);
    if (!second)
        return kNoTime;

    int milli = 0;
    if (takeOneOf(text, u".")) {
        int read = 0;
        while (const auto digit = takeNumber(text, 1)) {
            if (++read <= 3)
                milli = milli * 10 + *digit;
        }
        if (read == 0)
            return kNoTime;
        for (; read < 3; ++read)
            milli *= 10;
    }

    minutes offset{0};
    if (!takeOneOf(text, u"Zz")) {
        const bool west = text.startsWith(u'-');
        int offsetHours = 0;
        int offsetMinutes = 0;
        if (!takeOneOf(text, u"+-") || !takePair(text, u":", offsetHours, offsetMinutes) ||
            offsetHours > 23 || offsetMinutes > 59)
            return kNoTime;
        offset = hours(offsetHours) + minutes(offsetMinutes);
        if (west)
            offset = -offset;
    }

    const year_month_day date(year(*yearNumber), month(static_cast<unsigned>(monthNumber)),
                              day(static_cast<unsigned>(dayNumber)));
    // 60 is a leap second, which the systems' clocks do not have: it reads as the next second.
    if (!text.isEmpty() || !date.ok() || hour > 23 || minute > 59 || *second > 60)
        return kNoTime;
    return Time(sys_days(date)) + hours(hour) + minutes(minute) + seconds(*second) +
           milliseconds(milli) - offset;
}

} // namespace highraven
