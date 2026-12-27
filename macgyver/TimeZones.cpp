// ======================================================================
/*!
 * \brief Implementation of class TimeZones
 */
// ======================================================================

#include "TimeZones.h"
#include "DateTime.h"
#include "Exception.h"
#include "LocalDateTime.h"
#include "PosixTimeZones.h"
#include "StringConversion.h"
#include <memory>
#include <unordered_map>
#include <utility>

using namespace std;

namespace Fmi
{
// ----------------------------------------------------------------------
/*!
 * \brief Implementation hiding pimple
 */
// ----------------------------------------------------------------------

class TimeZones::Pimple
{
 public:
  Pimple() : itsRegions(date::get_tzdb())
  {
    try
    {
      // Create all known timezones once for better access speed later on.
      auto regions = date_time::TimeZonePtr::get_region_list();
      for (const auto& id : regions)
      {
        date_time::TimeZonePtr ptr(id);
        if (!ptr)
          throw Fmi::Exception(BCP, "Unknown timezone definition").addParameter("ID", id);

        itsKnownZones[id] = ptr;
        // The first region wins should two names differ only by case
        itsLowerCaseZones.emplace(Fmi::ascii_tolower_copy(id), ptr);
      }

      // Aliases used by existing clients. They are not listed as regions.
      auto utc = itsKnownZones.find("UTC");
      if (utc != itsKnownZones.end())
        itsLowerCaseZones.emplace("utctime", utc->second);
    }
    catch (...)
    {
      throw Fmi::Exception::Trace(BCP, "Operation failed!");
    }
  }

  // Exact name first, then case insensitively (gmt, europe/helsinki etc). Null if unknown.
  const Fmi::TimeZonePtr* find(const string& id) const
  {
    auto exact = itsKnownZones.find(id);
    if (exact != itsKnownZones.end())
      return &exact->second;

    auto lower = itsLowerCaseZones.find(Fmi::ascii_tolower_copy(id));
    if (lower != itsLowerCaseZones.end())
      return &lower->second;

    return nullptr;
  }

  const date::tzdb& itsRegions;
  std::unordered_map<std::string, Fmi::TimeZonePtr> itsKnownZones;
  std::unordered_map<std::string, Fmi::TimeZonePtr> itsLowerCaseZones;
};

// ----------------------------------------------------------------------
/*!
 * \brief Destructor
 */
// ----------------------------------------------------------------------

TimeZones::~TimeZones() = default;
// ----------------------------------------------------------------------
/*!
 * \brief Default constructor
 */
// ----------------------------------------------------------------------

TimeZones::TimeZones() : itsPimple(new Pimple()) {}
// ----------------------------------------------------------------------
/*!
 * \brief List the known databases
 */
// ----------------------------------------------------------------------

vector<string> TimeZones::region_list() const
{
  try
  {
    return date_time::TimeZonePtr::get_region_list();
  }
  catch (...)
  {
    throw Fmi::Exception::Trace(BCP, "Operation failed!");
  }
}
// ----------------------------------------------------------------------
/*!
 * \brief Test whether the name is a known region
 */
// ----------------------------------------------------------------------

bool TimeZones::is_region(const string& id) const
{
  return itsPimple->find(id) != nullptr;
}

// ----------------------------------------------------------------------
/*!
 * \brief Replace client aliases of a requested time zone by canonical names
 */
// ----------------------------------------------------------------------

string TimeZones::canonical_name(const string& name)
{
  const auto lower = Fmi::ascii_tolower_copy(name);
  if (lower == "local")
    return "localtime";
  if (lower == "utctime")
    return "UTC";
  return name;
}

// ----------------------------------------------------------------------
/*!
 * \brief Create a time zone given a region name
 */
// ----------------------------------------------------------------------

Fmi::TimeZonePtr TimeZones::time_zone_from_region(const string& id) const
{
  try
  {
    const auto* value = itsPimple->find(id);
    if (value != nullptr)
      return *value;

    throw Fmi::Exception(BCP, "TimeZones does not recognize region '" + id + "'");
  }
  catch (...)
  {
    throw Fmi::Exception::Trace(BCP, "Operation failed!");
  }
}

// ----------------------------------------------------------------------
/*!
 * \brief Create a time zone given a string (region name or posix description)
 */
// ----------------------------------------------------------------------

Fmi::TimeZonePtr TimeZones::time_zone_from_string(const string& desc) const
{
  try
  {
    // Try region name at first
    const auto* value = itsPimple->find(desc);
    if (value != nullptr)
      return *value;

    // A POSIX TZ rule string such as "EET-2EEST,M3.5.0/3,M10.5.0/4" if Fmi::PosixTimeZones
    // accepts it. Throws if the policy is Any and the limit of distinct POSIX time zones has
    // been reached.
    if (const auto* zone = Fmi::PosixTimeZones::find(desc))
      return zone;

    // Unknown names fall back to UTC
    return {};
  }
  catch (...)
  {
    throw Fmi::Exception::Trace(BCP, "Operation failed!");
  }
}

}  // namespace Fmi
