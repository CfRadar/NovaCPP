#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <variant>
#include <vector>

namespace np {

// Portable binary payload container across all SQL backends
struct SqlBlob {
    std::string data;
};

using SqlValue = std::variant<
    std::nullptr_t,
    int64_t,
    double,
    bool,
    std::string,
    SqlBlob
>;

using SqlRow = std::map<std::string, std::string>;

enum class SqlDialect {
    SQLite,
    PostgreSQL,
    MySQL,
    ODBC,
    Custom
};

inline std::string sqlDialectName(SqlDialect d) {
    switch (d) {
        case SqlDialect::SQLite: return "SQLite";
        case SqlDialect::PostgreSQL: return "PostgreSQL";
        case SqlDialect::MySQL: return "MySQL";
        case SqlDialect::ODBC: return "ODBC";
        case SqlDialect::Custom: return "Custom";
    }
    return "Unknown";
}

// Type conversion helpers to pack variadic C++ arguments into SqlValue
namespace detail {
    inline SqlValue toSqlValue(const SqlValue& v) { return v; }
    inline SqlValue toSqlValue(std::nullptr_t) { return nullptr; }
    inline SqlValue toSqlValue(bool v) { return v; }
    inline SqlValue toSqlValue(int v) { return static_cast<int64_t>(v); }
    inline SqlValue toSqlValue(long v) { return static_cast<int64_t>(v); }
    inline SqlValue toSqlValue(long long v) { return static_cast<int64_t>(v); }
    inline SqlValue toSqlValue(unsigned int v) { return static_cast<int64_t>(v); }
    inline SqlValue toSqlValue(unsigned long v) { return static_cast<int64_t>(v); }
    inline SqlValue toSqlValue(unsigned long long v) { return static_cast<int64_t>(v); }
    inline SqlValue toSqlValue(float v) { return static_cast<double>(v); }
    inline SqlValue toSqlValue(double v) { return v; }
    inline SqlValue toSqlValue(const std::string& v) { return v; }
    inline SqlValue toSqlValue(std::string_view v) { return std::string(v); }
    inline SqlValue toSqlValue(const char* v) {
        return v ? SqlValue(std::string(v)) : SqlValue(nullptr);
    }
    inline SqlValue toSqlValue(const SqlBlob& v) { return v; }

    inline std::string sqlValueToString(const SqlValue& v) {
        return std::visit([](const auto& arg) -> std::string {
            using T = std::decay_t<decltype(arg)>;
            if constexpr (std::is_same_v<T, std::nullptr_t>) return "";
            else if constexpr (std::is_same_v<T, int64_t>) return std::to_string(arg);
            else if constexpr (std::is_same_v<T, double>) return std::to_string(arg);
            else if constexpr (std::is_same_v<T, bool>) return arg ? "1" : "0";
            else if constexpr (std::is_same_v<T, std::string>) return arg;
            else if constexpr (std::is_same_v<T, SqlBlob>) return arg.data;
        }, v);
    }
} // namespace detail

// Translates portable '?' placeholders to '$1, $2, ...' for PostgreSQL while skipping quoted strings and comments
inline std::string translatePlaceholders(const std::string& sql, SqlDialect dialect) {
    if (dialect != SqlDialect::PostgreSQL) {
        return sql;
    }

    std::string out;
    out.reserve(sql.size() + 16);
    int paramIndex = 1;
    bool inSingle = false;
    bool inDouble = false;
    bool inLineComment = false;
    bool inBlockComment = false;

    for (size_t i = 0; i < sql.size(); ++i) {
        char c = sql[i];
        char next = (i + 1 < sql.size()) ? sql[i + 1] : '\0';

        if (inLineComment) {
            out += c;
            if (c == '\n') inLineComment = false;
            continue;
        }
        if (inBlockComment) {
            out += c;
            if (c == '*' && next == '/') {
                out += '/';
                ++i;
                inBlockComment = false;
            }
            continue;
        }
        if (inSingle) {
            out += c;
            if (c == '\'' && next == '\'') {
                out += '\'';
                ++i;
            } else if (c == '\'') {
                inSingle = false;
            }
            continue;
        }
        if (inDouble) {
            out += c;
            if (c == '"' && next == '"') {
                out += '"';
                ++i;
            } else if (c == '"') {
                inDouble = false;
            }
            continue;
        }

        if (c == '-' && next == '-') {
            inLineComment = true;
            out += "--";
            ++i;
            continue;
        }
        if (c == '/' && next == '*') {
            inBlockComment = true;
            out += "/*";
            ++i;
            continue;
        }
        if (c == '\'') {
            inSingle = true;
            out += c;
            continue;
        }
        if (c == '"') {
            inDouble = true;
            out += c;
            continue;
        }
        if (c == '?') {
            out += '$';
            out += std::to_string(paramIndex++);
            continue;
        }
        out += c;
    }
    return out;
}

// Portable DDL helpers for framework tables (checkpoints, vector store, app schemas)
namespace sqlDialect {
    inline std::string autoIncrementPk(SqlDialect d) {
        switch (d) {
            case SqlDialect::PostgreSQL: return "BIGSERIAL PRIMARY KEY";
            case SqlDialect::MySQL:      return "BIGINT AUTO_INCREMENT PRIMARY KEY";
            case SqlDialect::ODBC:       return "INTEGER PRIMARY KEY";
            default:                     return "INTEGER PRIMARY KEY AUTOINCREMENT";
        }
    }

    inline std::string blobType(SqlDialect d) {
        switch (d) {
            case SqlDialect::PostgreSQL: return "BYTEA";
            case SqlDialect::MySQL:      return "LONGBLOB";
            case SqlDialect::ODBC:       return "VARBINARY(MAX)";
            default:                     return "BLOB";
        }
    }

    inline std::string bigIntType(SqlDialect d) {
        switch (d) {
            case SqlDialect::SQLite: return "INTEGER";
            default:                 return "BIGINT";
        }
    }
} // namespace sqlDialect

class ISqlConnection;

// Generic RAII transaction scope guard for any ISqlConnection
class SqlTransaction {
private:
    ISqlConnection& m_conn;
    bool m_committed = false;
    bool m_rolledBack = false;

public:
    explicit SqlTransaction(ISqlConnection& conn);
    ~SqlTransaction();

    SqlTransaction(const SqlTransaction&) = delete;
    SqlTransaction& operator=(const SqlTransaction&) = delete;

    void commit();
    void rollback();
    bool isCommitted() const { return m_committed; }
};

// Abstract SQL connection interface implemented by SQLite, PostgreSQL, MySQL, ODBC, and custom drivers
class ISqlConnection {
public:
    virtual ~ISqlConnection() = default;

    virtual SqlDialect dialect() const = 0;
    virtual bool isAlive() const = 0;
    virtual const std::string& connectionInfo() const = 0;

    virtual void executeParams(const std::string& sql, const std::vector<SqlValue>& params) = 0;
    virtual void queryParams(
        const std::string& sql,
        const std::vector<SqlValue>& params,
        std::function<void(const SqlRow&)> rowCallback
    ) = 0;
    virtual std::vector<SqlRow> queryAllParams(const std::string& sql, const std::vector<SqlValue>& params) {
        std::vector<SqlRow> rows;
        queryParams(sql, params, [&](const SqlRow& r) { rows.push_back(r); });
        return rows;
    }
    virtual std::string queryScalarParams(
        const std::string& sql,
        const std::vector<SqlValue>& params,
        const std::string& fallback = ""
    ) {
        std::string result = fallback;
        bool found = false;
        queryParams(sql, params, [&](const SqlRow& r) {
            if (!found && !r.empty()) {
                result = r.begin()->second;
                found = true;
            }
        });
        return result;
    }

    virtual void begin() { executeParams("BEGIN;", {}); }
    virtual void commit() { executeParams("COMMIT;", {}); }
    virtual void rollback() { executeParams("ROLLBACK;", {}); }

    // Non-virtual variadic templates so every ISqlConnection matches SQLiteConnection's ergonomic API
    template <typename... Args>
    void execute(const std::string& sql, Args&&... args) {
        std::vector<SqlValue> params;
        params.reserve(sizeof...(Args));
        (params.push_back(detail::toSqlValue(std::forward<Args>(args))), ...);
        executeParams(sql, params);
    }

    template <typename... Args>
    void query(const std::string& sql, std::function<void(const SqlRow&)> rowCallback, Args&&... args) {
        std::vector<SqlValue> params;
        params.reserve(sizeof...(Args));
        (params.push_back(detail::toSqlValue(std::forward<Args>(args))), ...);
        queryParams(sql, params, std::move(rowCallback));
    }

    template <typename... Args>
    std::vector<SqlRow> queryAll(const std::string& sql, Args&&... args) {
        std::vector<SqlValue> params;
        params.reserve(sizeof...(Args));
        (params.push_back(detail::toSqlValue(std::forward<Args>(args))), ...);
        return queryAllParams(sql, params);
    }

    template <typename... Args>
    std::string queryScalar(const std::string& sql, Args&&... args) {
        if constexpr (sizeof...(Args) == 0) {
            return queryScalarParams(sql, {}, "");
        } else if constexpr (sizeof...(Args) == 1) {
            if (sql.find('?') == std::string::npos && sql.find('$') == std::string::npos && sql.find(':') == std::string::npos) {
                std::string fallback;
                auto extract = [&](auto&& v) {
                    if constexpr (std::is_convertible_v<decltype(v), std::string>) {
                        fallback = std::string(v);
                    }
                };
                (extract(args), ...);
                return queryScalarParams(sql, {}, fallback);
            }
            std::vector<SqlValue> params;
            (params.push_back(detail::toSqlValue(std::forward<Args>(args))), ...);
            return queryScalarParams(sql, params, "");
        } else {
            std::vector<SqlValue> params;
            params.reserve(sizeof...(Args));
            (params.push_back(detail::toSqlValue(std::forward<Args>(args))), ...);
            return queryScalarParams(sql, params, "");
        }
    }

    template <typename Callback>
    auto transaction(Callback&& fn) -> std::invoke_result_t<Callback, ISqlConnection&> {
        SqlTransaction tx(*this);
        if constexpr (std::is_void_v<std::invoke_result_t<Callback, ISqlConnection&>>) {
            fn(*this);
            tx.commit();
        } else {
            auto res = fn(*this);
            tx.commit();
            return res;
        }
    }
};

inline SqlTransaction::SqlTransaction(ISqlConnection& conn) : m_conn(conn) {
    m_conn.begin();
}

inline SqlTransaction::~SqlTransaction() {
    if (!m_committed && !m_rolledBack) {
        try { m_conn.rollback(); } catch (...) {}
    }
}

inline void SqlTransaction::commit() {
    if (!m_committed && !m_rolledBack) {
        m_conn.commit();
        m_committed = true;
    }
}

inline void SqlTransaction::rollback() {
    if (!m_committed && !m_rolledBack) {
        m_conn.rollback();
        m_rolledBack = true;
    }
}

// Pluggable URI-scheme SQL driver registry
class SqlDriverRegistry {
public:
    using DriverFactory = std::function<std::unique_ptr<ISqlConnection>(const std::string& uri)>;

private:
    std::unordered_map<std::string, DriverFactory> m_factories;
    DriverFactory m_defaultFactory;
    mutable std::mutex m_mtx;

    static std::string toLower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return s;
    }

public:
    static SqlDriverRegistry& instance() {
        static SqlDriverRegistry reg;
        return reg;
    }

    static std::string extractScheme(const std::string& uri) {
        size_t pos = uri.find("://");
        if (pos == std::string::npos) return "";
        return toLower(uri.substr(0, pos));
    }

    void registerScheme(const std::string& scheme, DriverFactory factory) {
        std::lock_guard<std::mutex> lock(m_mtx);
        m_factories[toLower(scheme)] = std::move(factory);
    }

    void setDefaultFactory(DriverFactory factory) {
        std::lock_guard<std::mutex> lock(m_mtx);
        m_defaultFactory = std::move(factory);
    }

    bool hasScheme(const std::string& scheme) const {
        std::lock_guard<std::mutex> lock(m_mtx);
        return m_factories.find(toLower(scheme)) != m_factories.end();
    }

    std::unique_ptr<ISqlConnection> open(const std::string& uri) const {
        DriverFactory factory;
        std::string scheme = extractScheme(uri);
        {
            std::lock_guard<std::mutex> lock(m_mtx);
            if (!scheme.empty()) {
                auto it = m_factories.find(scheme);
                if (it != m_factories.end()) {
                    factory = it->second;
                }
            } else {
                factory = m_defaultFactory;
            }
        }

        if (factory) {
            return factory(uri);
        }

        if (!scheme.empty()) {
            std::string hint;
            if (scheme == "postgres" || scheme == "postgresql") {
                hint = " Enable native PostgreSQL with CMake -DNOVACPP_ENABLE_POSTGRES=ON (requires libpq) or register a custom driver via np::SqlDriverRegistry::instance().registerScheme().";
            } else if (scheme == "mysql" || scheme == "mariadb") {
                hint = " Enable native MySQL/MariaDB with CMake -DNOVACPP_ENABLE_MYSQL=ON (requires libmysqlclient/libmariadb) or register a custom driver.";
            } else if (scheme == "odbc" || scheme == "mssql") {
                hint = " Enable ODBC with CMake -DNOVACPP_ENABLE_ODBC=ON (built-in odbc32 on Windows or unixODBC on Linux).";
            }
            throw std::invalid_argument(
                "[NovaCPP Database] Unsupported database scheme in DATABASE_URL: '" + scheme + "://'." + hint
            );
        }
        throw std::runtime_error("[NovaCPP Database] No default SQL driver registered.");
    }
};

} // namespace np
