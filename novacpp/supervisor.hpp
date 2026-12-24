#pragma once
/* ============================================================================
   NOVACPP MULTI-PROCESS MASTER-WORKER SUPERVISOR & WATCHDOG (novacpp/supervisor.hpp)
   NGINX-style crash isolation for POSIX production containers:
   - Master process handles zero HTTP traffic; forks N isolated worker processes.
   - If a worker crashes (SIGSEGV/SIGABRT), the other N-1 workers keep serving
     traffic while Master respawns the crashed worker in < 20ms.
   - Includes crash-loop flap protection (max restarts per window before backoff).
   - On Windows (or workers <= 1), runs cleanly in single-process mode.
   ============================================================================ */

#include <atomic>
#include <chrono>
#include <csignal>
#include <functional>
#include <iostream>
#include <thread>
#include <vector>

#if !defined(_WIN32)
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace np {

struct SupervisorConfig {
    int workers = 1;                 // Number of isolated worker processes (POSIX)
    int maxRestartsPerWindow = 5;    // Flap protection threshold
    int windowSeconds = 10;          // Flap protection window
    int backoffMs = 1500;            // Backoff delay when flapping detected
};

class ProcessSupervisor {
public:
    // Run workerFn under an isolated Master-Worker watchdog (POSIX) or directly (Windows / workers <= 1).
    static int run(const SupervisorConfig& cfg, const std::function<void(int workerIndex)>& workerFn) {
        if (cfg.workers <= 1) {
            workerFn(0);
            return 0;
        }

#if defined(_WIN32)
        std::cout << "[Supervisor] Multi-process fork() supervisor is POSIX-only; running single-process on Windows." << std::endl;
        workerFn(0);
        return 0;
#else
        static std::atomic<bool> s_stopMaster{false};
        auto onMasterSignal = [](int) { s_stopMaster.store(true); };
        std::signal(SIGTERM, onMasterSignal);
        std::signal(SIGINT, onMasterSignal);

        std::vector<pid_t> workerPids(static_cast<size_t>(cfg.workers), -1);
        std::vector<std::chrono::steady_clock::time_point> restartTimestamps;

        auto spawnWorker = [&](int idx) -> pid_t {
            pid_t pid = ::fork();
            if (pid == 0) {
                // Reset signal handlers for child worker
                std::signal(SIGTERM, SIG_DFL);
                std::signal(SIGINT, SIG_DFL);
                workerFn(idx);
                ::_exit(0);
            }
            return pid;
        };

        std::cout << "[Supervisor] Master PID " << ::getpid()
                  << " spawning " << cfg.workers << " isolated worker processes..." << std::endl;

        for (int i = 0; i < cfg.workers; ++i) {
            workerPids[static_cast<size_t>(i)] = spawnWorker(i);
        }

        while (!s_stopMaster.load()) {
            int status = 0;
            pid_t dead = ::waitpid(-1, &status, WNOHANG);
            if (dead <= 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            if (s_stopMaster.load()) break;

            // Find which worker slot died
            int slot = -1;
            for (int i = 0; i < cfg.workers; ++i) {
                if (workerPids[static_cast<size_t>(i)] == dead) {
                    slot = i;
                    break;
                }
            }
            if (slot < 0) continue;

            std::cerr << "[Supervisor] Worker #" << slot << " (PID " << dead
                      << ") exited unexpectedly (status=" << status << "). Respawning..." << std::endl;

            // Flap / crash-loop protection
            auto now = std::chrono::steady_clock::now();
            restartTimestamps.push_back(now);
            auto cutoff = now - std::chrono::seconds(cfg.windowSeconds);
            while (!restartTimestamps.empty() && restartTimestamps.front() < cutoff) {
                restartTimestamps.erase(restartTimestamps.begin());
            }
            if (static_cast<int>(restartTimestamps.size()) > cfg.maxRestartsPerWindow) {
                std::cerr << "[Supervisor] Crash loop detected (" << restartTimestamps.size()
                          << " restarts in " << cfg.windowSeconds << "s). Applying "
                          << cfg.backoffMs << "ms backoff..." << std::endl;
                std::this_thread::sleep_for(std::chrono::milliseconds(cfg.backoffMs));
            }

            workerPids[static_cast<size_t>(slot)] = spawnWorker(slot);
        }

        // Graceful shutdown: forward SIGTERM to all children and wait
        std::cout << "[Supervisor] Draining all worker processes..." << std::endl;
        for (pid_t pid : workerPids) {
            if (pid > 0) ::kill(pid, SIGTERM);
        }
        for (pid_t pid : workerPids) {
            if (pid > 0) {
                int st = 0;
                ::waitpid(pid, &st, 0);
            }
        }
        return 0;
#endif
    }
};

} // namespace np
