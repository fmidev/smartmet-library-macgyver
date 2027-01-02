// Tests of the template cache

#define BOOST_TEST_MODULE "TemplateFactoryTest"

#include "Exception.h"
#include "StringConversion.h"
#include "TemplateFactory.h"
#include <boost/test/included/unit_test.hpp>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace
{
namespace fs = std::filesystem;
using Fmi::CDT;
using Fmi::TemplateFormatter;
using std::string;

// The template files are written to a new directory, which is removed at the end
struct Directory
{
  const fs::path top = fs::current_path();
  string name = "TemplateFactoryTest-XXXXXX";
  Directory()
  {
    if (!mkdtemp(&name[0]))
      throw std::runtime_error("cannot create a directory");
    fs::current_path(name);
  }
  ~Directory()
  {
    fs::current_path(top);
    fs::remove_all(name);
  }
};

BOOST_GLOBAL_FIXTURE(Directory);

using Fmi::SharedFormatter;
using Fmi::TemplateFactory;

// Replace a file in one step, as an editor or a package manager does. The new
// file has another inode, so the change is seen at once.
void save(const string& file, const string& text)
{
  const string temporary = file + ".new";
  {
    std::ofstream out(temporary, std::ios::binary);
    out << text;
    if (!out.flush())
      throw std::runtime_error("cannot write " + temporary);
  }
  fs::rename(temporary, file);
}

string repeat(const string& text, int count)
{
  string result;
  for (int i = 0; i < count; ++i)
    result += text;
  return result;
}

CDT sample()
{
  CDT data;
  data["n"] = 1;
  return data;
}

// The parameters of the exception that the function throws
struct Problem
{
  string file, line, column, reason, chain, what;
};

Problem problemOf(const std::function<void()>& function)
{
  try
  {
    function();
  }
  catch (const Fmi::Exception& e)
  {
    auto get = [&e](const char* name)
    {
      const char* value = e.getParameterValue(name);
      return string(value ? value : "");
    };
    return {
        get("Template"), get("Line"), get("Column"), get("Reason"), get("Included from"), e.what()};
  }
  return {"", "", "", "no error was thrown", "", ""};
}

void inThreads(int count, const std::function<void(int)>& function)
{
  std::vector<std::thread> threads;
  for (int i = 0; i < count; ++i)
    threads.emplace_back(function, i);
  for (auto& thread : threads)
    thread.join();
}

BOOST_AUTO_TEST_CASE(cache)
{
  fs::create_directories("sub");
  save("page.tmpl", "page <TMPL_include \"sub/part.tmpl\">");
  save("sub/part.tmpl", "one");
  const CDT data = sample();
  TemplateFactory templates;

  const auto first = templates.get("page.tmpl");
  BOOST_CHECK_EQUAL(first->render(data), "page one");
  BOOST_CHECK_EQUAL(templates.get("page.tmpl"), first);
  BOOST_CHECK_EQUAL(templates.get(fs::absolute("page.tmpl")), first);

  save("sub/part.tmpl", "two");
  const auto second = templates.get("page.tmpl");
  BOOST_CHECK(second.get() != first.get());
  BOOST_CHECK_EQUAL(second->render(data), "page two");
  BOOST_CHECK_EQUAL(first->render(data), "page one");  // still usable
  BOOST_CHECK_EQUAL(templates.get("page.tmpl"), second);

  // A broken version is an error on every request, until it is corrected
  save("sub/part.tmpl", "<TMPL_if>");
  for (int i = 0; i < 2; ++i)
  {
    const Problem e = problemOf([&] { templates.get("page.tmpl"); });
    BOOST_CHECK_EQUAL(e.file, "sub/part.tmpl");
  }
  save("sub/part.tmpl", "three");
  BOOST_CHECK_EQUAL(templates.get("page.tmpl")->render(data), "page three");

  BOOST_CHECK_EQUAL(problemOf([&] { templates.get("absent.tmpl"); }).file, "absent.tmpl");
  save("absent.tmpl", "found");
  BOOST_CHECK_EQUAL(templates.get("absent.tmpl")->render(data), "found");
  fs::remove("absent.tmpl");
  BOOST_CHECK_EQUAL(problemOf([&] { templates.get("absent.tmpl"); }).line, "");

  BOOST_CHECK_EQUAL(problemOf([&] { templates.get(""); }).what,
                    "TemplateFactory: Cannot use empty templates");
}

// A name with .. after a symbolic link is not what it looks like
BOOST_AUTO_TEST_CASE(links)
{
  const CDT data = sample();
  fs::create_directories("links/real/sub");
  fs::create_directories("links/site");
  save("links/real/x.tmpl", "real");
  save("links/site/x.tmpl", "site");
  fs::create_directory_symlink("../real/sub", "links/site/link");
  const string name = "links/site/link/../x.tmpl";

  const TemplateFormatter t(name);
  BOOST_CHECK_EQUAL(t.render(data), "real");
  BOOST_CHECK(t.upToDate());
  TemplateFactory templates;
  BOOST_CHECK_EQUAL(templates.get("links/site/x.tmpl")->render(data), "site");
  BOOST_CHECK_EQUAL(templates.get(name)->render(data), "real");
  BOOST_CHECK_EQUAL(templates.get(name), templates.get(name));

  // Changing a link is a change
  save("links/one.inc", "one");
  save("links/two.inc", "two");
  fs::create_symlink("one.inc", "links/current.inc");
  save("links/main.tmpl", "<TMPL_include \"current.inc\">");
  BOOST_CHECK_EQUAL(templates.get("links/main.tmpl")->render(data), "one");
  fs::remove("links/current.inc");
  fs::create_symlink("two.inc", "links/current.inc");
  BOOST_CHECK_EQUAL(templates.get("links/main.tmpl")->render(data), "two");
}

// Simultaneous requests share one loading
BOOST_AUTO_TEST_CASE(sharedLoads)
{
  save("large.tmpl", repeat("<TMPL_var n>", 200000));
  TemplateFactory templates;
  std::atomic<int> waiting{4};
  std::vector<SharedFormatter> loaded(4);
  inThreads(4,
            [&](int i)
            {
              --waiting;
              while (waiting > 0)
                std::this_thread::yield();
              loaded[static_cast<std::size_t>(i)] = templates.get("large.tmpl");
            });
  BOOST_CHECK_EQUAL(std::set<SharedFormatter>(loaded.begin(), loaded.end()).size(), 1);
}

// Requests while an included file changes, is broken for a while, and is finally correct
BOOST_AUTO_TEST_CASE(changingFile)
{
  fs::create_directories("sub");
  save("page.tmpl", "page <TMPL_include \"sub/part.tmpl\"> end");
  save("sub/part.tmpl", "0");
  TemplateFactory templates;
  constexpr int versions = 100;
  std::atomic<int> saved{0}, wrong{0};
  inThreads(4,
            [&](int id)
            {
              if (id == 0)
              {
                for (int i = 1; i <= versions; ++i)
                {
                  const bool broken = i % 10 == 5;
                  save("sub/part.tmpl", broken ? "<TMPL_if>" : Fmi::to_string(i));
                  saved = i;
                  std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                return;
              }
              const CDT data = sample();
              while (saved < versions)
              {
                try
                {
                  const string text = templates.get("page.tmpl")->render(data);
                  const int version = std::atoi(text.c_str() + 5);
                  if (version % 10 == 5 || text != "page " + Fmi::to_string(version) + " end")
                    ++wrong;
                }
                catch (const Fmi::Exception& e)
                {
                  const char* file = e.getParameterValue("Template");
                  if (!file || string(file) != "sub/part.tmpl")
                    ++wrong;
                }
              }
            });
  BOOST_CHECK_EQUAL(wrong, 0);
  BOOST_CHECK_EQUAL(templates.get("page.tmpl")->render(sample()),
                    "page " + Fmi::to_string(versions) + " end");
}
}  // namespace
