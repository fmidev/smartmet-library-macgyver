// Tests of the template data type

#define BOOST_TEST_MODULE "CDTTest"

#include "CDT.h"
#include "Exception.h"
#include <boost/test/included/unit_test.hpp>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <thread>
#include <vector>

using Fmi::CDT;
using std::string;

namespace
{
string text(const CDT& value)
{
  return value.GetString();
}

CDT sample()
{
  CDT data;
  data["name"] = "x";
  data["rows"][0]["t"] = 1.5;
  data["rows"][1]["t"] = 2;
  return data;
}
}  // namespace

BOOST_AUTO_TEST_CASE(types)
{
  BOOST_CHECK_EQUAL(CDT().GetType(), CDT::UNDEF);
  BOOST_CHECK_EQUAL(CDT(1).GetType(), CDT::INT_VAL);
  BOOST_CHECK_EQUAL(CDT(1U).GetType(), CDT::INT_VAL);
  BOOST_CHECK_EQUAL(CDT(1L).GetType(), CDT::INT_VAL);
  BOOST_CHECK_EQUAL(CDT(1UL).GetType(), CDT::INT_VAL);
  BOOST_CHECK_EQUAL(CDT(1LL).GetType(), CDT::INT_VAL);
  BOOST_CHECK_EQUAL(CDT(1ULL).GetType(), CDT::INT_VAL);
  BOOST_CHECK_EQUAL(CDT(true).GetType(), CDT::INT_VAL);
  BOOST_CHECK_EQUAL(CDT(1.0F).GetType(), CDT::REAL_VAL);
  BOOST_CHECK_EQUAL(CDT(1.0).GetType(), CDT::REAL_VAL);
  BOOST_CHECK_EQUAL(CDT("1").GetType(), CDT::STRING_VAL);
  BOOST_CHECK_EQUAL(CDT(string("1")).GetType(), CDT::STRING_VAL);
  for (const auto type :
       {CDT::UNDEF, CDT::INT_VAL, CDT::REAL_VAL, CDT::STRING_VAL, CDT::ARRAY_VAL, CDT::HASH_VAL})
  {
    const CDT value(type);
    BOOST_CHECK_EQUAL(value.GetType(), type);
    BOOST_CHECK_EQUAL(value.Size(), 0);
    BOOST_CHECK(!value.Nonzero());
  }
}

BOOST_AUTO_TEST_CASE(number_to_string)
{
  BOOST_CHECK_EQUAL(text(-7), "-7");
  BOOST_CHECK_EQUAL(text(std::numeric_limits<std::int64_t>::min()), "-9223372036854775808");
  BOOST_CHECK_EQUAL(text(5.0), "5");
  BOOST_CHECK_EQUAL(text(0.1), "0.1");
  BOOST_CHECK_EQUAL(text(0.1 + 0.2), "0.30000000000000004");
  BOOST_CHECK_EQUAL(text(1.0 / 3), "0.3333333333333333");
  BOOST_CHECK_EQUAL(text(1234567.891), "1234567.891");
  BOOST_CHECK_EQUAL(text(1e16), "1e+16");
  BOOST_CHECK_EQUAL(text(1e20), "1e+20");
  BOOST_CHECK_EQUAL(text(1e-7), "1e-07");
  BOOST_CHECK_EQUAL(text(std::numeric_limits<double>::infinity()), "inf");
  BOOST_CHECK_EQUAL(text(std::numeric_limits<double>::quiet_NaN()), "nan");
  BOOST_CHECK_EQUAL(text(CDT()), "");
  BOOST_CHECK_EQUAL(text(CDT::ARRAY_VAL), "ARRAY");
  BOOST_CHECK_EQUAL(text(CDT::HASH_VAL), "HASH");

  // The text gives the same number
  for (const double value : {0.1 + 0.2, 1.0 / 3, 1e300 / 7, 60.1695, -24.93545})
    BOOST_CHECK_EQUAL(CDT(text(value)).GetFloat(), value);
}

BOOST_AUTO_TEST_CASE(string_to_number)
{
  auto type = [](const char* value) { return CDT(value).GetNumber().GetType(); };
  BOOST_CHECK_EQUAL(type("12"), CDT::INT_VAL);
  BOOST_CHECK_EQUAL(type("-12"), CDT::INT_VAL);
  BOOST_CHECK_EQUAL(type(""), CDT::INT_VAL);
  BOOST_CHECK_EQUAL(type("12.0"), CDT::REAL_VAL);
  BOOST_CHECK_EQUAL(type("x"), CDT::REAL_VAL);

  BOOST_CHECK_EQUAL(CDT("007").GetInt(), 7);
  BOOST_CHECK_EQUAL(CDT("+5").GetInt(), 5);
  BOOST_CHECK_EQUAL(CDT("2.9").GetInt(), 2);
  BOOST_CHECK_EQUAL(CDT("99999999999999999999").GetInt(), std::numeric_limits<std::int64_t>::max());
  BOOST_CHECK_EQUAL(CDT("-1.50e3").GetFloat(), -1500);
  BOOST_CHECK_EQUAL(CDT(".5").GetFloat(), 0.5);
  for (const char* invalid : {"x", "5.", "5x", " 5", "5 ", "1e", "1e+", "0x10", "--1", "nan"})
    BOOST_CHECK_EQUAL(CDT(invalid).GetFloat(), 0);
  BOOST_CHECK_EQUAL(CDT(string("5\0", 2)).GetFloat(), 0);

  BOOST_CHECK_EQUAL(CDT(-2.9).GetInt(), -2);
  BOOST_CHECK_EQUAL(CDT(1e30).GetInt(), std::numeric_limits<std::int64_t>::min());
  BOOST_CHECK_EQUAL(CDT(std::nan("")).GetInt(), std::numeric_limits<std::int64_t>::min());
  BOOST_CHECK_EQUAL(sample().GetInt(), 0);
  BOOST_CHECK_EQUAL(sample().GetNumber().GetInt(), 2);

  // Reading does not change the value
  const CDT value("12");
  BOOST_CHECK_EQUAL(value.GetFloat(), 12);
  BOOST_CHECK_EQUAL(value.GetType(), CDT::STRING_VAL);
}

BOOST_AUTO_TEST_CASE(element_access)
{
  CDT data = sample();
  BOOST_CHECK_EQUAL(data.GetType(), CDT::HASH_VAL);
  BOOST_CHECK_EQUAL(data["rows"].GetType(), CDT::ARRAY_VAL);
  BOOST_CHECK_EQUAL(data["rows"].Size(), 2);
  BOOST_CHECK(data.Exists("name"));
  BOOST_CHECK(!data.Exists("none"));
  BOOST_CHECK_EQUAL(text(data.At("rows").At(1).At("t")), "2");

  // Reading does not add elements
  const CDT& view = data;
  BOOST_CHECK_EQUAL(view["none"]["x"][7].GetType(), CDT::UNDEF);
  BOOST_CHECK_EQUAL(view["rows"][2].GetType(), CDT::UNDEF);
  BOOST_CHECK_EQUAL(view.GetCDT("rows").GetCDT(9).GetType(), CDT::UNDEF);
  BOOST_CHECK_EQUAL(data.Size(), 2);

  data["list"][2] = "c";
  BOOST_CHECK_EQUAL(data["list"].GetJSON(), R"([null,null,"c"])");
  CDT hash(CDT::HASH_VAL);
  hash[3] = "x";
  BOOST_CHECK(hash.Exists("3"));

  BOOST_CHECK_THROW(data.At("none"), Fmi::Exception);
  BOOST_CHECK_THROW(data["rows"].At(2), Fmi::Exception);
  BOOST_CHECK_THROW(data["rows"].At("x"), Fmi::Exception);
  BOOST_CHECK_THROW(data["name"]["x"], Fmi::Exception);
  BOOST_CHECK_THROW(data["name"][0], Fmi::Exception);
  BOOST_CHECK_THROW(data["rows"]["x"], Fmi::Exception);
  BOOST_CHECK_THROW(data["rows"].Exists("x"), Fmi::Exception);
  BOOST_CHECK_THROW(data["rows"][std::numeric_limits<std::size_t>::max()], Fmi::Exception);
  BOOST_CHECK_THROW(data["name"].PushBack(1), Fmi::Exception);
  BOOST_CHECK_THROW(data["rows"].Begin(), Fmi::Exception);
}

BOOST_AUTO_TEST_CASE(key_order)
{
  CDT data;
  for (const char* key : {"z", "B", "a", "10", "9"})
    data[string(key)] = 1;
  string keys;
  for (auto it = data.Begin(); it != data.End(); ++it)
    keys += it->first + ",";
  BOOST_CHECK_EQUAL(keys, "10,9,B,a,z,");
}

// Changing a value never changes its copies
BOOST_AUTO_TEST_CASE(copies)
{
  const CDT original = sample();
  const string expected = original.GetJSON();

  CDT copy = original;
  copy["name"] = "y";
  copy["rows"][0]["t"] = 9;
  copy["rows"].PushBack(1);
  copy.At("rows").At(1).At("t") = 7;
  for (auto it = copy.Begin(); it != copy.End(); ++it)
    it->second = 0;
  BOOST_CHECK_EQUAL(original.GetJSON(), expected);

  CDT array = original["rows"];
  array.PushBack(array);  // a copy of itself
  BOOST_CHECK_EQUAL(array.Size(), 3);
  BOOST_CHECK_EQUAL(array[2].Size(), 2);
  BOOST_CHECK_EQUAL(original.GetJSON(), expected);

  CDT merged = original;
  merged.MergeCDT(sample());
  merged["rows"].MergeCDT(merged["rows"]);
  BOOST_CHECK_EQUAL(merged["rows"].Size(), 4);
  BOOST_CHECK_EQUAL(original.GetJSON(), expected);

  CDT child = original;
  child = child["rows"];
  BOOST_CHECK_EQUAL(child.Size(), 2);
  CDT& same = child;
  child = same;
  BOOST_CHECK_EQUAL(child.Size(), 2);

  CDT source = original;
  const CDT target = std::move(source);
  BOOST_CHECK_EQUAL(target.GetJSON(), expected);
  source = "usable";
  BOOST_CHECK_EQUAL(text(source), "usable");
}

BOOST_AUTO_TEST_CASE(concat)
{
  CDT value;
  value.Concat("a").Concat("b");
  BOOST_CHECK_EQUAL(text(value), "ab");
  CDT number(1.5);
  BOOST_CHECK_EQUAL(text(number.Concat("x")), "1.5x");
  BOOST_CHECK_EQUAL(number.GetType(), CDT::STRING_VAL);
  BOOST_CHECK_THROW(CDT(CDT::ARRAY_VAL).Concat("x"), Fmi::Exception);
}

BOOST_AUTO_TEST_CASE(merge)
{
  CDT a;
  a["both"]["x"] = 1;
  a["a"] = 1;
  CDT b;
  b["both"]["x"] = 2;
  b["both"]["y"] = 2;
  b["b"] = 2;

  CDT fast = a;
  fast.MergeCDT(b);
  BOOST_CHECK_EQUAL(fast.GetJSON(), R"({"a":1,"b":2,"both":{"x":1}})");
  CDT deep = a;
  BOOST_CHECK_THROW(deep.MergeCDT(b, CDT::DEEP_MERGE), Fmi::Exception);  // x is a number in both
  a["both"] = CDT();
  a["both"]["z"] = 1;
  a.MergeCDT(b, CDT::DEEP_MERGE);
  BOOST_CHECK_EQUAL(a.GetJSON(), R"({"a":1,"b":2,"both":{"x":2,"y":2,"z":1}})");

  CDT array;
  array.PushBack("k");
  array.PushBack("v");
  CDT hash;
  hash["h"] = 1;
  CDT pairs = array;
  pairs.MergeCDT(hash);
  BOOST_CHECK_EQUAL(pairs.GetJSON(), R"(["k","v","h",1])");
  hash.MergeCDT(array);
  BOOST_CHECK_EQUAL(hash.GetJSON(), R"({"h":1,"k":"v"})");

  CDT empty;
  empty.MergeCDT(array);
  empty.MergeCDT(CDT());
  BOOST_CHECK_EQUAL(empty.GetJSON(), R"(["k","v"])");
  BOOST_CHECK_THROW(empty.MergeCDT("x"), Fmi::Exception);
}

BOOST_AUTO_TEST_CASE(json)
{
  CDT data = sample();
  data["none"] = CDT();
  BOOST_CHECK_EQUAL(data.GetJSON(), R"({"name":"x","none":null,"rows":[{"t":1.5},{"t":2}]})");
  const CDT special("<\"\\\n\x01'>");
  BOOST_CHECK_EQUAL(special.GetJSON(), R"("\u003c\"\\\n\u0001'\u003e")");
  BOOST_CHECK_EQUAL(special.GetJSON(false), R"(<\"\\\n\u0001'>)");
  BOOST_CHECK_EQUAL(CDT(1.5).GetJSON(false), "1.5");
}

BOOST_AUTO_TEST_CASE(dump)
{
  CDT data;
  data["ab"] = "x'";
  data["c"][0] = 1;
  data["d"] = CDT::ARRAY_VAL;
  BOOST_CHECK_EQUAL(data.RecursiveDump(),
                    "{\n  'ab' : \"x\\'\",\n  'c' : [\n          1\n        ],\n  'd' : [ ]\n}");
  BOOST_CHECK_EQUAL(CDT(5).Dump(), "5");
}

// Many threads read and copy one tree, and change their own copies
BOOST_AUTO_TEST_CASE(shared_between_threads)
{
  const CDT data = sample();
  const string expected = data.GetJSON();
  std::atomic<int> wrong{0};
  std::vector<std::thread> threads;
  for (int id = 0; id < 4; ++id)
    threads.emplace_back(
        [&, id]
        {
          for (int i = 0; i < 1000; ++i)
          {
            CDT copy = data;
            copy["rows"][0]["t"] = id;
            copy["rows"].PushBack(data["rows"]);
            if (copy["rows"][0]["t"].GetInt() != id || data.GetJSON() != expected)
              ++wrong;
          }
        });
  for (auto& thread : threads)
    thread.join();
  BOOST_CHECK_EQUAL(wrong, 0);
}
