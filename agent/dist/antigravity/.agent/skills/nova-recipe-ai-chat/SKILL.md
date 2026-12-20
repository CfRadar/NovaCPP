---
name: nova-recipe-ai-chat
description: >-
  Build a real-time streaming AI chat interface with StateGraph orchestration and Server-Sent Events in NovaCPP.
  Use when the user asks to create an AI assistant, real-time streaming LLM chat, interactive agent workspace, or tool-calling chat
  in a Nova project.
license: MIT
compatibility: Requires a NovaCPP project with C++17 compiler (MSVC 2022, GCC 11+, Clang 13+).
metadata:
  nova-version: ">=4.0.0"
  author: novacpp-core-team
  version: "2.0.0"
---

# NovaCPP End-to-End Recipe: Real-Time Streaming AI Chat

<!-- symbols: StateGraph, StreamEmitter, SSEChannel, ToolRegistry, RenderContext -->

## When to use
Use this recipe when creating a conversational AI chat workspace with `StateGraph` orchestration, non-blocking worker execution, and SSE streaming in NovaCPP.

## Prerequisites
- Working knowledge of:
  - [`nova-project-structure`](../nova-project-structure/SKILL.md): Multi-file folder boundaries.
  - [`nova-state-graph`](../nova-state-graph/SKILL.md): Agent cyclic graph and nodes.
  - [`nova-streaming`](../nova-streaming/SKILL.md): Real-time SSE token transport.
  - [`nova-mcp-and-tools`](../nova-mcp-and-tools/SKILL.md): Exposing tools to LLMs.
  - [`nova-ui-rendering`](../nova-ui-rendering/SKILL.md): Bento card layout and chat bubbles.

## Quick start
Split the AI chat feature cleanly across layers:
1. **`src/backend/ChatAgent.hpp` + `.cpp`** — `StateGraph` definition and background invocation via `np::WorkerPool::defaultPool()`.
2. **`src/components/ChatWidget.hpp`** — Reusable `np::Component` rendering the chat history and prompt form.
3. **`src/pages/ChatPage.hpp` + `.cpp`** — Mounts `ChatWidget` and wires `np.onForm("send_message", ...)`.
4. **`src/routes/ChatRoutes.hpp` + `.cpp`** — Registers `/chat` and `/api/chat/stream`, called from `src/main.cpp`.

## Steps
1. **Define Agent State & Graph (`src/backend/ChatAgent.hpp`)**:
   ```cpp
   #pragma once
   #include "novacpp/graph.hpp"
   #include <string>
   #include <vector>

   struct AssistantState {
       std::string input;
       std::vector<std::string> thoughts;
       std::string reply;
   };

   inline auto buildChatGraph() {
       np::StateGraph<AssistantState> graph;
       graph.addNode("think", [](const AssistantState& in, AssistantState& out) {
           out = in;
           out.thoughts.push_back("Synthesizing context...");
           out.reply = "Processed: " + in.input;
       });
       graph.setEntryPoint("think");
       graph.addEdge("think", np::END);
       return graph.compile();
   }
   ```
2. **Create Chat Component (`src/components/ChatWidget.hpp`)**:
   ```cpp
   #pragma once
   #include "novacpp/html.hpp"

   class ChatWidget : public np::Component {
   public:
       ChatWidget() : Component("ai-chat-box") {}
       void render(np::RenderContext& np) override {
           np << "<div class='bento-card col-12'>"
              << "  <div id='chat-history'></div>"
              << "  <form nova-form='send_message' nova-target='ai-chat-box'>"
              << "    <input name='prompt' placeholder='Ask a question...' required />"
              << "    <button type='submit' class='btn-primary'>Send</button>"
              << "  </form>"
              << "</div>";
       }
   };
   ```
3. **Dispatch Graph Execution in Background Pool (`src/pages/ChatPage.cpp`)**:
   ```cpp
   #include "pages/ChatPage.hpp"
   #include "components/ChatWidget.hpp"
   #include "backend/ChatAgent.hpp"
   #include "novacpp/worker_pool.hpp"

   static ChatWidget g_chatWidget;

   void renderChatPage(np::RenderContext& np) {
       np.onForm("send_message", [](const std::map<std::string, std::string>& data) {
           std::string prompt = data.count("prompt") ? data.at("prompt") : "";
           np::WorkerPool::defaultPool().enqueue([prompt]() {
               auto agent = buildChatGraph();
               AssistantState state{prompt, {}, ""};
               agent.invoke(state);
           });
       });
       np << "<div class='bento-grid'>";
       np.renderComponent(g_chatWidget);
       np << "</div>";
   }
   ```
4. **Register Routes (`src/routes/ChatRoutes.cpp` -> `src/main.cpp`)**:
   Register `/chat` and `/api/chat/stream` in `registerChatRoutes(np::NovaBuilder& app)` and invoke it from `src/main.cpp`.

## Rules
- MUST split agent graph logic (`src/backend/`), chat UI (`src/components/`, `src/pages/`), and route wiring (`src/routes/`).
- MUST implement `void render(np::RenderContext& np) override` on all `np::Component` subclasses.
- MUST invoke the AI state graph inside `np::WorkerPool::defaultPool().enqueue(...)` to avoid blocking HTTP threads.
- NEVER expose private API keys in client-side HTML or templates.

## Common mistakes
| Symptom | Cause | Fix |
|---|---|---|
| Server unresponsive during AI generation | Graph invoked synchronously inside HTTP route | Enqueue execution with `np::WorkerPool::defaultPool().enqueue(...)` |
| Token chunks arrive all at once at the end | Server buffering HTTP response body | Set `X-Accel-Buffering: no` and flush after each chunk |
| Chat history resets on reload | Ephemeral memory without checkpointer | Attach `SQLiteCheckpointer` to the agent graph |

## Verify
Verify streaming chat output via curl:
```bash
curl -N http://localhost:8080/api/chat/stream
```

## Go deeper
- [`references/chat-architecture.md`](references/chat-architecture.md): Event loop topology, tool execution interleaving, and client hydration mechanics.
