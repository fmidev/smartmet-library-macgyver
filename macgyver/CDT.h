// ======================================================================
/*!
 * \brief The data of a template: a tree of numbers, strings, arrays and hashes
 *
 * \code
 *   Fmi::CDT hash;
 *   hash["title"] = "Helsinki";
 *   hash["rows"][0]["temperature"] = 12.5;
 *   hash["rows"][1]["temperature"] = 13;
 * \endcode
 *
 * A CDT is a value like std::string. Copying an array or a hash is cheap,
 * because the copies share their content until one of them is changed. That
 * is never visible in the values.
 *
 * Const member functions only read, and nothing is cached in the object.
 * Therefore any number of threads may read and copy the same tree, and use
 * copies of it, at the same time. An object may not be modified while another
 * thread is using that same object.
 *
 * A reference to an element must not be used for changing the element after
 * the array or hash it is in has been copied.
 *
 * Numbers are always written and read in the C locale.
 */
// ======================================================================

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace Fmi
{
class CDT
{
 public:
  using Array = std::vector<CDT>;
  using Hash = std::map<std::string, CDT>;  // the keys are in bytewise order

  // In the order of the alternatives of itsValue
  enum Type
  {
    UNDEF,
    INT_VAL,
    REAL_VAL,
    STRING_VAL,
    ARRAY_VAL,
    HASH_VAL
  };

  // How MergeCDT handles a key that is in both hashes
  enum MergeStrategy
  {
    FAST_MERGE,  // the old value remains
    DEEP_MERGE   // the values are merged, too
  };

  // The constructors are implicit to enable hash["name"] = value.

  // Zero, an empty string, an empty array or an empty hash
  CDT(Type theType = UNDEF);

  // All integers are stored as signed 64-bit integers, and bool as 0 or 1
  CDT(int theValue) : itsValue(static_cast<std::int64_t>(theValue)) {}
  CDT(unsigned int theValue) : itsValue(static_cast<std::int64_t>(theValue)) {}
  CDT(long theValue) : itsValue(static_cast<std::int64_t>(theValue)) {}
  CDT(unsigned long theValue) : itsValue(static_cast<std::int64_t>(theValue)) {}
  CDT(long long theValue) : itsValue(static_cast<std::int64_t>(theValue)) {}
  CDT(unsigned long long theValue) : itsValue(static_cast<std::int64_t>(theValue)) {}
  CDT(double theValue) : itsValue(theValue) {}
  CDT(std::string theValue) : itsValue(std::move(theValue)) {}
  CDT(const char* theValue) : itsValue(std::string(theValue)) {}

  CDT(const CDT& other) = default;
  CDT(CDT&& other) noexcept { itsValue.swap(other.itsValue); }  // the other becomes undefined
  ~CDT() = default;

  // The argument is a copy, which makes hash = hash["child"] safe
  CDT& operator=(CDT other) noexcept
  {
    itsValue.swap(other.itsValue);
    return *this;
  }

  Type GetType() const { return static_cast<Type>(itsValue.index()); }

  // The number of elements or bytes. Zero for numbers and undefined values.
  std::size_t Size() const;

  // False for undefined values, zero, and empty strings, arrays and hashes
  bool Nonzero() const;

  // Strings that are not numbers as a whole are zero, and so are arrays, hashes and undefined
  // values. Reals are truncated to integers.
  std::int64_t GetInt() const;
  double GetFloat() const;

  // An integer or a real, whichever the value is or the string looks like. The size of an
  // array or a hash.
  CDT GetNumber() const;

  // A real is the shortest text that gives the same number when read. Undefined is an empty string,
  // an array is ARRAY and a hash is HASH.
  std::string GetString() const;
  void AppendString(std::string& theOutput) const;  // does not copy strings needlessly

  // Access for writing. An undefined value becomes a hash or an array, and a missing element
  // is added. An index of a hash is used as a key. Throws if the value has another type.
  CDT& operator[](const std::string& theKey);
  CDT& operator[](std::size_t thePosition);

  // Access for reading. The result is undefined if there is no such element.
  const CDT& operator[](const std::string& theKey) const { return GetCDT(theKey); }
  const CDT& operator[](std::size_t thePosition) const { return GetCDT(thePosition); }
  const CDT& GetCDT(const std::string& theKey) const;
  const CDT& GetCDT(std::size_t thePosition) const;

  // Access to an existing element. Throws if there is none.
  CDT& At(const std::string& theKey);
  CDT& At(std::size_t thePosition);

  // Throws if the value is not a hash
  bool Exists(const std::string& theKey) const;

  // Iteration over a hash. Throws if the value is not a hash.
  Hash::const_iterator Begin() const;
  Hash::const_iterator End() const;
  Hash::iterator Begin();
  Hash::iterator End();

  // Add to the end of an array. An undefined value becomes an array.
  void PushBack(CDT theValue);

  // Append to a string. A number becomes a string first.
  CDT& Concat(const std::string& theText);

  // Add the content of another array or hash. A hash is added to an array as alternating keys
  // and values, and an array to a hash in the same way.
  void MergeCDT(const CDT& theSource, MergeStrategy theStrategy = FAST_MERGE);

  // The value as JSON. Without quotes a string is only escaped for use inside a quoted string,
  // and < and > are left as they are.
  std::string GetJSON(bool theQuotes = true) const;

  // Indented text for debugging. The level is the initial indentation. In the global format
  // the elements of the outermost hash are printed as assignments.
  std::string Dump(std::size_t theLevel = 0, bool theGlobalFormat = false) const;
  std::string RecursiveDump(std::size_t theLevel = 0) const { return Dump(theLevel); }

 private:
  // These throw if the value has another type
  const Array& array() const;
  const Hash& hash() const;
  Array& mutableArray();
  Hash& mutableHash();

  std::variant<std::monostate,
               std::int64_t,
               double,
               std::string,
               std::shared_ptr<Array>,
               std::shared_ptr<Hash>>
      itsValue;
};

}  // namespace Fmi
