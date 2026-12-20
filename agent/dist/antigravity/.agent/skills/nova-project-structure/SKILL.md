---
name: nova-project-structure
description: >-
  Organize files, architectural layers, components, pages, routes, and backend services in a NovaCPP application.
  Use when the user asks where to place files, how to organize multi-file code, how to separate
  server vs UI concerns, or how to follow the NovaCPP modular monolith pattern. Not for writing
  routes (see nova-routing-and-handlers) or writing components (see nova-ui-rendering).
license: MIT
compatibility: Requires a NovaCPP project with C++17 compiler (MSVC 2022, GCC 11+, Clang 13+).
metadata:
  nova-version: ">=4.0.0"
  author: novacpp-core-team
  version: "2.0.0"
---

# NovaCPP Project Structure & Modular Monolith Architecture

<!-- symbols: NovaBuilder, RenderContext, Component -->

## When to use
Use this skill whenever creating new features, adding pages, components, routes, or backend services, or deciding how to split C++ files across the NovaCPP project tree.

## Prerequisites
- A scaffolded NovaCPP project (`nova-getting-started`).

## Quick start
```text
my-app/
├── CMakeLists.txt              # Auto-discovers all src/**/*.cpp via CONFIGURE_DEPENDS
├── nova.bat / nova.sh          # Cross-platform build & dev runners
├── .env                        # Runtime configuration (PORT, DATABASE_URL, REDIS_URL)
├── novacpp/                    # Core framework headers (html.hpp, sql.hpp, graph.hpp, ...)
├── src/
│   ├── main.cpp                # Thin composition root ONLY (env -> db -> auth -> routes -> listen)
│   ├── components/             # Reusable np::Component subclasses (1 component per file)
│   │   └── WelcomeCard.hpp     # [STARTER-EXAMPLE] Clear/replace when building a new app
│   ├── pages/                  # Full page render functions composing components (1 page per file)
│   │   └── HomePage.hpp / .cpp # [STARTER-EXAMPLE] Clear/replace when building a new app
│   ├── routes/                 # Route & REST API registration grouped by domain
│   │   └── AppRoutes.hpp / .cpp# [STARTER-EXAMPLE] Clear/replace when building a new app
│   ├── backend/                # Core DB/Auth + domain services & AI agents (zero HTML)
│   │   ├── Database.hpp / .cpp
│   │   └── Auth.hpp / .cpp
│   ├── frontend/
│   │   └── App.cpp             # Minimal frontend index shim
│   └── assets/                 # Static images, logos, fonts served under /assets/
├── render/                     # Client runtime (nova.js, styles.css) & esbuild vendor dist/
└── data/                       # Embedded SQLite WAL database storage directory
```

## Steps
1. **Keep `src/main.cpp` as a Thin Composition Root**:
   `src/main.cpp` should ONLY boot services and wire route modules:
   - `np::loadEnv(".env");`
   - `Database::connect();` + schema creation
   - `Auth::initializeSessions();`
   - `registerPageRoutes(app);` / `registerApiRoutes(app);` / `register<Domain>Routes(app);`
   - `app.listen(port);`
2. **Place Reusable Widgets in `src/components/`**:
   - Create one `.hpp` (or `.hpp` + `.cpp`) file per `np::Component` subclass (e.g., `src/components/InvoiceCard.hpp`).
   - Use clean `src/`-relative includes: `#include "novacpp/html.hpp"`, `#include "backend/Database.hpp"`.
3. **Place Page Views in `src/pages/`**:
   - Create one `.hpp` + `.cpp` pair per page (e.g., `src/pages/DashboardPage.hpp` and `src/pages/DashboardPage.cpp`).
   - Instantiate components as `static` or `std::shared_ptr`, register page click/form handlers, and compose the `.bento-grid`.
4. **Place Route Wiring in `src/routes/`**:
   - Group related HTML routes and JSON REST endpoints in `src/routes/<Domain>Routes.hpp` + `.cpp` exporting `void register<Domain>Routes(np::NovaBuilder& app)`.
   - Call `register<Domain>Routes(app);` from `src/main.cpp`.
5. **Place Data & Domain Logic in `src/backend/`**:
   - Put SQL repositories, authentication helpers, external HTTP clients, and `NovaGraph` workflows in `src/backend/<Domain>Service.hpp` + `.cpp`.
   - Keep `src/backend/` completely free of HTML markup.
6. **Automatic Compilation (No Manual CMake Edits)**:
   - `CMakeLists.txt` uses `file(GLOB_RECURSE NOVACPP_APP_SOURCES CONFIGURE_DEPENDS ...)` across `src/components/`, `src/pages/`, `src/routes/`, and `src/backend/`, and adds `src/` to `target_include_directories`. Any new `.cpp` file is compiled automatically on the next build or HMR save.

## Rules
- MUST clear/replace all `// [STARTER-EXAMPLE]` placeholder files (`WelcomeCard.hpp`, `HomePage.{hpp,cpp}`, `AppRoutes.{hpp,cpp}`) first when building a brand-new user application on a fresh scaffold (preserve `src/backend/Database.*` and `src/backend/Auth.*`).
- MUST split every new feature into its proper folders (`src/components/`, `src/pages/`, `src/routes/`, `src/backend/`).
- MUST keep `src/main.cpp` and `src/frontend/App.cpp` short — NEVER dump multiple pages, components, or SQL queries into a single file.
- MUST use `src/`-relative includes (`#include "components/..."`, `#include "pages/..."`, `#include "routes/..."`, `#include "backend/..."`) instead of deep `../../` chains.
- NEVER write raw SQL queries directly inside UI component `render()` methods; delegate to `src/backend/`.
- NEVER create secondary `NovaBuilder` server instances; maintain a single monolithic server.

## Common mistakes
| Symptom | Cause | Fix |
|---|---|---|
| Everything dumped into `App.cpp` or `main.cpp` | Ignored modular `src/` folders | Split into `src/components/<Name>.hpp`, `src/pages/<Name>Page.cpp`, `src/routes/<Domain>Routes.cpp`, `src/backend/<Domain>Service.cpp` |
| Circular `#include` dependencies | Backend includes UI pages | Keep `src/backend/` agnostic of `src/pages/` and `src/components/`; pass plain structs or maps |
| Multiple definition linker error (`LNK2005`) | Non-inline free functions defined in `.hpp` | Put function implementations in `.cpp` files or mark tiny header helpers `inline` |
| SQLite database not found | Relative path points outside working directory | Use `DATABASE_URL` or default `./data/nova.db` |

## Verify
Check project layout and build cleanly:
```bash
cmake --build build --target NovaCPP --parallel
```

## Go deeper
- [`references/monolith-architecture.md`](references/monolith-architecture.md): Deep dive into shared-memory in-process execution benefits over microservices.
