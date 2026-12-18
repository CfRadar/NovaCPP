/* ============================================================================
   NOVACPP BACKEND SERVER ENTRYPOINT
   Main orchestration file: environment loader, database pool, and routing.

   ============================================================================
   MINIMAL MAIN BOILERPLATE (To start fresh, you can use this minimal template):
   ============================================================================
   #include "../novacpp/html.hpp"
   #include "../novacpp/env.hpp"
   #include "../novacpp/state.hpp"
   #include "../novacpp/worker_pool.hpp"
   #include "../novacpp/redis_state.hpp"
   #include "backend/Database.hpp"
   #include "backend/Auth.hpp"

   void renderHomePage(np::RenderContext& np);

   int main() {
       np::loadEnv(".env");
       Database::connect();
       np::NovaBuilder np;
       np.route("/", renderHomePage);
       np.listen(8080);
       return 0;
   }
   ============================================================================ */

#include "../novacpp/html.hpp"
#include "../novacpp/env.hpp"
#include "../novacpp/state.hpp"
#include "../novacpp/worker_pool.hpp"
#include "../novacpp/redis_state.hpp"
#include "backend/Database.hpp"
#include "backend/Auth.hpp"
#include <csignal>
#include <cstdlib>

// Async-signal-safe shutdown flag
static volatile std::sig_atomic_t g_shutdownRequested = 0;

void signalHandler(int /*signum*/) {
    g_shutdownRequested = 1;
}

// Forward declare the page functions from frontend/App.cpp
void renderHomePage(np::RenderContext& np);
void renderAboutPage(np::RenderContext& np);

int main() {
    // 0. Load .env configuration file if present
    np::loadEnv(".env");

    // Intercept SIGINT and SIGTERM for graceful shutdown
    std::signal(SIGINT, signalHandler);
#if defined(SIGTERM)
    std::signal(SIGTERM, signalHandler);
#endif

    np::NovaBuilder np;
    // Background signal watcher calls stop() safely outside signal context
    std::atomic<bool> appDone{false};
    std::thread signalWatcher([&np, &appDone]() {
        while (!appDone.load()) {
            if (g_shutdownRequested) {
                std::cout << "\n[NovaCPP] Caught termination signal. Initiating graceful drain..." << std::endl;
                np.stop();
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    });

    // Optional: Initialize distributed Redis session store if REDIS_URL is provided
    std::string redisUrl = np::getEnvOr("REDIS_URL", "");
    if (!redisUrl.empty()) {
        std::cout << "[NovaCPP] Initializing distributed Redis state adapter from REDIS_URL" << std::endl;
        np::useStateStore(np::RedisStateStore::fromUri(redisUrl));
    }
    
    // 1. Initialize SQLite Database Engine (reads DATABASE_URL or defaults to ./data/nova.db with WAL mode)
    Database::connect();
    Database::execute(
        "CREATE TABLE IF NOT EXISTS users ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  name TEXT NOT NULL,"
        "  email TEXT NOT NULL UNIQUE,"
        "  role TEXT DEFAULT 'developer'"
        ");"
    );

    // Seed initial demonstration records if table is fresh
    if (Database::query("SELECT id FROM users LIMIT 1").empty()) {
        Database::execute("INSERT INTO users (name, email, role) VALUES ('Ada Lovelace', 'ada@novacpp.dev', 'architect');");
        Database::execute("INSERT INTO users (name, email, role) VALUES ('Alan Turing', 'alan@novacpp.dev', 'core-dev');");
        Database::execute("INSERT INTO users (name, email, role) VALUES ('Margaret Hamilton', 'margaret@novacpp.dev', 'lead');");
    }

    Auth::initializeSessions();
    
    // 2. Register SPA UI Routes
    np.route("/", renderHomePage);
    np.route("/about", renderAboutPage);
    np.route("/users/:id", [](np::RenderContext& app, const std::map<std::string, std::string>& params) {
        std::string id = params.count("id") ? np::escapeHtml(params.at("id")) : "unknown";
        app << "<div class='bento-grid'>"
            << "  <div class='bento-card col-12'>"
            << "    <h2>User Profile: " + id + "</h2>"
            << "    <p>Dynamic route parameter successfully bound from URL.</p>"
            << "    <a href='/' class='btn-primary' nova-link>&larr; Back to Home</a>"
            << "  </div>"
            << "</div>";
    });
    np.route("/orgs/{org}/repos/{repo}", [](np::RenderContext& app, const std::map<std::string, std::string>& params) {
        std::string org = params.count("org") ? np::escapeHtml(params.at("org")) : "none";
        std::string repo = params.count("repo") ? np::escapeHtml(params.at("repo")) : "none";
        app << "<div class='bento-grid'>"
            << "  <div class='bento-card col-12'>"
            << "    <h2>Repository: " + org + "/" + repo + "</h2>"
            << "    <p>Multi-parameter route successfully bound from URL.</p>"
            << "    <a href='/' class='btn-primary' nova-link>&larr; Back to Home</a>"
            << "  </div>"
            << "</div>";
    });

    // 2b. Native REST API & JSON Endpoints
    np.json("/api/status", [](const httplib::Request&) -> np::JsonResponse {
        return np::JsonResponse::ok(R"({"status":"online","version":"3.0.2","framework":"NovaCPP"})");
    });

    np.json("/api/users", [](const httplib::Request&) -> np::JsonResponse {
        auto rows = Database::query("SELECT id, name, email, role FROM users;");
        std::string json = "{\"users\":[";
        for (size_t i = 0; i < rows.size(); ++i) {
            if (i > 0) json += ",";
            json += "{\"id\":" + rows[i]["id"]
                  + ",\"name\":\"" + np::escapeJsonString(rows[i]["name"])
                  + "\",\"email\":\"" + np::escapeJsonString(rows[i]["email"])
                  + "\",\"role\":\"" + np::escapeJsonString(rows[i]["role"]) + "\"}";
        }
        json += "]}";
        return np::JsonResponse::ok(json);
    });

    np.get("/api/ping", [](const httplib::Request&, httplib::Response& res) {
        res.set_content("pong", "text/plain");
    });

    // Asynchronous background task trigger demonstration
    np.onClick("async_job", [&np]() {
        np.enqueueTask([]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
        });
    });

    // 3. Start the Live Server on the Cloud-provided PORT (or default to 8080)
    int port = std::stoi(np::getEnvOr("PORT", "8080"));
    
    np.listen(port);
    appDone.store(true);
    if (signalWatcher.joinable()) signalWatcher.join();
    return 0;
}
