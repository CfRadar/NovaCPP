#pragma once

/* ============================================================================
   NOVACPP ADAPTIVE DATABASE SERVICE (src/backend/Database.hpp)
   Multi-SQL Connection Pool (SQLite WAL default, PostgreSQL, MySQL, ODBC, Custom),
   Prepared Statements & Scoped Transactions — 100% Backwards-Compatible.

   USAGE:
   1. Connect at startup (switches driver automatically via DATABASE_URL):
      Database::connect();                              // SQLite WAL (./data/nova.db)
      Database::connect("postgres://user:pw@host/db");  // PostgreSQL (-DNOVACPP_ENABLE_POSTGRES=ON)
      Database::connect("mysql://user:pw@host/db");     // MySQL/MariaDB (-DNOVACPP_ENABLE_MYSQL=ON)
      Database::connect("odbc://Driver={...};...");     // Universal ODBC (-DNOVACPP_ENABLE_ODBC=ON)

   2. Execute DDL / Mutations / Queries (portable '?' placeholders auto-translated):
      Database::execute("INSERT INTO items (name) VALUES (?);", "Widget");
      auto rows = Database::query("SELECT id, name FROM items WHERE name = ?;", "Widget");
      std::string count = Database::queryScalar("SELECT COUNT(*) FROM items;");

   3. Scoped Atomic ACID Transactions (works with both ISqlConnection& and legacy SQLiteConnection&):
      Database::transaction([](np::ISqlConnection& db) {
          db.execute("UPDATE accounts SET balance = balance - ? WHERE id = ?;", 50, senderId);
          db.execute("UPDATE accounts SET balance = balance + ? WHERE id = ?;", 50, receiverId);
      });
   ============================================================================ */

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <chrono>
#include <stdexcept>
#include <type_traits>
#include "../../novacpp/sql.hpp"
#include "../../novacpp/sqlite.hpp"
#include "../../novacpp/drivers/odbc.hpp"
#include "../../novacpp/drivers/postgres.hpp"
#include "../../novacpp/drivers/mysql.hpp"
#include "../../novacpp/db_pool.hpp"

class Database {
private:
    static std::unique_ptr<np::ConnectionPool<np::ISqlConnection>> s_pool;
    static std::unique_ptr<np::ISqlConnection> s_primaryInstance;
    static std::string s_activeUri;
    static size_t s_poolSize;
    static std::mutex s_dbMutex;

public:
    // Connect to any supported SQL backend via URI and initialize connection pool (default pool size: 10)
    static void connect(const std::string& connectionString = "", size_t poolSize = 10);

    // Acquire an RAII Connection Guard with bounded timeout (default: 1500ms)
    static np::ConnectionPool<np::ISqlConnection>::Guard acquire(
        std::chrono::milliseconds timeout = std::chrono::milliseconds(1500)
    );

    // Execute raw DDL or SQL scripts without parameters via pooled connection
    static void execute(const std::string& sql);

    // Execute prepared statement with typed parameter binding via pooled connection
    template <typename First, typename... Rest>
    static void execute(const std::string& sql, First&& first, Rest&&... rest) {
        auto conn = acquire();
        conn->execute(sql, std::forward<First>(first), std::forward<Rest>(rest)...);
    }

    // Backward-compatible query execution method
    static void executeQuery(const std::string& query);

    // Execute SELECT query and return all rows via pooled connection
    static std::vector<std::map<std::string, std::string>> query(const std::string& sql);

    // Execute SELECT query with bound parameters and return all rows
    template <typename First, typename... Rest>
    static std::vector<std::map<std::string, std::string>> query(const std::string& sql, First&& first, Rest&&... rest) {
        auto conn = acquire();
        return conn->queryAll(sql, std::forward<First>(first), std::forward<Rest>(rest)...);
    }

    // Execute query and return first scalar value (supports optional fallback)
    static std::string queryScalar(const std::string& sql, const std::string& fallback = "");

    // Execute query with bound parameters and return first scalar value
    template <typename First, typename... Rest>
    static std::string queryScalar(const std::string& sql, First&& first, Rest&&... rest) {
        auto conn = acquire();
        return conn->queryScalar(sql, std::forward<First>(first), std::forward<Rest>(rest)...);
    }

    // Execute atomic transaction: accepts BOTH portable (np::ISqlConnection&) AND legacy (np::SQLiteConnection&) callbacks
    template <typename Callback>
    static auto transaction(Callback&& fn) {
        auto guard = acquire();
        if constexpr (std::is_invocable_v<Callback, np::ISqlConnection&>) {
            return guard->transaction(std::forward<Callback>(fn));
        } else {
            auto* sqliteConn = dynamic_cast<np::SQLiteConnection*>(guard.get());
            if (!sqliteConn) {
                throw std::runtime_error(
                    "[NovaCPP Database] Transaction callback expects np::SQLiteConnection&, "
                    "but the active database driver is " + np::sqlDialectName(guard->dialect()) +
                    ". Change the callback parameter to np::ISqlConnection& for multi-SQL portability."
                );
            }
            return sqliteConn->transaction(std::forward<Callback>(fn));
        }
    }

    // Returns true if an active database pool is initialized
    static bool isConnected();

    // Closes and releases all connections in the pool
    static void close();

    // Returns count of currently available/idle connections in pool
    static size_t getAvailableConnections();

    // Returns total pool capacity
    static size_t getPoolCapacity();

    // Returns the active SQL dialect (SQLite, PostgreSQL, MySQL, ODBC, Custom)
    static np::SqlDialect dialect();

    // Portable access to active primary connection or pool
    static np::ISqlConnection& getConnection();
    static np::ConnectionPool<np::ISqlConnection>& getPool();

    // Legacy SQLite-typed accessor (preserved for 100% backwards compatibility when running SQLite)
    static np::SQLiteConnection& getInstance();
};
