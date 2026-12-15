// ======================================================================
/*!
 * \file
 * \brief Regression tests for Fmi::TimeZones
 */
// ======================================================================

#include "StringConversion.h"
#include "TimeZones.h"
#include <boost/lexical_cast.hpp>
#include <regression/tframe.h>
#include <iostream>
#include <map>
#include <string>
#include <utility>
#include <vector>

using namespace std;
using namespace Fmi::date_time;

static Fmi::TimeZones timezones;

namespace TimeZonesTest
{
// ----------------------------------------------------------------------
/*
 * Test region list
 */
// ----------------------------------------------------------------------

void region_list()
{
  using boost::lexical_cast;

  vector<string> lst = timezones.region_list();
  if (lst.size() < 460)
    TEST_FAILED("There should at least 460 regions, not " + lexical_cast<string>(lst.size()));

  if (lst.front() != "Africa/Abidjan")
    TEST_FAILED("First region should be Africa/Abidjan");

  if (lst.back() != "Zulu")
    TEST_FAILED("Last region should be Zulu, not " + lst.back());

  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*
 * Test is_region: requests can validate a time zone name before using
 * time_zone_from_string, which falls back to UTC for unknown names
 */
// ----------------------------------------------------------------------

void is_region()
{
  if (!timezones.is_region("Europe/Helsinki"))
    TEST_FAILED("Europe/Helsinki should be a known region");
  if (!timezones.is_region("UTC"))
    TEST_FAILED("UTC should be a known region");
  if (timezones.is_region("Europe/Helsingki"))
    TEST_FAILED("Europe/Helsingki should not be a known region");
  if (timezones.is_region(""))
    TEST_FAILED("An empty name should not be a known region");
  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*
 * Test that region names are accepted also when only the case differs
 */
// ----------------------------------------------------------------------

void case_insensitive_region()
{
  for (const auto* name : {"gmt", "Gmt", "utc", "europe/helsinki", "EUROPE/HELSINKI", "eet",
                           "america/new_york"})
    if (!timezones.is_region(name))
      TEST_FAILED(string(name) + " should be a known region");

  if (timezones.is_region("europe/helsingki"))
    TEST_FAILED("europe/helsingki should not be a known region");

  // The canonical zone is returned, not UTC
  auto tz1 = timezones.time_zone_from_string("europe/helsinki");
  if (!tz1 || tz1->name() != "Europe/Helsinki")
    TEST_FAILED("europe/helsinki should be Europe/Helsinki, not " +
                (tz1 ? tz1->name() : string("null")));

  auto tz2 = timezones.time_zone_from_region("EUROPE/HELSINKI");
  if (tz2->name() != "Europe/Helsinki")
    TEST_FAILED("EUROPE/HELSINKI should be Europe/Helsinki, not " + tz2->name());

  auto tz3 = timezones.time_zone_from_string("gmt");
  if (!tz3 || tz3->name() != "GMT")
    TEST_FAILED("gmt should be GMT, not " + (tz3 ? tz3->name() : string("null")));

  // An exact match is preferred
  auto tz4 = timezones.time_zone_from_string("EET");
  if (!tz4 || tz4->name() != "EET")
    TEST_FAILED("EET should be EET, not " + (tz4 ? tz4->name() : string("null")));

  // utctime is an alias of UTC used by clients, a typo such as utz is not accepted
  for (const auto* name : {"utctime", "UTCtime"})
  {
    if (!timezones.is_region(name))
      TEST_FAILED(string(name) + " should be accepted as an alias of UTC");
    auto tz5 = timezones.time_zone_from_string(name);
    if (!tz5 || tz5->name() != "UTC")
      TEST_FAILED(string(name) + " should be UTC, not " + (tz5 ? tz5->name() : string("null")));
  }
  if (timezones.is_region("utz"))
    TEST_FAILED("utz should not be a known region");

  // Client aliases are replaced by canonical names, other names are kept as is
  const std::vector<std::pair<string, string>> canonical = {{"local", "localtime"},
                                                            {"Local", "localtime"},
                                                            {"localtime", "localtime"},
                                                            {"utctime", "UTC"},
                                                            {"UTCTIME", "UTC"},
                                                            {"utz", "utz"},
                                                            {"Europe/Helsinki", "Europe/Helsinki"}};
  for (const auto& [name, expected] : canonical)
  {
    const auto result = Fmi::TimeZones::canonical_name(name);
    if (result != expected)
      TEST_FAILED("canonical_name(" + name + ") should be " + expected + ", not " + result);
  }

  // No two regions may differ only by case, the case insensitive match would be ambiguous.
  // Aliases are not listed as regions.
  std::map<string, string> seen;
  for (const auto& region : timezones.region_list())
  {
    if (Fmi::ascii_tolower_copy(region) == "utctime")
      TEST_FAILED("The alias utctime should not be listed as a region");
    auto res = seen.emplace(Fmi::ascii_tolower_copy(region), region);
    if (!res.second && res.first->second != region)
      TEST_FAILED("Regions " + res.first->second + " and " + region + " differ only by case");
  }

  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*
 * Test time_zone_from_region
 */
// ----------------------------------------------------------------------

void time_zone_from_region()
{
  using boost::lexical_cast;
  using Fmi::TimeZonePtr;

  Fmi::TimeZonePtr tz = timezones.time_zone_from_region("Europe/Helsinki");
  LocalDateTime ldt1(DateTime(Date(2024, Feb, 7), TimeDuration(0, 0, 0)), tz);
  LocalDateTime ldt2(DateTime(Date(2024, Jun, 7), TimeDuration(0, 0, 0)), tz);

  if (tz->name() != "Europe/Helsinki")
    TEST_FAILED("Europe/Helsinki region should be Europe/Helsinki, not " + tz->name());
  if (ldt2.abbrev() != "EEST")
    TEST_FAILED("Europe/Helsinki dst_zone_abbrev should be EEST, not " + ldt2.abbrev());
  if (ldt1.abbrev() != "EET")
    TEST_FAILED("Europe/Helsinki std_zone_abbrev should be EET, not " + ldt1.abbrev());

// FIXME: not supported currently
#if 0
  string val;

  if ("2000-Mar-26 03:00:00" != (val = lexical_cast<string>(tz->dst_local_start_time(2000))))
    TEST_FAILED("dst_local_start_time should be 2000-Mar-26 03:00:00, not " + val);
  if ("2000-Oct-29 04:00:00" != (val = lexical_cast<string>(tz->dst_local_end_time(2000))))
    TEST_FAILED("dst_local_end_time should be 2000-Oct-29 04:00:00, not " + val);
  if ("02:00:00" != (val = lexical_cast<string>(tz->base_utc_offset())))
    TEST_FAILED("base_utc_offset should be 02:00:00, not " + val);
  if ("01:00:00" != (val = lexical_cast<string>(tz->dst_offset())))
    TEST_FAILED("dst_offset should be 01:00:00, not " + val);
#endif
  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*
 * Test time_zone_from_string
 */
// ----------------------------------------------------------------------

void time_zone_from_string()
{
  using boost::lexical_cast;
  using Fmi::TimeZonePtr;

  // UTC

  Fmi::DateTime time(Date(2024, Jan, 1), TimeDuration(0, 0, 0));

  {
    string posix = "UTC";
    string expected = "UTC";

    Fmi::TimeZonePtr tz = timezones.time_zone_from_string("UTC");
    Fmi::LocalDateTime ldt(time, tz);

    if (ldt.abbrev() != expected)
      TEST_FAILED("UTC string should be " + expected + ", not " + tz->name());
  }

  // Helsinki
  {
    string region = "Europe/Helsinki";
    string posix = "EET";

    Fmi::TimeZonePtr tz1 = timezones.time_zone_from_string(region);
    if (tz1->name() != region)
      TEST_FAILED(region + " string should be " + posix + ", not " + tz1->name());

    Fmi::TimeZonePtr tz2 = timezones.time_zone_from_string(posix);
    LocalDateTime ldt2(time, tz2);
    if (ldt2.abbrev() != posix)
      TEST_FAILED(posix + " string should be " + posix + ", not " + ldt2.abbrev());
  }

  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * The actual test suite
 */
// ----------------------------------------------------------------------

class tests : public tframe::tests
{
  virtual const char* error_message_prefix() const { return "\n\t"; }
  void test(void)
  {
    TEST(region_list);
    TEST(is_region);
    TEST(case_insensitive_region);
    TEST(time_zone_from_region);
    TEST(time_zone_from_string);
  }
};

}  // namespace TimeZonesTest

//! The main program
int main(void)
{
  using namespace std;
  cout << endl << "TimeZones" << endl << "===============" << endl;
  TimeZonesTest::tests t;
  return t.run();
}

// ======================================================================
