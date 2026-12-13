#include "PostgreSQLConnection.h"
#include "Cancellation.h"
#include "DebugTools.h"
#include <boost/test/included/unit_test.hpp>

#include <chrono>
#include <fstream>
#include <iostream>
#include <memory>
#include <future>
#include <optional>
#include <tuple>
#include <vector>
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>

namespace utf = boost::unit_test;
namespace db = Fmi::Database;

utf::test_suite* init_unit_test_suite(int argc, char* argv[])
{
  const char* name = "PostgreSQLConnection tester";
  utf::unit_test_log.set_threshold_level(utf::log_messages);
  utf::framework::master_test_suite().p_name.value = name;
  BOOST_TEST_MESSAGE("");
  BOOST_TEST_MESSAGE(name);
  BOOST_TEST_MESSAGE(std::string(std::strlen(name), '='));
  return nullptr;
}

namespace env
{
    db::PostgreSQLConnectionOptions opts;
//    std::shared_ptr<db::PostgreSQLConnection> conn;
}

BOOST_AUTO_TEST_CASE(get_connection_options)
{
    std::ifstream config("PostgreSQLConnectionTest.conf");
    BOOST_REQUIRE(bool(config));

    config >> env::opts.host
           >> env::opts.port
           >> env::opts.database
           >> env::opts.username
           >> env::opts.password;
}

BOOST_AUTO_TEST_CASE(test_parametrized_sql_1, * utf::depends_on("get_connection_options"))
{
    db::PostgreSQLConnection conn(env::opts);
    BOOST_REQUIRE(conn.isConnected());
    pqxx::result result =
        SHOW_EXCEPTIONS(conn.exec_params(
                "SELECT id, lat, lon FROM geonames WHERE name=$1",
                "Valassaaret"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(1));
    int id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, 632561);
}

// exec_params_n used to call itself recursively until the stack overflowed. The test is
// run in a child process so that such a crash does not take the test program down with it.
BOOST_AUTO_TEST_CASE(test_parametrized_sql_n, * utf::depends_on("get_connection_options"))
{
    const pid_t pid = fork();
    BOOST_REQUIRE(pid >= 0);
    if (pid == 0)
    {
        // Die quietly on a crash instead of running the signal handlers of Boost.Test
        signal(SIGSEGV, SIG_DFL);
        signal(SIGBUS, SIG_DFL);
        int status = 0;
        try
        {
            db::PostgreSQLConnection conn(env::opts);
            const std::string sql = "SELECT id FROM geonames WHERE name=$1";
            pqxx::result result = conn.exec_params_n(1, sql, "Valassaaret");
            if (result.size() != 1 || result[0]["id"].as<int>() != 632561)
                status = 1;
            try
            {
                // Wrong number of rows expected
                conn.exec_params_n(2, sql, "Valassaaret");
                status = 2;
            }
            catch (const Fmi::Exception&)
            {
            }
        }
        catch (...)
        {
            status = 3;
        }
        _exit(status);
    }

    int status = -1;
    BOOST_REQUIRE_EQUAL(waitpid(pid, &status, 0), pid);
    BOOST_REQUIRE_MESSAGE(WIFEXITED(status), "exec_params_n crashed");
    BOOST_CHECK_EQUAL(WEXITSTATUS(status), 0);
}

BOOST_AUTO_TEST_CASE(test_prepared_sql_1, * utf::depends_on("get_connection_options"))
{
    db::PostgreSQLConnection conn(env::opts);
    BOOST_REQUIRE(conn.isConnected());
    auto sql = SHOW_EXCEPTIONS(
        std::make_shared<db::PostgreSQLConnection::PreparedSQL>(
            conn,
            "test1",
            "SELECT id, lat, lon FROM geonames WHERE name=$1"));

    pqxx::result result= SHOW_EXCEPTIONS(sql->exec("Valassaaret"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(1));
    int id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, 632561);
}

BOOST_AUTO_TEST_CASE(test_prepared_sql_2, * utf::depends_on("get_connection_options"))
{
    db::PostgreSQLConnection conn(env::opts);
    BOOST_REQUIRE(conn.isConnected());
    auto sql = SHOW_EXCEPTIONS(
        std::make_shared<db::PostgreSQLConnection::PreparedSQL>(
            conn,
            "test2",
            "SELECT id, lat, lon FROM geonames WHERE name=$1 AND countries_iso2=$2"));

    const std::vector<std::string> params = { "Riga", "LV" };
    pqxx::result result= SHOW_EXCEPTIONS(sql->exec_p(params));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(2));
    int id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, 456172);
}

BOOST_AUTO_TEST_CASE(test_prepared_sql_reuse_no_transaction, * utf::depends_on("get_connection_options"))
{
    int id;
    pqxx::result result;
    db::PostgreSQLConnection conn(env::opts);
    BOOST_REQUIRE(conn.isConnected());
    auto sql = SHOW_EXCEPTIONS(
        std::make_shared<db::PostgreSQLConnection::PreparedSQL>(
            conn,
            "test3",
            "SELECT id, lat, lon FROM geonames WHERE name=$1 ORDER BY id ASC"));

    result = SHOW_EXCEPTIONS(sql->exec("Riga"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(2));
    id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, -16003156);

    result = SHOW_EXCEPTIONS(sql->exec("Turku"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(3));
    id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, -105198);

    result = SHOW_EXCEPTIONS(sql->exec("Tampere"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(2));
    id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, 634963);
}

BOOST_AUTO_TEST_CASE(test_prepared_sql_reuse_in_transaction, * utf::depends_on("get_connection_options"))
{
    int id;
    pqxx::result result;
    db::PostgreSQLConnection conn(env::opts);
    BOOST_REQUIRE(conn.isConnected());
    auto sql = SHOW_EXCEPTIONS(
        std::make_shared<db::PostgreSQLConnection::PreparedSQL>(
            conn,
            "test4",
            "SELECT id, lat, lon FROM geonames WHERE name=$1 ORDER BY id ASC"));

    auto transaction = conn.transaction();

    result = SHOW_EXCEPTIONS(sql->exec("Riga"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(2));
    id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, -16003156);

    result = SHOW_EXCEPTIONS(sql->exec("Turku"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(3));
    id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, -105198);

    result = SHOW_EXCEPTIONS(sql->exec("Tampere"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(2));
    id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, 634963);
}

BOOST_AUTO_TEST_CASE(test_parametrized_sql_2, * utf::depends_on("get_connection_options"))
{
    db::PostgreSQLConnection conn(env::opts);
    BOOST_REQUIRE(conn.isConnected());
    auto transaction = conn.transaction();
    pqxx::result result =
        SHOW_EXCEPTIONS(
            conn.exec_params(
                "SELECT id, lat, lon FROM geonames WHERE name=$1 AND countries_iso2=$2",
                "Riga",
                "LV"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(2));
    int id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, 456172);
}

BOOST_AUTO_TEST_CASE(test_parametrized_sql_3, * utf::depends_on("get_connection_options"))
{
    db::PostgreSQLConnection conn(env::opts);
    BOOST_REQUIRE(conn.isConnected());
    auto transaction = conn.transaction();

    const std::vector<std::string> params = { "Riga", "LV" };

    pqxx::result result =
        SHOW_EXCEPTIONS(
            conn.exec_params_p(
                "SELECT id, lat, lon FROM geonames WHERE name=$1 AND countries_iso2=$2",
                params));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(2));
    int id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, 456172);
}

BOOST_AUTO_TEST_CASE(test_prepared_sql_reopen, * utf::depends_on("get_connection_options"))
{
    db::PostgreSQLConnection conn(env::opts);
    BOOST_REQUIRE(conn.isConnected());
    auto sql = SHOW_EXCEPTIONS(
        std::make_shared<db::PostgreSQLConnection::PreparedSQL>(
            conn,
            "test",
            "SELECT id, lat, lon FROM geonames WHERE name=$1"));

    pqxx::result result= SHOW_EXCEPTIONS(sql->exec("Valassaaret"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(1));
    int id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, 632561);

    // Reopen connection and check whether prepared SQL is restored

    conn.reopen();

    result= SHOW_EXCEPTIONS(sql->exec("Valassaaret"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(1));
    id = result[0]["id"].as<int>();
    BOOST_CHECK_EQUAL(id, 632561);
}

BOOST_AUTO_TEST_CASE(test_executeNonTransaction_after_parametrized_sql,
    * utf::depends_on("get_connection_options"))
{
    db::PostgreSQLConnection conn(env::opts);
    BOOST_REQUIRE(conn.isConnected());

    pqxx::result result;
    const std::vector<std::string> params = { "Riga", "LV" };

    do {
        auto transaction = conn.transaction();
        result =
            SHOW_EXCEPTIONS(
                conn.exec_params_p(
                    "SELECT id, lat, lon FROM geonames WHERE name=$1 AND countries_iso2=$2",
                    params));
        BOOST_REQUIRE_EQUAL(result.size(), std::size_t(2));
        int id = result[0]["id"].as<int>();
        BOOST_CHECK_EQUAL(id, 456172);
    } while (false);

    result = SHOW_EXCEPTIONS(conn.executeNonTransaction("SELECT COUNT(*) FROM geonames"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(1));
}

BOOST_AUTO_TEST_CASE(test_executeNonTransaction_after_using_prepared_sql,
    * utf::depends_on("get_connection_options"))
{
    db::PostgreSQLConnection conn(env::opts);
    BOOST_REQUIRE(conn.isConnected());

    pqxx::result result;

    do {
        db::PostgreSQLConnection conn(env::opts);
        BOOST_REQUIRE(conn.isConnected());
        auto sql = SHOW_EXCEPTIONS(
            std::make_shared<db::PostgreSQLConnection::PreparedSQL>(
                conn,
                "test",
                "SELECT id, lat, lon FROM geonames WHERE name=$1"));

        result= SHOW_EXCEPTIONS(sql->exec("Valassaaret"));
        BOOST_REQUIRE_EQUAL(result.size(), std::size_t(1));
        int id = result[0]["id"].as<int>();
        BOOST_CHECK_EQUAL(id, 632561);
    } while (false);

    result = SHOW_EXCEPTIONS(conn.executeNonTransaction("SELECT COUNT(*) FROM geonames"));
    BOOST_REQUIRE_EQUAL(result.size(), std::size_t(1));
}

BOOST_AUTO_TEST_CASE(test_executeNonTransaction_with_active_transaction,
    * utf::depends_on("get_connection_options"))
{
    db::PostgreSQLConnection conn(env::opts);
    BOOST_REQUIRE(conn.isConnected());

    pqxx::result result;

    {
        auto transaction = conn.transaction();
        result = SHOW_EXCEPTIONS(transaction->execute("SELECT id, lat, lon FROM geonames WHERE name='Helsinki'"));
        // Transaction is active: should fail
        BOOST_REQUIRE_THROW(
            result = conn.executeNonTransaction("SELECT COUNT(*) FROM geonames"),
            Fmi::Exception);
    }

    // Now the transaction has ended
    BOOST_REQUIRE_NO_THROW(
        result = conn.executeNonTransaction("SELECT COUNT(*) FROM geonames"));
}

BOOST_AUTO_TEST_CASE(postgresql_connection_pool_test, * utf::depends_on("get_connection_options"))
{
    db::PostgreSQLConnectionPool conn_pool(2, 5, env::opts);

    const auto do_test = [&conn_pool](const std::string& name) -> int {
        pqxx::result result;
        auto conn = conn_pool.get();
        if (not conn->isConnected())
            throw Fmi::Exception(BCP, "Database connection not open");
        auto sql = SHOW_EXCEPTIONS(
            std::make_shared<db::PostgreSQLConnection::PreparedSQL>(
                *conn.get(),
                "test",
                "SELECT id, lat, lon FROM geonames WHERE name=$1 ORDER BY id ASC"));

        auto transaction = conn->transaction();

        result = SHOW_EXCEPTIONS(sql->exec(name));
        if (result.size() < 1)
            throw Fmi::Exception(BCP, "No results found");
        int id = result[0]["id"].as<int>();
        return id;
    };

    int id1, id2, id3;
    std::future<int> f1 = std::async(std::launch::async, do_test, "Riga");
    std::future<int> f2 = std::async(std::launch::async, do_test, "Turku");
    std::future<int> f3 = std::async(std::launch::async, do_test, "Tampere");

    BOOST_REQUIRE_NO_THROW(id1 = f1.get());
    BOOST_REQUIRE_NO_THROW(id2 = f2.get());
    BOOST_REQUIRE_NO_THROW(id3 = f3.get());

    BOOST_CHECK_EQUAL(id1, -16003156);
    BOOST_CHECK_EQUAL(id2, -105198);
    BOOST_CHECK_EQUAL(id3, 634963);
}
BOOST_AUTO_TEST_CASE(test_immediate_reconnect_after_broken_connection,
    * utf::depends_on("get_connection_options"))
{
    // A connection broken while idle (here: backend terminated from another connection) is
    // replaced at once on the next query, without the 10 s wait between retries
    db::PostgreSQLConnection conn(env::opts);
    db::PostgreSQLConnection killer(env::opts);
    BOOST_REQUIRE(conn.isConnected());

    const auto backend_pid = [](db::PostgreSQLConnection& c)
    { return c.executeNonTransaction("SELECT pg_backend_pid() AS pid")[0]["pid"].as<int>(); };

    const int pid1 = backend_pid(conn);
    killer.executeNonTransaction("SELECT pg_terminate_backend(" + std::to_string(pid1) + ")");

    const auto start = std::chrono::steady_clock::now();
    int pid2 = 0;
    BOOST_REQUIRE_NO_THROW(pid2 = backend_pid(conn));
    const double elapsed =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

    BOOST_CHECK_NE(pid1, pid2);
    BOOST_CHECK_LT(elapsed, 5.0);
}

BOOST_AUTO_TEST_CASE(test_broken_connection_in_transaction,
    * utf::depends_on("get_connection_options"))
{
    // A connection broken during a transaction aborts the transaction (no retry of the single
    // statement on a new connection); the connection itself is usable again afterwards
    db::PostgreSQLConnection conn(env::opts);
    db::PostgreSQLConnection killer(env::opts);
    BOOST_REQUIRE(conn.isConnected());

    const auto backend_pid = [](db::PostgreSQLConnection& c)
    { return c.executeNonTransaction("SELECT pg_backend_pid() AS pid")[0]["pid"].as<int>(); };

    const int pid1 = backend_pid(conn);
    const auto start = std::chrono::steady_clock::now();
    {
        auto transaction = conn.transaction();
        transaction->execute("CREATE TEMP TABLE broken_txn_test(i int)");
        killer.executeNonTransaction("SELECT pg_terminate_backend(" + std::to_string(pid1) + ")");
        BOOST_CHECK_THROW(transaction->execute("SELECT count(*) FROM broken_txn_test"),
                          Fmi::Exception);
        BOOST_CHECK_THROW(transaction->commit(), Fmi::Exception);
    }
    const double elapsed =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    BOOST_CHECK_LT(elapsed, 5.0);

    int pid2 = 0;
    BOOST_REQUIRE_NO_THROW(pid2 = backend_pid(conn));
    BOOST_CHECK_NE(pid1, pid2);
}

BOOST_AUTO_TEST_CASE(test_stream, * utf::depends_on("get_connection_options"))
{
    // The streamed rows are the same as the rows of the result of execute()
    db::PostgreSQLConnection conn(env::opts);
    BOOST_REQUIRE(conn.isConnected());

    const std::string sql =
        "SELECT id, name, lat FROM geonames WHERE countries_iso2='FI' ORDER BY id LIMIT 1000";
    const pqxx::result result = SHOW_EXCEPTIONS(conn.executeNonTransaction(sql));
    BOOST_REQUIRE_GT(result.size(), 0U);

    std::vector<std::tuple<int, std::string, double>> rows;
    const std::size_t count = SHOW_EXCEPTIONS(conn.stream(
        sql,
        [&](int id, const std::string& name, double lat) { rows.emplace_back(id, name, lat); }));

    BOOST_CHECK_EQUAL(count, rows.size());
    BOOST_REQUIRE_EQUAL(rows.size(), std::size_t(result.size()));
    for (std::size_t i = 0; i < rows.size(); i++)
    {
        BOOST_CHECK_EQUAL(std::get<0>(rows[i]), result[i]["id"].as<int>());
        BOOST_CHECK_EQUAL(std::get<1>(rows[i]), result[i]["name"].as<std::string>());
        BOOST_CHECK_EQUAL(std::get<2>(rows[i]), result[i]["lat"].as<double>());
    }
}

BOOST_AUTO_TEST_CASE(test_stream_null, * utf::depends_on("get_connection_options"))
{
    db::PostgreSQLConnection conn(env::opts);
    std::vector<std::optional<std::string>> values;
    SHOW_EXCEPTIONS(conn.stream("VALUES (1, 'a'), (2, NULL)",
                                [&](int, std::optional<std::string> value)
                                { values.push_back(std::move(value)); }));
    BOOST_REQUIRE_EQUAL(values.size(), 2U);
    BOOST_CHECK(values[0] == std::optional<std::string>("a"));
    BOOST_CHECK(!values[1]);
}

BOOST_AUTO_TEST_CASE(test_stream_function_throws, * utf::depends_on("get_connection_options"))
{
    // A failure in the middle of the result leaves the connection unusable, the next call
    // must reconnect
    db::PostgreSQLConnection conn(env::opts);
    std::size_t rows = 0;
    BOOST_CHECK_THROW(conn.stream("SELECT generate_series(1, 1000000)",
                                  [&](int)
                                  {
                                      if (++rows == 10)
                                          throw std::runtime_error("stop");
                                  }),
                      Fmi::Exception);
    BOOST_CHECK_EQUAL(rows, 10U);

    pqxx::result result;
    BOOST_REQUIRE_NO_THROW(result = conn.executeNonTransaction("SELECT 42 AS answer"));
    BOOST_CHECK_EQUAL(result[0]["answer"].as<int>(), 42);

    std::size_t count = 0;
    BOOST_REQUIRE_NO_THROW(count = conn.stream("SELECT generate_series(1, 100)", [](int) {}));
    BOOST_CHECK_EQUAL(count, 100U);
}

BOOST_AUTO_TEST_CASE(test_stream_cancelled, * utf::depends_on("get_connection_options"))
{
    // A cancelled request stops streaming at once, and the query is cancelled
    db::PostgreSQLConnection conn(env::opts);
    auto token = std::make_shared<Fmi::CancellationToken>();
    std::size_t rows = 0;
    const auto start = std::chrono::steady_clock::now();
    try
    {
        Fmi::CancellationScope scope(token);
        conn.stream("SELECT generate_series(1, 100000000)",
                    [&](int)
                    {
                        if (++rows == 1000)
                            token->cancel(Fmi::CancellationToken::Reason::Disconnected);
                    });
        BOOST_FAIL("Expected a cancellation");
    }
    catch (const Fmi::Exception& e)
    {
        BOOST_CHECK(Fmi::is_cancellation(e));
    }
    const double elapsed =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    BOOST_CHECK_EQUAL(rows, 1000U);
    BOOST_CHECK_LT(elapsed, 5.0);

    // Not cancelled outside the scope of the token
    std::size_t count = 0;
    BOOST_REQUIRE_NO_THROW(count = conn.stream("SELECT generate_series(1, 100)", [](int) {}));
    BOOST_CHECK_EQUAL(count, 100U);
}

BOOST_AUTO_TEST_CASE(test_execute_cancelled, * utf::depends_on("get_connection_options"))
{
    // A query blocked in the server is broken off when another thread cancels the request
    db::PostgreSQLConnection conn(env::opts);
    auto token = std::make_shared<Fmi::CancellationToken>();
    std::thread canceller(
        [token]()
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            token->cancel(Fmi::CancellationToken::Reason::Deadline);
        });
    const auto start = std::chrono::steady_clock::now();
    try
    {
        Fmi::CancellationScope scope(token);
        conn.executeNonTransaction("SELECT pg_sleep(30)");
        BOOST_FAIL("Expected a cancellation");
    }
    catch (const Fmi::Exception& e)
    {
        BOOST_CHECK(Fmi::is_cancellation(e));
    }
    canceller.join();
    const double elapsed =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    BOOST_CHECK_LT(elapsed, 5.0);

    // The connection is replaced and usable outside the scope of the token
    pqxx::result result;
    BOOST_REQUIRE_NO_THROW(result = conn.executeNonTransaction("SELECT 42 AS answer"));
    BOOST_CHECK_EQUAL(result[0]["answer"].as<int>(), 42);

    // A cancelled request does not start a query
    Fmi::CancellationScope scope(token);
    BOOST_CHECK_THROW(conn.executeNonTransaction("SELECT 1"), Fmi::Exception);
    BOOST_CHECK_THROW(conn.exec_params("SELECT $1::int", 1), Fmi::Exception);
}

BOOST_AUTO_TEST_CASE(test_stream_in_transaction, * utf::depends_on("get_connection_options"))
{
    db::PostgreSQLConnection conn(env::opts);
    auto transaction = conn.transaction();
    transaction->execute("CREATE TEMP TABLE stream_test AS SELECT generate_series(1, 5) AS i");
    int sum = 0;
    SHOW_EXCEPTIONS(conn.stream("SELECT i FROM stream_test", [&](int i) { sum += i; }));
    BOOST_CHECK_EQUAL(sum, 15);
    BOOST_CHECK_NO_THROW(transaction->commit());
}

BOOST_AUTO_TEST_CASE(test_connection_failure_is_service_unavailable,
    * utf::depends_on("get_connection_options"))
{
    // A database which cannot be reached is a service outage, an SQL error is not
    db::PostgreSQLConnectionOptions opts = env::opts;
    opts.host = "127.0.0.1";
    opts.port = 1;  // Nothing listens here
    // Fail at once instead of retrying. This is process wide, hence the last test.
    db::PostgreSQLConnection::disableReconnect();
    db::PostgreSQLConnection conn;
    try
    {
        conn.open(opts);
        BOOST_FAIL("Connecting to a closed port succeeded");
    }
    catch (const Fmi::Exception& e)
    {
        BOOST_CHECK(e.isServiceUnavailable());
    }

    db::PostgreSQLConnection good(env::opts);
    try
    {
        good.executeNonTransaction("SELECT no_such_column FROM pg_type");
        BOOST_FAIL("An invalid query succeeded");
    }
    catch (const Fmi::Exception& e)
    {
        BOOST_CHECK(!e.isServiceUnavailable());
    }
}
