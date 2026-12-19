#pragma once

#include "../sql.hpp"

#ifdef NOVACPP_HAS_POSTGRES
#include <libpq-fe.h>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace np {

class PostgresConnection : public ISqlConnection {
private:
    PGconn* m_conn = nullptr;
    std::string m_uri;
    mutable std::mutex m_mutex;

    PGresult* execInternal(const std::string& sql, const std::vector<SqlValue>& params) {
        std::string pgSql = translatePlaceholders(sql, SqlDialect::PostgreSQL);
        if (params.empty()) {
            return PQexec(m_conn, pgSql.c_str());
        }

        std::vector<std::string> storage;
        storage.reserve(params.size());
        std::vector<const char*> values(params.size(), nullptr);
        std::vector<int> lengths(params.size(), 0);
        std::vector<int> formats(params.size(), 0);

        for (size_t i = 0; i < params.size(); ++i) {
            if (std::holds_alternative<std::nullptr_t>(params[i])) {
                storage.emplace_back();
                values[i] = nullptr;
            } else if (std::holds_alternative<SqlBlob>(params[i])) {
                const auto& b = std::get<SqlBlob>(params[i]);
                storage.push_back(b.data);
                values[i] = storage.back().data();
                lengths[i] = static_cast<int>(storage.back().size());
                formats[i] = 1; // binary bytea
            } else {
                storage.push_back(detail::sqlValueToString(params[i]));
                values[i] = storage.back().c_str();
                lengths[i] = static_cast<int>(storage.back().size());
                formats[i] = 0; // text
            }
        }

        return PQexecParams(
            m_conn,
            pgSql.c_str(),
            static_cast<int>(params.size()),
            nullptr,
            values.data(),
            lengths.data(),
            formats.data(),
            0
        );
    }

public:
    explicit PostgresConnection(const std::string& uri) : m_uri(uri) {
        m_conn = PQconnectdb(uri.c_str());
        if (!m_conn || PQstatus(m_conn) != CONNECTION_OK) {
            std::string err = m_conn ? PQerrorMessage(m_conn) : "Allocation failed";
            if (m_conn) PQfinish(m_conn);
            m_conn = nullptr;
            throw std::runtime_error("[NovaCPP PostgreSQL Connect Error] " + err);
        }
    }

    ~PostgresConnection() override {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_conn) {
            PQfinish(m_conn);
            m_conn = nullptr;
        }
    }

    SqlDialect dialect() const override { return SqlDialect::PostgreSQL; }
    const std::string& connectionInfo() const override { return m_uri; }

    bool isAlive() const override {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_conn != nullptr && PQstatus(m_conn) == CONNECTION_OK;
    }

    void executeParams(const std::string& sql, const std::vector<SqlValue>& params) override {
        std::lock_guard<std::mutex> lock(m_mutex);
        PGresult* res = execInternal(sql, params);
        if (!res) throw std::runtime_error("[NovaCPP PostgreSQL] Null result.");
        ExecStatusType status = PQresultStatus(res);
        if (status != PGRES_COMMAND_OK && status != PGRES_TUPLES_OK) {
            std::string err = PQerrorMessage(m_conn);
            PQclear(res);
            throw std::runtime_error("[NovaCPP PostgreSQL Exec Error] " + err);
        }
        PQclear(res);
    }

    void queryParams(
        const std::string& sql,
        const std::vector<SqlValue>& params,
        std::function<void(const SqlRow&)> rowCallback
    ) override {
        std::lock_guard<std::mutex> lock(m_mutex);
        PGresult* res = execInternal(sql, params);
        if (!res) throw std::runtime_error("[NovaCPP PostgreSQL] Null result.");
        if (PQresultStatus(res) != PGRES_TUPLES_OK) {
            std::string err = PQerrorMessage(m_conn);
            PQclear(res);
            throw std::runtime_error("[NovaCPP PostgreSQL Query Error] " + err);
        }
        int nRows = PQntuples(res);
        int nCols = PQnfields(res);
        for (int r = 0; r < nRows; ++r) {
            SqlRow row;
            for (int c = 0; c < nCols; ++c) {
                const char* colName = PQfname(res, c);
                if (PQgetisnull(res, r, c)) {
                    row[colName ? colName : ""] = "";
                } else {
                    row[colName ? colName : ""] = std::string(PQgetvalue(res, r, c), PQgetlength(res, r, c));
                }
            }
            rowCallback(row);
        }
        PQclear(res);
    }
};

namespace detail {
    struct PostgresDriverRegistrar {
        PostgresDriverRegistrar() {
            auto factory = [](const std::string& uri) -> std::unique_ptr<ISqlConnection> {
                return std::make_unique<PostgresConnection>(uri);
            };
            SqlDriverRegistry::instance().registerScheme("postgres", factory);
            SqlDriverRegistry::instance().registerScheme("postgresql", factory);
        }
    };
    inline PostgresDriverRegistrar g_postgresDriverRegistrar;
} // namespace detail

} // namespace np
#endif // NOVACPP_HAS_POSTGRES
