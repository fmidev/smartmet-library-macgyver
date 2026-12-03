#pragma once

#include <cstdlib>
#include <optional>
#include <string>

#include <iostream>

namespace Fmi
{
namespace date_time
{

namespace parser
{
    struct date_members_t
    {
        unsigned year;
        unsigned month;
        unsigned mday;
    };

    struct seconds_members_t
    {
        unsigned seconds = 0;
        std::string frac_sec;

        operator double() const
        {
            return seconds + (frac_sec.empty() ? 0 : std::stod("0." + frac_sec));
        }
    };

    struct duration_members_t
    {
        int sign = 0;
        unsigned hours = 0;
        unsigned minutes = 0;
        std::optional<seconds_members_t> seconds;

        int get_hours() const
        {
            return sign * int(hours);
        }

        int get_minutes() const
        {
            return sign * int(minutes);
        }

        int get_seconds() const
        {
            return seconds ? sign * seconds->seconds : 0;
        }

        int get_mks() const
        {
            if (!seconds)
                return 0;
            // Exact conversion of the first six decimals: floating point arithmetics
            // followed by truncation would lose a microsecond for some values
            std::string frac = seconds->frac_sec.substr(0, 6);
            frac.resize(6, '0');
            return sign * std::stoi(frac);
        }
    };

    struct time_zone_offset_members_t
    {
        char sign;
        unsigned hours;
        unsigned minutes;

        int get_offset_minutes() const
        {
            switch (sign)
            {
                case '-':
                    return -1 * (hours * 60 + minutes);
                case '+':
                    return hours * 60 + minutes;
                default:
                    return 0;
            }
        }
    };

    struct date_time_members_t
    {
        date_members_t date{};
        std::optional<duration_members_t> time;
        std::optional<time_zone_offset_members_t> tz_offset;

        unsigned hours() const
        {
            return time ? time->hours : 0;
        }

        unsigned minutes() const
        {
            return time ? time->minutes : 0;
        }

        unsigned seconds() const
        {
            return time ? time->get_seconds() : 0;
        }

        unsigned mks() const
        {
            return time ? time->get_mks() : 0;
        }

        int offset_hours() const
        {
            return tz_offset ? tz_offset->hours : 0;
        }

        int offset_minutes() const
        {
            return tz_offset ? tz_offset->minutes : 0;
        }
    };

} // namespace parser
} // namespace date_time
} // namespace Fmi
