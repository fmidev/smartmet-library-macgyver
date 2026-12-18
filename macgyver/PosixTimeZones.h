// ======================================================================
/*!
 * \file
 * \brief Which POSIX TZ rule strings are accepted as time zone names
 */
// ======================================================================
/*!
 * POSIX TZ rule strings such as "EET-2EEST,M3.5.0/3,M10.5.0/4" can be used
 * as time zone names in TimeZones::time_zone_from_string,
 * TimeZoneFactory::time_zone_from_string and TimeZonePtr(const std::string&),
 * subject to the policy set here. The names may come from requests (the tz
 * option of the plugins), hence POSIX rules are not accepted by default.
 * Region names such as "Europe/Helsinki" are not affected.
 *
 * Nor is the local time zone of a process given by the TZ environment
 * variable: a program resolving it calls date::time_zone::locate_posix_zone
 * directly, which accepts any valid rule.
 *
 * The policy is process wide. It is meant to be set once at startup, before
 * time zones are looked up.
 */
// ======================================================================

#pragma once

#include "LocalDateTime.h"
#include <string>

namespace Fmi
{
namespace PosixTimeZones
{
enum class Policy
{
  Disabled,  //!< POSIX rules are not accepted (the default)
  Listed,    //!< only rules given to allow() are accepted
  Any        //!< any valid rule is accepted, up to the limit of distinct POSIX zones
};

//! Set the policy
void set_policy(Policy thePolicy);

//! The current policy
Policy policy();

/*!
 * \brief Accept the rule with the Listed policy
 *
 * Equivalent spellings of the rule are accepted too. Throws if the string
 * is not a valid POSIX rule, or if the limit of distinct POSIX zones has
 * been reached.
 */
TimeZonePtr allow(const std::string& theRule);

/*!
 * \brief The zone of a rule if the policy accepts it
 *
 * Returns nullptr if the policy does not accept the rule or if the string
 * is not a valid rule. With the Listed policy no zone is created for a rule
 * not given to allow(). Throws if the policy is Any and the limit of
 * distinct POSIX zones has been reached.
 */
const date::time_zone* find(const std::string& theRule);

}  // namespace PosixTimeZones
}  // namespace Fmi

// ======================================================================
