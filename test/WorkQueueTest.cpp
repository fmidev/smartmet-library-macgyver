#include "WorkQueue.h"
#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <thread>
#include <boost/test/included/unit_test.hpp>

using namespace boost::unit_test;

test_suite* init_unit_test_suite(int argc, char* argv[])
{
  const char* name = "WorkQueueTest";
  unit_test_log.set_threshold_level(log_messages);
  framework::master_test_suite().p_name.value = name;
  BOOST_TEST_MESSAGE("");
  BOOST_TEST_MESSAGE(name);
  BOOST_TEST_MESSAGE(std::string(std::strlen(name), '='));
  return nullptr;
}

BOOST_AUTO_TEST_CASE(process_items)
{
  std::atomic<int> sum{0};
  {
    Fmi::WorkQueue<int> queue([&sum](int value) { sum += value; }, 4);
    for (int i = 1; i <= 100; i++)
      queue(i);
  }
  BOOST_CHECK_EQUAL(sum, 5050);
}

// A repeated join_all() used to leave the mutex of the queue locked. The following use of
// the queue then blocked forever, hence it is done in a thread which can be abandoned.
BOOST_AUTO_TEST_CASE(join_all_twice)
{
  std::atomic<int> sum{0};
  auto* queue = new Fmi::WorkQueue<int>([&sum](int value) { sum += value; }, 2);
  (*queue)(1);
  queue->join_all();
  queue->join_all();
  BOOST_CHECK_EQUAL(sum, 1);

  auto done = std::make_shared<std::promise<void>>();
  std::future<void> future = done->get_future();
  std::thread thr(
      [queue, done]()
      {
        queue->join_all();
        done->set_value();
      });
  thr.detach();

  const bool ok = (future.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
  BOOST_CHECK_MESSAGE(ok, "the queue is locked after calling join_all() twice");

  // The queue cannot be destroyed if it is locked, the destructor would block too
  if (ok)
    delete queue;
}

// Every worker thread must get a working copy of a callable given as a temporary: it used
// to be moved to the first thread, which left the other threads with a moved-from object.
BOOST_AUTO_TEST_CASE(temporary_callable_for_all_threads)
{
  std::atomic<int> sum{0};
  {
    std::function<void(int)> func = [&sum](int value)
    {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      sum += value;
    };
    Fmi::WorkQueue<int> queue(std::move(func), 4);
    for (int i = 1; i <= 20; i++)
      queue(i);
  }
  BOOST_CHECK_EQUAL(sum, 210);
}
