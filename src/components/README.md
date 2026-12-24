# NovaCPP Modular UI Components

Place one reusable UI component per file in this directory — either as a C++17 header (`MyCard.hpp`) or as a native **`.nova` Single-File Component** (`MyCard.nova`, compiled automatically by `tools/nova_compiler.cpp` with zero Node.js required).

- Install accessible 0ms NovaUI components anytime:
  ```bash
  npx create-novacpp add dialog tabs toast dropdown table
  ```
- **Lifetime Safety Rule:** Never allocate `np::Component` on the local stack inside a route function; use `static MyComp g_comp;` or `std::make_shared<MyComp>()`.
- **Clean Includes:** Use `#include "novacpp/html.hpp"` and `#include "components/MyCard.hpp"` (CMake adds `src/` and `build/generated/` automatically).
