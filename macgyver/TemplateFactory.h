// ======================================================================
/*!
 * \brief A thread safe cache of templates
 *
 * \code
 *   Fmi::TemplateFactory templates;  // one for the whole plugin
 *   std::string page = templates.get("/etc/smartmet/page.tmpl")->render(hash);
 * \endcode
 */
// ======================================================================

#pragma once

#include "TemplateFormatter.h"
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace Fmi
{
using SharedFormatter = std::shared_ptr<const TemplateFormatter>;

class TemplateFactory
{
 public:
  TemplateFactory() = default;
  ~TemplateFactory() = default;

  TemplateFactory(const TemplateFactory& other) = delete;
  TemplateFactory(TemplateFactory&& other) = delete;
  TemplateFactory& operator=(const TemplateFactory& other) = delete;
  TemplateFactory& operator=(TemplateFactory&& other) = delete;

  // Get a template. It is loaded on the first request, and again when the file or any file it
  // includes has changed. Simultaneous requests for one template wait for a single loading.
  //
  // Throws if the template cannot be loaded, also when there is an older version in the cache.
  // Templates that were returned earlier remain valid.
  SharedFormatter get(const std::filesystem::path& theFilename) const;

 private:
  struct Entry;

  mutable std::mutex itsMutex;  // for the map only
  mutable std::map<std::string, std::shared_ptr<Entry>> itsEntries;
};

}  // namespace Fmi
