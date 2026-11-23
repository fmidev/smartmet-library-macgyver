#include "ThreadPool.h"
#include <atomic>
#include <iostream>
#include <boost/chrono.hpp>
#include <boost/thread.hpp>
#include <boost/test/included/unit_test.hpp>

using namespace boost::unit_test;

test_suite* init_unit_test_suite(int argc, char* argv[])
{
  const char* name = "Fmi::ThreadPool tester";
  // unit_test_log.set_threshold_level(log_test_units);
  unit_test_log.set_threshold_level(log_messages);
  framework::master_test_suite().p_name.value = name;
  BOOST_TEST_MESSAGE("");
  BOOST_TEST_MESSAGE(name);
  BOOST_TEST_MESSAGE(std::string(std::strlen(name), '='));
  std::setlocale(LC_ALL, "C");
  return nullptr;
}

BOOST_AUTO_TEST_CASE(test_thread_pool_1)
{
  std::atomic<int> count = 0;
  Fmi::ThreadPool::ThreadPool pool(4, 6);
  pool.setGracefulShutdown(true);
  pool.start();

  for (int i = 0; i < 10; ++i)
  {
    bool inserted = false;
    do
    {
        inserted = pool.schedule(
            [&count]() {
                boost::this_thread::sleep_for(boost::chrono::milliseconds(100));
                count++;
            });
        //std::cout << "i=" << i << " inserted=" << inserted << std::endl;
        if (!inserted)
        {
            boost::this_thread::sleep_for(boost::chrono::milliseconds(10));
        }
    } while (!inserted);
  }

  pool.join();
  pool.shutdown();
  BOOST_CHECK_EQUAL(count, 10);
}

// A graceful shutdown with a timeout must not wait forever for a stuck task: once the
// timeout elapses it falls back to interrupting the workers. The task sleeps with
// boost::this_thread::sleep_for, which is a boost interruption point (std::this_thread's
// sleep is not), so interrupt() actually aborts it.
BOOST_AUTO_TEST_CASE(shutdown_timeout_interrupts_stuck_task)
{
  std::atomic<bool> started{false};
  std::atomic<bool> completed{false};

  Fmi::ThreadPool::ThreadPool pool(1, 10);
  pool.setGracefulShutdown(true);
  pool.start();

  bool inserted = pool.schedule(
      [&started, &completed]()
      {
        started = true;
        boost::this_thread::sleep_for(boost::chrono::seconds(10));
        completed = true;  // must NOT be reached: the task is interrupted first
      });
  BOOST_REQUIRE(inserted);

  // Make sure a worker has actually picked up the task and is sleeping inside it.
  const auto start_deadline = boost::chrono::steady_clock::now() + boost::chrono::seconds(2);
  while (!started && boost::chrono::steady_clock::now() < start_deadline)
    boost::this_thread::sleep_for(boost::chrono::milliseconds(5));
  BOOST_REQUIRE_MESSAGE(started, "worker did not start task within 2 seconds");
  const auto t0 = boost::chrono::steady_clock::now();
  pool.shutdown(0.5);  // graceful, but bail out after 0.5 s and interrupt
  const auto elapsed_ms = boost::chrono::duration_cast<boost::chrono::milliseconds>(
                              boost::chrono::steady_clock::now() - t0)
                              .count();

  BOOST_TEST_MESSAGE("shutdown(0.5) with a 10 s task returned after " << elapsed_ms << " ms");
  BOOST_CHECK(!completed);           // task was interrupted, not run to completion
  BOOST_CHECK_LT(elapsed_ms, 5000);  // did not wait for the full 10 s task
  BOOST_CHECK_GE(elapsed_ms, 300);   // did wait roughly the timeout before interrupting
}

// With a generous timeout the currently running task still finishes gracefully; the
// timeout only bounds the wait, it does not cut a task short unnecessarily.
BOOST_AUTO_TEST_CASE(shutdown_timeout_allows_task_to_finish)
{
  std::atomic<bool> started{false};
  std::atomic<bool> completed{false};

  Fmi::ThreadPool::ThreadPool pool(1, 10);
  pool.setGracefulShutdown(true);
  pool.start();

  bool inserted = pool.schedule(
      [&started, &completed]()
      {
        started = true;
        boost::this_thread::sleep_for(boost::chrono::milliseconds(200));
        completed = true;
      });
  BOOST_REQUIRE(inserted);

  const auto start_deadline = boost::chrono::steady_clock::now() + boost::chrono::seconds(2);
  while (!started && boost::chrono::steady_clock::now() < start_deadline)
    boost::this_thread::sleep_for(boost::chrono::milliseconds(5));
  BOOST_REQUIRE_MESSAGE(started, "worker did not start task within 2 seconds");

  const auto t0 = boost::chrono::steady_clock::now();
  pool.shutdown(5.0);  // generous timeout: the 200 ms task finishes before it elapses
  const auto elapsed_ms = boost::chrono::duration_cast<boost::chrono::milliseconds>(
                              boost::chrono::steady_clock::now() - t0)
                              .count();

  BOOST_TEST_MESSAGE("shutdown(5.0) with a 200 ms task returned after " << elapsed_ms << " ms");
  BOOST_CHECK(completed);            // graceful shutdown let the running task finish
  BOOST_CHECK_LT(elapsed_ms, 4000);  // returned well before the timeout
}

// A task can be interrupted from another thread through current_worker_thread(), and the
// worker goes on with the next task if the task catches the interruption.
BOOST_AUTO_TEST_CASE(current_worker_thread_interrupts_task)
{
  BOOST_CHECK(Fmi::ThreadPool::current_worker_thread() == nullptr);

  std::atomic<boost::thread*> thread{nullptr};
  std::atomic<bool> interrupted{false};
  std::atomic<bool> next_ran{false};

  Fmi::ThreadPool::ThreadPool pool(1, 10);
  pool.setGracefulShutdown(true);
  pool.start();

  BOOST_REQUIRE(pool.schedule(
      [&thread, &interrupted]()
      {
        thread = Fmi::ThreadPool::current_worker_thread();
        try
        {
          boost::this_thread::sleep_for(boost::chrono::seconds(10));
        }
        catch (const boost::thread_interrupted&)
        {
          interrupted = true;
        }
      }));
  BOOST_REQUIRE(pool.schedule([&next_ran]() { next_ran = true; }));

  const auto deadline = boost::chrono::steady_clock::now() + boost::chrono::seconds(2);
  while (thread == nullptr && boost::chrono::steady_clock::now() < deadline)
    boost::this_thread::sleep_for(boost::chrono::milliseconds(5));
  BOOST_REQUIRE_MESSAGE(thread != nullptr, "the task did not get its worker thread");

  thread.load()->interrupt();
  while (!next_ran && boost::chrono::steady_clock::now() < deadline)
    boost::this_thread::sleep_for(boost::chrono::milliseconds(5));

  pool.shutdown();
  BOOST_CHECK(interrupted);
  BOOST_CHECK(next_ran);
}

// Retiring idle workers must not disturb the count of active workers: the count used to be
// decremented twice for an idle worker, which made the unsigned counter wrap around.
BOOST_AUTO_TEST_CASE(resize_retires_idle_workers)
{
  Fmi::ThreadPool::ThreadPool pool(4, 10);
  pool.setGracefulShutdown(true);
  pool.start();

  // Wait until all the workers are idle
  auto deadline = boost::chrono::steady_clock::now() + boost::chrono::seconds(5);
  while (pool.getActiveCount() != 0 && boost::chrono::steady_clock::now() < deadline)
    boost::this_thread::sleep_for(boost::chrono::milliseconds(5));
  BOOST_REQUIRE_EQUAL(pool.getActiveCount(), 0U);

  pool.resize(2);

  deadline = boost::chrono::steady_clock::now() + boost::chrono::seconds(5);
  while (pool.getPoolSize() != 2 && boost::chrono::steady_clock::now() < deadline)
    boost::this_thread::sleep_for(boost::chrono::milliseconds(5));
  BOOST_REQUIRE_EQUAL(pool.getPoolSize(), 2U);

  // A replacement worker may still be on its way to the idle state
  while (pool.getActiveCount() != 0 && boost::chrono::steady_clock::now() < deadline)
    boost::this_thread::sleep_for(boost::chrono::milliseconds(5));
  BOOST_CHECK_EQUAL(pool.getActiveCount(), 0U);

  pool.shutdown();
}

// join() must wait for a task which has been queued but which no worker has started yet:
// the woken worker is not counted as active until it gets the mutex back.
BOOST_AUTO_TEST_CASE(join_waits_for_queued_task)
{
  std::atomic<bool> done{false};

  Fmi::ThreadPool::ThreadPool pool(1, 10);
  pool.setGracefulShutdown(true);
  pool.start();

  // Wait until the worker is idle
  const auto deadline = boost::chrono::steady_clock::now() + boost::chrono::seconds(5);
  while (pool.getActiveCount() != 0 && boost::chrono::steady_clock::now() < deadline)
    boost::this_thread::sleep_for(boost::chrono::milliseconds(5));
  BOOST_REQUIRE_EQUAL(pool.getActiveCount(), 0U);

  BOOST_REQUIRE(pool.schedule(
      [&done]()
      {
        boost::this_thread::sleep_for(boost::chrono::milliseconds(100));
        done = true;
      }));
  pool.join();
  BOOST_CHECK(done);

  pool.shutdown();
}

// Growing the pool back while a shrink is still pending must cancel the shrink.
BOOST_AUTO_TEST_CASE(resize_grow_cancels_pending_shrink)
{
  std::atomic<int> started{0};
  std::atomic<bool> release{false};

  Fmi::ThreadPool::ThreadPool pool(4, 10);
  pool.setGracefulShutdown(true);
  pool.start();

  for (int i = 0; i < 4; i++)
    BOOST_REQUIRE(pool.schedule(
        [&started, &release]()
        {
          ++started;
          while (!release)
            boost::this_thread::sleep_for(boost::chrono::milliseconds(5));
        }));

  auto deadline = boost::chrono::steady_clock::now() + boost::chrono::seconds(5);
  while (started != 4 && boost::chrono::steady_clock::now() < deadline)
    boost::this_thread::sleep_for(boost::chrono::milliseconds(5));
  BOOST_REQUIRE_EQUAL(started, 4);

  // All the workers are busy, so the shrink cannot take place before the tasks end
  pool.resize(2);
  pool.resize(4);
  release = true;

  boost::this_thread::sleep_for(boost::chrono::milliseconds(300));
  BOOST_CHECK_EQUAL(pool.getPoolSize(), 4U);

  pool.shutdown();
}
