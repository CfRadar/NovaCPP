#include "novacpp/platform.hpp"
#include "Database.hpp"
#include <iostream>
#include <cstdlib>
#include <cctype>
#include <stdexcept>

std::unique_ptr<np::ConnectionPool<np::ISqlConnection>> Database::s_pool = nullptr;
std::unique_ptr<np::ISqlConnection> Database::s_primaryInstance = nullptr;
std::string Database::s_activeUri = "";
size_t Database::s_poolSize = 10;
std::mutex Database::s_dbMutex;

static std::string resolveDatabaseUri(const std::string& rawUri) {
    if (!rawUri.empty()) {
        return rawUri;
    }
    return np::getEnvOr("DATABASE_URL", "./data/nova.db");
}

void Database::connect(const std::string& connectionString, size_t poolSize) {
    std::lock_guard<std::mutex> lock(s_dbMutex);

    std::string targetUri = resolveDatabaseUri(connectionString);
    s_activeUri = targetUri;
    s_poolSize = (poolSize > 0) ? poolSize : 10;

    auto& registry = np::SqlDriverRegistry::instance();
    s_primaryInstance = registry.open(targetUri);
    s_pool = std::make_unique<np::ConnectionPool<np::ISqlConnection>>(
        targetUri,
        s_poolSize,
        [](const std::string& uri) {
            return np::SqlDriverRegistry::instance().open(uri);
        }
    );

    std::cout << "[BACKEND] Database Connection Pool (" << np::sqlDialectName(s_primaryInstance->dialect())
              << ") initialized with " << s_poolSize << " connections at: "
              << s_primaryInstance->connectionInfo() << "\n";
}

bool Database::isConnected() {
    std::lock_guard<std::mutex> lock(s_dbMutex);
    return s_pool != nullptr;
}

void Database::close() {
    std::lock_guard<std::mutex> lock(s_dbMutex);
    s_pool = nullptr;
    s_primaryInstance = nullptr;
}

np::ConnectionPool<np::ISqlConnection>& Database::getPool() {
    std::lock_guard<std::mutex> lock(s_dbMutex);
    if (!s_pool) {
        std::string targetUri = resolveDatabaseUri(s_activeUri);
        s_activeUri = targetUri;
        s_poolSize = (s_poolSize > 0) ? s_poolSize : 10;
        s_primaryInstance = np::SqlDriverRegistry::instance().open(targetUri);
        s_pool = std::make_unique<np::ConnectionPool<np::ISqlConnection>>(
            targetUri,
            s_poolSize,
            [](const std::string& uri) {
                return np::SqlDriverRegistry::instance().open(uri);
            }
        );
    }
    return *s_pool;
}

np::ConnectionPool<np::ISqlConnection>::Guard Database::acquire(std::chrono::milliseconds timeout) {
    return getPool().acquire(timeout);
}

size_t Database::getAvailableConnections() {
    return getPool().availableCount();
}

size_t Database::getPoolCapacity() {
    return getPool().capacity();
}

np::SqlDialect Database::dialect() {
    return getConnection().dialect();
}

np::ISqlConnection& Database::getConnection() {
    std::lock_guard<std::mutex> lock(s_dbMutex);
    if (!s_primaryInstance) {
        std::string targetUri = resolveDatabaseUri(s_activeUri);
        s_activeUri = targetUri;
        s_primaryInstance = np::SqlDriverRegistry::instance().open(targetUri);
    }
    return *s_primaryInstance;
}

np::SQLiteConnection& Database::getInstance() {
    auto& conn = getConnection();
    auto* sqliteConn = dynamic_cast<np::SQLiteConnection*>(&conn);
    if (!sqliteConn) {
        throw std::runtime_error(
            "[NovaCPP Database] Database::getInstance() returns np::SQLiteConnection&, "
            "but the active driver is " + np::sqlDialectName(conn.dialect()) +
            ". Use Database::getConnection() for portable multi-SQL access."
        );
    }
    return *sqliteConn;
}

void Database::execute(const std::string& sql) {
    auto conn = acquire();
    conn->execute(sql);
}

void Database::executeQuery(const std::string& query) {
    std::string trimmed = query;
    while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.front()))) {
        trimmed.erase(0, 1);
    }

    std::string upper = trimmed.substr(0, 6);
    for (auto& c : upper) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }

    auto conn = acquire();
    if (upper == "SELECT") {
        auto rows = conn->queryAll(query);
        std::cout << "[BACKEND] Query returned " << rows.size() << " rows.\n";
    } else {
        conn->execute(query);
        std::cout << "[BACKEND] Executed SQL statement successfully.\n";
    }
}

std::vector<std::map<std::string, std::string>> Database::query(const std::string& sql) {
    auto conn = acquire();
    return conn->queryAll(sql);
}

std::string Database::queryScalar(const std::string& sql, const std::string& fallback) {
    auto conn = acquire();
    return conn->queryScalar(sql, fallback);
}
