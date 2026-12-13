// This header file is not intended to be self sufficient and requires inclusion
// of PostgreSQLConnection.h beforehand. It is also not intended to be included
// directly by user code.
#pragma once

#include "Cancellation.h"
#include "Exception.h"
#include "PostgreSQLConnection.h"
#include <boost/thread.hpp>
#include <fmt/format.h>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <exception>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <pqxx/pqxx>
#include <string>
#include <thread>
#include <type_traits>

namespace Fmi
{
namespace Database
{
    // Wraps the exception being handled like Fmi::Exception::Trace, and marks the result
    // as a temporary service failure if the database connection was lost or could not be
    // opened, or if the server refuses service for the time being. May only be called in
    // a catch block.
    Fmi::Exception trace_failure(const char* theFile, int theLine, const char* theFunction,
                                 std::string theMessage);

    class PostgreSQLConnection::Impl final
    {
        mutable std::shared_ptr<pqxx::connection> itsConnection;  // PostgreSQL connection
        mutable std::shared_ptr<pqxx::work> itsTransaction;       // PostgreSQL transaction
        bool itsDebug = false;
        bool itsCollate = false;
        std::atomic<bool> itsCanceled{false};
        PostgreSQLConnectionOptions itsConnectionOptions;
        mutable std::map<unsigned int, std::string> itsDataTypes;
        mutable boost::condition_variable cond;
        mutable boost::mutex m;

        mutable bool last_failed = false;

        std::map<std::string, std::string> prepared_sqls;
        std::optional<std::string> itsEncoding;

    public:
        Impl(bool debug) : itsDebug(debug) {}

        Impl(const PostgreSQLConnectionOptions& theConnectionOptions);

        ~Impl() { close(); }

        auto getId() const -> PostgreSQLConnectionId
        {
            return itsConnectionOptions.getId();
        }

        bool open(const PostgreSQLConnectionOptions& theConnectionOptions);

        bool reopen();

        void close();

        void startTransaction();

        void endTransaction();

        void commitTransaction();

        void exec(bool require_transaction, const std::string& sql);

        pqxx::result execute(bool require_transaction, const std::string& sql, const pqxx::params& params);

        pqxx::result executeNonTransaction(const std::string& sql, const pqxx::params& params);

        pqxx::result exec_prepared(bool require_transaction, const std::string& name, const pqxx::params& params);

        pqxx::result exec_params(bool require_transaction, const std::string& sql, const pqxx::params& params);

        std::size_t stream(const std::string& sql, const StreamReader& reader);

        std::string quote(const std::string& theString);

        void cancel();

        bool isConnected() const;

        bool isCanceled() const { return itsCanceled.load(); }

        bool collateSupported() const { return itsCollate; }

        const std::map<unsigned int, std::string>& dataTypes() const { return itsDataTypes; }

        bool isDebug() const { return itsDebug; }

        void setDebug(bool debug) { itsDebug = debug; }

        std::shared_ptr<pqxx::connection> get_connection() const
        {
            if (itsConnection && isConnected())
                return itsConnection;

            return {};
        }

        bool isTransaction() const { return !!itsTransaction; }

        std::shared_ptr<pqxx::transaction_base> get_transaction_impl();

        void setClientEncoding(const std::string& theEncoding);

        void register_prepared_statement(const std::string& name, const std::string& sql);

        void unregister_prepared_statement(const std::string& name);

    private:
        Impl(const Impl&) = delete;
        Impl(Impl&&) = delete;
        Impl& operator=(const Impl&) = delete;
        Impl& operator=(Impl&&) = delete;

        template <typename ReturnType, typename... Args>
        using MethodType = ReturnType (PostgreSQLConnection::Impl::*)(Args...);

        template <typename ReturnType, typename... Args>
        ReturnType retry_on_failure(std::size_t numTries, MethodType<ReturnType, Args...> method, Args... args);

        template <typename ReturnType, typename... Args>
        ReturnType call_cancellable(MethodType<ReturnType, Args...> method, Args... args);

        std::shared_ptr<pqxx::connection> open_internal(std::size_t numReconnectAttempts);

        // Context for the broken connection log messages: how long the failed operation ran and
        // the configured dead connection detection settings, if any. An operation failing after
        // about tcp_user_timeout typically means the kernel aborted a silently dropped connection.
        std::string broken_connection_details(std::chrono::steady_clock::duration elapsed) const;

        void finalize_connection(pqxx::connection& connection);

        void checkSlowQuery(const std::string& theSQLStatement,
                            const std::chrono::time_point<std::chrono::high_resolution_clock>& start,
                            const std::chrono::time_point<std::chrono::high_resolution_clock>& end) const;

        std::shared_ptr<pqxx::work> try_create_transaction();

        pqxx::result try_execute(bool require_transaction, const std::string& sql, const pqxx::params& params);

        pqxx::result try_execute_non_transaction(const std::string& sql, const pqxx::params& params);

        std::size_t try_stream(const std::string& sql, const StreamReader& reader, std::size_t& rows);

        // Cancels the running query and closes the connection, a new one is opened on next use
        void discard_connection() noexcept;

        std::string try_quote(const std::string& theString);

        void try_set_client_encoding(const std::string& theEncoding);

        void try_register_prepared_statement(const std::string& name, const std::string& sql);

        void try_unregister_prepared_statement(const std::string& name);

        std::string get_prepared_sql_string(const std::string& name) const;

        pqxx::result try_exec_prepared(bool require_transaction, const std::string& name, const pqxx::params& params);

        std::shared_ptr<pqxx::transaction_base> try_get_transaction_impl();
    };


    template <typename ReturnType, typename... Args>
    ReturnType PostgreSQLConnection::Impl::retry_on_failure(
        std::size_t numTries,
        MethodType<ReturnType, Args...> method,
        Args... args)
    {
        // Override the number of retries if reconnect is disabled
        if (PostgreSQLConnection::reconnectDisabled.load())
        {
            numTries = 0;
        }

        last_failed = false;
        bool has_connection = bool(itsConnection);
        std::optional<boost::chrono::seconds> wait_duration;
        auto start = std::chrono::steady_clock::now();

        // A connection opened earlier (e.g. an idle pooled one) may have been dropped silently
        // while the server is fine. Its first failure is retried at once on a new connection
        // without using up an attempt; if that fails too, the normal waits apply.
        bool immediate_retry = has_connection && numTries > 0;

        for (std::size_t attempt = 0; attempt <= numTries;)
        {
            std::exception_ptr last_exception;
            try
            {
                if (wait_duration)
                {
                    boost::unique_lock<boost::mutex> lock(m);
                    cond.wait_for(lock, *wait_duration);
                    wait_duration.reset();
                }

                boost::this_thread::interruption_point();
                Fmi::check_cancelled();

                start = std::chrono::steady_clock::now();

                if (!has_connection)
                    itsConnection = open_internal(0);

                return call_cancellable<ReturnType, Args...>(method, args...);
            }
            catch(const pqxx::broken_connection& e)
            {
                last_failed = true;
                const auto details = broken_connection_details(std::chrono::steady_clock::now() - start);
                const int remaining = numTries - attempt;
                if (itsTransaction)
                {
                    // The transaction died with the connection: retrying just this statement on a
                    // new connection would run it without the earlier ones. Drop the transaction
                    // before the connection it refers to, and let the caller handle the failure.
                    std::cout << "PostgreSQL connection to " + fmt::format("{}", getId())
                                 + " broken during transaction, transaction aborted: "
                                 + std::string(e.what())
                              << details << std::endl;
                    itsTransaction.reset();
                    itsConnection.reset();
                    throw;
                }
                if (immediate_retry)
                {
                    std::cout << "PostgreSQL connection to " + fmt::format("{}", getId())
                                 + " broken during operation : " + std::string(e.what())
                              << " (reconnecting immediately)" << details << std::endl;
                    itsConnection.reset();
                    has_connection = false;
                    immediate_retry = false;
                    continue;
                }
                if (remaining > 0)
                {
                    std::cout << "PostgreSQL connection to " + fmt::format("{}", getId())
                                 + " broken during operation : " + std::string(e.what())
                              << " (attempts remaining " << numTries - attempt << ")" << details
                              << std::endl;
                    itsConnection.reset();
                    wait_duration = boost::chrono::seconds(10 + 3 * (attempt / 3));
                    has_connection = false;
                    ++attempt;
                }
                else
                {
                    std::cout << "PostgreSQL connection to " + fmt::format("{}", getId())
                                 + " broken during operation and no more retries left: "
                                 + std::string(e.what())
                              << details << std::endl;
                    last_failed = true;
                    throw;
                }
            }
        }

        throw Fmi::Exception(BCP, "INTERNAL ERROR: no supposed to be here (PostgreSQLConnectionImpl::retry_on_failure)");
    }


    // Calls the method so that the query is broken off if the request of the thread is
    // cancelled (Fmi::CancellationToken). The cancel request is sent in a thread of its own,
    // since it opens a new connection to the server, which may not answer. The connection is
    // then closed, so that a cancel request arriving late cannot hit the next query.
    template <typename ReturnType, typename... Args>
    ReturnType PostgreSQLConnection::Impl::call_cancellable(MethodType<ReturnType, Args...> method,
                                                            Args... args)
    {
        if (!Fmi::current_cancellation_token())
            return (this->*method)(args...);

        std::atomic<bool> cancel_sent{false};
        std::optional<Fmi::CancellationCallback> breaker;
        breaker.emplace(
            [&cancel_sent, connection = itsConnection]()
            {
                cancel_sent = true;
                std::thread(
                    [connection]()
                    {
                        try
                        {
                            connection->cancel_query();
                        }
                        catch (...)
                        {
                            // The query then ends when the connection is closed
                        }
                    })
                    .detach();
            });

        // Stop calling the breaker. If it has been called, the result may be incomplete and
        // the connection is closed.
        const auto stop = [&]()
        {
            breaker.reset();
            if (cancel_sent)
            {
                itsTransaction.reset();
                itsConnection.reset();
                Fmi::check_cancelled();
            }
        };

        try
        {
            Fmi::check_cancelled();
            if constexpr (std::is_void_v<ReturnType>)
            {
                (this->*method)(args...);
                stop();
            }
            else
            {
                ReturnType result = (this->*method)(args...);
                stop();
                return result;
            }
        }
        catch (...)
        {
            stop();
            throw;
        }
    }

} // namespace Database
} // namespace Fmi
