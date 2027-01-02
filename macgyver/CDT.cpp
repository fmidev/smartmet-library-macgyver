// ======================================================================
/*!
 * \brief The data of a template: a tree of numbers, strings, arrays and hashes
 */
// ======================================================================

#include "CDT.h"
#include "Exception.h"
#include "StringConversion.h"
#include <fmt/format.h>
#include <atomic>
#include <cstdlib>
#include <limits>
#include <locale.h>

namespace Fmi
{
namespace
{
const CDT& undefined()
{
  static const CDT value;
  return value;
}

// Content that may be changed: a copy if other objects share it
template <typename Container>
Container& unshared(std::shared_ptr<Container>& theContent)
{
  if (theContent.use_count() != 1)
    theContent = std::make_shared<Container>(*theContent);
  else
    // The last other owner may have stopped reading just now in another thread
    std::atomic_thread_fence(std::memory_order_acquire);
  return *theContent;
}

// ----------------------------------------------------------------------
// Numbers and strings
// ----------------------------------------------------------------------

// The shortest text that gives the same number when read
std::string real_to_string(double theValue)
{
  return fmt::format("{}", theValue);
}

double parse_real(const std::string& theText)
{
  static const locale_t classic = newlocale(LC_ALL_MASK, "C", nullptr);
  return strtod_l(theText.c_str(), nullptr, classic);
}

// The number a string stands for when a template calculates with it or compares it as a number.
//
// The conversion itself is done by strtoll and strtod_l. This function exists to decide what
// they do not decide:
//
//  - Whether the number is an integer or a real. "12" must remain an integer and "12.0" and
//    "1e3" are reals, since integers and reals are divided and printed differently. strtod
//    would make every number a real.
//
//  - Whether the text is a number at all. The whole text must be one: strtoll and strtod stop
//    at the first character they cannot use and return what they have read, so "12abc" would
//    be 12. Here it is zero.
//
//  - Which forms are numbers. strtod also accepts leading white space, "inf", "nan" and
//    hexadecimal numbers such as "0x1p3". In template data those are text, and hence zero.
//
// std::from_chars would do the last two, but it does not read reals before GCC 11.
//
// An empty string is the integer zero, and text that is not a number is the real zero. A
// number ending in a decimal point, such as "5.", is not a number. Too large integers
// saturate.
CDT parse_number(const std::string& theText)
{
  const char* pos = theText.c_str();  // ends in NUL, which stops all the scans below
  const char* const end = pos + theText.size();
  auto skip_digits = [&pos]
  {
    const char* const begin = pos;
    while (*pos >= '0' && *pos <= '9')
      ++pos;
    return pos != begin;
  };

  if (*pos == '-' || *pos == '+')
    ++pos;
  skip_digits();
  if (pos == end)
    return std::strtoll(theText.c_str(), nullptr, 10);

  if (*pos == '.')
  {
    ++pos;
    if (pos == end)
      return 0.0;
    skip_digits();
  }
  if (*pos == 'e' || *pos == 'E')
  {
    ++pos;
    if (*pos == '-' || *pos == '+')
      ++pos;
    if (!skip_digits())
      return 0.0;
  }
  return pos == end ? parse_real(theText) : 0.0;
}

// Values that do not fit give the smallest integer
std::int64_t to_integer(double theValue)
{
  constexpr double limit = 9223372036854775808.0;  // 2^63
  if (theValue >= -limit && theValue < limit)
    return static_cast<std::int64_t>(theValue);
  return std::numeric_limits<std::int64_t>::min();
}

// ----------------------------------------------------------------------
// JSON and debug output
// ----------------------------------------------------------------------

// Which characters are escaped in addition to those that JSON requires
enum class Escape
{
  Minimal,
  Html,       // < and >
  JavaScript  // ' and the short forms of \v and \0
};

// The short escape sequence of a character, or null
const char* short_escape(char theChar, Escape theMode)
{
  const bool javascript = (theMode == Escape::JavaScript);
  switch (theChar)
  {
    case '"':
      return "\\\"";
    case '\\':
      return "\\\\";
    case '\b':
      return "\\b";
    case '\f':
      return "\\f";
    case '\n':
      return "\\n";
    case '\r':
      return "\\r";
    case '\t':
      return "\\t";
    case '\'':
      return javascript ? "\\'" : nullptr;
    case '\v':
      return javascript ? "\\v" : nullptr;
    case '\0':
      return javascript ? "\\0" : nullptr;
    default:
      return nullptr;
  }
}

void append_escaped(const std::string& theText, Escape theMode, std::string& theOutput)
{
  const char* const hex = "0123456789abcdef";
  for (const char c : theText)
  {
    const auto code = static_cast<unsigned char>(c);
    if (const char* escaped = short_escape(c, theMode))
      theOutput += escaped;
    else if (code < ' ' || (theMode == Escape::Html && (c == '<' || c == '>')))
    {
      theOutput += "\\u00";
      theOutput += hex[code / 16];
      theOutput += hex[code % 16];
    }
    else
      theOutput += c;
  }
}

void append_json(const CDT& theValue, std::string& theOutput)
{
  switch (theValue.GetType())
  {
    case CDT::UNDEF:
      theOutput += "null";
      break;
    case CDT::INT_VAL:
    case CDT::REAL_VAL:
      theValue.AppendString(theOutput);
      break;
    case CDT::STRING_VAL:
      theOutput += '"';
      append_escaped(theValue.GetString(), Escape::Html, theOutput);
      theOutput += '"';
      break;
    case CDT::ARRAY_VAL:
      theOutput += '[';
      for (std::size_t i = 0; i < theValue.Size(); i++)
      {
        if (i > 0)
          theOutput += ',';
        append_json(theValue.GetCDT(i), theOutput);
      }
      theOutput += ']';
      break;
    case CDT::HASH_VAL:
      theOutput += '{';
      for (auto it = theValue.Begin(); it != theValue.End(); ++it)
      {
        if (it != theValue.Begin())
          theOutput += ',';
        append_json(it->first, theOutput);
        theOutput += ':';
        append_json(it->second, theOutput);
      }
      theOutput += '}';
      break;
  }
}

// The elements of an array or a hash are indented by the offset and two spaces for each level.
// The offset grows by the width of the key. Global means the outermost value of the global
// format.
void append_dump(const CDT& theValue,
                 std::size_t theLevel,
                 std::size_t theOffset,
                 bool theGlobal,
                 std::string& theOutput)
{
  const std::string outer(theOffset + 2 * theLevel, ' ');
  const std::string inner = outer + "  ";
  const char* const separator = theGlobal ? ";\n" : ",\n";

  switch (theValue.GetType())
  {
    case CDT::UNDEF:
    case CDT::INT_VAL:
    case CDT::REAL_VAL:
      theValue.AppendString(theOutput);
      break;
    case CDT::STRING_VAL:
      theOutput += '"';
      append_escaped(theValue.GetString(), Escape::JavaScript, theOutput);
      theOutput += '"';
      break;
    case CDT::ARRAY_VAL:
      if (theValue.Size() == 0)
      {
        theOutput += "[ ]";
        break;
      }
      theOutput += "[\n";
      for (std::size_t i = 0; i < theValue.Size(); i++)
      {
        if (i > 0)
          theOutput += separator;
        theOutput += inner;
        append_dump(theValue.GetCDT(i), theLevel + 1, theOffset, false, theOutput);
      }
      theOutput += "\n" + outer + "]";
      break;
    case CDT::HASH_VAL:
      if (theValue.Size() == 0)
      {
        theOutput += theGlobal ? "" : "{ }";
        break;
      }
      theOutput += theGlobal ? "\n" : "{\n";
      for (auto it = theValue.Begin(); it != theValue.End(); ++it)
      {
        if (it != theValue.Begin())
          theOutput += separator;
        theOutput += inner;
        theOutput += theGlobal ? " " : "'";
        append_escaped(it->first, Escape::JavaScript, theOutput);
        theOutput += theGlobal ? " = " : "' : ";
        const auto width = it->first.size() + (theGlobal ? 4 : 5);
        append_dump(it->second, theLevel + 1, theOffset + width, false, theOutput);
      }
      theOutput += "\n" + outer + (theGlobal ? " " : "}");
      break;
  }
}

}  // namespace

// ----------------------------------------------------------------------
// Construction and access to the content
// ----------------------------------------------------------------------

CDT::CDT(Type theType)
{
  switch (theType)
  {
    case UNDEF:
      break;
    case INT_VAL:
      itsValue = std::int64_t{0};
      break;
    case REAL_VAL:
      itsValue = 0.0;
      break;
    case STRING_VAL:
      itsValue = std::string();
      break;
    case ARRAY_VAL:
      itsValue = std::make_shared<Array>();
      break;
    case HASH_VAL:
      itsValue = std::make_shared<Hash>();
      break;
  }
}

const CDT::Array& CDT::array() const
{
  if (const auto* content = std::get_if<ARRAY_VAL>(&itsValue))
    return **content;
  throw Fmi::Exception(BCP, "The template data value is not an array");
}

const CDT::Hash& CDT::hash() const
{
  if (const auto* content = std::get_if<HASH_VAL>(&itsValue))
    return **content;
  throw Fmi::Exception(BCP, "The template data value is not a hash");
}

CDT::Array& CDT::mutableArray()
{
  array();  // check the type
  return unshared(std::get<ARRAY_VAL>(itsValue));
}

CDT::Hash& CDT::mutableHash()
{
  hash();  // check the type
  return unshared(std::get<HASH_VAL>(itsValue));
}

std::size_t CDT::Size() const
{
  switch (GetType())
  {
    case STRING_VAL:
      return std::get<STRING_VAL>(itsValue).size();
    case ARRAY_VAL:
      return array().size();
    case HASH_VAL:
      return hash().size();
    default:
      return 0;
  }
}

// ----------------------------------------------------------------------
// Conversions
// ----------------------------------------------------------------------

bool CDT::Nonzero() const
{
  switch (GetType())
  {
    case INT_VAL:
      return std::get<INT_VAL>(itsValue) != 0;
    case REAL_VAL:
      return std::get<REAL_VAL>(itsValue) != 0;
    default:
      return Size() != 0;
  }
}

std::int64_t CDT::GetInt() const
{
  switch (GetType())
  {
    case INT_VAL:
      return std::get<INT_VAL>(itsValue);
    case REAL_VAL:
      return to_integer(std::get<REAL_VAL>(itsValue));
    case STRING_VAL:
      return GetNumber().GetInt();
    default:
      return 0;
  }
}

double CDT::GetFloat() const
{
  switch (GetType())
  {
    case INT_VAL:
      return static_cast<double>(std::get<INT_VAL>(itsValue));
    case REAL_VAL:
      return std::get<REAL_VAL>(itsValue);
    case STRING_VAL:
      return GetNumber().GetFloat();
    default:
      return 0;
  }
}

CDT CDT::GetNumber() const
{
  switch (GetType())
  {
    case INT_VAL:
    case REAL_VAL:
      return *this;
    case STRING_VAL:
      return parse_number(std::get<STRING_VAL>(itsValue));
    default:
      return Size();
  }
}

std::string CDT::GetString() const
{
  std::string result;
  AppendString(result);
  return result;
}

void CDT::AppendString(std::string& theOutput) const
{
  switch (GetType())
  {
    case UNDEF:
      break;
    case INT_VAL:
      theOutput += Fmi::to_string(std::get<INT_VAL>(itsValue));
      break;
    case REAL_VAL:
      theOutput += real_to_string(std::get<REAL_VAL>(itsValue));
      break;
    case STRING_VAL:
      theOutput += std::get<STRING_VAL>(itsValue);
      break;
    case ARRAY_VAL:
      theOutput += "ARRAY";
      break;
    case HASH_VAL:
      theOutput += "HASH";
      break;
  }
}

std::string CDT::GetJSON(bool theQuotes) const
{
  std::string result;
  if (!theQuotes && GetType() == STRING_VAL)
    append_escaped(std::get<STRING_VAL>(itsValue), Escape::Minimal, result);
  else
    append_json(*this, result);
  return result;
}

std::string CDT::Dump(std::size_t theLevel, bool theGlobalFormat) const
{
  std::string result;
  append_dump(*this, theLevel, 0, theGlobalFormat && theLevel == 0, result);
  return result;
}

// ----------------------------------------------------------------------
// Elements
// ----------------------------------------------------------------------

CDT& CDT::operator[](const std::string& theKey)
{
  if (GetType() == UNDEF)
    *this = HASH_VAL;
  return mutableHash()[theKey];
}

CDT& CDT::operator[](std::size_t thePosition)
{
  if (GetType() == HASH_VAL)
    return mutableHash()[Fmi::to_string(thePosition)];
  if (GetType() == UNDEF)
    *this = ARRAY_VAL;
  auto& content = mutableArray();
  if (thePosition >= content.max_size())
    throw Fmi::Exception(BCP, "Too large index for a template data array")
        .addParameter("Index", Fmi::to_string(thePosition));
  if (thePosition >= content.size())
    content.resize(thePosition + 1);
  return content[thePosition];
}

const CDT& CDT::GetCDT(const std::string& theKey) const
{
  if (GetType() != HASH_VAL)
    return undefined();
  const auto& content = hash();
  const auto it = content.find(theKey);
  return it == content.end() ? undefined() : it->second;
}

const CDT& CDT::GetCDT(std::size_t thePosition) const
{
  if (GetType() != ARRAY_VAL || thePosition >= array().size())
    return undefined();
  return array()[thePosition];
}

CDT& CDT::At(const std::string& theKey)
{
  auto& content = mutableHash();
  const auto it = content.find(theKey);
  if (it == content.end())
    throw Fmi::Exception(BCP, "The template data hash has no such key").addParameter("Key", theKey);
  return it->second;
}

CDT& CDT::At(std::size_t thePosition)
{
  auto& content = mutableArray();
  if (thePosition >= content.size())
    throw Fmi::Exception(BCP, "The template data array has no such element")
        .addParameter("Index", Fmi::to_string(thePosition))
        .addParameter("Size", Fmi::to_string(content.size()));
  return content[thePosition];
}

bool CDT::Exists(const std::string& theKey) const
{
  return hash().count(theKey) > 0;
}

CDT::Hash::const_iterator CDT::Begin() const
{
  return hash().begin();
}

CDT::Hash::const_iterator CDT::End() const
{
  return hash().end();
}

CDT::Hash::iterator CDT::Begin()
{
  return mutableHash().begin();
}

CDT::Hash::iterator CDT::End()
{
  return mutableHash().end();
}

// ----------------------------------------------------------------------
// Adding content
// ----------------------------------------------------------------------

void CDT::PushBack(CDT theValue)
{
  if (GetType() == UNDEF)
    *this = ARRAY_VAL;
  mutableArray().push_back(std::move(theValue));
}

CDT& CDT::Concat(const std::string& theText)
{
  if (GetType() == ARRAY_VAL || GetType() == HASH_VAL)
    throw Fmi::Exception(BCP, "Cannot append text to an array or a hash in template data");
  if (GetType() != STRING_VAL)
    *this = GetString();
  std::get<STRING_VAL>(itsValue) += theText;
  return *this;
}

void CDT::MergeCDT(const CDT& theSource, MergeStrategy theStrategy)
{
  if (GetType() == UNDEF)
  {
    *this = theSource;
    return;
  }
  if (theSource.GetType() == UNDEF)
    return;

  const CDT source = theSource;  // the source may be a part of this value
  const bool pairs = (source.GetType() == HASH_VAL);

  if (GetType() == ARRAY_VAL)
  {
    auto& content = mutableArray();
    if (pairs)
      for (const auto& item : source.hash())
      {
        content.emplace_back(item.first);
        content.push_back(item.second);
      }
    else
      content.insert(content.end(), source.array().begin(), source.array().end());
    return;
  }

  auto& content = mutableHash();
  if (!pairs)
  {
    const auto& items = source.array();
    for (std::size_t i = 0; i < items.size(); i += 2)
      content.emplace(items[i].GetString(), source.GetCDT(i + 1));
    return;
  }
  for (const auto& item : source.hash())
  {
    const auto result = content.insert(item);
    if (!result.second && theStrategy == DEEP_MERGE)
      result.first->second.MergeCDT(item.second, theStrategy);
  }
}

}  // namespace Fmi
