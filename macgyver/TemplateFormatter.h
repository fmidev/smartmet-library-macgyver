// ======================================================================
/*!
 * \brief A text template and its formatting with data
 *
 * \code
 *   const Fmi::TemplateFormatter formatter("/etc/smartmet/page.tmpl");
 *   Fmi::CDT hash;
 *   hash["title"] = "Helsinki";
 *   std::string page = formatter.render(hash);
 * \endcode
 *
 * The object contains the parsed template and everything it includes. It does
 * not change when it is used, so any number of threads can share one const
 * object. They can also share the data, which is only read.
 *
 * All errors are Fmi::Exceptions. The message is of the form
 *
 *   file:line:column: reason (included from file:line:column, ...)
 *
 * and the same information is available as the parameters
 *
 *   Template       the file with the error
 *   Line, Column   starting from one, if the error is not in the file as a whole.
 *                  Columns count bytes.
 *   Reason         what is wrong
 *   Included from  the include directives that lead to the file, innermost first,
 *                  if the error is in an included file
 *
 * Use Fmi::TemplateFactory to keep templates in memory and up to date.
 */
// ======================================================================

#pragma once

#include "CDT.h"
#include <cstddef>
#include <filesystem>
#include <iosfwd>
#include <memory>
#include <string>

namespace Fmi
{
class TemplateFormatter
{
 public:
  // Exceeding a limit is an error
  struct Limits
  {
    // Loop iterations and block calls in total
    std::size_t iterations = 100'000'000;
    // Bytes of text in total, including intermediate results such as text before escaping
    std::size_t bytes = 1'000'000'000;
  };

  // Load a template. Included files are searched in the directories of the including files
  // starting from the main template, and last in the directory of the file with the directive.
  explicit TemplateFormatter(const std::filesystem::path& theFilename);

  std::string render(const CDT& theData) const;

  // Append to the output. If there is an error the output is not changed.
  void render(const CDT& theData, std::string& theOutput) const;
  void render(const CDT& theData, std::string& theOutput, const Limits& theLimits) const;

  // False if the template or an included file has been changed, replaced or removed after it
  // was loaded. Costs one stat call for each file.
  bool upToDate() const;

  // ----------------------------------------------------------------------
  // For source compatibility. These do the same as the functions above.
  // ----------------------------------------------------------------------

  // To be loaded with load_template. Rendering throws before that.
  TemplateFormatter();
  void load_template(const std::string& theFilename);

  // The result is always zero. Errors are thrown, and the message is also written to the log.
  int process(const CDT& theData, std::string& theOutput, std::string& theLog) const;
  int process(const CDT& theData, std::ostream& theOutput, std::ostream& theLog) const;

 private:
  struct Impl;
  std::shared_ptr<const Impl> itsImpl;  // shared by copies, and never null
};

}  // namespace Fmi
