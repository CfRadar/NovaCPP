#pragma once
// [STARTER-EXAMPLE] Replace or remove this file when building your own app.
#include "novacpp/html.hpp"
#include "novacpp/state.hpp"
#include <string>

inline np::State<int>& starterCounter() {
    static np::State<int> s_count(0);
    return s_count;
}

class WelcomeCard : public np::Component {
public:
    WelcomeCard() : Component("welcome-card") {}

    void render(np::RenderContext& np) override {
        std::string valStr = std::to_string(starterCounter().get());
        np << R"html(<div class="bento-card col-6 nova-starter-card nova-animate-in nova-delay-3" nova-signals='{"val":)html"
           << valStr
           << R"html(}' style="display:flex; flex-direction:column; justify-content:space-between; gap:18px;">
            <div>
                <span class="badge badge-blue" style="margin-bottom:10px; display:inline-block;">0MS OPTIMISTIC + C++17 STATE</span>
                <h3 style="margin:0 0 6px 0; font-size:1.2rem;">Surgical DOM Counter</h3>
                <p style="margin:0; color:var(--text-secondary); font-size:0.92rem;">
                    Updates at 0ms via <code>nova-optimistic</code> and syncs with session-isolated <code>np::State&lt;int&gt;</code> — zero JSON APIs.
                </p>
            </div>
            <div class="nova-counter-box">
                <span style="color:var(--text-secondary); font-size:0.92rem; font-weight:500;">Current Value</span>
                <strong class="nova-counter-value" nova-text="val">)html"
           << valStr
           << R"html(</strong>
            </div>
            <div class="nova-action-row">
                <button class="btn-primary" nova-click="inc" nova-target="welcome-card" nova-optimistic="val = val + 1">+ Increment</button>
                <button class="btn-secondary" nova-click="dec" nova-target="welcome-card" nova-optimistic="val = val - 1">&minus; Decrement</button>
                <button class="btn-secondary" nova-click="reset" nova-target="welcome-card" nova-optimistic="val = 0">Reset</button>
            </div>
        </div>)html";
    }
};
