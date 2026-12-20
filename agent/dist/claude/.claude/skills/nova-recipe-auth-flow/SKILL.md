---
name: nova-recipe-auth-flow
description: >-
  Implement a complete full-stack authentication flow with signup, login, session cookies, and route guards in NovaCPP.
  Use when the user asks to build an end-to-end authentication system, user registration, credential check, or protected dashboard
  in a Nova project.
license: MIT
compatibility: Requires a NovaCPP project with C++17 compiler (MSVC 2022, GCC 11+, Clang 13+).
metadata:
  nova-version: ">=4.0.0"
  author: novacpp-core-team
  version: "2.0.0"
---

# NovaCPP End-to-End Recipe: Full Authentication & Role Flow

<!-- symbols: Auth, Database, RenderContext, NovaBuilder, SQLiteConnection -->

## When to use
Use this recipe when building multi-user accounts, credential registration, sign-in forms, cookie-based session tracking, and protected dashboards in NovaCPP.

## Prerequisites
- Working knowledge of:
  - [`nova-project-structure`](../nova-project-structure/SKILL.md): Multi-file folder boundaries.
  - [`nova-auth`](../nova-auth/SKILL.md): `Auth::registerUser`, `Auth::login`, `Auth::isAuthenticated`, `Auth::getCurrentUser`, `Auth::hasRole`, `Auth::logout`.
  - [`nova-sessions-state`](../nova-sessions-state/SKILL.md): Per-user session isolation (`np::State<T>` and `np::Context::current_session_id`).
  - [`nova-routing-and-handlers`](../nova-routing-and-handlers/SKILL.md): Modular route registration in `src/routes/`.

## Quick start
Organize auth cleanly across modular files:
1. **`src/components/LoginCard.hpp`** — Login form component (`nova-form="do_login"`).
2. **`src/pages/LoginPage.hpp` + `.cpp`** — Renders `LoginCard` and registers `np.onForm("do_login", ...)`.
3. **`src/pages/DashboardPage.hpp` + `.cpp`** — Checks `Auth::isAuthenticated(sid)` and renders user-specific data.
4. **`src/routes/AuthRoutes.hpp` + `.cpp`** — Registers `/login` and `/dashboard`, wired from `src/main.cpp`.

## Steps
1. **Initialize Auth Subsystem (`src/main.cpp`)**:
   Invoke `Auth::initializeSessions();` right after `Database::connect();`:
   ```cpp
   Database::connect();
   Auth::initializeSessions();
   registerAuthRoutes(app);
   ```
2. **Create Login Component (`src/components/LoginCard.hpp`)**:
   ```cpp
   #pragma once
   #include "novacpp/html.hpp"
   #include "novacpp/state.hpp"

   inline np::State<std::string>& authStatusMsg() {
       static np::State<std::string> s_msg("");
       return s_msg;
   }

   class LoginCard : public np::Component {
   public:
       LoginCard() : Component("login-card") {}
       void render(np::RenderContext& np) override {
           np << "<div class='bento-card col-6'>"
              << "  <h2>Sign In</h2>"
              << "  <form nova-form='do_login' nova-target='login-card'>"
              << "    <input name='user' placeholder='Username' required />"
              << "    <input type='password' name='pass' placeholder='Password' required />"
              << "    <button type='submit' class='btn-primary'>Login</button>"
              << "  </form>"
              << "  <p>" << np::escapeHtml(authStatusMsg().get()) << "</p>"
              << "</div>";
       }
   };
   ```
3. **Register Login & Logout Handlers (`src/pages/LoginPage.cpp`)**:
   ```cpp
   #include "pages/LoginPage.hpp"
   #include "components/LoginCard.hpp"
   #include "backend/Auth.hpp"

   static LoginCard g_loginCard;

   void renderLoginPage(np::RenderContext& np) {
       np.onForm("do_login", [](const std::map<std::string, std::string>& data) {
           std::string user = data.count("user") ? data.at("user") : "";
           std::string pass = data.count("pass") ? data.at("pass") : "";
           std::string sid  = np::Context::current_session_id;
           if (Auth::login(user, pass, sid)) {
               authStatusMsg() = "Signed in as " + user;
           } else {
               authStatusMsg() = "Invalid credentials.";
           }
       });
       np << "<div class='bento-grid'>";
       np.renderComponent(g_loginCard);
       np << "</div>";
   }
   ```
4. **Guard Protected Dashboard (`src/pages/DashboardPage.cpp`)**:
   ```cpp
   #include "pages/DashboardPage.hpp"
   #include "backend/Auth.hpp"

   void renderDashboardPage(np::RenderContext& np) {
       std::string sid = np::Context::current_session_id;
       if (!Auth::isAuthenticated(sid)) {
           np << "<div class='bento-card col-12'><h2>401 Unauthorized</h2><a href='/login' nova-link>Sign In</a></div>";
           return;
       }
       np.onClick("do_logout", []() {
           Auth::logout(np::Context::current_session_id);
       });
       std::string user = np::escapeHtml(Auth::getCurrentUser(sid));
       np << "<div class='bento-card col-12'><h1>Welcome, " << user << "</h1>"
          << "<button nova-click='do_logout'>Sign Out</button></div>";
   }
   ```
5. **Enforce Role-Based Access (RBAC)**:
   ```cpp
   if (!Auth::hasRole(sid, "admin")) {
       np << "<div class='bento-card col-12'><h2>403 Forbidden: Admin privileges required</h2></div>";
       return;
   }
   ```

## Rules
- MUST split login UI, protected pages, and route registrations across `src/components/`, `src/pages/`, and `src/routes/`.
- MUST initialize `Auth::initializeSessions();` in `src/main.cpp` before `app.listen(port)`.
- MUST store per-user state in `np::State<T>` or SQL (NEVER in plain global C++ variables).
- ALWAYS escape `Auth::getCurrentUser(sid)` with `np::escapeHtml(...)` before rendering.
- NEVER pass passwords via GET query strings; always use POST form handlers (`nova-form`).

## Common mistakes
| Symptom | Cause | Fix |
|---|---|---|
| User remains unauthenticated after login | Session ID mismatch | Pass `np::Context::current_session_id` to `Auth::login` |
| One user sees another user's username | Used plain `static std::string` instead of `np::State<std::string>` | Always use `np::State<T>` or `Auth::getCurrentUser(sid)` |
| Admin page accessible to standard users | Checked `isAuthenticated` instead of `hasRole` | Check `Auth::hasRole(sid, "admin")` for privileged views |

## Verify
Verify guarded route response:
```bash
curl -i http://localhost:8080/dashboard
```

## Go deeper
- [`references/auth-lifecycle.md`](references/auth-lifecycle.md): Complete HTTP cookie lifecycle, cryptographic token signing, and session revocation.
