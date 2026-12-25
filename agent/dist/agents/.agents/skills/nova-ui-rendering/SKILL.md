---
name: nova-ui-rendering
description: >-
  Build modular, reactive, anti-slop UI components, responsive phone+desktop layouts, and page views in NovaCPP.
  Use when the user asks to render components, design a layout, update HTML views,
  or build UI elements in src/components/ and src/pages/. Not for client wire protocol (see nova-browser-client) or routing (see nova-routing-and-handlers).
license: MIT
compatibility: Requires a NovaCPP project with C++17 compiler (MSVC 2022, GCC 11+, Clang 13+).
metadata:
  nova-version: ">=5.0.0"
  author: novacpp-core-team
  version: "2.1.0"
---

# NovaCPP UI Component Rendering & Bento Grid

<!-- symbols: Component, RenderContext, NovaBuilder -->

## When to use
Use this skill when creating reusable `np::Component` widgets in `src/components/`, building page views in `src/pages/`, writing HTML markup with stream operators (`np << "..."`), or laying out responsive 12-column Bento Grids.

## Prerequisites
- A NovaCPP project following `nova-project-structure` (`src/components/` and `src/pages/`).
- Understanding of the component lifetime invariant.

## Quick start
Split the reusable component and the page that mounts it into separate files:

**1. Component (`src/components/CounterCard.hpp`):**
```cpp
#pragma once
#include "novacpp/html.hpp"
#include "novacpp/state.hpp"
#include <string>

inline np::State<int>& appCounterState() {
    static np::State<int> s_counter(0);
    return s_counter;
}

class CounterCard : public np::Component {
public:
    CounterCard() : Component("counter-card") {}

    void render(np::RenderContext& np) override {
        np << "<div class='bento-card col-6'>"
           << "  <h3>Reactive Counter</h3>"
           << "  <p>Count: <strong>" << std::to_string(appCounterState().get()) << "</strong></p>"
           << "  <button class='btn-primary' nova-click='inc' nova-target='counter-card'>+ Increment</button>"
           << "</div>";
    }
};
```

**2. Page (`src/pages/HomePage.cpp`):**
```cpp
#include "pages/HomePage.hpp"
#include "components/CounterCard.hpp"

// Safe Static Lifetime
static CounterCard g_counterCard;

void renderHomePage(np::RenderContext& np) {
    np.onClick("inc", []() {
        auto& c = appCounterState();
        c = c.get() + 1;
    });

    np << "<div class='bento-grid'>";
    np.renderComponent(g_counterCard);
    np << "</div>";
}
```
Full compilable source available in [`assets/component_example.cpp`](assets/component_example.cpp).

## Steps
1. **Create One File Per Component in `src/components/`**:
   Inherit from `np::Component` and provide a unique ID in the constructor (`src/components/MetricCard.hpp`):
   ```cpp
   #pragma once
   #include "novacpp/html.hpp"

   class MetricCard : public np::Component {
   public:
       MetricCard() : Component("metric-card") {}
       void render(np::RenderContext& np) override {
           np << "<div class='bento-card col-4'><h3>Active Users</h3><p>1,248</p></div>";
       }
   };
   ```
2. **Choose a Safe Lifetime Model in `src/pages/<Page>.cpp`**:
   - **Static / Global (Recommended for Shared UI)**:
     ```cpp
     static MetricCard g_metricCard;
     ```
   - **Heap-Allocated Shared Pointer (For Parameterized UI)**:
     ```cpp
     auto dynamicCard = std::make_shared<MetricCard>();
     np.renderComponent(dynamicCard); // Automatically registered to ServerContext
     ```
3. **Mount in the 12-Column Bento Grid**:
   Wrap components inside `<div class='bento-grid'>` using `col-12`, `col-6`, `col-4`, or `col-3`:
   ```cpp
   np << "<div class='bento-grid'>";
   np.renderComponent(g_metricCard);
   np << "</div>";
   ```
4. **Register Surgical Interactions**:
   In your page function, register matching click or form actions:
   ```cpp
   np.onClick("refresh_metrics", []() { /* update state */ });
   ```
5. **Single-File `.nova` Components & NovaUI Kit (v5.0)**:
   - Author `.nova` files in `src/components/` (`<cpp>`, `<template id="..." props="...">`, `{{ autoEscaped }}`, `@if`/`@for`, `<style scoped>`) — compiled automatically by the native C++17 `nova_compiler` (zero Node.js required) into `build/generated/*.nova.hpp`.
   - Scaffold accessible, 0ms-interactive NovaUI components with:
     ```bash
     npx create-novacpp add dialog tabs toast dropdown table
     ```

## Rules
- MUST place each reusable `np::Component` in its own file under `src/components/` and each page view in `src/pages/`.
- MUST assign a unique string ID to every component class constructor (`Component("unique-id")`).
- MUST design deliberately for **both Phone (`375px–430px`) and Desktop (`1280px–1440px`)** viewports: use `clamp()` headings, `min-width: 0` + `overflow-wrap: anywhere` on flex/grid children, `minmax(min(100%, 260px), 1fr)` grids, `100dvh`, `44×44px` mobile touch targets, and `16px` mobile inputs to prevent iOS zoom.
- NEVER ship generic "AI slop" defaults: no indigo/purple-on-slate gradients, no blurred hero orbs, no nested cards for every datum, no eyebrow pill spam, no raw emojis as UI icons, no fake pulsing status dots, no fabricated KPIs/testimonials, and no AI copy clichés (see `references/anti-slop-design-system.md`).
- NEVER instantiate `np::Component` as a local stack variable inside route functions (`void renderHome(...) { MyComp comp; ... }` is strictly forbidden).
- NEVER build user-supplied content directly into raw HTML without `np::escapeHtml(...)`.

## Common mistakes
| Symptom | Cause | Fix |
|---|---|---|
| Runtime crash / `std::logic_error` | Component instantiated on the local stack inside route function | Use `static MyComp g_comp;` or `std::make_shared<MyComp>()` |
| Horizontal scroll or clipped cards on phone | Fixed `px` widths or `repeat(auto-fill, minmax(280px, 1fr))` without `min(100%, ...)` | Use `minmax(min(100%, 260px), 1fr)`, `min-width: 0`, and `overflow-wrap: anywhere` |
| Long titles/URLs overflow flex container | Flex/grid child missing `min-width: 0` | Add `min-width: 0` on flex children and `text-wrap: balance` on headings |
| Page looks generic / "vibe-coded" | Default dark-slate + purple gradient + 3 equal cards + emoji buttons | Follow [`references/anti-slop-design-system.md`](references/anti-slop-design-system.md) |
| Clicking button reloads entire page | Missing `nova-target` attribute on trigger button | Add `nova-target="comp-id"` matching the component's unique ID |

## Verify
Compile and visually inspect the rendered page in a browser at **both Desktop (`1440×900`) and Phone (`390×844`)** viewports:
```bash
cmake --build build --target NovaCPP --parallel
```
Verify zero horizontal overflow (`document.documentElement.scrollWidth <= window.innerWidth`), clean text wrapping, >= 4.5:1 contrast, and crisp tap targets.

## Go deeper
- [`references/anti-slop-design-system.md`](references/anti-slop-design-system.md): Complete Anti-Slop Design Guardrails and Dual-Viewport Phone+Desktop Responsive Engineering playbook.
- [`references/component-lifetimes.md`](references/component-lifetimes.md): Complete guide to stack vs heap allocation, stack guards, and thread-local render builders.
