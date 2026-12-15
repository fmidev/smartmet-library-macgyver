// ======================================================================
/*!
 * \file
 * \brief Interface of TimeZones class
 */
// ======================================================================

#pragma once

#include "LocalDateTime.h"
#include <memory>
#include <string>
#include <vector>

namespace Fmi
{
class TimeZones
{
 public:
  ~TimeZones();
  TimeZones();
  TimeZones& operator=(const TimeZones& other) = delete;
  TimeZones(const TimeZones& other) = delete;

  std::vector<std::string> region_list() const;

  // True if the name is a known region. time_zone_from_string returns UTC for unknown names,
  // use this to report invalid names given in requests.
  //
  // Region names are matched case insensitively (gmt, europe/helsinki) if there is no exact
  // match, also in time_zone_from_string and time_zone_from_region. utctime is accepted as
  // an alias of UTC, but is not listed in region_list.
  bool is_region(const std::string& id) const;

  // The time zone name given in a request with client aliases replaced by their canonical
  // names (case insensitively): local -> localtime (the keyword for the time zone of each
  // location, which callers resolve themselves) and utctime -> UTC. Other names are returned
  // unchanged. Call this where the tz option of a request is read.
  static std::string canonical_name(const std::string& name);

  Fmi::TimeZonePtr time_zone_from_string(const std::string& desc) const;
  Fmi::TimeZonePtr time_zone_from_region(const std::string& id) const;

 private:
  // Implementation hiding
  class Pimple;
  std::unique_ptr<Pimple> itsPimple;

};  // class TimeZones
}  // namespace Fmi

// ======================================================================
