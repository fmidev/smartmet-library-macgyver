#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>
#include "NumericCast.h"  // Assuming this is the header with our implementation

TEST_CASE("numeric_cast basic functionality", "[numeric_cast]") {
    SECTION("Same type casts") {
        REQUIRE(Fmi::numeric_cast<int>(42) == 42);
        REQUIRE(Fmi::numeric_cast<double>(3.14) == 3.14);
    }

    SECTION("Valid integer conversions") {
        REQUIRE(Fmi::numeric_cast<int32_t>(int16_t{100}) == 100);
        REQUIRE(Fmi::numeric_cast<int64_t>(int32_t{1000000}) == 1000000);
        REQUIRE(Fmi::numeric_cast<int16_t>(int8_t{50}) == 50);
    }

    SECTION("Valid floating point to integer conversions") {
        REQUIRE(Fmi::numeric_cast<int32_t>(2.0f) == 2);
        REQUIRE(Fmi::numeric_cast<int64_t>(3.0) == 3);
    }
}

TEST_CASE("numeric_cast signed/unsigned conversions", "[numeric_cast]") {
    SECTION("Unsigned to signed valid conversions") {
        REQUIRE(Fmi::numeric_cast<int32_t>(uint16_t{1000}) == 1000);
        REQUIRE(Fmi::numeric_cast<int64_t>(uint32_t{1000000}) == 1000000);
    }

    SECTION("Signed to unsigned valid conversions") {
        REQUIRE(Fmi::numeric_cast<uint32_t>(int16_t{1000}) == 1000);
        REQUIRE(Fmi::numeric_cast<uint64_t>(int32_t{1000000}) == 1000000);
    }
}

TEST_CASE("numeric_cast overflow checks", "[numeric_cast]") {
    SECTION("Unsigned to signed overflow") {
        uint32_t large_unsigned = std::numeric_limits<int32_t>::max();
        large_unsigned++;  // Now larger than max signed int32

        REQUIRE_THROWS_AS(
            Fmi::numeric_cast<int32_t>(large_unsigned),
            Fmi::Exception
        );
    }

    SECTION("Signed to unsigned negative value") {
        REQUIRE_THROWS_AS(
            Fmi::numeric_cast<uint32_t>(int32_t{-1}),
            Fmi::Exception
        );
    }

    SECTION("Integer overflow") {
        int32_t large_int = std::numeric_limits<int16_t>::max();
        large_int++;  // Now larger than max int16

        REQUIRE_THROWS_AS(
            Fmi::numeric_cast<int16_t>(large_int),
            Fmi::Exception
        );

        REQUIRE_THROWS_AS(
            Fmi::numeric_cast<int64_t>(std::numeric_limits<uint64_t>::max()),
            Fmi::Exception
        );
    }
}

TEST_CASE("numeric_cast floating point checks", "[numeric_cast]") {
    SECTION("Float to integer overflow") {
        float large_float = static_cast<float>(std::numeric_limits<int32_t>::max()) * 2.0f;

        REQUIRE_THROWS_AS(
            Fmi::numeric_cast<int32_t>(large_float),
            Fmi::Exception
        );
    }

    SECTION("Float just above the integer range") {
        // The largest values of the integer types are not exactly representable as
        // floating point numbers, they are rounded up to the next power of two
        REQUIRE_THROWS_AS(Fmi::numeric_cast<int32_t>(2147483648.0f), Fmi::Exception);
        REQUIRE_THROWS_AS(Fmi::numeric_cast<int64_t>(9223372036854775808.0), Fmi::Exception);
        REQUIRE_THROWS_AS(Fmi::numeric_cast<int64_t>(9223372036854775808.0f), Fmi::Exception);

        REQUIRE(Fmi::numeric_cast<int32_t>(2147483647.0) == std::numeric_limits<int32_t>::max());
        REQUIRE(Fmi::numeric_cast<int32_t>(-2147483648.0) == std::numeric_limits<int32_t>::min());
        REQUIRE(Fmi::numeric_cast<int32_t>(2147483520.0f) == 2147483520);
        REQUIRE(Fmi::numeric_cast<int64_t>(-9223372036854775808.0) ==
                std::numeric_limits<int64_t>::min());
    }

    SECTION("NaN to integer") {
        REQUIRE_THROWS_AS(
            Fmi::numeric_cast<int32_t>(std::numeric_limits<float>::quiet_NaN()), Fmi::Exception);
        REQUIRE_THROWS_AS(
            Fmi::numeric_cast<int64_t>(std::numeric_limits<double>::quiet_NaN()), Fmi::Exception);
    }

    SECTION("Float to unsigned integer") {
        REQUIRE(Fmi::numeric_cast<uint32_t>(1.0) == 1u);
        REQUIRE(Fmi::numeric_cast<uint32_t>(4294967295.0) == 4294967295u);
        REQUIRE_THROWS_AS(Fmi::numeric_cast<uint32_t>(-1.0), Fmi::Exception);
        REQUIRE_THROWS_AS(Fmi::numeric_cast<uint32_t>(4294967296.0), Fmi::Exception);
        REQUIRE_THROWS_AS(Fmi::numeric_cast<uint64_t>(18446744073709551616.0), Fmi::Exception);
        REQUIRE_THROWS_AS(
            Fmi::numeric_cast<uint32_t>(std::numeric_limits<double>::quiet_NaN()), Fmi::Exception);
    }

    SECTION("Double to float potential precision loss") {
        double precise_value = 1.23456789012345;
        float float_value = Fmi::numeric_cast<float>(precise_value);

        // Verify the cast succeeds but expect some precision loss
        REQUIRE(std::abs(float_value - precise_value) < 1e-6f);
    }
}

TEST_CASE("numeric_cast edge cases", "[numeric_cast]") {
    SECTION("Maximum values") {
        REQUIRE(Fmi::numeric_cast<int32_t>(std::numeric_limits<int16_t>::max()) 
                == std::numeric_limits<int16_t>::max());
    }

    SECTION("Minimum values") {
        REQUIRE(Fmi::numeric_cast<int32_t>(std::numeric_limits<int16_t>::min()) 
                == std::numeric_limits<int16_t>::min());
    }

    SECTION("Zero conversions") {
        REQUIRE(Fmi::numeric_cast<uint32_t>(0) == 0);
        REQUIRE(Fmi::numeric_cast<int32_t>(0u) == 0);
        REQUIRE(Fmi::numeric_cast<float>(0) == 0.0f);
    }
}

TEST_CASE("numeric_cast from long long types", "[numeric_cast]") {
    SECTION("long long to size_t") {
        REQUIRE(Fmi::numeric_cast<std::size_t>(42LL) == 42U);
        REQUIRE_THROWS_AS(Fmi::numeric_cast<std::size_t>(-1LL), Fmi::Exception);
    }

    SECTION("unsigned long long to int") {
        REQUIRE(Fmi::numeric_cast<int>(42ULL) == 42);
        REQUIRE_THROWS_AS(Fmi::numeric_cast<int>(1ULL << 40), Fmi::Exception);
    }
}
