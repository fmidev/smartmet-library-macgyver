// ======================================================================
/*!
 * \file
 * \brief Regression tests for time zones given as POSIX TZ rule strings
 *
 * A separate program, since the last test fills the process wide table of
 * POSIX time zones up to its limit.
 */
// ======================================================================

#include "PosixTimeZones.h"
#include "TimeZoneFactory.h"
#include "TimeZones.h"
#include "date_time/LocalDateTime.h"
#include <regression/tframe.h>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

using namespace std;
using namespace Fmi::date_time;

namespace PosixTimeZoneTest
{
Fmi::TimeZones timezones;

const string eet = "EET-2EEST,M3.5.0/3,M10.5.0/4";

// 2026-01-15 12:00 and 2026-07-01 12:00 UTC
const std::time_t winter = 1768478400;
const std::time_t summer = 1782907200;

long offset_at(const Fmi::TimeZonePtr& tz, std::time_t t)
{
  return static_cast<long>(LocalDateTime(from_time_t(t), tz).offset().total_seconds());
}

bool throws(const std::function<void()>& theFunction)
{
  try
  {
    theFunction();
  }
  catch (...)
  {
    return true;
  }
  return false;
}

// ----------------------------------------------------------------------
/*!
 * \brief By default POSIX rules are not accepted as time zone names
 *
 * The local time zone given by TZ may still be a POSIX rule.
 */
// ----------------------------------------------------------------------

void policy_disabled()
{
  using Fmi::PosixTimeZones::Policy;
  if (Fmi::PosixTimeZones::policy() != Policy::Disabled)
    TEST_FAILED("POSIX rules should be disabled by default");

  if (timezones.time_zone_from_string(eet)->name() != "UTC")
    TEST_FAILED("TimeZones should fall back to UTC for a POSIX rule when they are disabled");
  if (!throws([] { Fmi::TimeZonePtr tz(eet); }))
    TEST_FAILED("TimeZonePtr should throw for a POSIX rule when they are disabled");
  if (!throws([] { Fmi::TimeZoneFactory::instance().time_zone_from_string(eet); }))
    TEST_FAILED("TimeZoneFactory should throw for a POSIX rule when they are disabled");

  // The local time zone (TZ) is resolved directly
  const auto* local = date::time_zone::locate_posix_zone(eet);
  if (local == nullptr || local->name() != eet)
    TEST_FAILED("A POSIX rule should still be usable as the local time zone");

  // which does not make it acceptable as a name
  if (timezones.time_zone_from_string(eet)->name() != "UTC")
    TEST_FAILED("Using a rule as the local time zone should not make it acceptable as a name");

  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief Only the listed POSIX rules are accepted
 */
// ----------------------------------------------------------------------

void policy_listed()
{
  using Fmi::PosixTimeZones::Policy;
  Fmi::PosixTimeZones::set_policy(Policy::Listed);

  const auto allowed = Fmi::PosixTimeZones::allow("<EET>-2<EEST>-3,M3.5.0/03:00,M10.5.0/4");
  if (allowed->name() != eet)
    TEST_FAILED("The allowed zone should be named " + eet + ", not " + allowed->name());

  // The rule in any spelling, by all the ways to name a time zone
  if (timezones.time_zone_from_string(eet) != allowed ||
      timezones.time_zone_from_string("EET-2EEST,M3.5.0/3,M10.5.0/4:00") != allowed ||
      Fmi::TimeZonePtr(eet) != allowed ||
      Fmi::TimeZoneFactory::instance().time_zone_from_string(eet) != allowed)
    TEST_FAILED("An allowed rule should be accepted in any spelling");

  // Other rules are not accepted
  const string other = "CET-1CEST,M3.5.0,M10.5.0/3";
  if (timezones.time_zone_from_string(other)->name() != "UTC")
    TEST_FAILED("TimeZones should fall back to UTC for a rule not allowed");
  if (!throws([&] { Fmi::TimeZonePtr tz(other); }))
    TEST_FAILED("TimeZonePtr should throw for a rule not allowed");

  // Only valid rules can be allowed
  if (!throws([] { Fmi::PosixTimeZones::allow("Europe/Helsnki"); }))
    TEST_FAILED("Allowing an invalid rule should throw");

  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief The rest of the tests accept any valid rule
 */
// ----------------------------------------------------------------------

void policy_any()
{
  using Fmi::PosixTimeZones::Policy;
  Fmi::PosixTimeZones::set_policy(Policy::Any);
  if (Fmi::PosixTimeZones::policy() != Policy::Any)
    TEST_FAILED("The policy should be Any");
  if (timezones.time_zone_from_string("CET-1CEST,M3.5.0,M10.5.0/3")->name() !=
      "CET-1CEST,M3.5.0,M10.5.0/3")
    TEST_FAILED("Any valid rule should be accepted with the policy Any");
  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief A POSIX rule is accepted by all the ways to name a time zone
 */
// ----------------------------------------------------------------------

void from_string()
{
  const auto tz1 = timezones.time_zone_from_string(eet);
  if (tz1->name() != eet)
    TEST_FAILED("The zone should be named " + eet + ", not " + tz1->name());

  const LocalDateTime w(from_time_t(winter), tz1);
  const LocalDateTime s(from_time_t(summer), tz1);
  if (w.offset().total_seconds() != 7200 || w.dst_on() || w.abbrev() != "EET")
    TEST_FAILED("Winter time should be EET +02:00, not " + w.abbrev() + " " +
                to_string(w.offset().total_seconds()));
  if (s.offset().total_seconds() != 10800 || !s.dst_on() || s.abbrev() != "EEST")
    TEST_FAILED("Summer time should be EEST +03:00, not " + s.abbrev() + " " +
                to_string(s.offset().total_seconds()));
  if (s.local_time() != time_from_string("2026-07-01 15:00:00"))
    TEST_FAILED("Local summer time should be 2026-07-01 15:00, not " +
                to_simple_string(s.local_time()));

  const auto tz2 = Fmi::TimeZoneFactory::instance().time_zone_from_string(eet);
  const Fmi::TimeZonePtr tz3(eet);
  if (tz2 != tz1 || tz3 != tz1)
    TEST_FAILED("TimeZones, TimeZoneFactory and TimeZonePtr should give the same zone");

  // A zone recreated from its name is the same zone
  if (Fmi::TimeZonePtr(tz1->name()) != tz1)
    TEST_FAILED("The zone recreated from its name should be the same zone");

  // Region names are still preferred
  if (timezones.time_zone_from_string("Europe/Helsinki")->name() != "Europe/Helsinki")
    TEST_FAILED("Europe/Helsinki should still be a region");

  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief Equivalent spellings of a rule share one zone
 */
// ----------------------------------------------------------------------

void canonical_form()
{
  const auto tz1 = timezones.time_zone_from_string(eet);
  for (const auto* rule : {"EET-2:00EEST-3,M3.5.0/03:00,M10.5.0/04:00",
                           "EET-2EEST-3,M3.5.0/3,M10.5.0/4",
                           "<EET>-2<EEST>,M3.5.0/3,M10.5.0/4"})
  {
    const auto tz2 = timezones.time_zone_from_string(rule);
    if (tz2 != tz1)
      TEST_FAILED(string(rule) + " should share the zone " + eet + ", not be " + tz2->name());
  }

  // A different rule is a different zone
  const auto tz3 = timezones.time_zone_from_string("EET-2EEST,M3.5.0/3,M10.5.0/5");
  if (tz3 == tz1)
    TEST_FAILED("A different rule should be a different zone");

  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief Invalid and too long strings are not POSIX zones
 */
// ----------------------------------------------------------------------

void invalid_rules()
{
  const string too_long = "<" + string(130, 'A') + ">-2";
  for (const string& rule : {string("Europe/Helsnki"),
                             string("EET"),
                             string("EET-2EEST,M3.5.0/3"),
                             eet + "x",
                             string("EET-2EEST,M13.5.0/3,M10.5.0/4"),
                             too_long})
  {
    if (date::time_zone::locate_posix_zone(rule) != nullptr)
      TEST_FAILED("'" + rule + "' should not be accepted as a POSIX time zone");

    // TimeZones falls back to UTC for unknown names (EET is a region though)
    if (rule != "EET" && timezones.time_zone_from_string(rule)->name() != "UTC")
      TEST_FAILED("'" + rule + "' should fall back to UTC in TimeZones");

    // The others throw
    if (rule != "EET")
    {
      bool thrown = false;
      try
      {
        Fmi::TimeZonePtr tz(rule);
      }
      catch (...)
      {
        thrown = true;
      }
      if (!thrown)
        TEST_FAILED("TimeZonePtr('" + rule + "') should throw");

      thrown = false;
      try
      {
        Fmi::TimeZoneFactory::instance().time_zone_from_string(rule);
      }
      catch (...)
      {
        thrown = true;
      }
      if (!thrown)
        TEST_FAILED("TimeZoneFactory should throw for '" + rule + "'");
    }
  }
  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief Conversions agree with glibc
 *
 * Rules with daylight saving time all year are left out: for a few hours
 * after the new year glibc uses the rule of the new year only, although the
 * daylight saving time of the previous year is still in effect.
 */
// ----------------------------------------------------------------------

void compare_with_glibc()
{
  const char* old = getenv("TZ");
  const string saved = (old ? old : "");

  for (const auto* rule : {"EET-2EEST,M3.5.0/3,M10.5.0/4",
                           "EST5EDT,M3.2.0,M11.1.0",
                           "AEST-10AEDT,M10.1.0,M4.1.0/3",
                           "<-03>3<-02>,M3.5.0/-2,M10.5.0/-1",
                           "NZST-12NZDT,M9.5.0,M4.1.0/3",
                           "<+1030>-10:30<+11>-11,M10.1.0,M4.1.0",
                           "IST-1GMT0,M10.5.0,M3.5.0/1",
                           "CET-1CEST,J60/2,J300/3",
                           "<+0545>-5:45",
                           "UTC0"})
  {
    setenv("TZ", rule, 1);
    tzset();
    const Fmi::TimeZonePtr tz(rule);
    int bad = 0;
    // 1971-2100 with an irregular step
    for (std::time_t t = 31536000; t < 4102444800; t += 86400 + 3607)
    {
      struct tm ref{};
      localtime_r(&t, &ref);
      const LocalDateTime ldt(from_time_t(t), tz);
      if (ldt.offset().total_seconds() != ref.tm_gmtoff || ldt.dst_on() != (ref.tm_isdst > 0) ||
          ldt.abbrev() != ref.tm_zone)
      {
        if (bad++ == 0)
          cout << "\n\t" << rule << " at " << t << ": " << ldt.abbrev() << " "
               << ldt.offset().total_seconds() << " " << ldt.dst_on() << " vs glibc " << ref.tm_zone
               << " " << ref.tm_gmtoff << " " << ref.tm_isdst;
      }
    }
    if (bad > 0)
      TEST_FAILED(string(rule) + ": " + to_string(bad) + " differences to glibc");
  }

  if (old)
    setenv("TZ", saved.c_str(), 1);
  else
    unsetenv("TZ");
  tzset();
  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief Local times in a clock change and all year daylight saving time
 */
// ----------------------------------------------------------------------

void local_times()
{
  const auto tz = timezones.time_zone_from_string(eet);

  // Skipped hour: 03:30 does not exist on 2026-03-29
  const LocalDateTime skipped(Date(2026, 3, 29),
                              TimeDuration(3, 30, 0),
                              tz,
                              LocalDateTime::NOT_DATE_TIME_ON_ERROR,
                              LocalDateTime::Choose::NONE);
  if (!skipped.is_not_a_date_time())
    TEST_FAILED("2026-03-29 03:30 should not exist in " + eet);

  // Repeated hour: 03:30 occurs twice on 2026-10-25
  const LocalDateTime earliest(Date(2026, 10, 25),
                               TimeDuration(3, 30, 0),
                               tz,
                               LocalDateTime::EXCEPTION_ON_ERROR,
                               LocalDateTime::Choose::EARLIEST);
  const LocalDateTime latest(Date(2026, 10, 25),
                             TimeDuration(3, 30, 0),
                             tz,
                             LocalDateTime::EXCEPTION_ON_ERROR,
                             LocalDateTime::Choose::LATEST);
  if (earliest.utc_time() != time_from_string("2026-10-25 00:30:00") ||
      latest.utc_time() != time_from_string("2026-10-25 01:30:00"))
    TEST_FAILED("2026-10-25 03:30 should be 00:30 or 01:30 UTC, not " +
                to_simple_string(earliest.utc_time()) + " and " +
                to_simple_string(latest.utc_time()));

  // Daylight saving time all year: still in effect just after the new year
  const auto all_year = timezones.time_zone_from_string("EST5EDT4,0/0,J365/25");
  for (const auto* when : {"2026-01-01 02:00:00", "2026-07-01 12:00:00", "2026-12-31 23:00:00"})
  {
    const LocalDateTime ldt(time_from_string(when), all_year);
    if (ldt.offset().total_seconds() != -14400 || !ldt.dst_on())
      TEST_FAILED(string("EST5EDT4,0/0,J365/25 should be EDT -04:00 at ") + when + ", not " +
                  ldt.abbrev() + " " + to_string(ldt.offset().total_seconds()));
  }

  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief Concurrent lookups of the same rule give the same zone
 */
// ----------------------------------------------------------------------

void concurrent_lookups()
{
  const string rule = "MSK-3MSD,M3.5.0/2,M10.5.0/3";
  vector<const date::time_zone*> found(8, nullptr);
  vector<std::thread> threads;
  for (std::size_t i = 0; i < found.size(); i++)
    threads.emplace_back(
        [&, i]
        {
          for (int k = 0; k < 1000; k++)
            found[i] = Fmi::TimeZonePtr(rule).zone_ptr();
        });
  for (auto& t : threads)
    t.join();
  for (const auto* zone : found)
    if (zone == nullptr || zone != found[0])
      TEST_FAILED("Concurrent lookups should give the same zone");
  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief The number of distinct POSIX zones is limited
 *
 * Must be the last test, the table stays full.
 */
// ----------------------------------------------------------------------

void limit()
{
  const auto first = Fmi::TimeZonePtr(eet);

  // Distinct rules: offsets of 1...3600 seconds east of UTC
  auto rule = [](int i)
  {
    const int m = i / 60;
    const int sec = i % 60;
    return string("<XXX>-0:") + (m < 10 ? "0" : "") + to_string(m) + ":" + (sec < 10 ? "0" : "") +
           to_string(sec);
  };

  int created = 0;
  bool limited = false;
  for (int i = 1; i <= 3600 && !limited; i++)
  {
    try
    {
      if (date::time_zone::locate_posix_zone(rule(i)) == nullptr)
        TEST_FAILED("'" + rule(i) + "' should be a valid POSIX rule");
      ++created;
    }
    catch (const std::runtime_error&)
    {
      limited = true;
    }
  }
  if (!limited)
    TEST_FAILED("The number of POSIX time zones should be limited");
  if (created < 900 || created > 1000)
    TEST_FAILED("Unexpected number of POSIX time zones before the limit: " + to_string(created));

  // Existing zones still work, also through other spellings
  if (Fmi::TimeZonePtr(eet) != first ||
      Fmi::TimeZonePtr("<EET>-2<EEST>,M3.5.0/3,M10.5.0/4") != first)
    TEST_FAILED("Existing POSIX zones should still be found when the limit has been reached");
  if (offset_at(first, summer) != 10800)
    TEST_FAILED("Existing POSIX zones should still work when the limit has been reached");

  // A new valid rule is an error in TimeZones too, not silently UTC
  bool thrown = false;
  try
  {
    timezones.time_zone_from_string("<YYY>-1:23:45");
  }
  catch (...)
  {
    thrown = true;
  }
  if (!thrown)
    TEST_FAILED("TimeZones should throw for a new POSIX rule when the limit has been reached");

  // Regions are not affected
  if (timezones.time_zone_from_string("Europe/Helsinki")->name() != "Europe/Helsinki")
    TEST_FAILED("Regions should not be affected by the limit");

  // No new rule can be allowed
  if (!throws([] { Fmi::PosixTimeZones::allow("<ZZZ>-2:34:56"); }))
    TEST_FAILED("Allowing a new rule should throw when the limit has been reached");

  // With the Listed policy lookups of other rules create no zones, hence do not throw
  using Fmi::PosixTimeZones::Policy;
  Fmi::PosixTimeZones::set_policy(Policy::Listed);
  for (int i = 1; i <= 100; i++)
  {
    const int m = i % 60;
    const string other =
        "<WWW>-" + to_string(i / 60 + 3) + ":" + string(m < 10 ? "0" : "") + to_string(m) + ":17";
    if (Fmi::PosixTimeZones::find(other) != nullptr ||
        timezones.time_zone_from_string(other)->name() != "UTC")
      TEST_FAILED("A rule not allowed should not be accepted: " + other);
  }
  if (Fmi::TimeZonePtr(eet) != first)
    TEST_FAILED("The allowed rule should still be accepted");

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
    TEST(policy_disabled);
    TEST(policy_listed);
    TEST(policy_any);
    TEST(from_string);
    TEST(canonical_form);
    TEST(invalid_rules);
    TEST(compare_with_glibc);
    TEST(local_times);
    TEST(concurrent_lookups);
    TEST(limit);
  }
};

}  // namespace PosixTimeZoneTest

//! The main program
int main(void)
{
  cout << endl << "POSIX time zone tester" << endl << "======================" << endl;
  PosixTimeZoneTest::tests t;
  return t.run();
}
