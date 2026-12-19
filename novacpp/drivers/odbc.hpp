#pragma once

#include "../sql.hpp"

#ifdef NOVACPP_HAS_ODBC
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include <sql.h>
#include <sqlext.h>
#include <cstring>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace np {

class OdbcConnection : public ISqlConnection {
private:
    SQLHENV m_env = SQL_NULL_HENV;
    SQLHDBC m_dbc = SQL_NULL_HDBC;
    std::string m_connStr;
    mutable std::mutex m_mutex;
    bool m_connected = false;

    static std::string getDiagError(SQLSMALLINT handleType, SQLHANDLE handle) {
        SQLCHAR state[6] = {0};
        SQLCHAR msg[512] = {0};
        SQLINTEGER nativeErr = 0;
        SQLSMALLINT msgLen = 0;
        if (SQL_SUCCEEDED(SQLGetDiagRecA(handleType, handle, 1, state, &nativeErr, msg, sizeof(msg), &msgLen))) {
            return std::string(reinterpret_cast<char*>(state)) + ": " + std::string(reinterpret_cast<char*>(msg));
        }
        return "Unknown ODBC error";
    }

    static std::string stripScheme(const std::string& uri) {
        if (uri.rfind("odbc://", 0) == 0) return uri.substr(7);
        if (uri.rfind("mssql://", 0) == 0) return uri.substr(8);
        return uri;
    }

    struct BoundStorage {
        std::vector<std::string> strings;
        std::vector<SQLLEN> indicators;
    };

    void bindParams(SQLHSTMT stmt, const std::vector<SqlValue>& params, BoundStorage& store) {
        store.strings.reserve(params.size());
        store.indicators.resize(params.size(), 0);
        for (size_t i = 0; i < params.size(); ++i) {
            SQLUSMALLINT col = static_cast<SQLUSMALLINT>(i + 1);
            if (std::holds_alternative<std::nullptr_t>(params[i])) {
                store.strings.emplace_back();
                store.indicators[i] = SQL_NULL_DATA;
                SQLBindParameter(stmt, col, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 1, 0, nullptr, 0, &store.indicators[i]);
            } else if (std::holds_alternative<SqlBlob>(params[i])) {
                const auto& b = std::get<SqlBlob>(params[i]);
                store.strings.push_back(b.data);
                store.indicators[i] = static_cast<SQLLEN>(store.strings.back().size());
                SQLBindParameter(stmt, col, SQL_PARAM_INPUT, SQL_C_BINARY, SQL_LONGVARBINARY,
                                 store.strings.back().size(), 0,
                                 const_cast<char*>(store.strings.back().data()),
                                 static_cast<SQLLEN>(store.strings.back().size()), &store.indicators[i]);
            } else {
                store.strings.push_back(detail::sqlValueToString(params[i]));
                store.indicators[i] = static_cast<SQLLEN>(store.strings.back().size());
                SQLBindParameter(stmt, col, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR,
                                 store.strings.back().size() > 0 ? store.strings.back().size() : 1, 0,
                                 const_cast<char*>(store.strings.back().data()),
                                 static_cast<SQLLEN>(store.strings.back().size()), &store.indicators[i]);
            }
        }
    }

public:
    explicit OdbcConnection(const std::string& uri) : m_connStr(stripScheme(uri)) {
        if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &m_env))) {
            throw std::runtime_error("[NovaCPP ODBC] Failed to allocate environment handle.");
        }
        SQLSetEnvAttr(m_env, SQL_ATTR_ODBC_VERSION, reinterpret_cast<SQLPOINTER>(SQL_OV_ODBC3), 0);
        if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_DBC, m_env, &m_dbc))) {
            SQLFreeHandle(SQL_HANDLE_ENV, m_env);
            throw std::runtime_error("[NovaCPP ODBC] Failed to allocate connection handle.");
        }
        SQLCHAR outConn[1024] = {0};
        SQLSMALLINT outLen = 0;
        SQLRETURN rc = SQLDriverConnectA(
            m_dbc, nullptr,
            reinterpret_cast<SQLCHAR*>(const_cast<char*>(m_connStr.c_str())), SQL_NTS,
            outConn, sizeof(outConn), &outLen, SQL_DRIVER_NOPROMPT
        );
        if (!SQL_SUCCEEDED(rc)) {
            std::string err = getDiagError(SQL_HANDLE_DBC, m_dbc);
            SQLFreeHandle(SQL_HANDLE_DBC, m_dbc);
            SQLFreeHandle(SQL_HANDLE_ENV, m_env);
            m_dbc = SQL_NULL_HDBC;
            m_env = SQL_NULL_HENV;
            throw std::runtime_error("[NovaCPP ODBC Connect Error] " + err);
        }
        m_connected = true;
    }

    ~OdbcConnection() override {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_dbc != SQL_NULL_HDBC) {
            if (m_connected) SQLDisconnect(m_dbc);
            SQLFreeHandle(SQL_HANDLE_DBC, m_dbc);
        }
        if (m_env != SQL_NULL_HENV) {
            SQLFreeHandle(SQL_HANDLE_ENV, m_env);
        }
    }

    SqlDialect dialect() const override { return SqlDialect::ODBC; }
    const std::string& connectionInfo() const override { return m_connStr; }

    bool isAlive() const override {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_connected || m_dbc == SQL_NULL_HDBC) return false;
        SQLUINTEGER dead = SQL_CD_FALSE;
        if (SQL_SUCCEEDED(SQLGetConnectAttrA(m_dbc, SQL_ATTR_CONNECTION_DEAD, &dead, 0, nullptr))) {
            return dead == SQL_CD_FALSE;
        }
        return true;
    }

    void executeParams(const std::string& sql, const std::vector<SqlValue>& params) override {
        std::lock_guard<std::mutex> lock(m_mutex);
        SQLHSTMT stmt = SQL_NULL_HSTMT;
        if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_STMT, m_dbc, &stmt))) {
            throw std::runtime_error("[NovaCPP ODBC] Failed to allocate statement handle.");
        }
        try {
            BoundStorage store;
            if (!params.empty()) {
                if (!SQL_SUCCEEDED(SQLPrepareA(stmt, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql.c_str())), SQL_NTS))) {
                    throw std::runtime_error("[NovaCPP ODBC Prepare Error] " + getDiagError(SQL_HANDLE_STMT, stmt));
                }
                bindParams(stmt, params, store);
                SQLRETURN rc = SQLExecute(stmt);
                if (!SQL_SUCCEEDED(rc) && rc != SQL_NO_DATA) {
                    throw std::runtime_error("[NovaCPP ODBC Exec Error] " + getDiagError(SQL_HANDLE_STMT, stmt));
                }
            } else {
                SQLRETURN rc = SQLExecDirectA(stmt, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql.c_str())), SQL_NTS);
                if (!SQL_SUCCEEDED(rc) && rc != SQL_NO_DATA) {
                    throw std::runtime_error("[NovaCPP ODBC Exec Error] " + getDiagError(SQL_HANDLE_STMT, stmt));
                }
            }
            SQLFreeHandle(SQL_HANDLE_STMT, stmt);
        } catch (...) {
            SQLFreeHandle(SQL_HANDLE_STMT, stmt);
            throw;
        }
    }

    void queryParams(
        const std::string& sql,
        const std::vector<SqlValue>& params,
        std::function<void(const SqlRow&)> rowCallback
    ) override {
        std::lock_guard<std::mutex> lock(m_mutex);
        SQLHSTMT stmt = SQL_NULL_HSTMT;
        if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_STMT, m_dbc, &stmt))) {
            throw std::runtime_error("[NovaCPP ODBC] Failed to allocate statement handle.");
        }
        try {
            BoundStorage store;
            SQLRETURN rc = SQL_SUCCESS;
            if (!params.empty()) {
                if (!SQL_SUCCEEDED(SQLPrepareA(stmt, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql.c_str())), SQL_NTS))) {
                    throw std::runtime_error("[NovaCPP ODBC Prepare Error] " + getDiagError(SQL_HANDLE_STMT, stmt));
                }
                bindParams(stmt, params, store);
                rc = SQLExecute(stmt);
            } else {
                rc = SQLExecDirectA(stmt, reinterpret_cast<SQLCHAR*>(const_cast<char*>(sql.c_str())), SQL_NTS);
            }
            if (!SQL_SUCCEEDED(rc) && rc != SQL_NO_DATA) {
                throw std::runtime_error("[NovaCPP ODBC Query Error] " + getDiagError(SQL_HANDLE_STMT, stmt));
            }

            SQLSMALLINT colCount = 0;
            SQLNumResultCols(stmt, &colCount);
            std::vector<std::string> colNames(colCount);
            for (SQLSMALLINT i = 0; i < colCount; ++i) {
                SQLCHAR nameBuf[256] = {0};
                SQLSMALLINT nameLen = 0;
                SQLDescribeColA(stmt, i + 1, nameBuf, sizeof(nameBuf), &nameLen, nullptr, nullptr, nullptr, nullptr);
                colNames[i] = std::string(reinterpret_cast<char*>(nameBuf), nameLen);
            }

            while (SQL_SUCCEEDED(SQLFetch(stmt))) {
                SqlRow row;
                for (SQLSMALLINT i = 0; i < colCount; ++i) {
                    std::string val;
                    char buf[4096];
                    SQLLEN ind = 0;
                    while (true) {
                        SQLRETURN grc = SQLGetData(stmt, i + 1, SQL_C_CHAR, buf, sizeof(buf), &ind);
                        if (grc == SQL_NO_DATA || ind == SQL_NULL_DATA) break;
                        if (!SQL_SUCCEEDED(grc)) break;
                        size_t chunkLen = (ind == SQL_NO_TOTAL || ind >= static_cast<SQLLEN>(sizeof(buf)))
                                              ? (sizeof(buf) - 1)
                                              : static_cast<size_t>(ind);
                        val.append(buf, chunkLen);
                        if (grc == SQL_SUCCESS) break;
                    }
                    row[colNames[i]] = val;
                }
                rowCallback(row);
            }
            SQLFreeHandle(SQL_HANDLE_STMT, stmt);
        } catch (...) {
            SQLFreeHandle(SQL_HANDLE_STMT, stmt);
            throw;
        }
    }

    void begin() override {
        std::lock_guard<std::mutex> lock(m_mutex);
        SQLSetConnectAttrA(m_dbc, SQL_ATTR_AUTOCOMMIT, reinterpret_cast<SQLPOINTER>(SQL_AUTOCOMMIT_OFF), 0);
    }

    void commit() override {
        std::lock_guard<std::mutex> lock(m_mutex);
        SQLEndTran(SQL_HANDLE_DBC, m_dbc, SQL_COMMIT);
        SQLSetConnectAttrA(m_dbc, SQL_ATTR_AUTOCOMMIT, reinterpret_cast<SQLPOINTER>(SQL_AUTOCOMMIT_ON), 0);
    }

    void rollback() override {
        std::lock_guard<std::mutex> lock(m_mutex);
        SQLEndTran(SQL_HANDLE_DBC, m_dbc, SQL_ROLLBACK);
        SQLSetConnectAttrA(m_dbc, SQL_ATTR_AUTOCOMMIT, reinterpret_cast<SQLPOINTER>(SQL_AUTOCOMMIT_ON), 0);
    }
};

namespace detail {
    struct OdbcDriverRegistrar {
        OdbcDriverRegistrar() {
            auto factory = [](const std::string& uri) -> std::unique_ptr<ISqlConnection> {
                return std::make_unique<OdbcConnection>(uri);
            };
            SqlDriverRegistry::instance().registerScheme("odbc", factory);
            SqlDriverRegistry::instance().registerScheme("mssql", factory);
        }
    };
    inline OdbcDriverRegistrar g_odbcDriverRegistrar;
} // namespace detail

} // namespace np
#endif // NOVACPP_HAS_ODBC
