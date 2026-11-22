// ======================================================================
/*!
 * \file
 * \brief Regression tests for class WorldTimeZones
 */
// ======================================================================

#include "WorldTimeZones.h"
#include "Exception.h"
#include <boost/test/included/unit_test.hpp>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <unistd.h>
#include <utility>
#include <vector>

using namespace boost::unit_test;

namespace
{
struct Cleanup
{
  Cleanup(const std::string& fn) : fn(fn) {}
  ~Cleanup() { unlink(fn.c_str()); }
  const std::string fn;
};

// Write a 2x2 shapepack covering 0,0...1,1 with the given runs (start index, zone number)
void write_shapepack(const std::string& fn,
                     const std::vector<std::string>& zones,
                     const std::vector<std::pair<uint32_t, uint16_t>>& runs)
{
  std::ofstream out(fn.c_str(), std::ios::binary);
  out << "SHAPEPACK\n2 2 0 0 1 1 " << zones.size() << "\n";
  for (const auto& zone : zones)
    out << zone << "\n";
  const uint32_t size = runs.size();
  out.write(reinterpret_cast<const char*>(&size), sizeof(size));
  for (const auto& run : runs)
  {
    out.write(reinterpret_cast<const char*>(&run.first), sizeof(run.first));
    out.write(reinterpret_cast<const char*>(&run.second), sizeof(run.second));
  }
}
}  // namespace

test_suite* init_unit_test_suite(int argc, char* argv[])
{
  const char* name = "WorldTimeZones tester";
  unit_test_log.set_threshold_level(log_messages);
  framework::master_test_suite().p_name.value = name;
  BOOST_TEST_MESSAGE("");
  BOOST_TEST_MESSAGE(name);
  BOOST_TEST_MESSAGE(std::string(std::strlen(name), '='));
  return nullptr;
}

// The binary search must not read past the last run. Note that the out of
// bounds read is detected reliably only with an address sanitizer.

BOOST_AUTO_TEST_CASE(zone_name_single_run)
{
  BOOST_TEST_MESSAGE(" + WorldTimeZones::zone_name() with a single run");

  const std::string fn = "WorldTimeZones1.tmp";
  Cleanup cleanup(fn);
  write_shapepack(fn, {"A"}, {{0, 1}});

  Fmi::WorldTimeZones zones(fn);
  BOOST_CHECK_EQUAL(zones.zone_name(0, 0), "A");
  BOOST_CHECK_EQUAL(zones.zone_name(1, 0), "A");
  BOOST_CHECK_EQUAL(zones.zone_name(0, 1), "A");
  BOOST_CHECK_EQUAL(zones.zone_name(1, 1), "A");
}

BOOST_AUTO_TEST_CASE(zone_name_last_run)
{
  BOOST_TEST_MESSAGE(" + WorldTimeZones::zone_name() in the last runs");

  const std::string fn = "WorldTimeZones2.tmp";
  Cleanup cleanup(fn);

  // Index is j + i * height: 0 = A, 1 = B, 2 = no zone, 3 = C
  write_shapepack(fn, {"A", "B", "C"}, {{0, 1}, {1, 2}, {2, 0}, {3, 3}});

  Fmi::WorldTimeZones zones(fn);
  BOOST_CHECK_EQUAL(zones.zone_name(0, 0), "A");
  BOOST_CHECK_EQUAL(zones.zone_name(0, 1), "B");
  BOOST_CHECK_THROW(zones.zone_name(1, 0), Fmi::Exception);
  BOOST_CHECK_EQUAL(zones.zone_name(1, 1), "C");
}

BOOST_AUTO_TEST_CASE(zone_name_no_runs)
{
  BOOST_TEST_MESSAGE(" + WorldTimeZones::zone_name() without data");

  const std::string fn = "WorldTimeZones3.tmp";
  Cleanup cleanup(fn);
  write_shapepack(fn, {"A"}, {});

  Fmi::WorldTimeZones zones(fn);
  BOOST_CHECK_THROW(zones.zone_name(0, 0), Fmi::Exception);
}
