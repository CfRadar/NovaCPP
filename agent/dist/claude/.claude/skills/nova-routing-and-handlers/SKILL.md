---
name: nova-routing-and-handlers
description: >-
  Register HTTP routes, native REST JSON endpoints, path parameters, and form handlers in NovaCPP.
  Use when the user asks to add an endpoint, route, REST API, JSON response, form handler, or URL parameters
  in src/routes/. Not for UI component rendering (see nova-ui-rendering) or user authentication (see nova-auth).
license: MIT
compatibility: Requires a NovaCPP project with C++17 compiler (MSVC 2022, GCC 11+, Clang 13+).
metadata:
  nova-version: ">=4.0.0"
  author: novacpp-core-team
  version: "2.0.0"
---

# NovaCPP Routing, REST APIs & Handlers

<!-- symbols: NovaBuilder, JsonResponse, RenderContext -->

## When to use
Use this skill when adding new web pages, REST API endpoints, URL path parameters (`:id`, `{param}`), form submission handlers, or action callbacks inside modular route files in `src/routes/`.

## Prerequisites
- A NovaCPP project with `src/main.cpp` and `src/routes/`.
- Server initialized with `np::NovaBuilder`.

## Quick start
Keep `src/main.cpp` thin and register routes in `src/routes/`:

**1. Route module (`src/routes/ApiRoutes.cpp`):**
```cpp
#include "routes/ApiRoutes.hpp"

void registerApiRoutes(np::NovaBuilder& app) {
    // Native REST JSON API
    app.json("/api/status", [](const httplib::Request&) -> np::JsonResponse {
        return np::JsonResponse::ok(R"({"status":"online","version":"4.0.1"})");
    });
}
```

**2. Page route module (`src/routes/PageRoutes.cpp`):**
```cpp
#include "routes/PageRoutes.hpp"
#include "pages/HomePage.hpp"
#include "pages/UserProfilePage.hpp"

void registerPageRoutes(np::NovaBuilder& app) {
    app.route("/", renderHomePage);
    app.route("/users/:id", renderUserProfilePage);
}
```

**3. Wire in `src/main.cpp`:**
```cpp
registerPageRoutes(app);
registerApiRoutes(app);
app.listen(port);
```
Full compilable source available in [`assets/route_example.cpp`](assets/route_example.cpp).

## Steps
1. **Adding an HTML SPA Route**:
   Create the page in `src/pages/<Name>Page.hpp` + `.cpp` and register it in `src/routes/PageRoutes.cpp`:
   ```cpp
   app.route("/about", renderAboutPage);
   ```
2. **Adding URL Path Parameters**:
   NovaCPP supports both colon-syntax (`:id`) and brace-syntax (`{id}`):
   ```cpp
   app.route("/posts/:id", renderPostPage);
   // Inside src/pages/PostPage.cpp:
   // std::string id = params.count("id") ? np::escapeHtml(params.at("id")) : "0";
   ```
3. **Adding a Native REST API Endpoint**:
   Register in `src/routes/ApiRoutes.cpp` (or `src/routes/<Domain>Routes.cpp`) using `app.json(path, callback)`:
   ```cpp
   app.json("/api/v1/metrics", [](const httplib::Request&) -> np::JsonResponse {
       return np::JsonResponse::ok(R"({"cpu_percent": 14.2, "memory_mb": 28})");
   });
   ```
   For HTTP method-restricted JSON APIs:
   ```cpp
   app.json("/api/v1/login", "POST", [](const httplib::Request& req) -> np::JsonResponse {
       if (req.body.find("token") != std::string::npos) {
           return np::JsonResponse::ok(R"({"authenticated":true})");
       }
       return np::JsonResponse::unauthorized(R"({"error":"Invalid token"})");
   });
   ```
4. **Convenience Verbs**:
   Use `app.get(...)`, `app.post(...)`, `app.put(...)`, `app.del(...)` for raw HTTP endpoints.
5. **Form Submission Handlers**:
   Register form handlers inside your page rendering function in `src/pages/` using `np.onForm`:
   ```cpp
   np.onForm("submit_feedback", [](const std::map<std::string, std::string>& data) {
       std::string comment = data.count("comment") ? data.at("comment") : "";
       // Delegate persistence to src/backend/
   });
   ```

## Rules
- MUST place route registrations in `src/routes/<Domain>Routes.hpp` + `.cpp` and invoke `register<Domain>Routes(app)` from `src/main.cpp`.
- MUST register all routes before calling `app.listen(port);`.
- MUST use `np::JsonResponse` status factories (`ok`, `created`, `badRequest`, `unauthorized`, `notFound`, `internalError`).
- MUST validate existence of path parameters using `params.count(key)` before accessing.
- NEVER block the HTTP request thread with long computations; use `np::WorkerPool::defaultPool()`.
- NEVER concatenate user input into HTML without `np::escapeHtml(...)` or JSON without `np::escapeJsonString(...)`.

## Common mistakes
| Symptom | Cause | Fix |
|---|---|---|
| 404 for registered route | Route registered after `app.listen()` or `register*Routes(app)` not called in `main.cpp` | Call `register*Routes(app)` in `src/main.cpp` before `app.listen(port)` |
| Empty form data map | Client POST omitted `Content-Type: application/json` or form-urlencoded | Verify client request includes standard content type headers |
| Exception on path parameter | Missing key accessed directly via `params.at("key")` | Check `if (params.count("key"))` or provide a default fallback |

## Verify
Test newly added endpoints:
```bash
curl -i http://localhost:8080/api/status
```
Expect HTTP 200 with `Content-Type: application/json`.

## Go deeper
- [`references/routing-api.md`](references/routing-api.md): Complete list of `JsonResponse` factory methods and raw server route accessors.
