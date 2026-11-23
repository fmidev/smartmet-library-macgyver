#include "DirectoryMonitor.h"
#include "DateTime.h"
#include <boost/chrono.hpp>
#include <boost/scope_exit.hpp>
#include <boost/thread.hpp>
#include <regression/tframe.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <fstream>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;

namespace microsec_clock = Fmi::date_time::MicrosecClock;

namespace DirectoryMonitorTests
{
void stopping_test()
{
  std::atomic<bool> started(false);
  std::mutex m;
  std::condition_variable c;
  Fmi::DirectoryMonitor monitor;
  monitor.watch(
      ".",
      [](Fmi::DirectoryMonitor::Watcher,
         const fs::path&,
         const boost::regex,
         const Fmi::DirectoryMonitor::Status&) {},
      [](Fmi::DirectoryMonitor::Watcher, const fs::path&, const boost::regex&, const std::string&) {
      },
      10);
  const Fmi::DateTime start = microsec_clock::universal_time();
  std::thread t(
      [&monitor, &started, &m, &c]()
      {
	std::unique_lock<std::mutex> lock(m);
        started = true;
        c.notify_all();
	lock.unlock();
        monitor.run();
      });

  {
    std::unique_lock<std::mutex> lock(m);
    if (not started)
    {
      c.wait_for(lock, std::chrono::seconds(5), [&started]() -> bool { return started; });
    }
  }

  // const Fmi::DateTime t1 = microsec_clock::universal_time();
  // std::cout << t1 - start << std::endl;
  monitor.stop();
  t.join();

  const Fmi::DateTime done = microsec_clock::universal_time();
  if ((done - start).total_milliseconds() > 500)
  {
    std::ostringstream tmp;
    tmp << (done - start);
    TEST_FAILED("Stopping Fmi::DirectoryMonitor takes too long (" + tmp.str() + ")");
  }

  TEST_PASSED();
}

void interruption_test()
{
  std::atomic<bool> started(false);
  std::mutex m;
  std::condition_variable c;
  Fmi::DirectoryMonitor monitor;
  monitor.watch(
      ".",
      [](Fmi::DirectoryMonitor::Watcher,
         const fs::path&,
         const boost::regex,
         const Fmi::DirectoryMonitor::Status&) {},
      [](Fmi::DirectoryMonitor::Watcher, const fs::path&, const boost::regex&, const std::string&) {
      },
      10);
  boost::thread task(
      [&monitor, &started, &m, &c]()
      {
	std::unique_lock<std::mutex> lock(m);
        started = true;
        c.notify_all();
	lock.unlock();
        monitor.run();
      });

  BOOST_SCOPE_EXIT(&monitor, &task)
  {
    monitor.stop();
    task.join();
  }
  BOOST_SCOPE_EXIT_END;

  {
    std::unique_lock<std::mutex> lock(m);
    if (not started)
    {
      c.wait_for(lock, std::chrono::seconds(5), [&started]() -> bool { return started; });
    }
  }

  const Fmi::DateTime t1 = microsec_clock::universal_time();
  // std::cout << t1 - start << std::endl;
  task.interrupt();
  bool joined = task.try_join_for(boost::chrono::milliseconds(1000));
  if (joined)
  {
    const Fmi::DateTime t2 = microsec_clock::universal_time();
    const auto dt = 1.0e-6 * (t2-t1).total_microseconds();
    if (dt > 0.1)
    {
        std::cout << "\nStopping time dt seconds after interruption" << std::endl;
    }
  }
  else
  {
    const Fmi::DateTime t2 = microsec_clock::universal_time();
    const auto dt = 1.0e-6 * (t2-t1).total_microseconds();
    std::cout << "\nWait time " << dt << " seconds is too long" << std::endl;
    TEST_FAILED("Interrupting request did not stop directory monitor");
  }

  TEST_PASSED();
}

void wait_until_ready_test_1()
{
  Fmi::DateTime t2, t3;

  do {
    Fmi::DirectoryMonitor monitor;
    monitor.watch(
		  ".",
		  [](Fmi::DirectoryMonitor::Watcher,
		     const fs::path&,
		     const boost::regex,
		     const Fmi::DirectoryMonitor::Status&) {},
		  [](Fmi::DirectoryMonitor::Watcher, const fs::path&, const boost::regex&, const std::string&) {
		  },
		  10);

    boost::thread task([&monitor]() { monitor.run(); });
    t2 = microsec_clock::universal_time();

    BOOST_SCOPE_EXIT(&monitor, &task)
      {
	monitor.stop();
	task.join();
      }
    BOOST_SCOPE_EXIT_END;

    bool ok = monitor.wait_until_ready();
    if (not ok)
      {
	TEST_FAILED("Waiting for first scan returned false");
      }
  } while (false);

  // Timing could be extremely unreliable especially in virtual machines
  // (at least under Virtual Box)
  t3 = microsec_clock::universal_time();
  const auto dt = (t3 - t2).total_milliseconds();
  if (dt > 750) {
    TEST_FAILED("Waiting for test end took " + std::to_string(dt) + " millisec > 750");
  }

  TEST_PASSED();
}

void wait_until_ready_test_2()
{
  static Fmi::DateTime t1;

  do {
    Fmi::DirectoryMonitor monitor;
    monitor.watch(
		  ".",
		  [](Fmi::DirectoryMonitor::Watcher,
		     const fs::path&,
		     const boost::regex,
		     const Fmi::DirectoryMonitor::Status&) {},
		  [](Fmi::DirectoryMonitor::Watcher, const fs::path&,
		     const boost::regex&, const std::string&) {
		  },
		  10);

    boost::thread task([&monitor]() { monitor.run(); });

    BOOST_SCOPE_EXIT(&monitor, &task)
      {
	monitor.stop();
	task.join();
      }
    BOOST_SCOPE_EXIT_END;

    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    t1 = microsec_clock::universal_time();

    bool ok = monitor.wait_until_ready();
    if (!ok)
      {
	TEST_FAILED("Monitor already ended. Should have returned false");
      }
  } while (false);

  const auto t2 = microsec_clock::universal_time();
  const auto dt = (t2 - t1).total_milliseconds();
  if (dt > 250) {
    TEST_FAILED("Waiting for test end took " + std::to_string(dt) + " millisec > 250");
  }

  TEST_PASSED();
}

// A file created in the same second as the previous scan must be noticed, although the
// modification time of the directory (one second resolution) does not change any more.
void same_second_change_test()
{
  const fs::path dir = fs::path("tmp") / ("dirmon_" + std::to_string(getpid()));

  bool same_second = false;
  bool found = false;

  for (int attempt = 0; attempt < 5 && !same_second; attempt++)
  {
    fs::remove_all(dir);
    fs::create_directories(dir);
    BOOST_SCOPE_EXIT(&dir)
    {
      fs::remove_all(dir);
    }
    BOOST_SCOPE_EXIT_END;

    // Start early in a second so that everything below fits into it
    while (std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
                   .count() %
               1000 >
           100)
      std::this_thread::sleep_for(std::chrono::milliseconds(5));

    const std::time_t t0 = std::time(nullptr);
    std::ofstream(dir / "A") << "A";

    std::atomic<bool> seen(false);
    Fmi::DirectoryMonitor monitor;
    monitor.watch(
        dir,
        [&seen](Fmi::DirectoryMonitor::Watcher,
                const fs::path&,
                const boost::regex,
                const Fmi::DirectoryMonitor::Status& status)
        {
          for (const auto& item : *status)
            if (item.first.filename() == "B")
              seen = true;
        },
        [](Fmi::DirectoryMonitor::Watcher, const fs::path&, const boost::regex&, const std::string&)
        {
        },
        1,
        Fmi::DirectoryMonitor::CREATE | Fmi::DirectoryMonitor::DELETE);

    boost::thread task([&monitor]() { monitor.run(); });
    BOOST_SCOPE_EXIT(&monitor, &task)
    {
      monitor.stop();
      task.join();
    }
    BOOST_SCOPE_EXIT_END;

    if (!monitor.wait_until_ready())
      TEST_FAILED("Waiting for first scan returned false");

    std::ofstream(dir / "B") << "B";
    same_second = (std::time(nullptr) == t0);

    for (int i = 0; i < 80 && !seen; i++)
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    found = seen;
  }

  if (!same_second)
    TEST_FAILED("Failed to create a file in the same second as the first scan");
  if (!found)
    TEST_FAILED("A file created in the same second as the previous scan was not reported");

  TEST_PASSED();
}

// ----------------------------------------------------------------------

// The actual test driver
class tests : public tframe::tests
{
  //! Overridden message separator
  virtual const char* error_message_prefix() const { return "\n\t"; }
  //! Main test suite
  void test(void)
  {
    TEST(stopping_test);
    TEST(interruption_test);
    TEST(wait_until_ready_test_1);
    TEST(wait_until_ready_test_2);
    TEST(same_second_change_test);
  }

};  // class tests

}  // namespace DirectoryMonitorTests

int main(void)
{
  std::cout << std::endl
            << "DirectoryMonitor tester" << std::endl
            << "=======================" << std::endl;
  DirectoryMonitorTests::tests t;
  return t.run();
}
