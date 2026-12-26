/*
 * Solar calculations - selftests
 */

#include "Astronomy.h"
#include "TimeParser.h"
#include "TimeZoneFactory.h"
#include <chrono>
#include <cmath>
#include <future>
#include <iostream>
#include <thread>
#include <vector>

using namespace std;

using namespace Fmi::Astronomy;

// ptime, time_duration, not_a_time_date

#define _LATLON(deg, min, sec) (((double)(deg)) + (min) / 60.0 + (sec) / 3600.0)

#define LON_E _LATLON
#define LON_W(d, m, s) (-_LATLON(d, m, s))

#define LAT_N _LATLON
#define LAT_S(d, m, s) (-_LATLON(d, m, s))

struct test_data_t
{
  const char *title;
  const char *tz_str;  // time zone id
  double lon, lat;     // longitude/latitude

  Fmi::DateTime when;  // Fmi::Date & time in LOCAL time
  double right_decl;
  double right_azim;
  double right_elev;

  Fmi::DateTime right_sunrise;
  Fmi::DateTime right_sunset;
  Fmi::TimeDuration right_noon;
  Fmi::TimeDuration daylen;

  /* Any better way to do this?
   */
  test_data_t(const char *_title,
              const char *_tz_str,
              double _lon,
              double _lat,
              Fmi::DateTime _when,
              double d,
              double a,
              double e,
              Fmi::DateTime sr,
              Fmi::DateTime ss,
              const Fmi::TimeDuration &noon,
              const Fmi::TimeDuration &_daylen)
      : title(_title),
        tz_str(_tz_str),
        lon(_lon),
        lat(_lat),
        when(_when),
        right_decl(d),
        right_azim(a),
        right_elev(e),
        right_sunrise(sr),
        right_sunset(ss),
        right_noon(noon),
        daylen(_daylen)
  {
  }
};

static vector<test_data_t> test_data;

static Fmi::TimeZonePtr tz_from_region(const string &id)
{
  return date::locate_zone(id);
}

static void prepare_test_data()
{
  const Fmi::Date JUN_18_2008(2008, 6, 18);
  const Fmi::Date DEC_31_2012(2012, 12, 31);
  const Fmi::Date APR_4_1970(1970, 4, 4);
  const Fmi::Date MAY_16_2008(2008, 5, 16);
  const Fmi::Date JUL_28_2008(2008, 7, 28);
  const Fmi::Date NOV_26_2012(2012, 11, 26);
  const Fmi::Date JAN_17_2013(2013, 1, 17);
  const Fmi::Date JUN_14_2012(2012, 6, 14);
  const Fmi::Date JUN_12_2012(2012, 6, 12);
  const Fmi::Date JUL_02_2012(2012, 7, 2);
  const Fmi::Date OCT_7_2013(2013, 10, 7);
  const Fmi::Date JUN_18_2019(2019, 6, 18);
  const Fmi::Date NOV_20_2023(2023, 11, 20);
  const Fmi::Date JAN_10_2024(2024, 1, 10);
  const Fmi::Date JAN_17_2024(2024, 1, 17);
  const Fmi::Date JAN_22_2024(2024, 1, 22);

  /* HELSINKI 2008-Jun-18 15:34:07
   */
  test_data.push_back(test_data_t("Helsinki",
                                  "Europe/Helsinki",
                                  LON_E(24, 58, 0),
                                  LAT_N(60, 10, 0),
                                  //
                                  Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(15, 34, 7)),
                                  23.4191,   // declination
                                  227.0028,  // azimuth
                                  46.6335,   // elevation
                                  //
                                  Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(3, 53, 41)),
                                  Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(22, 49, 8)),
                                  Fmi::TimeDuration(13, 21, 13),
                                  Fmi::TimeDuration(18, 55, 27)));

  // Kuusamo

  test_data.push_back(test_data_t("Kuusamo",
                                  "Europe/Helsinki",
                                  LON_E(29, 12, 0),
                                  LAT_N(66, 0, 0),  //
                                  //
                                  Fmi::DateTime(JUN_14_2012, Fmi::TimeDuration(13, 20, 0)),
                                  23.2897,  // declination
                                  185.565,  // azimuth
                                  47.2234,  // elevation
                                  //
                                  Fmi::DateTime(JUN_12_2012, Fmi::TimeDuration(1, 10, 31)),
                                  Fmi::DateTime(JUL_02_2012, Fmi::TimeDuration(0, 40, 55)),
                                  Fmi::TimeDuration(13, 03, 26),
                                  Fmi::TimeDuration(24, 0, 0)));

  /* Utsjoki kesäaurinko / kaamos / jotain väliltä
   */
  test_data.push_back(
      test_data_t("Utsjoki 1",
                  "Europe/Helsinki",
                  LON_E(27, 1, 25),
                  LAT_N(69, 54, 22),
                  //
                  Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(13, 0, 0)),
                  23.41723981574298,  // declination
                  175.8591,           // azimuth
                  43.4874,            // elevation
                  //
                  Fmi::DateTime(Fmi::Date(2008, 5, 16), Fmi::TimeDuration(1, 35, 59)),
                  Fmi::DateTime(Fmi::Date(2008, 7, 29), Fmi::TimeDuration(0, 23, 43)),
                  Fmi::TimeDuration(13, 12, 59),
                  Fmi::Hours(24)));

  test_data.push_back(
      test_data_t("Utsjoki 2",
                  "Europe/Helsinki",
                  LON_E(27, 1, 25),
                  LAT_N(69, 54, 22),
                  //
                  Fmi::DateTime(DEC_31_2012, Fmi::TimeDuration(13, 0, 0)),
                  -23.045737369904682,  // declination
                  190.34,               // azimuth
                  -3.1991,              // elevation
                  //
                  Fmi::DateTime(Fmi::Date(2013, 1, 17), Fmi::TimeDuration(11, 43, 30)),
                  Fmi::DateTime(Fmi::Date(2012, 11, 25), Fmi::TimeDuration(12, 18, 5)),
                  Fmi::TimeDuration(12, 14, 49),
                  Fmi::Seconds(0)));

  // Sun rises for the summer
  test_data.push_back(
      test_data_t("Utsjoki 3",
                  "Europe/Helsinki",
                  LON_E(27, 1, 25),
                  LAT_N(69, 54, 22),
                  //
                  Fmi::DateTime(MAY_16_2008, Fmi::TimeDuration(13, 0, 0)),
                  19.2338,  // declination
                  177.476,  // azimuth
                  39.3317,  // elevation
                  //
                  Fmi::DateTime(Fmi::Date(2008, 5, 16), Fmi::TimeDuration(1, 35, 59)),
                  Fmi::DateTime(Fmi::Date(2008, 7, 29), Fmi::TimeDuration(0, 23, 43)),
                  Fmi::TimeDuration(13, 8, 15),
                  Fmi::TimeDuration(24, 0, 0)));

  // ... and sets in July
  test_data.push_back(
      test_data_t("Utsjoki 4",
                  "Europe/Helsinki",
                  LON_E(27, 1, 25),
                  LAT_N(69, 54, 22),
                  //
                  Fmi::DateTime(JUL_28_2008, Fmi::TimeDuration(13, 0, 0)),
                  18.8471,  // declination
                  174.407,  // azimuth
                  38.8839,  // elevation
                  //
                  Fmi::DateTime(Fmi::Date(2008, 7, 28), Fmi::TimeDuration(2, 0, 4)),
                  Fmi::DateTime(Fmi::Date(2008, 7, 29), Fmi::TimeDuration(0, 23, 43)),
                  Fmi::TimeDuration(13, 18, 24),
                  Fmi::TimeDuration(22, 23, 39)));

  // Sun sets for winter
  test_data.push_back(
      test_data_t("Utsjoki 5",
                  "Europe/Helsinki",
                  LON_E(27, 1, 25),
                  LAT_N(69, 54, 22),
                  //
                  Fmi::DateTime(NOV_26_2012, Fmi::TimeDuration(13, 0, 0)),
                  -21.0557,  // declination
                  194.139,   // azimuth
                  -1.39563,  // elevation
                  //
                  Fmi::DateTime(Fmi::Date(2013, 1, 17), Fmi::TimeDuration(11, 43, 30)),
                  Fmi::DateTime(Fmi::Date(2012, 11, 25), Fmi::TimeDuration(12, 18, 5)),
                  Fmi::TimeDuration(11, 59, 9),
                  Fmi::TimeDuration(0, 0, 0)));

  // ... and rises in January
  test_data.push_back(
      test_data_t("Utsjoki 6",
                  "Europe/Helsinki",
                  LON_E(27, 1, 25),
                  LAT_N(69, 54, 22),
                  //
                  Fmi::DateTime(JAN_17_2013, Fmi::TimeDuration(13, 0, 0)),
                  -20.6575,   // declination
                  188.872,    // azimuth
                  -0.410117,  // elevation
                  //
                  Fmi::DateTime(Fmi::Date(2013, 1, 17), Fmi::TimeDuration(11, 43, 30)),
                  Fmi::DateTime(Fmi::Date(2013, 1, 17), Fmi::TimeDuration(13, 1, 14)),
                  Fmi::TimeDuration(12, 21, 52),
                  Fmi::TimeDuration(1, 17, 44)));

  /* Boost DST does NOT work right with historic Fmi::Dates; Finland did NOT
   * have DST in 1970 (or the CSV file does not reflect this).
   *
   * If 'have DST' is set in NOAA page, the results match.
   */

#if 0
    test_data.push_back( test_data_t(
          "Utsjoki 0", 
          "Europe/Helsinki", LON_E(27,1,25), LAT_N(69,54,22),
          //
          Fmi::DateTime( APR_4_1970, Fmi::TimeDuration(13,0,0) ),
          5.626002121616464,      // declination
          192.399,     // azimuth
          25.3369,      // elevation
          //
          Fmi::DateTime( APR_4_1970, Fmi::TimeDuration(5,3,54) ),
          Fmi::DateTime( APR_4_1970, Fmi::TimeDuration(19,28,48) ),
          Fmi::TimeDuration(12,15,10),
		  Fmi::TimeDuration(14,24,53)
    ));
#endif

  /* London, no DST
   */
  test_data.push_back(test_data_t("Lontoo",
                                  "Europe/London",
                                  LON_W(0, 10, 0),
                                  LAT_N(51, 30, 0),
                                  //
                                  Fmi::DateTime(DEC_31_2012, Fmi::TimeDuration(22, 5, 59)),
                                  -23.00891107988152,  // declination
                                  310.218,             // azimuth (dark; NOAA gives no value)
                                  -53.5585,            // elevation (dark; NOAA gives no value)
                                  //
                                  Fmi::DateTime(DEC_31_2012, Fmi::TimeDuration(8, 6, 21)),
                                  Fmi::DateTime(DEC_31_2012, Fmi::TimeDuration(16, 1, 32)),
                                  Fmi::TimeDuration(12, 3, 37),
                                  Fmi::TimeDuration(7, 55, 11)));

  /* Chicago, IL (-6 hrs, DST)
   */
  test_data.push_back(test_data_t("Chicago (-6)",
                                  "America/Chicago",
                                  LON_W(87, 39, 0),
                                  LAT_N(41, 51, 0),
                                  //
                                  Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(8, 0, 0)),
                                  23.419408805735358,  // declination
                                  82.4293,             // azimuth
                                  27.776,              // elevation
                                  //
                                  Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(5, 15, 10)),
                                  Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(20, 28, 35)),
                                  Fmi::TimeDuration(12, 51, 45),
                                  Fmi::TimeDuration(15, 13, 25)));

  /* Bombay, India (+5:30 hrs)
   */
  test_data.push_back(test_data_t("Mumbai (+5:30)",
                                  "Asia/Calcutta",
                                  LON_E(72, 50, 0),
                                  LAT_N(18, 56, 0),  // whole India in one time zone
                                  //
                                  Fmi::DateTime(JUN_18_2019, Fmi::TimeDuration(13, 20, 0)),
                                  23.3976,  // declination
                                  297.186,  // azimuth
                                  79.6093,  // elevation
                                  //
                                  Fmi::DateTime(JUN_18_2019, Fmi::TimeDuration(6, 1, 38)),
                                  Fmi::DateTime(JUN_18_2019, Fmi::TimeDuration(19, 17, 48)),
                                  Fmi::TimeDuration(12, 39, 36),
                                  Fmi::TimeDuration(13, 16, 10)));

  /* Kiribati (+14 time zone)
   *
   * NOTE: NOAA web pages don't take > +-12hr time zones. The reference values
   *       have been calculated with UTC setup and -1 day:
   *
   *       azel.html:
   *           Offset to UTC:      0
   *           Daylight saving:    no
   *           Date:               Jun 17th 2008
   *           Time:               18:00:00 (= 8am at UTC+14)
   */
  test_data.push_back(test_data_t(
      "Kiribati (+14)",
      "Pacific/Kiritimati",
      LON_W(157, 42, 0),
      LAT_N(1, 52, 0),
      //
      Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(8, 0, 0)),
      23.40385438036006,  // declination
      65.6055,            // azimuth
      20.9652,            // elevation
      //
      Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(6, 24, 58)),   // NOAA says 16:24:58 UTC (17th)
      Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(18, 38, 49)),  // NOAA says 4:38:49 UTC (18th)
      Fmi::TimeDuration(12, 31, 47),                              // NOAA says 22:31:47 UTC (17th)
      Fmi::TimeDuration(12, 13, 51)));

  /* Honolulu, HI (-10 hrs, no DST)
   */
  test_data.push_back(test_data_t("Honolulu (-10)",
                                  "Pacific/Honolulu",
                                  LON_W(157, 51, 0),
                                  LAT_N(21, 18, 0),
                                  //
                                  Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(19, 37, 0)),
                                  23.429473208579576,  // declination
                                  297.686,             // azimuth
                                  -5.2182,             // elevation
                                  //
                                  Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(5, 49, 47)),
                                  Fmi::DateTime(JUN_18_2008, Fmi::TimeDuration(19, 15, 37)),
                                  Fmi::TimeDuration(12, 32, 35),
                                  Fmi::TimeDuration(13, 25, 50)));

  /* Namaka, Fidzi (+12 hours, DST)
   */

  test_data.push_back(test_data_t("Namaka (+12)",
                                  "Pacific/Fiji",
                                  LON_E(177, 58, 59),
                                  LAT_S(17, 45, 57),
                                  //
                                  Fmi::DateTime(OCT_7_2013, Fmi::TimeDuration(8, 0, 0)),
                                  -5.41583,  // declination
                                  85.5431,   // azimuth
                                  31.1536,   // elevation
                                  //
                                  Fmi::DateTime(OCT_7_2013, Fmi::TimeDuration(5, 45, 38)),
                                  Fmi::DateTime(OCT_7_2013, Fmi::TimeDuration(18, 6, 36)),
                                  Fmi::TimeDuration(11, 56, 8),
                                  Fmi::TimeDuration(12, 20, 58)));

  /* Pago Pago, American Samoa (-11, no DST)
   */

  test_data.push_back(test_data_t("Apia (+11)",
                                  "Pacific/Pago_Pago",
                                  LON_W(170, 42, 7),
                                  LAT_S(14, 16, 41),
                                  //
                                  Fmi::DateTime(OCT_7_2013, Fmi::TimeDuration(8, 0, 0)),
                                  -5.78214,  // declination
                                  89.0152,   // azimuth
                                  27.9459,   // elevation
                                  //
                                  Fmi::DateTime(OCT_7_2013, Fmi::TimeDuration(6, 1, 11)),
                                  Fmi::DateTime(OCT_7_2013, Fmi::TimeDuration(18, 19, 55)),
                                  Fmi::TimeDuration(12, 10, 35),
                                  Fmi::TimeDuration(12, 18, 44)));

  /* Wellington 2024-Jan-10 12:00:00
   */
  test_data.push_back(test_data_t("Wellington",
                                  "Pacific/Auckland",
                                  LON_E(174, 46, 32),
                                  LAT_N(-41, 46, 14),
                                  //
                                  Fmi::DateTime(JAN_10_2024, Fmi::TimeDuration(12, 0, 0)),
                                  -22.0677,  // declination
                                  52.3171,   // azimuth
                                  63.9919,   // elevation
                                  //
                                  Fmi::DateTime(JAN_10_2024, Fmi::TimeDuration(6, 2, 28)),
                                  Fmi::DateTime(JAN_10_2024, Fmi::TimeDuration(20, 53, 10)),
                                  Fmi::TimeDuration(13, 27, 48),
                                  Fmi::TimeDuration(14, 50, 42)));

  /* Nauru 2024-Jan-10 12:00:00
   */
  test_data.push_back(test_data_t("Nauru",
                                  "Pacific/Nauru",
                                  LON_E(166, 55, 0),
                                  LAT_S(0, 32, 0),
                                  //
                                  Fmi::DateTime(JAN_10_2024, Fmi::TimeDuration(12, 0, 0)),
                                  -22.0617,  // declination
                                  147.088,   // azimuth
                                  64.0659,   // elevation
                                  //
                                  Fmi::DateTime(JAN_10_2024, Fmi::TimeDuration(6, 54, 53)),
                                  Fmi::DateTime(JAN_10_2024, Fmi::TimeDuration(19, 4, 1)),
                                  Fmi::TimeDuration(12, 59, 15),
                                  Fmi::TimeDuration(12, 9, 8)));

  /* Sörvågen 2024-Jan-17 8:00:00
   */
  test_data.push_back(test_data_t("Sörvågen",
                                  "Europe/Oslo",
                                  LON_E(25, 58, 9),
                                  LAT_N(70, 58, 53),
                                  //
                                  Fmi::DateTime(JAN_17_2024, Fmi::TimeDuration(8, 0, 0)),
                                  -20.8258,  // declination
                                  132.321,   // azimuth
                                  -8.3843,   // elevation
                                  //
                                  Fmi::DateTime(JAN_22_2024, Fmi::TimeDuration(11, 1, 56)),
                                  Fmi::DateTime(NOV_20_2023, Fmi::TimeDuration(11, 33, 52)),
                                  Fmi::TimeDuration(11, 25, 51),
                                  Fmi::TimeDuration(0, 0, 0)));
};

#define validate(a, b, factor)                                         \
  if (std::isnan(b))                                                   \
  {                                                                    \
    cerr << "NOT TESTED " << #a << ": " << a << endl;                  \
  }                                                                    \
  else if (floor((a) * (factor) + 0.5) == floor((b) * (factor) + 0.5)) \
  {                                                                    \
    cerr << "OK " << #a << ": " << a << " ~ " << b << endl;            \
  }                                                                    \
  else                                                                 \
  {                                                                    \
    cerr << "FAILED " << #a << ": " << a << " != " << b << endl;       \
    fails++;                                                           \
  }

#define validate_time(a, b)                                      \
  if (abs(((a) - (b)).total_seconds()) == 0)                     \
  {                                                              \
    cerr << "OK " << #a << ": " << a << " = " << b << endl;      \
  }                                                              \
  else if (abs(((a) - (b)).total_seconds()) <= 1)                \
  {                                                              \
    cerr << "OK " << #a << ": " << a << " ~ " << b << endl;      \
  }                                                              \
  else                                                           \
  {                                                              \
    cerr << "FAILED " << #a << ": " << a << " != " << b << endl; \
    fails++;                                                     \
  }

#define not_tested_time(a)                            \
  {                                                   \
    cerr << "NOT TESTED " << #a << ": " << a << endl; \
  }

/*
 */
int main(int argc, const char **argv)
{
  unsigned fails = 0;

  prepare_test_data();

  for (unsigned n = 0; n < test_data.size(); n++)
  {
    test_data_t *td = &test_data[n];

    cout << "\n*** " << td->title << " " << td->when << " (" << td->tz_str << ") ***\n\n";

    // For Posix time zone date, see i.e.
    //
    // <http://home.tiscali.nl/~t876506/TZworld.html>
    // <http://www.timeanddate.com/library/abbreviations/timezones/eu/eet.html>
    // <http://www.timeanddate.com/library/abbreviations/timezones/>
    //
    // <http://www.kellonaika.fi/aikavyohykkeet.php>
    // <http://en.wikipedia.org/wiki/List_of_zoneinfo_timezones>
    //

    Fmi::TimeZonePtr tz = tz_from_region(td->tz_str);

    if (!tz)
      throw runtime_error("Unknown time zone: '" + string(td->tz_str) + "'");

    //---
    // EXCEPTION_ON_ERROR: throws up if given time is non-existing, or possible
    //                      duplicate (happens in night, when DST changes)
    //

    Fmi::LocalDateTime ldt =
        Fmi::TimeParser::make_time(td->when.date(), td->when.time_of_day(), tz);

    solar_position_t sp = solar_position(ldt, td->lon, td->lat);

    validate(sp.declination, td->right_decl, 100);
    validate(sp.azimuth, td->right_azim, 100);
    validate(sp.elevation, td->right_elev, 100);

    //---
    solar_time_t ss = solar_time(ldt, td->lon, td->lat);

    validate_time(ss.sunrise.local_time(), td->right_sunrise);
    validate_time(ss.sunset.local_time(), td->right_sunset);

    // Skip the test if no noon given for comparison
    //
    if (td->right_noon.total_seconds() == 0)
    {
      not_tested_time(ss.noon);
    }
    else
    {
      validate_time(ss.noon.local_time(), Fmi::DateTime(td->when.date(), td->right_noon));
    }

    validate_time(ss.daylength(), td->daylen);
  }

  // Near the south pole the sunrise search used to loop forever. A result or an exception is
  // accepted, the call must just return. The thread is detached so that a hang fails the test
  // instead of hanging it.
  for (double lat : {-90.0, -89.9})
  {
    auto tz = Fmi::TimeZoneFactory::instance().time_zone_from_string("UTC");
    Fmi::LocalDateTime ldt(Fmi::DateTime(Fmi::Date(2023, 1, 15), Fmi::Hours(12)), tz);
    auto done = std::make_shared<std::promise<void>>();
    auto finished = done->get_future();
    std::thread(
        [done, ldt, lat]()
        {
          try
          {
            solar_time(ldt, 25, lat);
          }
          catch (...)
          {
          }
          done->set_value();
        })
        .detach();
    if (finished.wait_for(std::chrono::seconds(10)) == std::future_status::ready)
      cerr << "OK solar_time at latitude " << lat << " returns" << endl;
    else
    {
      cerr << "FAILED solar_time at latitude " << lat << " does not return" << endl;
      fails++;
    }
  }

  // Day lengths at 60-89.5 degrees north and south around the equinoxes and solstices compared
  // with minutes of sun above the horizon from the low precision almanac formulas. On days with
  // the sun up or down all day the result must be 24 h or 0 h; transition days, where the
  // sunrise/sunset search works on one instant of the day, may differ more.
  {
    auto rad = [](double d) { return d * M_PI / 180; };
    auto elevation = [&](double jd, double lat, double lon)
    {
      double n = jd - 2451545.0;
      double L = std::fmod(280.460 + 0.9856474 * n, 360);
      double g = rad(std::fmod(357.528 + 0.9856003 * n, 360));
      double lambda = rad(L + 1.915 * std::sin(g) + 0.020 * std::sin(2 * g));
      double eps = rad(23.439 - 0.0000004 * n);
      double ra = std::atan2(std::cos(eps) * std::sin(lambda), std::cos(lambda));
      double dec = std::asin(std::sin(eps) * std::sin(lambda));
      double gmst = std::fmod(280.46061837 + 360.98564736629 * n, 360);
      double ha = rad(gmst + lon) - ra;
      return std::asin(std::sin(rad(lat)) * std::sin(dec) +
                       std::cos(rad(lat)) * std::cos(dec) * std::cos(ha)) *
             180 / M_PI;
    };

    auto tz = Fmi::TimeZoneFactory::instance().time_zone_from_string("UTC");
    const double lon = 0;
    unsigned sweep_fails = 0;
    unsigned count = 0;
    const std::vector<Fmi::Date> centers = {Fmi::Date(2023, 3, 20),
                                            Fmi::Date(2023, 6, 21),
                                            Fmi::Date(2023, 9, 23),
                                            Fmi::Date(2023, 12, 21),
                                            Fmi::Date(2024, 3, 20),
                                            Fmi::Date(2024, 6, 21),
                                            Fmi::Date(2024, 9, 22),
                                            Fmi::Date(2024, 12, 21)};
    for (const auto &center : centers)
      for (int dd = -20; dd <= 20; dd++)
        for (double absLat = 60; absLat <= 89.5; absLat += 0.5)
          for (double lat : {absLat, -absLat})
          {
            Fmi::Date day = (Fmi::DateTime(center) + Fmi::Hours(24 * dd)).date();
            double jd0 = 2451544.5 + (day - Fmi::Date(2000, 1, 1));
            int up = 0;
            for (int i = 0; i < 1440; i++)
              if (elevation(jd0 + (i + 0.5) / 1440, lat, lon) > -0.833)
                ++up;

            Fmi::LocalDateTime ldt(Fmi::DateTime(day, Fmi::Hours(12)), tz);
            long minutes = solar_time(ldt, lon, lat).daylength().total_seconds() / 60;
            long limit = ((up == 0 || up == 1440) ? 30 : 400);
            ++count;
            if (std::abs(minutes - up) > limit)
            {
              cerr << "FAILED day length at latitude " << lat << " on " << day << ": " << minutes
                   << " minutes, expected " << up << endl;
              ++sweep_fails;
            }
          }
    if (sweep_fails == 0)
      cerr << "OK " << count << " polar day lengths" << endl;
    fails += sweep_fails;
  }

  // The moon rises and sets between two calculation hours
  {
    auto tz = Fmi::TimeZoneFactory::instance().time_zone_from_string("UTC");
    Fmi::LocalDateTime ldt(Fmi::DateTime(Fmi::Date(2026, 3, 14), Fmi::Hours(12)), tz);
    const auto lt = lunar_time(ldt, 25, 65, true);
    if (lt.moonrise_today() && lt.moonset_today() && lt.moonrise < lt.moonset)
      cerr << "OK short lunar visit above the horizon" << endl;
    else
    {
      cerr << "FAILED short lunar visit above the horizon is not found" << endl;
      fails++;
    }
  }

  // The moon rises during the last hour of a 25 hour day
  {
    auto tz = Fmi::TimeZoneFactory::instance().time_zone_from_string("Europe/Helsinki");
    Fmi::LocalDateTime ldt(Fmi::Date(2013, 10, 27),
                           Fmi::Hours(12),
                           tz,
                           Fmi::LocalDateTime::EXCEPTION_ON_ERROR);
    const auto lt = lunar_time(ldt, 23, 60, true);
    if (lt.moonrise_today() && lt.moonset_today() &&
        lt.moonrise.local_time().time_of_day().hours() == 23)
      cerr << "OK moonrise in the last hour of the day when DST ends" << endl;
    else
    {
      cerr << "FAILED moonrise in the last hour of the day when DST ends is not found" << endl;
      fails++;
    }
  }

  cout << "\n" << fails << " failures.\n";
  return fails ? -1 : 0;
}
