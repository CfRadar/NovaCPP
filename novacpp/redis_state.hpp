#pragma once

#include <string>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <chrono>
#include <sstream>
#include <vector>
#include <iostream>
#include <ctime>
#include "state.hpp"

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
#else
  #include <sys/types.h>
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <netdb.h>
  #include <unistd.h>
#endif

namespace np {

// In-Memory Shared State Store (Useful for mock testing, fallback, and multi-pod emulation)
class InMemorySharedStateStore : public IStateStore {
private:
    struct Entry {
        std::string value;
        std::time_t expiryTime;
    };
    mutable std::mutex m_mtx;
    std::unordered_map<std::string, Entry> m_store;

    std::string makeKey(const std::string& sid, const std::string& key) const {
        return "nova:" + sid + ":" + key;
    }

public:
    bool get(const std::string& sessionId, const std::string& key, std::string& outVal) override {
        std::lock_guard<std::mutex> lock(m_mtx);
        std::string k = makeKey(sessionId, key);
        auto it = m_store.find(k);
        if (it != m_store.end()) {
            std::time_t now = std::time(nullptr);
            if (it->second.expiryTime <= 0 || it->second.expiryTime >= now) {
                outVal = it->second.value;
                return true;
            }
            m_store.erase(it);
        }
        return false;
    }

    bool set(const std::string& sessionId, const std::string& key, const std::string& val, int ttlSeconds) override {
        std::lock_guard<std::mutex> lock(m_mtx);
        std::string k = makeKey(sessionId, key);
        std::time_t expiry = (ttlSeconds > 0) ? (std::time(nullptr) + ttlSeconds) : 0;
        m_store[k] = { val, expiry };
        return true;
    }

    bool remove(const std::string& sessionId, const std::string& key) override {
        std::lock_guard<std::mutex> lock(m_mtx);
        std::string k = makeKey(sessionId, key);
        return m_store.erase(k) > 0;
    }

    bool clearSession(const std::string& sessionId) override {
        std::lock_guard<std::mutex> lock(m_mtx);
        std::string prefix = "nova:" + sessionId + ":";
        bool removed = false;
        for (auto it = m_store.begin(); it != m_store.end();) {
            if (it->first.rfind(prefix, 0) == 0) {
                it = m_store.erase(it);
                removed = true;
            } else {
                ++it;
            }
        }
        return removed;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(m_mtx);
        return m_store.size();
    }
};

// Concrete Redis State Store using standard RESP protocol over TCP with automated in-memory fallback
class RedisStateStore : public IStateStore {
private:
    std::string m_host;
    int m_port;
    std::string m_password;
    mutable std::mutex m_mtx;
    InMemorySharedStateStore m_fallback;
    bool m_connected = false;

#ifdef _WIN32
    using SocketHandle = SOCKET;
    static constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
    static void closeSocket(SocketHandle s) { if (s != INVALID_SOCKET) closesocket(s); }
#else
    using SocketHandle = int;
    static constexpr SocketHandle kInvalidSocket = -1;
    static void closeSocket(SocketHandle s) { if (s >= 0) close(s); }
#endif

    std::string makeKey(const std::string& sid, const std::string& key) const {
        return "nova:" + sid + ":" + key;
    }

    static std::string encodeRespCommand(const std::vector<std::string>& args) {
        std::ostringstream ss;
        ss << "*" << args.size() << "\r\n";
        for (const auto& arg : args) {
            ss << "$" << arg.size() << "\r\n" << arg << "\r\n";
        }
        return ss.str();
    }

    SocketHandle openSocket() const {
#ifdef _WIN32
        WSADATA wsaData;
        WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif
        struct addrinfo hints{}, *res = nullptr;
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        std::string portStr = std::to_string(m_port);
        if (getaddrinfo(m_host.c_str(), portStr.c_str(), &hints, &res) != 0 || !res) {
            return kInvalidSocket;
        }

        SocketHandle sock = kInvalidSocket;
        for (struct addrinfo* p = res; p != nullptr; p = p->ai_next) {
            sock = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
            if (sock == kInvalidSocket) continue;
#ifdef _WIN32
            DWORD timeoutMs = 1500;
            setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
            setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
#else
            struct timeval tv{ 1, 500000 };
            setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
            setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
            if (connect(sock, p->ai_addr, static_cast<int>(p->ai_addrlen)) == 0) {
                break;
            }
            closeSocket(sock);
            sock = kInvalidSocket;
        }
        freeaddrinfo(res);
        return sock;
    }

    static bool sendAll(SocketHandle sock, const std::string& data) {
        size_t sent = 0;
        while (sent < data.size()) {
            int n = send(sock, data.data() + sent, static_cast<int>(data.size() - sent), 0);
            if (n <= 0) return false;
            sent += static_cast<size_t>(n);
        }
        return true;
    }

    static bool readLine(SocketHandle sock, std::string& line) {
        line.clear();
        char ch = 0;
        while (true) {
            int n = recv(sock, &ch, 1, 0);
            if (n <= 0) return false;
            if (ch == '\r') {
                char lf = 0;
                if (recv(sock, &lf, 1, 0) <= 0) return false;
                return true;
            }
            line.push_back(ch);
        }
    }

    static bool readExact(SocketHandle sock, size_t len, std::string& out) {
        out.resize(len);
        size_t got = 0;
        while (got < len) {
            int n = recv(sock, &out[got], static_cast<int>(len - got), 0);
            if (n <= 0) return false;
            got += static_cast<size_t>(n);
        }
        char crlf[2];
        if (recv(sock, crlf, 2, 0) != 2) return false;
        return true;
    }

    bool executeResp(const std::vector<std::string>& args, std::string& outValue, bool& outIsNil, std::vector<std::string>* outArray = nullptr) const {
        outIsNil = false;
        SocketHandle sock = openSocket();
        if (sock == kInvalidSocket) return false;

        if (!m_password.empty()) {
            std::string authCmd = encodeRespCommand({"AUTH", m_password});
            if (!sendAll(sock, authCmd)) {
                closeSocket(sock);
                return false;
            }
            std::string authResp;
            if (!readLine(sock, authResp) || authResp.empty() || authResp[0] == '-') {
                closeSocket(sock);
                return false;
            }
        }

        std::string cmd = encodeRespCommand(args);
        if (!sendAll(sock, cmd)) {
            closeSocket(sock);
            return false;
        }

        std::string header;
        if (!readLine(sock, header) || header.empty()) {
            closeSocket(sock);
            return false;
        }

        char prefix = header[0];
        std::string body = header.substr(1);
        bool ok = false;

        if (prefix == '+' || prefix == ':') {
            outValue = body;
            ok = true;
        } else if (prefix == '$') {
            long long len = std::stoll(body);
            if (len < 0) {
                outIsNil = true;
                ok = true;
            } else {
                ok = readExact(sock, static_cast<size_t>(len), outValue);
            }
        } else if (prefix == '*') {
            long long count = std::stoll(body);
            if (count < 0) {
                outIsNil = true;
                ok = true;
            } else {
                ok = true;
                for (long long i = 0; i < count; ++i) {
                    std::string itemHdr;
                    if (!readLine(sock, itemHdr) || itemHdr.empty()) { ok = false; break; }
                    if (itemHdr[0] == '$') {
                        long long ilen = std::stoll(itemHdr.substr(1));
                        std::string itemVal;
                        if (ilen >= 0) {
                            if (!readExact(sock, static_cast<size_t>(ilen), itemVal)) { ok = false; break; }
                        }
                        if (outArray) outArray->push_back(std::move(itemVal));
                    }
                }
            }
        }

        closeSocket(sock);
        return ok;
    }

    // Attempt to test raw TCP connection to Redis
    bool testConnection() {
#ifdef _WIN32
        WSADATA wsaData;
        WSAStartup(MAKEWORD(2, 2), &wsaData);
        SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (sock == INVALID_SOCKET) return false;

        u_long mode = 1;
        ioctlsocket(sock, FIONBIO, &mode);

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<u_short>(m_port));
        inet_pton(AF_INET, m_host.c_str(), &addr.sin_addr);

        connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));

        fd_set writeSet;
        FD_ZERO(&writeSet);
        FD_SET(sock, &writeSet);
        timeval tv{ 0, 50000 }; // 50ms timeout
        int sel = select(0, nullptr, &writeSet, nullptr, &tv);

        closesocket(sock);
        return (sel > 0);
#else
        int sock = socket(AF_INET, SOCK_STREAM, 0);
        if (sock < 0) return false;
        struct timeval tv{ 0, 50000 };
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(m_port);
        inet_pton(AF_INET, m_host.c_str(), &addr.sin_addr);

        int res = connect(sock, (struct sockaddr*)&addr, sizeof(addr));
        close(sock);
        return (res == 0);
#endif
    }

public:
    explicit RedisStateStore(const std::string& host = "127.0.0.1", int port = 6379, const std::string& password = "")
        : m_host(host), m_port(port), m_password(password) {
        m_connected = testConnection();
    }

    static std::shared_ptr<RedisStateStore> fromUri(const std::string& redisUri) {
        // Parse redis://[password@]host[:port]
        std::string host = "127.0.0.1";
        int port = 6379;
        std::string password = "";

        std::string s = redisUri;
        if (s.rfind("redis://", 0) == 0) {
            s = s.substr(8);
        }

        size_t atPos = s.find('@');
        if (atPos != std::string::npos) {
            password = s.substr(0, atPos);
            // Strip "default:" username prefix if present in redis://default:pass@host
            size_t userColon = password.find(':');
            if (userColon != std::string::npos) {
                password = password.substr(userColon + 1);
            }
            s = s.substr(atPos + 1);
        }

        size_t colonPos = s.find(':');
        if (colonPos != std::string::npos) {
            host = s.substr(0, colonPos);
            try {
                port = std::stoi(s.substr(colonPos + 1));
            } catch (...) {}
        } else if (!s.empty()) {
            host = s;
        }

        return std::make_shared<RedisStateStore>(host, port, password);
    }

    bool isConnectedToRedis() const {
        return m_connected;
    }

    bool get(const std::string& sessionId, const std::string& key, std::string& outVal) override {
        std::lock_guard<std::mutex> lock(m_mtx);
        if (m_connected) {
            std::string resp;
            bool isNil = false;
            if (executeResp({"GET", makeKey(sessionId, key)}, resp, isNil)) {
                if (isNil) return false;
                outVal = std::move(resp);
                return true;
            }
        }
        return m_fallback.get(sessionId, key, outVal);
    }

    bool set(const std::string& sessionId, const std::string& key, const std::string& val, int ttlSeconds) override {
        std::lock_guard<std::mutex> lock(m_mtx);
        if (m_connected) {
            std::string resp;
            bool isNil = false;
            std::vector<std::string> cmd = (ttlSeconds > 0)
                ? std::vector<std::string>{"SETEX", makeKey(sessionId, key), std::to_string(ttlSeconds), val}
                : std::vector<std::string>{"SET", makeKey(sessionId, key), val};
            if (executeResp(cmd, resp, isNil)) {
                return true;
            }
        }
        return m_fallback.set(sessionId, key, val, ttlSeconds);
    }

    bool remove(const std::string& sessionId, const std::string& key) override {
        std::lock_guard<std::mutex> lock(m_mtx);
        if (m_connected) {
            std::string resp;
            bool isNil = false;
            if (executeResp({"DEL", makeKey(sessionId, key)}, resp, isNil)) {
                return resp != "0";
            }
        }
        return m_fallback.remove(sessionId, key);
    }

    bool clearSession(const std::string& sessionId) override {
        std::lock_guard<std::mutex> lock(m_mtx);
        if (m_connected) {
            std::string resp;
            bool isNil = false;
            std::vector<std::string> keys;
            if (executeResp({"KEYS", "nova:" + sessionId + ":*"}, resp, isNil, &keys)) {
                if (!keys.empty()) {
                    std::vector<std::string> delCmd = {"DEL"};
                    delCmd.insert(delCmd.end(), keys.begin(), keys.end());
                    executeResp(delCmd, resp, isNil);
                    return true;
                }
                return false;
            }
        }
        return m_fallback.clearSession(sessionId);
    }
};

} // namespace np
