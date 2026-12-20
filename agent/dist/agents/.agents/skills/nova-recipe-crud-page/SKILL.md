---
name: nova-recipe-crud-page
description: >-
  Build an interactive full-stack CRUD entity management interface with Bento Grid cards and surgical swaps in NovaCPP.
  Use when the user asks to create an entity management page, a table with add/edit/delete operations, or a database-backed
  CRUD view in a Nova project.
license: MIT
compatibility: Requires a NovaCPP project with C++17 compiler (MSVC 2022, GCC 11+, Clang 13+).
metadata:
  nova-version: ">=4.0.0"
  author: novacpp-core-team
  version: "2.0.0"
---

# NovaCPP End-to-End Recipe: Interactive CRUD Management Page

<!-- symbols: Database, Component, RenderContext, NovaBuilder, SQLiteConnection -->

## When to use
Use this recipe when creating a complete create, read, update, and delete (CRUD) management dashboard or table view with surgical DOM replacement in NovaCPP.

## Prerequisites
- Working knowledge of:
  - [`nova-project-structure`](../nova-project-structure/SKILL.md): Multi-file folder boundaries.
  - [`nova-database`](../nova-database/SKILL.md): Parameterized Adaptive SQL queries.
  - [`nova-routing-and-handlers`](../nova-routing-and-handlers/SKILL.md): Route and form registration.
  - [`nova-ui-rendering`](../nova-ui-rendering/SKILL.md): Bento card component layout.
  - [`nova-browser-client`](../nova-browser-client/SKILL.md): `nova-target`, `nova-form`, and `nova-click` DOM wiring.

## Quick start
Split every CRUD feature across four modular files:
1. **`src/backend/ProjectsRepo.hpp`** — SQL schema + CRUD queries (no HTML).
2. **`src/components/ProjectsCard.hpp`** — Reusable `np::Component` rendering the table and form.
3. **`src/pages/ProjectsPage.hpp` + `.cpp`** — Mounts `ProjectsCard` and registers `np.onForm` / `np.onClick`.
4. **`src/routes/ProjectRoutes.hpp` + `.cpp`** — Registers `/projects` and is called from `src/main.cpp`.

## Steps
1. **Repository (`src/backend/ProjectsRepo.hpp`)**:
   ```cpp
   #pragma once
   #include "backend/Database.hpp"
   #include <map>
   #include <string>
   #include <vector>

   class ProjectsRepo {
   public:
       static void initSchema() {
           Database::execute(
               "CREATE TABLE IF NOT EXISTS projects ("
               "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
               "  name TEXT NOT NULL"
               ");"
           );
       }
       static std::vector<std::map<std::string, std::string>> listAll() {
           return Database::query("SELECT id, name FROM projects ORDER BY id DESC;");
       }
       static void create(const std::string& name) {
           if (!name.empty()) {
               Database::execute("INSERT INTO projects (name) VALUES (?);", name);
           }
       }
       static void removeById(const std::string& id) {
           if (!id.empty()) {
               Database::execute("DELETE FROM projects WHERE id = ?;", id);
           }
       }
   };
   ```

2. **Component (`src/components/ProjectsCard.hpp`)**:
   ```cpp
   #pragma once
   #include "novacpp/html.hpp"
   #include "backend/ProjectsRepo.hpp"

   class ProjectsCard : public np::Component {
   public:
       ProjectsCard() : Component("projects-card") {}

       void render(np::RenderContext& np) override {
           auto rows = ProjectsRepo::listAll();
           np << "<div class='bento-card col-12'>"
              << "  <h3>Projects</h3>"
              << "  <form nova-form='create_project' nova-target='projects-card'>"
              << "    <input name='name' placeholder='Project name' required />"
              << "    <button type='submit' class='btn-primary'>Add</button>"
              << "  </form>"
              << "  <ul>";
           for (const auto& r : rows) {
               std::string id = np::escapeHtml(r.at("id"));
               std::string name = np::escapeHtml(r.at("name"));
               np << "<li>" << name
                  << " <button nova-click='delete_project_" << id << "' nova-target='projects-card'>Delete</button>"
                  << "</li>";
           }
           np << "  </ul></div>";
       }
   };
   ```

3. **Page (`src/pages/ProjectsPage.cpp`)**:
   ```cpp
   #include "pages/ProjectsPage.hpp"
   #include "components/ProjectsCard.hpp"
   #include "backend/ProjectsRepo.hpp"

   static ProjectsCard g_projectsCard;

   void renderProjectsPage(np::RenderContext& np) {
       np.onForm("create_project", [](const std::map<std::string, std::string>& data) {
           if (data.count("name")) ProjectsRepo::create(data.at("name"));
       });
       for (const auto& r : ProjectsRepo::listAll()) {
           std::string id = r.at("id");
           np.onClick("delete_project_" + id, [id]() {
               ProjectsRepo::removeById(id);
           });
       }
       np << "<div class='bento-grid'>";
       np.renderComponent(g_projectsCard);
       np << "</div>";
   }
   ```

4. **Route Wiring (`src/routes/ProjectRoutes.cpp` -> `src/main.cpp`)**:
   ```cpp
   #include "routes/ProjectRoutes.hpp"
   #include "pages/ProjectsPage.hpp"
   #include "backend/ProjectsRepo.hpp"

   void registerProjectRoutes(np::NovaBuilder& app) {
       ProjectsRepo::initSchema();
       app.route("/projects", renderProjectsPage);
   }
   ```
   Call `registerProjectRoutes(app);` from `src/main.cpp` before `app.listen(port)`.

## Rules
- MUST split CRUD features across `src/backend/`, `src/components/`, `src/pages/`, and `src/routes/`.
- MUST implement `void render(np::RenderContext& np) override` (never `std::string render()`).
- MUST allocate components in static or shared storage (`static ProjectsCard g_card` or `std::shared_ptr<ProjectsCard>`).
- MUST use parameterized queries (`Database::execute("... ?", val)`) and escape all rendered values with `np::escapeHtml(...)`.
- NEVER reload the full page for item mutations; use `nova-target="projects-card"` for surgical swaps.

## Common mistakes
| Symptom | Cause | Fix |
|---|---|---|
| Crash with `std::logic_error` on route | Component allocated on stack inside page function | Declare `static ProjectsCard g_projectsCard;` at file scope |
| Form does not update component | Missing `nova-target` or mismatched `nova-form` name | Match `<form nova-form="create_project" nova-target="projects-card">` with `np.onForm("create_project", ...)` |
| SQL or XSS injection | Unescaped strings in SQL or HTML | Use `?` parameters in `Database::execute` and `np::escapeHtml(...)` in HTML |

## Verify
Build and test the CRUD route:
```bash
cmake --build build --target NovaCPP --parallel
curl -i http://localhost:8080/projects
```

## Go deeper
- [`references/crud-architecture.md`](references/crud-architecture.md): Entity lifecycle, relational joins, and transactional consistency in NovaCPP.
