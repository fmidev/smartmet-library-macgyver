// ======================================================================
/*!
 * \file
 * \brief Implementation of the policy for POSIX TZ rule strings
 */
// ======================================================================

#include "PosixTimeZones.h"
#include "Exception.h"
#include <atomic>
#include <map>
#include <mutex>

#if defined(USE_OS_TZDB) && USE_OS_TZDB
// ptz.h has to use the types of the date library, as in tz.cpp
#undef HAS_CHRONO_20
#define HAS_CHRONO_20 0
#include "date_time/date/ptz.h"
#endif

namespace Fmi
{
namespace PosixTimeZones
{
namespace
{
std::atomic<Policy> current_policy{Policy::Disabled};

// The zones of the rules given to allow(), by the canonical form of the rule
std::mutex allowed_mutex;
std::map<std::string, const date::time_zone*> allowed_zones;

#if defined(USE_OS_TZDB) && USE_OS_TZDB
// The canonical form of a rule, empty if the string is not a valid rule. The length limit is
// the same as in date::time_zone::locate_posix_zone.
std::string canonical_rule(const std::string& theRule)
{
  if (theRule.empty() || theRule.size() > 128)
    return {};
  try
  {
    return Posix::time_zone{theRule}.name();
  }
  catch (...)
  {
    return {};
  }
}
#endif

}  // namespace

void set_policy(Policy thePolicy)
{
  current_policy.store(thePolicy);
}

Policy policy()
{
  return current_policy.load();
}

TimeZonePtr allow(const std::string& theRule)
{
  try
  {
#if defined(USE_OS_TZDB) && USE_OS_TZDB
    const auto* zone = date::time_zone::locate_posix_zone(theRule);
    if (zone == nullptr)
      throw Fmi::Exception(BCP, "Not a valid POSIX time zone rule: '" + theRule + "'");

    std::lock_guard<std::mutex> lock(allowed_mutex);
    allowed_zones[zone->name()] = zone;  // the name is the canonical form of the rule
    return zone;
#else
    throw Fmi::Exception(BCP, "POSIX time zone rules are not supported on this platform");
#endif
  }
  catch (...)
  {
    throw Fmi::Exception::Trace(BCP, "Operation failed!");
  }
}

const date::time_zone* find(const std::string& theRule)
{
#if defined(USE_OS_TZDB) && USE_OS_TZDB
  switch (policy())
  {
    case Policy::Disabled:
      return nullptr;
    case Policy::Any:
      return date::time_zone::locate_posix_zone(theRule);
    case Policy::Listed:
    {
      // Canonicalize without creating a zone, so that rejected rules consume nothing
      const auto rule = canonical_rule(theRule);
      if (rule.empty())
        return nullptr;
      std::lock_guard<std::mutex> lock(allowed_mutex);
      auto it = allowed_zones.find(rule);
      return (it == allowed_zones.end() ? nullptr : it->second);
    }
  }
#endif
  return nullptr;
}

}  // namespace PosixTimeZones
}  // namespace Fmi

// ======================================================================
