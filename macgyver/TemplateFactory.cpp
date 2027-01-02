// ======================================================================
/*!
 * \brief A thread safe cache of templates
 */
// ======================================================================

#include "TemplateFactory.h"
#include "AtomicSharedPtr.h"
#include "Exception.h"

namespace Fmi
{
struct TemplateFactory::Entry
{
  AtomicSharedPtr<const TemplateFormatter> formatter;  // null until the first success
  std::mutex loading;

  // Null if the template must be loaded
  SharedFormatter current() const
  {
    auto result = formatter.load();
    return result && result->upToDate() ? result : nullptr;
  }
};

SharedFormatter TemplateFactory::get(const std::filesystem::path& theFilename) const
{
  if (theFilename.empty())
    throw Fmi::Exception(BCP, "TemplateFactory: Cannot use empty templates");

  // The name is not simplified, since a/../b is not always b when a is a symbolic link
  const std::string key = std::filesystem::absolute(theFilename).string();

  std::shared_ptr<Entry> entry;
  {
    const std::lock_guard<std::mutex> lock(itsMutex);
    auto& slot = itsEntries[key];
    if (!slot)
      slot = std::make_shared<Entry>();
    entry = slot;
  }

  if (auto formatter = entry->current())
    return formatter;

  const std::lock_guard<std::mutex> loading(entry->loading);
  if (auto formatter = entry->current())  // loaded by another thread meanwhile
    return formatter;

  try
  {
    const auto formatter = std::make_shared<const TemplateFormatter>(theFilename);
    entry->formatter.store(formatter);
    return formatter;
  }
  catch (...)
  {
    // Names that do not work are not collected
    const std::lock_guard<std::mutex> lock(itsMutex);
    const auto it = itsEntries.find(key);
    if (it != itsEntries.end() && it->second == entry)
      itsEntries.erase(it);
    throw;
  }
}

}  // namespace Fmi
