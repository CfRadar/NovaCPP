#pragma once
#include "platform.hpp"
#include <ctime>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <queue>
#include <memory>
#include <condition_variable>
#include <chrono>
#include <atomic>
#include <algorithm>
#include <random>
#include <string>
#include <vector>
#include <thread>
#include <regex>
#include <type_traits>
#include <stdexcept>
#include "state.hpp"
#include "worker_pool.hpp"

namespace np {
class NovaBuilder;
using RenderContext = NovaBuilder;

// Safe HTML entity escaping to prevent XSS when interpolating dynamic values
inline std::string escapeHtml(const std::string &input) {
  std::string out;
  out.reserve(input.size() + 16);
  for (char c : input) {
    switch (c) {
    case '&': out += "&amp;"; break;
    case '<': out += "&lt;"; break;
    case '>': out += "&gt;"; break;
    case '"': out += "&quot;"; break;
    case '\'': out += "&#39;"; break;
    default: out += c; break;
    }
  }
  return out;
}

// Safe JSON string value escaping to prevent JSON injection
inline std::string escapeJsonString(const std::string &input) {
  std::string out;
  out.reserve(input.size() + 16);
  for (unsigned char c : input) {
    switch (c) {
    case '"': out += "\\\""; break;
    case '\\': out += "\\\\"; break;
    case '\b': out += "\\b"; break;
    case '\f': out += "\\f"; break;
    case '\n': out += "\\n"; break;
    case '\r': out += "\\r"; break;
    case '\t': out += "\\t"; break;
    default:
      if (c < 0x20) {
        char buf[8];
        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
        out += buf;
      } else {
        out += static_cast<char>(c);
      }
      break;
    }
  }
  return out;
}

// Safe suffix check (prevents unsigned integer underflow on short strings)
inline bool endsWith(const std::string &str, const std::string &suffix) {
  return str.size() >= suffix.size() &&
         str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// Dev-mode detection: true when NOVA_DEV=1, ENVIRONMENT=development, or Debug build (unless production)
inline bool isDevMode() {
  std::string envProd = np::getEnvOr("ENVIRONMENT", np::getEnvOr("NODE_ENV", ""));
  if (envProd == "production") return false;
  std::string devFlag = np::getEnvOr("NOVA_DEV", "");
  if (devFlag == "1" || devFlag == "true") return true;
  if (devFlag == "0" || devFlag == "false") return false;
#ifndef NDEBUG
  return true;
#else
  return false;
#endif
}

// Global context extension to track current route parameters
namespace Context {
    inline thread_local std::map<std::string, std::string> current_params;
}

// Dynamic route entry for parameterized URL matching
struct RouteEntry {
  std::string patternString;
  std::regex regexPattern;
  std::vector<std::string> paramNames;
  std::function<void(NovaBuilder &, const std::map<std::string, std::string> &)> callback;
  bool isDynamic = false;
};

// Result of resolving a requested path against registered routes
struct RouteMatch {
  bool matched = false;
  std::function<void(NovaBuilder &, const std::map<std::string, std::string> &)> callback;
  std::map<std::string, std::string> params;
  std::string matchedPattern;
};

// Compiles patterns like "/users/:id" or "/users/{id}" into regular expressions
inline bool compileRoutePattern(const std::string &pattern, std::regex &outRegex, std::vector<std::string> &outParams) {
  outParams.clear();
  std::string regexStr = "^";
  size_t i = 0;
  bool isDynamic = false;

  while (i < pattern.length()) {
    if (pattern[i] == '{') {
      size_t close = pattern.find('}', i + 1);
      if (close != std::string::npos) {
        std::string pName = pattern.substr(i + 1, close - i - 1);
        outParams.push_back(pName);
        regexStr += "([^/]+)";
        i = close + 1;
        isDynamic = true;
        continue;
      }
    } else if (pattern[i] == ':') {
      size_t end = i + 1;
      while (end < pattern.length() && (std::isalnum(static_cast<unsigned char>(pattern[end])) || pattern[end] == '_')) {
        end++;
      }
      if (end > i + 1) {
        std::string pName = pattern.substr(i + 1, end - i - 1);
        outParams.push_back(pName);
        regexStr += "([^/]+)";
        i = end;
        isDynamic = true;
        continue;
      }
    }

    char c = pattern[i];
    if (c == '.' || c == '+' || c == '?' || c == '*' || c == '^' || c == '$' || c == '(' || c == ')' || c == '[' || c == ']' || c == '\\' || c == '|') {
      regexStr += '\\';
    }
    regexStr += c;
    i++;
  }
  regexStr += "$";
  if (isDynamic) {
    try {
      outRegex = std::regex(regexStr);
    } catch (...) {
      return false;
    }
  }
  return isDynamic;
}

// Component Interface for surgical DOM updates
class Component {
public:
  std::string id;
  Component(const std::string &id) : id(id) {}
  virtual void render(NovaBuilder &np) = 0;
  virtual ~Component() = default;
};

namespace internal {

// Detects if a pointer resides within the current thread's stack frame
inline bool isAddressOnCurrentStack(const void* ptr) noexcept {
  volatile char anchor = 0;
  const uintptr_t currentStackAddr = reinterpret_cast<uintptr_t>(&anchor);
  const uintptr_t targetAddr = reinterpret_cast<uintptr_t>(ptr);

  // Typical thread stacks range from 1MB to 8MB.
  // In 64-bit address spaces, heap and global/static segments are gigabytes or terabytes away.
  constexpr uintptr_t STACK_FRAME_ESTIMATE = 8 * 1024 * 1024; // 8MB

  if (targetAddr >= currentStackAddr) {
    return (targetAddr - currentStackAddr) < STACK_FRAME_ESTIMATE;
  } else {
    return (currentStackAddr - targetAddr) < STACK_FRAME_ESTIMATE;
  }
}

} // namespace internal

// Declarative UI helpers for zero-JS npm ecosystem integration
namespace ui {
  // Returns data-nova-effect attribute string for interactive elements
  inline std::string effect(const std::string &effectName) {
    return " data-nova-effect=\"" + effectName + "\"";
  }

  // Returns data-nova-widget mount attribute string for visualizer components
  inline std::string widget(const std::string &widgetName, const std::string &propsJson = "{}") {
    return " data-nova-widget=\"" + widgetName + "\" data-nova-props=\"" + propsJson + "\"";
  }

  // Declarative button with optional built-in npm effect
  inline std::string button(const std::string &label, 
                            const std::string &className = "btn-primary", 
                            const std::string &effectName = "") {
    std::string html = "<button class=\"" + className + "\"";
    if (!effectName.empty()) {
      html += effect(effectName);
    }
    html += ">" + label + "</button>";
    return html;
  }

  // Declarative form helper with action name and optional target element ID
  inline std::string form(const std::string &actionName, 
                          const std::string &targetId = "", 
                          const std::string &className = "") {
    std::string html = "<form nova-form=\"" + actionName + "\"";
    if (!targetId.empty()) {
      html += " nova-target=\"" + targetId + "\"";
    }
    if (!className.empty()) {
      html += " class=\"" + className + "\"";
    }
    html += ">";
    return html;
  }
} // namespace ui
} // namespace np

// Increase cpp-httplib thread pool so SSE + concurrent requests never exhaust worker threads
#ifndef CPPHTTPLIB_THREAD_POOL_COUNT
#define CPPHTTPLIB_THREAD_POOL_COUNT 32
#endif
#include "internal/httplib.h"
#ifdef _WIN32
#include <bcrypt.h>
#endif

namespace np {

// Lightweight JSON parser for form payload maps
inline std::map<std::string, std::string> parseJsonMap(const std::string &jsonStr) {
  std::map<std::string, std::string> result;
  size_t i = 0;
  while (i < jsonStr.length()) {
    size_t keyStart = jsonStr.find('"', i);
    if (keyStart == std::string::npos) break;
    size_t keyEnd = jsonStr.find('"', keyStart + 1);
    if (keyEnd == std::string::npos) break;
    std::string key = jsonStr.substr(keyStart + 1, keyEnd - keyStart - 1);

    size_t colon = jsonStr.find(':', keyEnd + 1);
    if (colon == std::string::npos) break;

    size_t valStart = jsonStr.find_first_not_of(" \t\r\n", colon + 1);
    if (valStart == std::string::npos) break;

    std::string val;
    if (jsonStr[valStart] == '"') {
      size_t valEnd = valStart + 1;
      while (valEnd < jsonStr.length()) {
        if (jsonStr[valEnd] == '"' && jsonStr[valEnd - 1] != '\\') break;
        valEnd++;
      }
      if (valEnd < jsonStr.length()) {
        val = jsonStr.substr(valStart + 1, valEnd - valStart - 1);
        i = valEnd + 1;
      } else {
        break;
      }
    } else {
      size_t valEnd = jsonStr.find_first_of(",}\r\n", valStart);
      if (valEnd == std::string::npos) valEnd = jsonStr.length();
      val = jsonStr.substr(valStart, valEnd - valStart);
      while (!val.empty() && std::isspace(static_cast<unsigned char>(val.back()))) {
        val.pop_back();
      }
      i = valEnd;
    }
    result[key] = val;
  }
  return result;
}

// Fluent response builder for JSON REST APIs, webhooks, and status handling
struct JsonResponse {
  int status = 200;
  std::string body = "{}";
  std::map<std::string, std::string> headers;

  JsonResponse() = default;
  explicit JsonResponse(std::string jsonBody, int statusCode = 200)
      : status(statusCode), body(std::move(jsonBody)) {}

  JsonResponse &withStatus(int code) {
    status = code;
    return *this;
  }

  JsonResponse &withHeader(const std::string &key, const std::string &value) {
    headers[key] = value;
    return *this;
  }

  void apply(httplib::Response &res) const {
    res.status = status;
    for (const auto &pair : headers) {
      res.set_header(pair.first, pair.second);
    }
    res.set_content(body, "application/json");
  }

  static JsonResponse ok(const std::string &json = "{}") {
    return JsonResponse(json, 200);
  }

  static JsonResponse created(const std::string &json = "{}") {
    return JsonResponse(json, 201);
  }

  static JsonResponse badRequest(const std::string &errorMsg = "Bad Request") {
    return JsonResponse("{\"error\":\"" + errorMsg + "\"}", 400);
  }

  static JsonResponse unauthorized(const std::string &errorMsg = "Unauthorized") {
    return JsonResponse("{\"error\":\"" + errorMsg + "\"}", 401);
  }

  static JsonResponse forbidden(const std::string &errorMsg = "Forbidden") {
    return JsonResponse("{\"error\":\"" + errorMsg + "\"}", 403);
  }

  static JsonResponse notFound(const std::string &errorMsg = "Not Found") {
    return JsonResponse("{\"error\":\"" + errorMsg + "\"}", 404);
  }

  static JsonResponse serverError(const std::string &errorMsg = "Internal Server Error") {
    return JsonResponse("{\"error\":\"" + errorMsg + "\"}", 500);
  }
};

// Helper to generate a 128-bit cryptographic session ID (OS CSPRNG)
inline std::string generateSessionId() {
  unsigned char buf[16] = {0};
  bool ok = false;
#ifdef _WIN32
  ok = (BCryptGenRandom(nullptr, buf, sizeof(buf), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0);
#else
  std::ifstream urandom("/dev/urandom", std::ios::binary);
  if (urandom) {
    urandom.read(reinterpret_cast<char *>(buf), sizeof(buf));
    ok = (urandom.gcount() == sizeof(buf));
  }
#endif
  if (!ok) {
    static std::mutex rng_mtx;
    std::lock_guard<std::mutex> lock(rng_mtx);
    std::random_device rd;
    for (size_t i = 0; i < sizeof(buf); ++i) {
      buf[i] = static_cast<unsigned char>(rd() & 0xFF);
    }
  }
  static const char *hex = "0123456789abcdef";
  std::string res;
  res.reserve(32);
  for (size_t i = 0; i < sizeof(buf); ++i) {
    res += hex[(buf[i] >> 4) & 0x0F];
    res += hex[buf[i] & 0x0F];
  }
  return res;
}

// Verify request originates from loopback (127.0.0.1 / ::1) for dev-only control endpoints
inline bool isLoopbackRequest(const httplib::Request &req) {
  return req.remote_addr == "127.0.0.1" || req.remote_addr == "::1" || req.remote_addr == "::ffff:127.0.0.1";
}

// Same-origin CSRF check for mutating /nova/* POST requests
inline bool isCsrfValid(const httplib::Request &req) {
  if (req.has_header("Sec-Fetch-Site")) {
    std::string sfs = req.get_header_value("Sec-Fetch-Site");
    if (sfs == "cross-site") return false;
  }
  if (req.has_header("Origin") && req.has_header("Host")) {
    std::string origin = req.get_header_value("Origin");
    std::string host = req.get_header_value("Host");
    if (origin != "http://" + host && origin != "https://" + host) {
      return false;
    }
  }
  return true;
}

// Fast binary file reader + FNV-1a ETag static asset server with in-memory prod cache
struct CachedStaticAsset {
  std::string content;
  std::string etag;
};

inline std::string computeEtag(const std::string &content) {
  uint64_t hash = 14695981039346656037ULL;
  for (unsigned char c : content) {
    hash ^= c;
    hash *= 1099511628211ULL;
  }
  std::ostringstream oss;
  oss << "\"nova-" << std::hex << hash << "\"";
  return oss.str();
}

inline bool readFileFast(const std::string &path, std::string &out) {
  std::ifstream ifs(path, std::ios::binary | std::ios::ate);
  if (!ifs) return false;
  std::streamsize sz = ifs.tellg();
  if (sz < 0) return false;
  out.resize(static_cast<size_t>(sz));
  ifs.seekg(0, std::ios::beg);
  return static_cast<bool>(ifs.read(&out[0], sz));
}

inline void serveStaticFile(const std::string &filePath, const std::string &mimeType,
                            const httplib::Request &req, httplib::Response &res) {
  static std::mutex cache_mtx;
  static std::map<std::string, CachedStaticAsset> cache;

  bool dev = isDevMode();
  std::string content;
  std::string etag;

  if (!dev) {
    std::lock_guard<std::mutex> lock(cache_mtx);
    auto it = cache.find(filePath);
    if (it != cache.end()) {
      content = it->second.content;
      etag = it->second.etag;
    }
  }

  if (etag.empty()) {
    if (!readFileFast(filePath, content)) {
      res.status = 404;
      return;
    }
    etag = computeEtag(content);
    if (!dev) {
      std::lock_guard<std::mutex> lock(cache_mtx);
      cache[filePath] = {content, etag};
    }
  }

  res.set_header("ETag", etag);
  res.set_header("Cache-Control", dev ? "no-cache" : "public, max-age=3600");
  if (req.has_header("If-None-Match") && req.get_header_value("If-None-Match") == etag) {
    res.status = 304;
    return;
  }
  res.set_content(content, mimeType);
}

// Helper to extract the nova_session cookie
inline std::string getSessionCookie(const httplib::Request &req) {
  if (req.has_header("Cookie")) {
    std::string cookies = req.get_header_value("Cookie");
    size_t pos = cookies.find("nova_session=");
    if (pos != std::string::npos) {
      size_t end = cookies.find(";", pos);
      if (end == std::string::npos)
        end = cookies.length();
      return cookies.substr(pos + 13, end - (pos + 13));
    }
  }
  return "";
}

struct HMREvent {
  std::string event;
  std::string data;
};

struct HMRClientQueue {
  std::mutex q_mtx;
  std::queue<HMREvent> events;
};

struct ServerContext {
  httplib::Server svr;

  mutable std::shared_mutex routes_mutex;
  std::map<std::string, std::function<void(NovaBuilder &)>> routes;
  std::vector<RouteEntry> dynamic_routes;

  mutable std::shared_mutex callbacks_mutex;
  std::map<std::string, std::function<void()>> callbacks;
  std::map<std::string, std::function<void(const std::map<std::string, std::string>&)>> form_callbacks;

  mutable std::shared_mutex components_mutex;
  std::map<std::string, Component *> components;
  std::map<std::string, std::shared_ptr<Component>> owned_components;

  mutable std::mutex session_paths_mutex;
  std::string current_path = "/";
  std::map<std::string, std::string> session_current_paths;

  // Real-time HMR Channel members
  std::mutex hmr_clients_mutex;
  std::condition_variable hmr_cv;
  std::vector<std::shared_ptr<HMRClientQueue>> hmr_clients;
  std::string last_build_error;
  std::atomic<bool> hmr_active{true};
  std::atomic<bool> is_shutting_down{false};

  // Background session state cleaner
  std::thread session_cleaner_thread;
  std::condition_variable cleaner_cv;
  std::mutex cleaner_mtx;

  ~ServerContext() {
    stop();
  }

  void stop() {
    if (!is_shutting_down.exchange(true)) {
      hmr_active = false;
      hmr_cv.notify_all();
      cleaner_cv.notify_all();
      if (session_cleaner_thread.joinable()) {
        session_cleaner_thread.join();
      }
      svr.stop();
    }
  }

  void broadcastHMR(const std::string &event, const std::string &data = "{}") {
    std::lock_guard<std::mutex> lock(hmr_clients_mutex);
    if (event == "build-error") {
      last_build_error = data;
    } else if (event == "build-success" || event == "reload") {
      last_build_error.clear();
    }
    for (auto &client : hmr_clients) {
      std::lock_guard<std::mutex> q_lock(client->q_mtx);
      client->events.push({event, data});
    }
    hmr_cv.notify_all();
  }
};

class NovaBuilder {
private:
  std::shared_ptr<ServerContext> m_server;
  std::vector<std::string> elements;
  std::string m_sessionId = "default";
  std::map<std::string, std::string> m_params;

public:
  // Backwards compatibility legacy mutex handle
  mutable std::mutex builder_mutex;

  NovaBuilder() : m_server(std::make_shared<ServerContext>()) {
    elements.reserve(64);
  }

  NovaBuilder(std::shared_ptr<ServerContext> server,
              const std::string &sessionId = "default",
              const std::map<std::string, std::string> &params = {})
      : m_server(server), m_sessionId(sessionId), m_params(params) {
    elements.reserve(64);
  }

  // Create an isolated request-scoped render context that shares the server definition
  NovaBuilder createScopedContext(const std::string &sessionId,
                                  const std::map<std::string, std::string> &params = {}) const {
    return NovaBuilder(m_server, sessionId, params);
  }

  ~NovaBuilder() = default;

  void stop() {
    if (m_server) {
      m_server->stop();
    }
  }

  void broadcastHMR(const std::string &event, const std::string &data = "{}") {
    if (m_server) {
      m_server->broadcastHMR(event, data);
    }
  }

  void clear() {
    elements.clear();
  }

  void render(const std::string &html_string) {
    elements.push_back(html_string);
  }

  // Safely append HTML-escaped text content (XSS-safe helper)
  NovaBuilder &text(const std::string &plainText) {
    elements.push_back(escapeHtml(plainText));
    return *this;
  }

  void append(const std::string &html_string) {
    elements.push_back(html_string);
  }

  NovaBuilder &operator<<(const std::string &html_string) {
    elements.push_back(html_string);
    return *this;
  }

  std::string str() const {
    std::string out;
    size_t total = 0;
    for (const auto &el : elements) total += el.size() + 1;
    out.reserve(total);
    for (const auto &el : elements) {
      out += el;
      // Only insert a newline after complete HTML tags so chained `<<` inside
      // open attributes (e.g. nova-signals='...' JSON) never inject raw newlines.
      if (!el.empty() && el.back() == '>') {
        out.push_back('\n');
      }
    }
    return out;
  }

  // Ergonomic alias for str()
  std::string getHtml() const {
    return str();
  }

  // Manually trigger a registered click action (useful for automated testing)
  bool executeClick(const std::string &actionName) {
    if (!m_server) return false;
    std::shared_lock<std::shared_mutex> lock(m_server->callbacks_mutex);
    auto it = m_server->callbacks.find(actionName);
    if (it != m_server->callbacks.end()) {
      it->second();
      return true;
    }
    return false;
  }

  // Manually trigger a registered form submission (useful for automated testing)
  bool executeForm(const std::string &actionName, const std::map<std::string, std::string> &data) {
    if (!m_server) return false;
    std::shared_lock<std::shared_mutex> lock(m_server->callbacks_mutex);
    auto it = m_server->form_callbacks.find(actionName);
    if (it != m_server->form_callbacks.end()) {
      it->second(data);
      return true;
    }
    return false;
  }

  const std::string &sessionId() const {
    return m_sessionId;
  }

  std::string param(const std::string &key, const std::string &fallback = "") const {
    auto it = m_params.find(key);
    return (it != m_params.end()) ? it->second : fallback;
  }

  const std::map<std::string, std::string> &params() const {
    if (!m_params.empty()) {
      return m_params;
    }
    return np::Context::current_params;
  }

  size_t size() const {
    return elements.size();
  }

  // Register a C++ callback for a button action (like React's onClick)
  void onClick(const std::string &actionName, std::function<void()> callback) {
    if (m_server) {
      std::unique_lock<std::shared_mutex> lock(m_server->callbacks_mutex);
      m_server->callbacks[actionName] = std::move(callback);
    }
  }

  // Register a C++ callback for a form submission with serialized input values
  void onForm(const std::string &actionName,
              std::function<void(const std::map<std::string, std::string> &)> callback) {
    if (m_server) {
      std::unique_lock<std::shared_mutex> lock(m_server->callbacks_mutex);
      m_server->form_callbacks[actionName] = std::move(callback);
    }
  }

  // Alias for onForm accepting typed map callback
  void action(const std::string &actionName,
              std::function<void(const std::map<std::string, std::string> &)> callback) {
    onForm(actionName, std::move(callback));
  }

  // Register a C++ callback that runs when the page is loaded/refreshed
  void onLoad(std::function<void()> callback) {
    if (m_server) {
      std::unique_lock<std::shared_mutex> lock(m_server->callbacks_mutex);
      m_server->callbacks["__onLoad"] = std::move(callback);
    }
  }

  // Register a route with parameter extraction (supports :param and {param})
  void route(const std::string &pathPattern,
             std::function<void(NovaBuilder &, const std::map<std::string, std::string> &)> renderCallback) {
    std::regex compiledRegex;
    std::vector<std::string> paramNames;
    bool isDynamic = compileRoutePattern(pathPattern, compiledRegex, paramNames);

    if (m_server) {
      std::unique_lock<std::shared_mutex> lock(m_server->routes_mutex);
      if (isDynamic) {
        RouteEntry entry;
        entry.patternString = pathPattern;
        entry.regexPattern = compiledRegex;
        entry.paramNames = paramNames;
        entry.callback = renderCallback;
        entry.isDynamic = true;
        m_server->dynamic_routes.push_back(entry);
      } else {
        m_server->routes[pathPattern] = [renderCallback](NovaBuilder &builder) {
          static const std::map<std::string, std::string> empty_params;
          renderCallback(builder, empty_params);
        };
      }
    }
  }

  // Register a route for the Single Page Application (backward-compatible overload)
  void route(const std::string &path,
             std::function<void(NovaBuilder &)> renderCallback) {
    std::regex compiledRegex;
    std::vector<std::string> paramNames;
    if (compileRoutePattern(path, compiledRegex, paramNames)) {
      RouteEntry entry;
      entry.patternString = path;
      entry.regexPattern = compiledRegex;
      entry.paramNames = paramNames;
      entry.isDynamic = true;
      entry.callback = [renderCallback](NovaBuilder &builder, const std::map<std::string, std::string> &) {
        renderCallback(builder);
      };
      if (m_server) {
        std::unique_lock<std::shared_mutex> lock(m_server->routes_mutex);
        m_server->dynamic_routes.push_back(entry);
      }
    } else {
      if (m_server) {
        std::unique_lock<std::shared_mutex> lock(m_server->routes_mutex);
        m_server->routes[path] = renderCallback;
      }
    }
  }

  // Expose underlying httplib::Server reference for advanced protocol extensions
  httplib::Server &rawServer() {
    return m_server->svr;
  }

  // Register raw HTTP route with direct Request and Response access
  void rawRoute(const std::string &path, const std::string &method,
                std::function<void(const httplib::Request &, httplib::Response &)> handler) {
    if (!m_server) return;
    std::string m = method;
    std::transform(m.begin(), m.end(), m.begin(), ::toupper);
    if (m == "GET") {
      m_server->svr.Get(path, handler);
    } else if (m == "POST") {
      m_server->svr.Post(path, handler);
    } else if (m == "PUT") {
      m_server->svr.Put(path, handler);
    } else if (m == "PATCH") {
      m_server->svr.Patch(path, handler);
    } else if (m == "DELETE") {
      m_server->svr.Delete(path, handler);
    } else if (m == "OPTIONS") {
      m_server->svr.Options(path, handler);
    }
  }

  // HTTP GET convenience helper
  void get(const std::string &path,
           std::function<void(const httplib::Request &, httplib::Response &)> handler) {
    rawRoute(path, "GET", std::move(handler));
  }

  // HTTP POST convenience helper
  void post(const std::string &path,
            std::function<void(const httplib::Request &, httplib::Response &)> handler) {
    rawRoute(path, "POST", std::move(handler));
  }

  // HTTP PUT convenience helper
  void put(const std::string &path,
           std::function<void(const httplib::Request &, httplib::Response &)> handler) {
    rawRoute(path, "PUT", std::move(handler));
  }

  // HTTP DELETE convenience helper
  void del(const std::string &path,
           std::function<void(const httplib::Request &, httplib::Response &)> handler) {
    rawRoute(path, "DELETE", std::move(handler));
  }

  // Register a JSON REST endpoint (GET and POST) supporting string, const char*, and JsonResponse
  template <typename F>
  void json(const std::string &path, F callback) {
    if (!m_server) return;
    auto handler = [callback](const httplib::Request &req, httplib::Response &res) {
      if constexpr (std::is_invocable_v<F, const httplib::Request &>) {
        using RetType = std::decay_t<std::invoke_result_t<F, const httplib::Request &>>;
        if constexpr (std::is_same_v<RetType, JsonResponse>) {
          JsonResponse jres = callback(req);
          jres.apply(res);
        } else {
          res.set_content(std::string(callback(req)), "application/json");
        }
      } else {
        using RetType = std::decay_t<std::invoke_result_t<F>>;
        if constexpr (std::is_same_v<RetType, JsonResponse>) {
          JsonResponse jres = callback();
          jres.apply(res);
        } else {
          res.set_content(std::string(callback()), "application/json");
        }
      }
    };
    m_server->svr.Get(path, handler);
    m_server->svr.Post(path, handler);
  }

  // Register a JSON REST endpoint with explicit HTTP method
  template <typename F>
  void json(const std::string &path, const std::string &method, F callback) {
    rawRoute(path, method, [callback](const httplib::Request &req, httplib::Response &res) {
      if constexpr (std::is_invocable_v<F, const httplib::Request &>) {
        using RetType = std::decay_t<std::invoke_result_t<F, const httplib::Request &>>;
        if constexpr (std::is_same_v<RetType, JsonResponse>) {
          JsonResponse jres = callback(req);
          jres.apply(res);
        } else {
          res.set_content(std::string(callback(req)), "application/json");
        }
      } else {
        using RetType = std::decay_t<std::invoke_result_t<F>>;
        if constexpr (std::is_same_v<RetType, JsonResponse>) {
          JsonResponse jres = callback();
          jres.apply(res);
        } else {
          res.set_content(std::string(callback()), "application/json");
        }
      }
    });
  }

  // Resolve a path against static and dynamic routes
  RouteMatch resolveRoute(const std::string &path) const {
    RouteMatch match;
    if (!m_server) return match;

    std::shared_lock<std::shared_mutex> lock(m_server->routes_mutex);

    // 1. Fast path: exact literal match
    auto it = m_server->routes.find(path);
    if (it != m_server->routes.end()) {
      match.matched = true;
      match.matchedPattern = path;
      auto cb = it->second;
      match.callback = [cb](NovaBuilder &b, const std::map<std::string, std::string> &) {
        cb(b);
      };
      return match;
    }

    // 2. Dynamic regex match in registration order
    for (const auto &entry : m_server->dynamic_routes) {
      std::smatch sm;
      if (std::regex_match(path, sm, entry.regexPattern)) {
        match.matched = true;
        match.matchedPattern = entry.patternString;
        match.callback = entry.callback;
        for (size_t i = 0; i < entry.paramNames.size(); ++i) {
          if (i + 1 < sm.size()) {
            match.params[entry.paramNames[i]] = sm[i + 1].str();
          }
        }
        return match;
      }
    }
    return match;
  }

private:
  void renderComponentMarkup(Component &comp, int pollIntervalMs = 0) {
    if (pollIntervalMs > 0) {
      elements.push_back("<div id=\"" + comp.id + "\" nova-poll=\"" +
                         std::to_string(pollIntervalMs) + "\">");
    } else {
      elements.push_back("<div id=\"" + comp.id + "\">");
    }
    comp.render(*this);
    elements.push_back("</div>");
  }

public:
  // Register and render a modular component by reference with stack lifetime guard
  void renderComponent(Component &comp, int pollIntervalMs = 0) {
#ifndef NOVACPP_DISABLE_STACK_GUARDS
    if (internal::isAddressOnCurrentStack(&comp)) {
      throw std::logic_error(
          "\n[NovaCPP LIFETIME VIOLATION] Component '" + comp.id + "' was instantiated on the stack!\n"
          "Components registered in NovaCPP must persist across HTTP requests for surgical DOM updates.\n"
          "Declare your component with static lifetime or global scope:\n"
          "    static " + comp.id + "Comp myComp;\n"
          "    np.renderComponent(myComp);\n"
          "Or pass a std::shared_ptr on the heap:\n"
          "    np.renderComponent(std::make_shared<" + comp.id + "Comp>());\n"
      );
    }
#endif
    if (m_server) {
      std::unique_lock<std::shared_mutex> lock(m_server->components_mutex);
      m_server->components[comp.id] = &comp;
    }
    renderComponentMarkup(comp, pollIntervalMs);
  }

  // Register and render a modular component managed by std::shared_ptr
  template <typename TComponent, typename = std::enable_if_t<std::is_base_of_v<Component, TComponent>>>
  void renderComponent(std::shared_ptr<TComponent> comp, int pollIntervalMs = 0) {
    if (!comp) return;
    if (m_server) {
      std::unique_lock<std::shared_mutex> lock(m_server->components_mutex);
      m_server->owned_components[comp->id] = comp;
      m_server->components[comp->id] = comp.get();
    }
    renderComponentMarkup(*comp, pollIntervalMs);
  }

  // Enqueue an asynchronous background task to the worker pool
  bool enqueueTask(std::function<void()> task) {
    return np::WorkerPool::defaultPool().enqueue(std::move(task));
  }

  // Reference to default background worker pool
  np::WorkerPool &workers() {
    return np::WorkerPool::defaultPool();
  }

  // Triggers a client-side npm effect upon surgical DOM delivery
  void triggerEffect(const std::string &effectName) {
    elements.push_back("<span data-nova-trigger-effect=\"" + effectName + "\" style=\"display:none;\"></span>");
  }

  // Generate the HTML string
  std::string generateHTML(bool includeWrapper = true) const {
    std::string out;

    if (includeWrapper) {
      bool dev = isDevMode();
      std::string cache_buster = dev ? ("?v=" + std::to_string(time(nullptr))) : "";
      out += "<!DOCTYPE html>\n";
      out += "<html lang=\"en\">\n<head>\n";
      out += "    <meta charset=\"UTF-8\">\n";
      out += "    <meta name=\"viewport\" content=\"width=device-width, "
             "initial-scale=1.0\">\n";
      out += "    <title>NovaCPP App</title>\n";
      out += "    <link rel=\"stylesheet\" href=\"/styles.css" + cache_buster +
             "\">\n";

      // Inject browser import map if available (cached in production)
      static std::mutex im_mtx;
      static bool im_loaded = false;
      static std::string im_cached;
      std::string im_content;
      if (!dev) {
        std::lock_guard<std::mutex> lock(im_mtx);
        if (!im_loaded) {
          readFileFast("./render/dist/importmap.json", im_cached);
          im_loaded = true;
        }
        im_content = im_cached;
      } else {
        readFileFast("./render/dist/importmap.json", im_content);
      }
      if (im_content.find("\"imports\": {") != std::string::npos &&
          im_content.find("\"imports\": {}") == std::string::npos) {
        out += "    <script type=\"importmap\">\n" + im_content + "\n    </script>\n";
      }

      out += "</head>\n<body>\n";
      out += "    <div id=\"root\">\n";
    }

    for (const auto &el : elements) {
      out += "        " + el + "\n";
    }

    if (includeWrapper) {
      bool dev = isDevMode();
      std::string cache_buster = dev ? ("?v=" + std::to_string(time(nullptr))) : "";
      out += "    </div>\n";
      out += "    <script src=\"/nova.js" + cache_buster + "\"></script>\n";
      if (dev) {
        out += "    <script src=\"/nova-hmr.js" + cache_buster + "\"></script>\n";
      }
      out += "    <script type=\"module\" src=\"/app.js" + cache_buster + "\"></script>\n";
      out += "</body>\n</html>\n";
    }
    return out;
  }

  // Session path accessors
  std::string getSessionPath(const std::string &sid) const {
    if (!m_server) return "/";
    std::lock_guard<std::mutex> lock(m_server->session_paths_mutex);
    auto it = m_server->session_current_paths.find(sid);
    if (it != m_server->session_current_paths.end()) {
      return it->second;
    }
    return m_server->current_path;
  }

  void setSessionPath(const std::string &sid, const std::string &path) {
    if (!m_server) return;
    std::lock_guard<std::mutex> lock(m_server->session_paths_mutex);
    if (m_server->session_current_paths.size() > 10000) {
      m_server->session_current_paths.clear();
    }
    m_server->session_current_paths[sid] = path;
  }

  void eraseSessionPath(const std::string &sid) {
    if (!m_server) return;
    std::lock_guard<std::mutex> lock(m_server->session_paths_mutex);
    m_server->session_current_paths.erase(sid);
  }

  // Prepare session state for a request with hardened cookie flags
  void initializeSessionContext(const httplib::Request &req,
                                httplib::Response &res) {
    std::string sid = getSessionCookie(req);
    if (sid.empty()) {
      sid = generateSessionId();
      bool isSecure = req.has_header("X-Forwarded-Proto") && 
                      req.get_header_value("X-Forwarded-Proto") == "https";
      std::string env_p = np::getEnvOr("ENVIRONMENT", np::getEnvOr("NODE_ENV", ""));
      if (env_p == "production") {
        isSecure = true;
      }

      std::string cookieVal = "nova_session=" + sid + "; Path=/; HttpOnly; SameSite=Lax";
      if (isSecure) {
        cookieVal += "; Secure";
      }
      res.set_header("Set-Cookie", cookieVal);
    }
    // Tell the np::State class which user is currently executing
    np::Context::current_session_id = sid;
  }

  // Starts the Live Server
  void listen(int port) {
    if (!m_server) return;
    httplib::Server &svr = m_server->svr;

    // Global HTTP defensive security headers on all responses
    svr.set_post_routing_handler([](const httplib::Request &/*req*/, httplib::Response &res) {
      res.set_header("X-Frame-Options", "DENY");
      res.set_header("X-Content-Type-Options", "nosniff");
      res.set_header("Referrer-Policy", "strict-origin-when-cross-origin");
    });

    // Mount static asset directories with strict path traversal checking
    svr.Get(R"(/assets/(.*))", [](const httplib::Request &req, httplib::Response &res) {
      std::string subpath = req.matches[1];
      if (subpath.find("..") != std::string::npos || subpath.find('\\') != std::string::npos) {
        res.status = 403;
        return;
      }
      std::string mime = "application/octet-stream";
      if (endsWith(subpath, ".png")) mime = "image/png";
      else if (endsWith(subpath, ".jpg") || endsWith(subpath, ".jpeg")) mime = "image/jpeg";
      else if (endsWith(subpath, ".svg")) mime = "image/svg+xml";
      else if (endsWith(subpath, ".webp")) mime = "image/webp";
      else if (endsWith(subpath, ".woff2")) mime = "font/woff2";
      else if (endsWith(subpath, ".css")) mime = "text/css";
      else if (endsWith(subpath, ".js")) mime = "application/javascript";
      serveStaticFile("./src/assets/" + subpath, mime, req, res);
    });

    // Serve static CSS & JS files with ETag + Cache-Control
    svr.Get("/styles.css", [](const httplib::Request &req, httplib::Response &res) {
      serveStaticFile("./render/styles.css", "text/css", req, res);
    });
    svr.Get("/nova.js", [](const httplib::Request &req, httplib::Response &res) {
      serveStaticFile("./render/nova.js", "application/javascript", req, res);
    });
    svr.Get("/nova-hmr.js", [](const httplib::Request &req, httplib::Response &res) {
      if (!isDevMode()) { res.status = 404; return; }
      serveStaticFile("./render/nova-hmr.js", "application/javascript", req, res);
    });
    svr.Get("/app.js", [](const httplib::Request &req, httplib::Response &res) {
      serveStaticFile("./render/app.js", "application/javascript", req, res);
    });
    svr.Get("/NovaCPP.png", [](const httplib::Request &req, httplib::Response &res) {
      serveStaticFile("./src/assets/NovaCPP.png", "image/png", req, res);
    });

    // Serve pre-bundled vendor dependencies (/dist/*) with strict security and safe suffix checks
    svr.Get(R"(/dist/(.*))", [](const httplib::Request &req, httplib::Response &res) {
      std::string subpath = req.matches[1];
      if (subpath.find("..") != std::string::npos || subpath.find('\\') != std::string::npos) {
        res.status = 403;
        return;
      }
      std::string mime = "application/octet-stream";
      if (endsWith(subpath, ".js")) mime = "application/javascript";
      else if (endsWith(subpath, ".css")) mime = "text/css";
      else if (endsWith(subpath, ".json") || endsWith(subpath, ".map")) mime = "application/json";
      serveStaticFile("./render/dist/" + subpath, mime, req, res);
    });

    // Server-Sent Events (SSE) Hot Module Replacement Stream (dev-mode only)
    svr.Get("/nova/hmr", [this](const httplib::Request &req, httplib::Response &res) {
      if (!isDevMode()) {
        res.status = 404;
        return;
      }
      auto client_queue = std::make_shared<HMRClientQueue>();
      {
        std::lock_guard<std::mutex> lock(this->m_server->hmr_clients_mutex);
        client_queue->events.push({"connected", "{\"status\":\"ready\"}"});
        if (!this->m_server->last_build_error.empty()) {
          client_queue->events.push({"build-error", this->m_server->last_build_error});
        }
        this->m_server->hmr_clients.push_back(client_queue);
      }

      res.set_header("Cache-Control", "no-cache");
      res.set_header("Connection", "keep-alive");

      res.set_chunked_content_provider(
          "text/event-stream",
          [this, client_queue](size_t /*offset*/, httplib::DataSink &sink) {
            if (!sink.is_writable() || !this->m_server->hmr_active) {
              return false;
            }

            HMREvent next_ev;
            bool has_event = false;

            {
              std::unique_lock<std::mutex> lock(this->m_server->hmr_clients_mutex);
              {
                std::lock_guard<std::mutex> q_lock(client_queue->q_mtx);
                if (!client_queue->events.empty()) {
                  next_ev = client_queue->events.front();
                  client_queue->events.pop();
                  has_event = true;
                }
              }

              if (!has_event) {
                this->m_server->hmr_cv.wait_for(lock, std::chrono::seconds(2), [this, client_queue]() {
                  if (!this->m_server->hmr_active) return true;
                  std::lock_guard<std::mutex> q_lock(client_queue->q_mtx);
                  return !client_queue->events.empty();
                });

                if (!this->m_server->hmr_active || !sink.is_writable()) {
                  return false;
                }

                std::lock_guard<std::mutex> q_lock(client_queue->q_mtx);
                if (!client_queue->events.empty()) {
                  next_ev = client_queue->events.front();
                  client_queue->events.pop();
                  has_event = true;
                }
              }
            }

            if (has_event) {
              std::string payload = "event: " + next_ev.event + "\ndata: " + next_ev.data + "\n\n";
              return sink.write(payload.data(), payload.size());
            } else {
              std::string ping = ": ping\n\n";
              return sink.write(ping.data(), ping.size());
            }
          },
          [this, client_queue](bool /*success*/) {
            std::lock_guard<std::mutex> lock(this->m_server->hmr_clients_mutex);
            this->m_server->hmr_clients.erase(
                std::remove(this->m_server->hmr_clients.begin(), this->m_server->hmr_clients.end(), client_queue),
                this->m_server->hmr_clients.end());
          });
    });

    // Endpoint for dev runners to broadcast hot reload events (dev-mode + loopback only)
    svr.Post("/nova/hmr/broadcast", [this](const httplib::Request &req, httplib::Response &res) {
      if (!isDevMode() || !isLoopbackRequest(req)) {
        res.status = 403;
        res.set_content("{\"error\":\"Forbidden\"}", "application/json");
        return;
      }
      std::string event = req.get_header_value("X-Nova-HMR-Event");
      if (event.empty()) event = "component-update";
      std::string data = req.body.empty() ? "{}" : req.body;
      this->broadcastHMR(event, data);
      res.set_content("{\"status\":\"ok\"}", "application/json");
    });

    // Graceful stop endpoint for dev reloader (dev-mode + loopback only, async to avoid self-deadlock)
    svr.Post("/nova/stop", [this](const httplib::Request &req, httplib::Response &res) {
      if (!isDevMode() || !isLoopbackRequest(req)) {
        res.status = 403;
        res.set_content("{\"error\":\"Forbidden\"}", "application/json");
        return;
      }
      res.set_content("{\"status\":\"stopping\"}", "application/json");
      auto srv = this->m_server;
      std::thread([srv]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
        if (srv) srv->stop();
      }).detach();
    });

    // Kubernetes Liveness Probe
    svr.Get("/healthz", [](const httplib::Request &/*req*/, httplib::Response &res) {
      res.set_content("{\"status\":\"ok\"}", "application/json");
    });

    // Kubernetes Readiness Probe
    svr.Get("/readyz", [this](const httplib::Request &/*req*/, httplib::Response &res) {
      if (this->m_server && this->m_server->is_shutting_down.load()) {
        res.status = 503;
        res.set_content("{\"status\":\"draining\"}", "application/json");
        return;
      }
      res.set_content("{\"status\":\"ready\"}", "application/json");
    });

    // Start periodic background session state eviction worker
    m_server->session_cleaner_thread = std::thread([server = this->m_server]() {
      while (!server->is_shutting_down.load()) {
        std::unique_lock<std::mutex> lock(server->cleaner_mtx);
        server->cleaner_cv.wait_for(lock, std::chrono::seconds(60), [server]() {
          return server->is_shutting_down.load();
        });
        if (server->is_shutting_down.load()) break;
        np::StateRegistry::instance().evictAll();
      }
    });

    // Endpoint for manual session state eviction (dev-mode + loopback only)
    svr.Post("/nova/session/evict", [](const httplib::Request &req, httplib::Response &res) {
      if (!isDevMode() || !isLoopbackRequest(req)) {
        res.status = 403;
        res.set_content("{\"error\":\"Forbidden\"}", "application/json");
        return;
      }
      size_t count = np::StateRegistry::instance().evictAll();
      res.set_content("{\"status\":\"ok\",\"evicted\":" + std::to_string(count) + "}", "application/json");
    });

    // Endpoint for session logout and state destruction (CSRF protected)
    svr.Post("/nova/session/logout", [this](const httplib::Request &req, httplib::Response &res) {
      if (!isCsrfValid(req)) {
        res.status = 403;
        res.set_content("{\"error\":\"CSRF check failed\"}", "application/json");
        return;
      }
      std::string sid = getSessionCookie(req);
      if (!sid.empty()) {
        np::StateRegistry::instance().clearSessionAll(sid);
        this->eraseSessionPath(sid);
      }
      res.set_header("Set-Cookie", "nova_session=; Path=/; Expires=Thu, 01 Jan 1970 00:00:00 GMT; HttpOnly; SameSite=Lax");
      res.set_content("{\"status\":\"logged_out\"}", "application/json");
    });

    // SPA Navigation Route (Lockless concurrent rendering)
    svr.Post("/nova/navigate",
             [this](const httplib::Request &req, httplib::Response &res) {
               this->initializeSessionContext(req, res);
               std::string path = req.get_header_value("X-Nova-Path");
               std::string sid = np::Context::current_session_id;

               RouteMatch rm = this->resolveRoute(path);
               if (rm.matched) {
                 this->setSessionPath(sid, path);

                 bool isHMR = req.has_header("X-Nova-HMR");
                 // Trigger onLoad for route transitions, but preserve state during HMR Fast Refresh
                 if (!isHMR) {
                   std::function<void()> onLoadCb = nullptr;
                   {
                     std::shared_lock<std::shared_mutex> lock(this->m_server->callbacks_mutex);
                     auto it = this->m_server->callbacks.find("__onLoad");
                     if (it != this->m_server->callbacks.end()) {
                       onLoadCb = it->second;
                     }
                   }
                   if (onLoadCb) {
                     onLoadCb();
                   }
                 }

                 np::Context::current_params = rm.params;
                 NovaBuilder scopedBuilder = this->createScopedContext(sid, rm.params);
                 rm.callback(scopedBuilder, rm.params);
                 // Return only inner HTML since it's an SPA transition
                 res.set_content(scopedBuilder.generateHTML(false), "text/html");
               } else {
                 res.status = 404;
               }
             });

    // The action route handles AJAX requests from the browser (CSRF + exception boundary)
    svr.Post(R"(/nova/action/(.*))", [this](const httplib::Request &req,
                                         httplib::Response &res) {
      if (!isCsrfValid(req)) {
        res.status = 403;
        res.set_content("{\"error\":\"CSRF check failed\"}", "application/json");
        return;
      }
      this->initializeSessionContext(req, res);
      std::string sid = np::Context::current_session_id;
      std::string actionName = req.matches[1];

      // Execute the registered C++ callback for THIS specific user's state
      std::function<void()> actCb = nullptr;
      {
        std::shared_lock<std::shared_mutex> lock(this->m_server->callbacks_mutex);
        auto it = this->m_server->callbacks.find(actionName);
        if (it != this->m_server->callbacks.end()) {
          actCb = it->second;
        }
      }
      try {
        if (actCb) {
          actCb();
        }
      } catch (const std::exception &ex) {
        res.status = 500;
        res.set_content(isDevMode() ? ("<div class='nova-server-error'>Action error: " + escapeHtml(ex.what()) + "</div>")
                                    : "<div class='nova-server-error'>Internal Server Error</div>", "text/html");
        return;
      }

      // Check if this action targeted specific component(s)
      std::string targetId = req.get_header_value("X-Nova-Target");

      if (!targetId.empty()) {
        if (targetId.find(',') != std::string::npos) {
          // MULTI-TARGET SWAP (Lockless)
          std::stringstream ss(targetId);
          std::string token;
          std::string multiHtml;
          bool matchedAny = false;
          while (std::getline(ss, token, ',')) {
            size_t first = token.find_first_not_of(" \t\r\n");
            if (first == std::string::npos) continue;
            size_t last = token.find_last_not_of(" \t\r\n");
            std::string cleanId = token.substr(first, (last - first + 1));
            Component *comp = nullptr;
            {
              std::shared_lock<std::shared_mutex> lock(this->m_server->components_mutex);
              auto it = this->m_server->components.find(cleanId);
              if (it != this->m_server->components.end()) {
                comp = it->second;
              }
            }
            if (comp) {
              NovaBuilder partialBuilder = this->createScopedContext(sid);
              comp->render(partialBuilder);
              multiHtml += "<template data-nova-swap=\"" + cleanId + "\">" +
                           partialBuilder.generateHTML(false) +
                           "</template>\n";
              matchedAny = true;
            }
          }
          if (matchedAny) {
            res.set_header("X-Nova-Multi-Target", "true");
            res.set_content(multiHtml, "text/html");
            return;
          }
        } else {
          Component *comp = nullptr;
          {
            std::shared_lock<std::shared_mutex> lock(this->m_server->components_mutex);
            auto it = this->m_server->components.find(targetId);
            if (it != this->m_server->components.end()) {
              comp = it->second;
            }
          }
          if (comp) {
            // SINGLE-TARGET PARTIAL RENDER (Lockless)
            NovaBuilder partialBuilder = this->createScopedContext(sid);
            comp->render(partialBuilder);
            res.set_content(partialBuilder.generateHTML(false), "text/html");
            return;
          }
        }
      }

      // FULL RENDER: Re-render the current route for this specific session lock-free
      std::string active_path = this->getSessionPath(sid);
      RouteMatch rm = this->resolveRoute(active_path);
      if (rm.matched) {
        np::Context::current_params = rm.params;
        NovaBuilder scopedBuilder = this->createScopedContext(sid, rm.params);
        rm.callback(scopedBuilder, rm.params);
        res.set_content(scopedBuilder.generateHTML(false), "text/html");
      } else {
        res.set_content("", "text/html");
      }
    });

    // The form route handles serialized form submissions from the browser (CSRF + exception boundary)
    svr.Post(R"(/nova/form/(.*))", [this](const httplib::Request &req,
                                       httplib::Response &res) {
      if (!isCsrfValid(req)) {
        res.status = 403;
        res.set_content("{\"error\":\"CSRF check failed\"}", "application/json");
        return;
      }
      this->initializeSessionContext(req, res);
      std::string sid = np::Context::current_session_id;
      std::string actionName = req.matches[1];

      // Parse payload
      std::map<std::string, std::string> formData;
      if (req.has_header("Content-Type") && 
          req.get_header_value("Content-Type").find("application/json") != std::string::npos) {
        formData = parseJsonMap(req.body);
      } else {
        for (const auto &param : req.params) {
          formData[param.first] = param.second;
        }
      }

      // Execute registered C++ form handler for this specific user session
      std::function<void(const std::map<std::string, std::string> &)> formCb = nullptr;
      std::function<void()> actCb = nullptr;
      {
        std::shared_lock<std::shared_mutex> lock(this->m_server->callbacks_mutex);
        auto fit = this->m_server->form_callbacks.find(actionName);
        if (fit != this->m_server->form_callbacks.end()) {
          formCb = fit->second;
        } else {
          auto ait = this->m_server->callbacks.find(actionName);
          if (ait != this->m_server->callbacks.end()) {
            actCb = ait->second;
          }
        }
      }

      try {
        if (formCb) {
          formCb(formData);
        } else if (actCb) {
          actCb();
        }
      } catch (const std::exception &ex) {
        res.status = 500;
        res.set_content(isDevMode() ? ("<div class='nova-server-error'>Form error: " + escapeHtml(ex.what()) + "</div>")
                                    : "<div class='nova-server-error'>Internal Server Error</div>", "text/html");
        return;
      }

      // Check if this action targeted specific component(s) for partial render
      std::string targetId = req.get_header_value("X-Nova-Target");

      if (!targetId.empty()) {
        if (targetId.find(',') != std::string::npos) {
          // MULTI-TARGET SWAP (Lockless)
          std::stringstream ss(targetId);
          std::string token;
          std::string multiHtml;
          bool matchedAny = false;
          while (std::getline(ss, token, ',')) {
            size_t first = token.find_first_not_of(" \t\r\n");
            if (first == std::string::npos) continue;
            size_t last = token.find_last_not_of(" \t\r\n");
            std::string cleanId = token.substr(first, (last - first + 1));
            Component *comp = nullptr;
            {
              std::shared_lock<std::shared_mutex> lock(this->m_server->components_mutex);
              auto it = this->m_server->components.find(cleanId);
              if (it != this->m_server->components.end()) {
                comp = it->second;
              }
            }
            if (comp) {
              NovaBuilder partialBuilder = this->createScopedContext(sid);
              comp->render(partialBuilder);
              multiHtml += "<template data-nova-swap=\"" + cleanId + "\">" +
                           partialBuilder.generateHTML(false) +
                           "</template>\n";
              matchedAny = true;
            }
          }
          if (matchedAny) {
            res.set_header("X-Nova-Multi-Target", "true");
            res.set_content(multiHtml, "text/html");
            return;
          }
        } else {
          Component *comp = nullptr;
          {
            std::shared_lock<std::shared_mutex> lock(this->m_server->components_mutex);
            auto it = this->m_server->components.find(targetId);
            if (it != this->m_server->components.end()) {
              comp = it->second;
            }
          }
          if (comp) {
            // SINGLE-TARGET PARTIAL RENDER (Lockless)
            NovaBuilder partialBuilder = this->createScopedContext(sid);
            comp->render(partialBuilder);
            res.set_content(partialBuilder.generateHTML(false), "text/html");
            return;
          }
        }
      }

      // FULL RENDER: Re-render the active route for this session lock-free
      std::string active_path = this->getSessionPath(sid);
      RouteMatch rm = this->resolveRoute(active_path);
      if (rm.matched) {
        np::Context::current_params = rm.params;
        NovaBuilder scopedBuilder = this->createScopedContext(sid, rm.params);
        rm.callback(scopedBuilder, rm.params);
        res.set_content(scopedBuilder.generateHTML(false), "text/html");
      } else {
        res.set_content("", "text/html");
      }
    });

    // The polling route handles automatic background updates
    svr.Post("/nova/poll", [this](const httplib::Request &req,
                                httplib::Response &res) {
      this->initializeSessionContext(req, res);
      std::string sid = np::Context::current_session_id;

      std::string targetId = req.get_header_value("X-Nova-Target");
      Component *comp = nullptr;
      if (!targetId.empty()) {
        std::shared_lock<std::shared_mutex> lock(this->m_server->components_mutex);
        auto it = this->m_server->components.find(targetId);
        if (it != this->m_server->components.end()) {
          comp = it->second;
        }
      }

      if (comp) {
        // PARTIAL RENDER: Only re-render the targeted component lock-free
        NovaBuilder partialBuilder = this->createScopedContext(sid);
        comp->render(partialBuilder);
        res.set_content(partialBuilder.generateHTML(false), "text/html");
      } else {
        res.status = 404;
      }
    });

    // Wildcard fallback for direct URL navigation (e.g. hitting refresh on /about)
    svr.Get(".*", [this](const httplib::Request &req, httplib::Response &res) {
      std::string path = req.path;

      // Ignore static assets and health probes that slipped through
      if (path == "/styles.css" || path == "/nova.js" || path == "/app.js" ||
          path == "/NovaCPP.png" || path == "/healthz" || path == "/readyz" ||
          path.rfind("/assets/", 0) == 0 ||
          path.rfind("/dist/", 0) == 0)
        return;

      RouteMatch rm = this->resolveRoute(path);
      if (rm.matched) {
        this->initializeSessionContext(req, res);
        std::string sid = np::Context::current_session_id;
        this->setSessionPath(sid, path);

        std::function<void()> onLoadCb = nullptr;
        {
          std::shared_lock<std::shared_mutex> lock(this->m_server->callbacks_mutex);
          auto it = this->m_server->callbacks.find("__onLoad");
          if (it != this->m_server->callbacks.end()) {
            onLoadCb = it->second;
          }
        }
        if (onLoadCb) {
          onLoadCb();
        }

        np::Context::current_params = rm.params;
        NovaBuilder scopedBuilder = this->createScopedContext(sid, rm.params);
        rm.callback(scopedBuilder, rm.params);
        res.set_content(scopedBuilder.generateHTML(true), "text/html");
      } else {
        res.status = 404;
        res.set_content("<h1>404 Not Found</h1>", "text/html");
      }
    });

    std::cout << "NovaCPP: Live Server running! Open http://localhost:" << port
              << " in your browser.\n";

    if (!svr.listen("0.0.0.0", port)) {
      std::cerr << "\n[NovaCPP ERROR] Failed to start server! Port " << port
                << " is already in use.\n";
      std::cerr << "Are you already running another NovaCPP app (like the "
                   "stopwatch) in the background?\n";
      std::cerr << "Please close the other terminal or kill the process and "
                   "try again.\n\n";
    }
  }
};


} // namespace np
