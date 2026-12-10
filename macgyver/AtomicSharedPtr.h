#pragma once

#include <atomic>
#include <memory>

// std::atomic_load etc for std::shared_ptr are deprecated in C++20 and removed in C++26.
// std::atomic<std::shared_ptr> replaces them, but it is not available in C++17 (RHEL8 GCC 8).
// All modules must use the same language standard, since the member type differs.
#if defined(__cpp_lib_atomic_shared_ptr) && __cpp_lib_atomic_shared_ptr >= 201711L
#define FMI_ATOMIC_SHARED_PTR_STD 1
#endif

namespace Fmi
{
template <typename Type>
class AtomicSharedPtr
{
#ifdef FMI_ATOMIC_SHARED_PTR_STD
  std::atomic<std::shared_ptr<Type>> content;
#else
  std::shared_ptr<Type> content;
#endif

 public:
  AtomicSharedPtr() = default;

  AtomicSharedPtr(const std::shared_ptr<Type>& ptr) : content(ptr) {}

  AtomicSharedPtr(const AtomicSharedPtr<Type>& ptr) : content(ptr.load()) {}

  AtomicSharedPtr<Type>& operator=(const AtomicSharedPtr<Type>& ptr)
  {
    store(ptr.load());
    return *this;
  }

#ifdef FMI_ATOMIC_SHARED_PTR_STD
  std::shared_ptr<Type> load() const { return content.load(); }

  void store(const std::shared_ptr<Type>& ptr) { content.store(ptr); }

  void reset() { content.store(std::shared_ptr<Type>()); }

  std::shared_ptr<Type> exchange(std::shared_ptr<Type>& ptr) { return content.exchange(ptr); }
#else
  std::shared_ptr<Type> load() const { return std::atomic_load(&content); }

  void store(const std::shared_ptr<Type>& ptr) { std::atomic_store(&content, ptr); }

  void reset() { std::atomic_store(&content, std::shared_ptr<Type>()); }

  std::shared_ptr<Type> exchange(std::shared_ptr<Type>& ptr)
  {
    return std::atomic_exchange(&content, ptr);
  }
#endif
};
}  // namespace Fmi
