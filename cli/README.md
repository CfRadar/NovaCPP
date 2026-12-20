# create-novacpp

The official CLI scaffolder for **[NovaCPP](https://github.com/CfRadar/NovaCPP)** — a full-stack ISO C++17 web and agentic AI framework.

NovaCPP compiles your reactive UI, HTTP/REST server, Adaptive SQL database layer (SQLite WAL, PostgreSQL, MySQL/MariaDB, ODBC), and Pregel AI agent workflows into a **single native binary** with zero JSON serialization overhead. Every scaffolded project also ships with **22 built-in AI Agent Skills** for Google Antigravity, Claude Code, Cursor, Codex, GitHub Copilot, and Windsurf.

- **Documentation:** [nova-documentation.vercel.app](https://nova-documentation.vercel.app/)
- **Source Code:** [github.com/CfRadar/NovaCPP](https://github.com/CfRadar/NovaCPP)

---

## Quickstart

Create a new modular NovaCPP application in seconds:

```bash
npx create-novacpp@latest my-app
cd my-app
```

Launch the hot-reloading development server:

```bash
npm run dev
```

Or on Windows PowerShell:

```powershell
.\nova.bat dev
```

The dev server starts on `http://localhost:8080` with fast incremental C++17 rebuilds, CSS hot-swapping, and Fast Refresh over SSE.

---

## Modular Project Layout

CMake automatically discovers every `.cpp` file added to `src/` via `CONFIGURE_DEPENDS` — no manual `CMakeLists.txt` edits required:

```text
my-app/
├── CMakeLists.txt              # Auto-discovers all src/**/*.cpp
├── Dockerfile                  # Hardened 3-stage Node 22 + Debian slim build
├── src/
│   ├── main.cpp                # Thin composition root
│   ├── components/             # Reusable np::Component cards (1 per file)
│   ├── pages/                  # Full page views (1 per file)
│   ├── routes/                 # Page & REST JSON route modules
│   └── backend/                # Adaptive SQL (Database.*), Auth.*, domain services
├── render/                     # Client runtime (nova.js, styles.css) & esbuild vendor dist/
└── novacpp/                    # Core C++17 framework headers
```

---

## In-Framework AI Agent Skills System

Every scaffolded project includes canonical agent adapters so AI coding assistants generate idiomatic, compiling, multi-file C++17 on the first try:

```bash
# Auto-detect your editor and install agent adapters
npx create-novacpp agent install

# Install explicitly for specific assistants (antigravity, claude, cursor, copilot, windsurf, all)
npx create-novacpp agent install --agent all

# Validate installed skill integrity
npx create-novacpp agent doctor

# List configured agent adapters
npx create-novacpp agent list
```

### Supported AI Assistants

| Assistant | Config Location |
|---|---|
| **Google Antigravity** | `.agent/skills/`, `.agents/skills/`, `.agent/rules/nova.md` |
| **Claude Code** | `.claude/skills/`, `CLAUDE.md` |
| **Cursor** | `.cursor/rules/*.mdc` |
| **OpenAI Codex CLI** | `AGENTS.md` |
| **GitHub Copilot** | `.github/copilot-instructions.md` |
| **Windsurf** | `.windsurf/rules/*.md` |

---

## Core Framework Features

- **No-API Monolith Architecture:** Reactive UI components (`np::Component`) and session-isolated state (`np::State<T>`) run in the same C++17 process with ~3.5 KB gzip client runtime (`nova.js`).
- **Adaptive SQL Engine:** Zero-config embedded SQLite WAL out of the box, plus opt-in native PostgreSQL (`libpq`), MySQL/MariaDB, and ODBC drivers behind a health-checked RAII `ConnectionPool`.
- **Standard npm Ecosystem:** Install any browser npm package via `npm install`; NovaCPP pre-bundles it automatically with `esbuild` and import maps.
- **NovaGraph Agentic AI Runtime:** Native Pregel cyclic `StateGraph`, WAL checkpointing with time-travel, Human-in-the-Loop breakpoints, MCP tool integration, and AVX2/SSE2 SIMD vector RAG.
- **Cloud-Native Production Ready:** Built-in `/healthz` and `/readyz` probes, graceful `SIGTERM` drain, Redis distributed sessions, and a hardened 3-stage Docker build.

---

## License

NovaCPP and `create-novacpp` are [MIT licensed](https://github.com/CfRadar/NovaCPP/blob/main/LICENSE).
