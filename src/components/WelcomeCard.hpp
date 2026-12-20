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
        int val = starterCounter().get();
        np << R"html(<div class="bento-card col-6 nova-starter-card nova-animate-in nova-delay-3" style="display:flex; flex-direction:column; justify-content:space-between; gap:18px;">
            <div>
                <span class="badge badge-blue" style="margin-bottom:10px; display:inline-block;">LIVE C++17 REACTIVITY</span>
                <h3 style="margin:0 0 6px 0; font-size:1.2rem;">Surgical DOM Counter</h3>
                <p style="margin:0; color:var(--text-secondary); font-size:0.92rem;">
                    Powered by session-isolated <code>np::State&lt;int&gt;</code>. Clicking updates only this card in microseconds — zero JSON APIs.
                </p>
            </div>
            <div class="nova-counter-box">
                <span style="color:var(--text-secondary); font-size:0.92rem; font-weight:500;">Current Value</span>
                <strong class="nova-counter-value">)html"
           << std::to_string(val)
           << R"html(</strong>
            </div>
            <div class="nova-action-row">
                <button class="btn-primary" nova-click="inc" nova-target="welcome-card">+ Increment</button>
                <button class="btn-secondary" nova-click="dec" nova-target="welcome-card">&minus; Decrement</button>
                <button class="btn-secondary" nova-click="reset" nova-target="welcome-card">Reset</button>
            </div>
        </div>)html";
    }
};
