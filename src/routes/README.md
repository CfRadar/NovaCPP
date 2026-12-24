# NovaCPP Route Modules

Group HTML SPA routes (`app.route(...)`) and native REST JSON endpoints (`app.json(...)`) by domain in this directory (e.g., `AppRoutes.{hpp,cpp}`, `AuthRoutes.{hpp,cpp}`, `ApiRoutes.{hpp,cpp}`).

- Export a `void register<Domain>Routes(np::NovaBuilder& app)` function and call it from `src/main.cpp` before `app.listen(port)`.
- CMake automatically discovers every `.cpp` file added here via `CONFIGURE_DEPENDS` — no manual `CMakeLists.txt` edits required.
