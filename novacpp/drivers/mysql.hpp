#pragma once

#include "../sql.hpp"

#ifdef NOVACPP_HAS_MYSQL
#include <mysql.h>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace np {

class MySQLConnection : public ISqlConnection {
private:
    MYSQL* m_conn = nullptr;
    std::string m_uri;
    mutable std::mutex m_mutex;

    struct ParsedMySqlUri {
        std::string host = "127.0.0.1";
        unsigned int port = 3306;
        std::string user;
        std::string pass;
        std::string db;
    };

    static ParsedMySqlUri parseUri(const std::string& uri) {
        ParsedMySqlUri out;
        std::string rest = uri;
        size_t pos = rest.find("://");
        if (pos != std::string::npos) rest = rest.substr(pos + 3);
        size_t at = rest.find('@');
        if (at != std::string::npos) {
            std::string creds = rest.substr(0, at);
            rest = rest.substr(at + 1);
            size_t colon = creds.find(':');
            if (colon != std::string::npos) {
                out.user = creds.substr(0, colon);
                out.pass = creds.substr(colon + 1);
            } else {
                out.user = creds;
            }
        }
        size_t slash = rest.find('/');
        std::string hostPort = (slash != std::string::npos) ? rest.substr(0, slash) : rest;
        if (slash != std::string::npos) {
            out.db = rest.substr(slash + 1);
            size_t q = out.db.find('?');
            if (q != std::string::npos) out.db = out.db.substr(0, q);
        }
        size_t colon = hostPort.find(':');
        if (colon != std::string::npos) {
            out.host = hostPort.substr(0, colon);
            out.port = static_cast<unsigned int>(std::stoul(hostPort.substr(colon + 1)));
        } else if (!hostPort.empty()) {
            out.host = hostPort;
        }
        return out;
    }

public:
    explicit MySQLConnection(const std::string& uri) : m_uri(uri) {
        m_conn = mysql_init(nullptr);
        if (!m_conn) throw std::runtime_error("[NovaCPP MySQL] mysql_init failed.");
        auto p = parseUri(uri);
        if (!mysql_real_connect(m_conn, p.host.c_str(), p.user.c_str(), p.pass.c_str(), p.db.c_str(), p.port, nullptr, 0)) {
            std::string err = mysql_error(m_conn);
            mysql_close(m_conn);
            m_conn = nullptr;
            throw std::runtime_error("[NovaCPP MySQL Connect Error] " + err);
        }
    }

    ~MySQLConnection() override {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_conn) {
            mysql_close(m_conn);
            m_conn = nullptr;
        }
    }

    SqlDialect dialect() const override { return SqlDialect::MySQL; }
    const std::string& connectionInfo() const override { return m_uri; }

    bool isAlive() const override {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_conn != nullptr && mysql_ping(m_conn) == 0;
    }

    void executeParams(const std::string& sql, const std::vector<SqlValue>& params) override {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (params.empty()) {
            if (mysql_real_query(m_conn, sql.c_str(), static_cast<unsigned long>(sql.size())) != 0) {
                throw std::runtime_error("[NovaCPP MySQL Exec Error] " + std::string(mysql_error(m_conn)));
            }
            MYSQL_RES* res = mysql_store_result(m_conn);
            if (res) mysql_free_result(res);
            return;
        }

        MYSQL_STMT* stmt = mysql_stmt_init(m_conn);
        if (!stmt) throw std::runtime_error("[NovaCPP MySQL] mysql_stmt_init failed.");
        try {
            if (mysql_stmt_prepare(stmt, sql.c_str(), static_cast<unsigned long>(sql.size())) != 0) {
                throw std::runtime_error("[NovaCPP MySQL Prepare Error] " + std::string(mysql_stmt_error(stmt)));
            }
            std::vector<MYSQL_BIND> binds(params.size());
            std::vector<std::string> storage(params.size());
            std::vector<unsigned long> lengths(params.size(), 0);
            std::vector<bool> isNull(params.size(), false);
            std::memset(binds.data(), 0, sizeof(MYSQL_BIND) * binds.size());

            for (size_t i = 0; i < params.size(); ++i) {
                if (std::holds_alternative<std::nullptr_t>(params[i])) {
                    binds[i].buffer_type = MYSQL_TYPE_NULL;
                    isNull[i] = true;
                } else if (std::holds_alternative<SqlBlob>(params[i])) {
                    storage[i] = std::get<SqlBlob>(params[i]).data;
                    lengths[i] = static_cast<unsigned long>(storage[i].size());
                    binds[i].buffer_type = MYSQL_TYPE_BLOB;
                    binds[i].buffer = const_cast<char*>(storage[i].data());
                    binds[i].buffer_length = lengths[i];
                    binds[i].length = &lengths[i];
                } else {
                    storage[i] = detail::sqlValueToString(params[i]);
                    lengths[i] = static_cast<unsigned long>(storage[i].size());
                    binds[i].buffer_type = MYSQL_TYPE_STRING;
                    binds[i].buffer = const_cast<char*>(storage[i].data());
                    binds[i].buffer_length = lengths[i];
                    binds[i].length = &lengths[i];
                }
            }
            if (mysql_stmt_bind_param(stmt, binds.data()) != 0 || mysql_stmt_execute(stmt) != 0) {
                throw std::runtime_error("[NovaCPP MySQL Exec Error] " + std::string(mysql_stmt_error(stmt)));
            }
            mysql_stmt_close(stmt);
        } catch (...) {
            mysql_stmt_close(stmt);
            throw;
        }
    }

    void queryParams(
        const std::string& sql,
        const std::vector<SqlValue>& params,
        std::function<void(const SqlRow&)> rowCallback
    ) override {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::string finalSql = sql;
        if (!params.empty()) {
            // Escape and substitute '?' safely using mysql_real_escape_string
            std::string built;
            built.reserve(sql.size() + params.size() * 16);
            size_t pIdx = 0;
            for (size_t i = 0; i < sql.size(); ++i) {
                if (sql[i] == '?' && pIdx < params.size()) {
                    if (std::holds_alternative<std::nullptr_t>(params[pIdx])) {
                        built += "NULL";
                    } else {
                        std::string raw = detail::sqlValueToString(params[pIdx]);
                        std::string esc(raw.size() * 2 + 1, '\0');
                        unsigned long len = mysql_real_escape_string(m_conn, &esc[0], raw.data(), static_cast<unsigned long>(raw.size()));
                        esc.resize(len);
                        built += '\'';
                        built += esc;
                        built += '\'';
                    }
                    ++pIdx;
                } else {
                    built += sql[i];
                }
            }
            finalSql = std::move(built);
        }

        if (mysql_real_query(m_conn, finalSql.c_str(), static_cast<unsigned long>(finalSql.size())) != 0) {
            throw std::runtime_error("[NovaCPP MySQL Query Error] " + std::string(mysql_error(m_conn)));
        }
        MYSQL_RES* res = mysql_store_result(m_conn);
        if (!res) return;
        unsigned int numFields = mysql_num_fields(res);
        MYSQL_FIELD* fields = mysql_fetch_fields(res);
        MYSQL_ROW mrow;
        while ((mrow = mysql_fetch_row(res)) != nullptr) {
            unsigned long* lens = mysql_fetch_lengths(res);
            SqlRow row;
            for (unsigned int i = 0; i < numFields; ++i) {
                std::string col = (fields && fields[i].name) ? fields[i].name : "";
                row[col] = (mrow[i] && lens) ? std::string(mrow[i], lens[i]) : "";
            }
            rowCallback(row);
        }
        mysql_free_result(res);
    }
};

namespace detail {
    struct MySQLDriverRegistrar {
        MySQLDriverRegistrar() {
            auto factory = [](const std::string& uri) -> std::unique_ptr<ISqlConnection> {
                return std::make_unique<MySQLConnection>(uri);
            };
            SqlDriverRegistry::instance().registerScheme("mysql", factory);
            SqlDriverRegistry::instance().registerScheme("mariadb", factory);
        }
    };
    inline MySQLDriverRegistrar g_mysqlDriverRegistrar;
} // namespace detail

} // namespace np
#endif // NOVACPP_HAS_MYSQL
