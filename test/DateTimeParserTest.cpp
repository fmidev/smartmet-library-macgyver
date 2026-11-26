// ======================================================================
/*!
 * \file
 * \brief Regression tests for class DateTimeParser
 */
// ======================================================================

#include "DateTimeParser.h"
#include "TimeZoneFactory.h"
#include <regression/tframe.h>

using Fmi::date_time::Hours;
using Fmi::date_time::Minutes;
using Fmi::date_time::Seconds;

namespace second_clock = Fmi::date_time::SecondClock;

template <typename T>
std::string tostring(const T& obj)
{
  std::ostringstream out;
  out << obj;
  return out.str();
}

// Protection against conflicts with global functions
namespace DateTimeParserTest
{
// ----------------------------------------------------------------------

void parse_timestamp()
{
  using namespace Fmi;

  Fmi::DateTime res, ok;

  DateTimeParser parser;

  ok = Fmi::DateTime(Fmi::Date(2007, 1, 2), Hours(5) + Minutes(0));
  if ((res = parser.parse("20070102T0500")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15));
  if ((res = parser.parse("20000228T0515")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  try
  {
    res = parser.parse("foobar");
    TEST_FAILED("Should fail to parse 'foobar', got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  try
  {
    res = parser.parse("12345678901");
    TEST_FAILED("Should fail to parse '12345678901', got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  try
  {
    res = parser.parse("123456789012");
    TEST_FAILED("Should fail to parse '123456789012', got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  TEST_PASSED();
}

// ----------------------------------------------------------------------

void parse_epoch()
{
  using namespace Fmi;

  Fmi::DateTime res, ok;

  DateTimeParser parser;

  // Fmi::Date +%s --date="2007-01-02 05:00:00 UTC"  --> 1167714000
  ok = Fmi::DateTime(Fmi::Date(2007, 1, 2), Hours(5) + Minutes(0));
  if ((res = parser.parse("1167714000")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  // Fmi::Date +%s --date="2000-02-28 05:15:00 UTC" --> 951714900
  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15));
  if ((res = parser.parse("951714900")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  try
  {
    res = parser.parse("foobar");
    TEST_FAILED("Should fail to parse 'foobar', got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  try
  {
    res = parser.parse("12345678901");
    TEST_FAILED("Should fail to parse '12345678901', got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  // This looks like a valid Fmi::Datetime:

  ok = Fmi::DateTime(Fmi::Date(2014, 05, 13), Hours(20) + Minutes(8));
  if ((res = parser.parse("1400011680")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  TEST_PASSED();
}

// ----------------------------------------------------------------------

void parse_iso()
{
  using namespace Fmi;

  Fmi::DateTime res, ok;

  DateTimeParser parser;

  ok = Fmi::DateTime(Fmi::Date(2007, 1, 2), Hours(5) + Minutes(0));
  if ((res = parser.parse("20070102T050000")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15));
  if ((res = parser.parse("20000228T051500")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2007, 1, 2), Hours(5) + Minutes(0));
  if ((res = parser.parse("2007-01-02T05:00:00")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15));
  if ((res = parser.parse("2000-02-28T05:15:00")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15) + Seconds(10));
  if ((res = parser.parse("2000-02-28T05:15:10")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15) + Seconds(10));
  if ((res = parser.parse("2000-02-28T05:15:10Z")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(4) + Minutes(15) + Seconds(10));
  if ((res = parser.parse("2000-02-28T05:15:10+01:00")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(3) + Minutes(45) + Seconds(10));
  if ((res = parser.parse("2000-02-28T05:15:10+01:30")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(3) + Minutes(45) + Seconds(10));
  if ((res = parser.parse("2000-02-28T02:15:10-01:30")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15) + Seconds(10));
  if ((res = parser.parse("2000-02-28T051510")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15) + Seconds(10));
  if ((res = parser.parse("20000228T05:15:10")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15) + Seconds(10));
  if ((res = parser.parse("2000-0228T0515:10")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28));
  if ((res = parser.parse("20000228T")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(12));
  if ((res = parser.parse("20000228T12")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  // Fractional seconds are ignored
  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(12));
  if ((res = parser.parse("2000-02-28T12:00:00.321")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(9));
  if ((res = parser.parse("2000-02-28T12:00:00.321+03:00")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  // Fractional seconds are ignored
  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(12));
  try
  {
    res = parser.parse("2000-02-28T12:00:00.3233");
    TEST_FAILED("Expected to fail when given four fractional seconds");

    res = parser.parse("2000-02-28T12:00:00.33");
    TEST_FAILED("Expected to fail when given two fractional seconds");

    res = parser.parse("2000-02-28T12:00:00.33");
    TEST_FAILED("Expected to fail when given one fractional second");
  }
  catch (...)
  {
  }

  // BRAINSTORM-480
  ok = Fmi::DateTime(Fmi::Date(2015, 6, 9), Hours(13));
  if ((res = parser.parse("2015-06-09T16:00:00+03")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));
  if ((res = parser.parse("2015-06-09T16:00:00+03:00")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));
  if ((res = parser.parse("2015-06-09T16:00:00+0300")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2015, 6, 9), Hours(13) + Minutes(30));
  if ((res = parser.parse("2015-06-09T08:00:00-05:30")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  if ((res = parser.parse("2015-06-09T08:00:00-0530")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  try
  {
    res = parser.parse("2015-06-09T16:00:00+00300");
    TEST_FAILED("Should fail to parse '00300' timezone, got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  try
  {
    res = parser.parse("2015-06-09T16:00:00--0300");
    TEST_FAILED("Should fail to parse double minus in timezone, got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  try
  {
    res = parser.parse("2015-06-09T16:00:00%0300");
    TEST_FAILED("Should fail to parse invalid sign in timezone, got " + to_simple_string(res));
  }
  catch (...)
  {
  }

#ifdef WE_DO_NOT_SUPPORT_FRACTIONS
  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15) + Seconds(10) + microSeconds(123456));
  if ((res = parser.parse("2000-02-28T05:15:10.123456")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15) + Seconds(10) + microSeconds(987654));
  if ((res = parser.parse("2000-02-28T05:15:10.987654Z")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));
#endif
  // the Gregorian calendar is officially introduced on 1582-10-15
  ok = Fmi::DateTime(Fmi::Date(1582, 10, 15), Hours(0) + Minutes(0) + Seconds(0));
  if ((res = parser.parse("1582-10-15T00:00:00Z")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  try
  {
    res = parser.parse("foobar");
    TEST_FAILED("Should fail to parse 'foobar', got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  try
  {
    res = parser.parse("12345678901");
    TEST_FAILED("Should fail to parse '12345678901', got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  try
  {
    res = parser.parse("foobar");
    TEST_FAILED("Should fail to parse 'foobar', got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  try
  {
    res = parser.parse("12345678901");
    TEST_FAILED("Should fail to parse '12345678901', got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  try
  {
    res = parser.parse("123456789012");
    TEST_FAILED("Should fail to parse '123456789012', got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  // BRAINSTORM-696

  try
  {
    res = parser.parse("20160101T00000");  // extra zero
    TEST_FAILED("Should fail to parse 20160101T00000 due to an extra zero, got " +
                to_simple_string(res));
  }
  catch (...)
  {
  }

  TEST_PASSED();
}

// ----------------------------------------------------------------------

void parse_fmi()
{
  using namespace Fmi;

  Fmi::DateTime res, ok;

  DateTimeParser parser;

  ok = Fmi::DateTime(Fmi::Date(2009, 12, 12), Hours(5) + Minutes(0));
  if ((res = parser.parse("200912120500")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(1800, 1, 1), Hours(15) + Minutes(0));
  if ((res = parser.parse("180001011500")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  try
  {
    res = parser.parse("2009121205");
    TEST_FAILED("Should fail to parse '2009121205', due to missing minute definition");
  }
  catch (...)
  {
  }

  try
  {
    res = parser.parse("200912120500334");
    TEST_FAILED("Should fail to parse '200912120500334', due to extra tokens");
  }
  catch (...)
  {
  }

  TEST_PASSED();
}

// ----------------------------------------------------------------------

void parse_sql()
{
  using namespace Fmi;

  Fmi::DateTime res, ok;

  DateTimeParser parser;

  ok = Fmi::DateTime(Fmi::Date(2007, 1, 2), Hours(5) + Minutes(0));
  if ((res = parser.parse("2007-01-02 05:00:00")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15));
  if ((res = parser.parse("2000-02-28 05:15:00")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5));
  if ((res = parser.parse("2000-02-28 05")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(20) + Seconds(34));
  if ((res = parser.parse("2000-02-28 05:20:34")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28));
  if ((res = parser.parse("2000-02-28")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  try
  {
    res = parser.parse("foobar");
    TEST_FAILED("Should fail to parse 'foobar', got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  try
  {
    res = parser.parse("12345678901");
    TEST_FAILED("Should fail to parse '12345678901', got " + to_simple_string(res));
  }
  catch (...)
  {
  }

  TEST_PASSED();
}

// ----------------------------------------------------------------------

void parse()
{
  using namespace Fmi;

  Fmi::DateTime res, ok;

  DateTimeParser parser;

  ok = Fmi::DateTime(Fmi::Date(2007, 1, 2), Hours(5) + Minutes(0));
  if ((res = parser.parse("200701020500")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15));
  if ((res = parser.parse("200002280515")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2007, 1, 2), Hours(5) + Minutes(0));
  if ((res = parser.parse("20070102T050000")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15));
  if ((res = parser.parse("20000228T051500")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2007, 1, 2), Hours(5) + Minutes(0));
  if ((res = parser.parse("2007-01-02 05:00:00")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15));
  if ((res = parser.parse("2000-02-28 05:15:00")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  // Fmi::Date +%s --date="2007-01-02 05:00:00 UTC"  --> 1167714000
  ok = Fmi::DateTime(Fmi::Date(2007, 1, 2), Hours(5) + Minutes(0));
  if ((res = parser.parse("1167714000")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  // Fmi::Date +%s --date="2000-02-28 05:15:00 UTC" --> 951714900
  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15));
  if ((res = parser.parse("951714900")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2007, 1, 2), Hours(5) + Minutes(0));
  if ((res = parser.parse("2007-01-02T05:00:00")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2000, 2, 28), Hours(5) + Minutes(15));
  if ((res = parser.parse("2000-02-28T05:15:00")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2013, 5, 15), Hours(13) + Minutes(17) + Seconds(23));
  if ((res = parser.parse("20130515131723")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  ok = Fmi::DateTime(Fmi::Date(2013, 5, 15), Hours(13) + Minutes(17));
  if ((res = parser.parse("201305151317")) != ok)
    TEST_FAILED("Expected " + to_simple_string(ok) + ", got " + to_simple_string(res));

  parser.parse("-10h");
  parser.parse("+12h");
  parser.parse("+13H");
  parser.parse("-14H");

  parser.parse("-10m");
  parser.parse("+12m");
  parser.parse("+13M");
  parser.parse("-14M");

  TEST_PASSED();
}

void parse_http()
{
  using namespace Fmi;

  Fmi::DateTime res, ok;

  DateTimeParser parser;

  ok = Fmi::DateTime(Fmi::Date(1994, 11, 6), Hours(8) + Minutes(49) + Seconds(37));

  if ((res = parser.parse_http("Sun, 06 Nov 1994 08:49:37 GMT")) != ok)
    TEST_FAILED("Failed to parse Sun, 06 Nov 1994 08:49:37 GMT");

  if ((res = parser.parse_http("Sunday, 06-Nov-94 08:49:37 GMT")) != ok)
    TEST_FAILED("Failed to parse Sunday, 06-Nov-94 08:49:37 GMT");

  if ((res = parser.parse_http("Sun Nov  6 08:49:37 1994")) != ok)
    TEST_FAILED("Failed to parse Sun Nov  6 08:49:37 1994");

  // Invalid field values and separators must be rejected
  for (const std::string input : {"Sun, 06 Nov 1994 99:99:99 GMT",
                                  "Sun, 06 Nov 1994 24:00:00 GMT",
                                  "Sun, 06 Nov 1994 08:60:37 GMT",
                                  "Sun, 06 Nov 1994 08:49:60 GMT",
                                  "Sun, 06 Nov 1994 08x49y37 GMT",
                                  "Sun, 06 Nov 1994 08:49:37xx GMT",
                                  "Sun, 65542 Nov 1994 08:49:37 GMT",
                                  "Sun, 06 Nov 67530 08:49:37 GMT",
                                  "Sun Nov  6 99:49:37 1994"})
  {
    try
    {
      res = parser.parse_http(input);
      TEST_FAILED("Should fail to parse '" + input + "', got " + to_simple_string(res));
    }
    catch (const tframe::failed&)
    {
      throw;
    }
    catch (...)
    {
    }
  }

  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief Parse offsets
 */
// ----------------------------------------------------------------------

void parse_offset()
{
  using namespace Fmi;

  DateTimeParser parser;

  // Now rounded to closest minute
  Fmi::DateTime now = second_clock::universal_time();
  Fmi::TimeDuration tnow = now.time_of_day();
  int secs = tnow.seconds();
  if (secs >= 30)
    now += Seconds(60 - secs);
  else
    now -= Seconds(secs);

  Fmi::DateTime res, ok;

  res = parser.parse("0");
  if (res - now != Minutes(0))
    TEST_FAILED("Failed to parse 0 correctly, got " + to_simple_string(res));

  res = parser.parse("0m");
  if (res - now != Minutes(0))
    TEST_FAILED("Failed to parse 0m correctly, got " + to_simple_string(res));

  res = parser.parse("0h");
  if (res - now != Minutes(0))
    TEST_FAILED("Failed to parse 0h correctly, got " + to_simple_string(res));

  res = parser.parse("0d");
  if (res - now != Minutes(0))
    TEST_FAILED("Failed to parse 0d correctly, got " + to_simple_string(res));

  res = parser.parse("+1");
  if (res - now != Minutes(1))
    TEST_FAILED("Failed to parse +1 correctly, got " + to_simple_string(res));

  res = parser.parse("+10m");
  if (res - now != Minutes(10))
    TEST_FAILED("Failed to parse +10m correctly, got " + to_simple_string(res));

  res = parser.parse("+3h");
  if (res - now != Hours(3))
    TEST_FAILED("Failed to parse +3h correctly, got " + to_simple_string(res));

  res = parser.parse("-24h");
  if (now - res != Hours(24))
    TEST_FAILED("Failed to parse -24h correctly, got " + to_simple_string(res));

  res = parser.parse("+2d");
  if (res - now != Hours(48))
    TEST_FAILED("Failed to parse +2d correctly, got " + to_simple_string(res));

  res = parser.parse("+2y");
  if (res - now != Hours(2 * 365 * 24))
    TEST_FAILED("Failed to parse +2y correctly, got " + to_simple_string(res));

  res = parser.parse("+2w");
  if (res - now != Hours(2 * 24 * 7))
    TEST_FAILED("Failed to parse +2w correctly, got " + to_simple_string(res));

  res = parser.parse("+2H");
  if (res - now != Hours(2))
    TEST_FAILED("Failed to parse +2H correctly, got " + to_simple_string(res));

  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief Parse durations
 */
// ----------------------------------------------------------------------

void parse_duration()
{
  using namespace Fmi;

  Fmi::TimeDuration res, ok;

  DateTimeParser parser;

  res = parser.parse_duration("0");
  if (res != Seconds(0))
    TEST_FAILED("Failed to parse 0 correctly, got " + to_simple_string(res));

  // Offsets which do not fit into an int must be rejected instead of wrapping around
  for (const std::string input : {"+4294967295", "+2147483648h", "-2147483649"})
  {
    try
    {
      res = parser.parse_duration(input);
      TEST_FAILED("Should fail to parse " + input + ", got " + to_simple_string(res));
    }
    catch (const tframe::failed&)
    {
      throw;
    }
    catch (...)
    {
    }
  }

  res = parser.parse_duration("+1");
  if (res != Minutes(1))
    TEST_FAILED("Failed to parse +1 correctly, got " + to_simple_string(res));

  res = parser.parse_duration("+10m");
  if (res != Minutes(10))
    TEST_FAILED("Failed to parse +10m correctly, got " + to_simple_string(res));

  res = parser.parse_duration("+3h");
  if (res != Hours(3))
    TEST_FAILED("Failed to parse +3h correctly, got " + to_simple_string(res));

  res = parser.parse_duration("-24h");
  if (res != Hours(-24))
    TEST_FAILED("Failed to parse -24h correctly, got " + to_simple_string(res));

  res = parser.parse_duration("+2d");
  if (res != Hours(2 * 24))
    TEST_FAILED("Failed to parse +2d correctly, got " + to_simple_string(res));

  res = parser.parse_duration("+2W");
  if (res != Hours(7 * 2 * 24))
    TEST_FAILED("Failed to parse +2W correctly, got " + to_simple_string(res));

  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief Test copying and moving a parser
 */
// ----------------------------------------------------------------------

void copy_and_move()
{
  using namespace Fmi;
  DateTimeParser parser;
  DateTimeParser copy(parser);
  DateTimeParser moved(std::move(copy));
  DateTimeParser assigned;
  assigned = moved;
  DateTimeParser move_assigned;
  move_assigned = std::move(assigned);

  const std::string expected = "2000-Feb-28 12:00:00";
  for (const DateTimeParser* p : {&parser, &moved, &move_assigned})
  {
    auto res = tostring(p->parse("200002281200"));
    if (res != expected)
      TEST_FAILED("Expected " + expected + ", got " + res);
  }
  TEST_PASSED();
}

// ----------------------------------------------------------------------
/*!
 * \brief Parse ISO8601 durations
 */
// ----------------------------------------------------------------------

void parse_iso_duration()
{
  using namespace Fmi;

  Fmi::TimeDuration res;

  DateTimeParser parser;

  res = parser.parse_iso_duration("P2W");
  if (res != Hours(7 * 2 * 24))
    TEST_FAILED("Failed to parse P2W correctly, got " + to_simple_string(res));

  res = parser.parse_iso_duration("P1D");
  if (res != Hours(24))
    TEST_FAILED("Failed to parse P1D correctly, got " + to_simple_string(res));

  res = parser.parse_iso_duration("P2D");
  if (res != Hours(2 * 24))
    TEST_FAILED("Failed to parse P2D correctly, got " + to_simple_string(res));

  res = parser.parse_iso_duration("PT0H");
  if (res != Seconds(0))
    TEST_FAILED("Failed to parse PT0H correctly, got " + to_simple_string(res));

  res = parser.parse_iso_duration("PT1M");
  if (res != Minutes(1))
    TEST_FAILED("Failed to parse PT1M correctly, got " + to_simple_string(res));

  res = parser.parse_iso_duration("PT10M");
  if (res != Minutes(10))
    TEST_FAILED("Failed to parse PT10M correctly, got " + to_simple_string(res));

  res = parser.parse_iso_duration("PT3H");
  if (res != Hours(3))
    TEST_FAILED("Failed to parse PT3H correctly, got " + to_simple_string(res));

  res = parser.parse_iso_duration("P1DT10H20M30S");
  if (res != Hours(24) + Hours(10) + Minutes(20) + Seconds(30))
    TEST_FAILED("Failed to parse P1DT10H20M30S correctly, got " + to_simple_string(res));

  // A duration needs at least one element, fractional seconds are kept
  for (const std::string input : {"P", "PT", "P1DT"})
  {
    try
    {
      res = parser.parse_iso_duration(input);
      TEST_FAILED(input + " should not be a valid duration, got " + to_simple_string(res));
    }
    catch (const tframe::failed&)
    {
      throw;
    }
    catch (...)
    {
    }
  }
  res = parser.parse_iso_duration("PT1.5S");
  if (res != Seconds(1) + Microseconds(500000))
    TEST_FAILED("Failed to parse PT1.5S correctly, got " + to_simple_string(res));

  TEST_PASSED();
}

// ----------------------------------------------------------------------

// ----------------------------------------------------------------------
// Eight digit strings which are valid dates are ISO basic format dates, not epoch seconds

void parse_basic_date()
{
  using namespace Fmi;
  DateTimeParser parser;

  auto res = parser.parse("20260925");
  if (res != DateTime(Date(2026, 9, 25)))
    TEST_FAILED("20260925: expected 2026-09-25 00:00, got " + tostring(res));

  // Not a valid date, hence epoch seconds
  res = parser.parse("99999999");
  if (res != DateTime(Date(1973, 3, 3), Hours(9) + Minutes(46) + Seconds(39)))
    TEST_FAILED("99999999: expected 1973-03-03 09:46:39, got " + tostring(res));

  TEST_PASSED();
}

// ----------------------------------------------------------------------
// Times with explicit zone information, epochs and offsets are UTC even when
// a time zone is given; only times without zone information are local.

void parse_utc_in_zone()
{
  using namespace Fmi;
  DateTimeParser parser;

  auto zone = TimeZoneFactory::instance().time_zone_from_string("Europe/Helsinki");

  auto res = parser.parse("2026-09-25T12:00:00Z", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 25), Hours(12)))
    TEST_FAILED("Z time: expected 12:00 UTC, got " + tostring(res.utc_time()));

  res = parser.parse("2026-09-25T12:00:00+01:00", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 25), Hours(11)))
    TEST_FAILED("+01:00 time: expected 11:00 UTC, got " + tostring(res.utc_time()));

  res = parser.parse("2026-09-25T12:00:00Z", "iso", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 25), Hours(12)))
    TEST_FAILED("iso Z time: expected 12:00 UTC, got " + tostring(res.utc_time()));

  res = parser.parse("2026-09-25T12:00:00", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 25), Hours(9)))
    TEST_FAILED("Local time: expected 09:00 UTC, got " + tostring(res.utc_time()));

  // All zone forms accepted by the ISO grammar must be recognized as UTC
  res = parser.parse("2026-09-25T12:00:00.000Z", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 25), Hours(12)))
    TEST_FAILED("Fractional Z time: expected 12:00 UTC, got " + tostring(res.utc_time()));

  res = parser.parse("2026-09-25T12:00:00+0100", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 25), Hours(11)))
    TEST_FAILED("+0100 time: expected 11:00 UTC, got " + tostring(res.utc_time()));

  res = parser.parse("2026-9-5T12:00:00Z", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 5), Hours(12)))
    TEST_FAILED("One digit month Z time: expected 12:00 UTC, got " + tostring(res.utc_time()));

  res = parser.parse("2026-09-25T12:00:00+14:00", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 24), Hours(22)))
    TEST_FAILED("+14:00 time: expected 22:00 UTC, got " + tostring(res.utc_time()));

  res = parser.parse("2026-09-25T12:00:00.000Z", "iso", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 25), Hours(12)))
    TEST_FAILED("iso fractional Z time: expected 12:00 UTC, got " + tostring(res.utc_time()));

  // YYYYMMDDHHMM timestamps with a zone are UTC too
  res = parser.parse("202609251200Z", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 25), Hours(12)))
    TEST_FAILED("Timestamp with Z: expected 12:00 UTC, got " + tostring(res.utc_time()));

  res = parser.parse("202609251200+0100", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 25), Hours(11)))
    TEST_FAILED("Timestamp with +0100: expected 11:00 UTC, got " + tostring(res.utc_time()));

  res = parser.parse("202609251200Z", "fmi", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 25), Hours(12)))
    TEST_FAILED("fmi timestamp with Z: expected 12:00 UTC, got " + tostring(res.utc_time()));

  res = parser.parse("202609251200", "fmi", zone);
  if (res.utc_time() != DateTime(Date(2026, 9, 25), Hours(9)))
    TEST_FAILED("fmi timestamp: expected 09:00 UTC, got " + tostring(res.utc_time()));

  auto now = SecondClock::universal_time();
  res = parser.parse("0", zone);
  auto diff = res.utc_time() - now;
  if (diff > Minutes(1) || diff < Minutes(-1))
    TEST_FAILED("Offset 0: expected the current UTC time " + tostring(now) + ", got " +
                tostring(res.utc_time()));

  TEST_PASSED();
}

// The epoch parser must not accept trailing garbage

void parse_epoch_garbage()
{
  using namespace Fmi;
  DateTimeParser parser;

  for (const std::string input : {"202301dropthedb", "12345abc"})
  {
    try
    {
      auto res = parser.parse(input);
      TEST_FAILED("Should not return result " + tostring(res) + " for input " + input);
    }
    catch (const tframe::failed&)
    {
      throw;
    }
    catch (...)
    {
    }
  }

  try
  {
    auto res = parser.parse("12345abc", "epoch");
    TEST_FAILED("Should not return result " + tostring(res) + " for epoch input 12345abc");
  }
  catch (const tframe::failed&)
  {
    throw;
  }
  catch (...)
  {
  }

  TEST_PASSED();
}

// Hours, minutes and seconds must be in range

void parse_hms_range()
{
  using namespace Fmi;
  DateTimeParser parser;

  for (const std::string input : {"2000-02-28T25:00:00",
                                  "2000-02-28T23:61:00",
                                  "2000-02-28T23:00:61",
                                  "200002282500",
                                  "200002282361"})
  {
    try
    {
      auto res = parser.parse(input);
      TEST_FAILED("Should not return result " + tostring(res) + " for input " + input);
    }
    catch (const tframe::failed&)
    {
      throw;
    }
    catch (...)
    {
    }
  }

  for (const std::string format : {"iso", "fmi"})
  {
    const std::string input = (format == "iso" ? "2000-02-28T25:61:61" : "200002282561");
    try
    {
      auto res = parser.parse(input, format);
      TEST_FAILED("Should not return result " + tostring(res) + " for " + format + " input " +
                  input);
    }
    catch (const tframe::failed&)
    {
      throw;
    }
    catch (...)
    {
    }
  }

  TEST_PASSED();
}

void parse_wintertime()
{
  using namespace Fmi;

  DateTimeParser parser;

  auto zone = TimeZoneFactory::instance().time_zone_from_string("Europe/Helsinki");

  Fmi::LocalDateTime ok = LocalDateTime(
      Date(2012, 10, 27), Hours(3) + Minutes(30), zone, Fmi::LocalDateTime::EXCEPTION_ON_ERROR);
  Fmi::LocalDateTime res = parser.parse("201210270330", zone);
  if (res != ok)
    TEST_FAILED("Expected " + tostring(ok) + ", got " + tostring(res));

  ok = LocalDateTime(
      Date(2012, 10, 27), Hours(2) + Minutes(30), zone, Fmi::LocalDateTime::EXCEPTION_ON_ERROR);
  res = parser.parse("201210270230", zone);
  if (res != ok)
    TEST_FAILED("Expected " + tostring(ok) + ", got " + tostring(res));

  ok = LocalDateTime(
      Date(2012, 10, 27), Hours(1) + Minutes(30), zone, Fmi::LocalDateTime::EXCEPTION_ON_ERROR);
  res = parser.parse("201210270130", zone);
  if (res != ok)
    TEST_FAILED("Expected " + tostring(ok) + ", got " + tostring(res));

  TEST_PASSED();
}

void parse_summertime()
{
  using namespace Fmi;
  DateTimeParser parser;

  auto zone = TimeZoneFactory::instance().time_zone_from_string("Europe/Helsinki");

  Fmi::LocalDateTime ok = Fmi::LocalDateTime(
      Date(2013, 3, 31), Hours(1) + Minutes(30), zone, Fmi::LocalDateTime::EXCEPTION_ON_ERROR);
  Fmi::LocalDateTime res = parser.parse("201303310130", zone);
  if (res != ok)
    TEST_FAILED("Expected " + tostring(ok) + ", got " + tostring(res));

  ok = Fmi::LocalDateTime(
      Date(2013, 3, 31), Hours(2) + Minutes(30), zone, Fmi::LocalDateTime::EXCEPTION_ON_ERROR);
  res = parser.parse("201303310230", zone);
  if (res != ok)
    TEST_FAILED("Expected " + tostring(ok) + ", got " + tostring(res));

#if 0
  // FIXME: make_time behavior has changed (it returns now 04:00 - closest valid time)
  //        disable test for now
  // We expect 04:30 for invalid 03:30!!
  ok = Fmi::LocalDateTime(
      Date(2013, 3, 31), Hours(4) + Minutes(30), zone, Fmi::LocalDateTime::EXCEPTION_ON_ERROR);
  res = parser.parse("201303310330", zone);
  if (res != ok)
    TEST_FAILED("Expected " + tostring(ok) + ", got " + tostring(res));
#endif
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
    TEST(parse_wintertime);
    TEST(parse_summertime);
    TEST(parse_timestamp);
    TEST(parse_iso);
    TEST(parse_fmi);
    TEST(parse_sql);
    TEST(parse_epoch);
    TEST(parse);
    TEST(parse_http);
    TEST(parse_offset);
    TEST(parse_duration);
    TEST(parse_iso_duration);
    TEST(parse_utc_in_zone);
    TEST(parse_basic_date);
    TEST(copy_and_move);
    TEST(parse_epoch_garbage);
    TEST(parse_hms_range);
  }
};

}  // namespace DateTimeParserTest

//! The main program
int main(void)
{
  using namespace std;
  cout << endl << "DateTimeParser tester" << endl << "=====================" << endl;
  DateTimeParserTest::tests t;
  return t.run();
}

// ======================================================================
