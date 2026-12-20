# NovaCPP Modular Pages

Place one full page view per `.hpp` / `.cpp` pair in this directory (e.g., `HomePage.hpp` + `HomePage.cpp`, `DashboardPage.hpp` + `DashboardPage.cpp`).

- Compose reusable `np::Component` subclasses from `src/components/` inside `<div class="bento-grid">`.
- Register page-specific `np.onClick(...)` and `np.onForm(...)` handlers inside your `render<Name>Page(np::RenderContext& np)` function.
- Wire the page into `src/routes/PageRoutes.cpp` (or a domain route file in `src/routes/`).
- `CMakeLists.txt` automatically discovers every `.cpp` file added here via `CONFIGURE_DEPENDS`.
