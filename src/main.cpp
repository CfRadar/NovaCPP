/* ============================================================================
   NOVACPP SERVER ENTRYPOINT (Thin Composition Root)
   ============================================================================ */

#include "novacpp/html.hpp"
#include "novacpp/env.hpp"
#include "novacpp/redis_state.hpp"
#include "backend/Database.hpp"
#include "backend/Auth.hpp"
#include "routes/AppRoutes.hpp"
#include <atomic>
#include <chrono>
#include <csignal>
#include <iostream>
#include <thread>

static volatile std::sig_atomic_t g_shutdownRequested = 0;

void signalHandler(int /*signum*/) {
    g_shutdownRequested = 1;
}

int main() {
    np::loadEnv(".env");

    std::signal(SIGINT, signalHandler);
#if defined(SIGTERM)
    std::signal(SIGTERM, signalHandler);
#endif

    np::NovaBuilder app;
    std::atomic<bool> appDone{false};
    std::thread signalWatcher([&app, &appDone]() {
        while (!appDone.load()) {
            if (g_shutdownRequested) {
                std::cout << "\n[NovaCPP] Caught termination signal. Draining..." << std::endl;
                app.stop();
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    });

    std::string redisUrl = np::getEnvOr("REDIS_URL", "");
    if (!redisUrl.empty()) {
        np::useStateStore(np::RedisStateStore::fromUri(redisUrl));
    }

    Database::connect();
    Auth::initializeSessions();

    // Register modular routes from src/routes/
    registerAppRoutes(app);

    int port = std::stoi(np::getEnvOr("PORT", "8080"));
    app.listen(port);

    appDone.store(true);
    if (signalWatcher.joinable()) signalWatcher.join();
    return 0;
}
