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
  // match, also in time_zone_from_string and time_zone_from_region.
  bool is_region(const std::string& id) const;

  Fmi::TimeZonePtr time_zone_from_string(const std::string& desc) const;
  Fmi::TimeZonePtr time_zone_from_region(const std::string& id) const;

 private:
  // Implementation hiding
  class Pimple;
  std::unique_ptr<Pimple> itsPimple;

};  // class TimeZones
}  // namespace Fmi

// ======================================================================
