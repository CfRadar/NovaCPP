// [STARTER-EXAMPLE] Replace or remove this file when building your own app.
#include "pages/HomePage.hpp"
#include "components/WelcomeCard.hpp"

static WelcomeCard g_welcomeCard;

void renderHomePage(np::RenderContext& np) {
    np.onClick("inc", []() {
        auto& c = starterCounter();
        c = c.get() + 1;
    });
    np.onClick("dec", []() {
        auto& c = starterCounter();
        c = c.get() - 1;
    });
    np.onClick("reset", []() {
        starterCounter() = 0;
    });

    np << R"html(
    <div class="bento-grid nova-starter-grid">

        <!-- Top Navbar -->
        <header class="bento-card navbar-card nova-navbar col-12 nova-animate-in nova-delay-1">
            <div style="display:flex; align-items:center; gap:10px;">
                <img src="/assets/NovaCPP.png" alt="NovaCPP" style="height:30px; width:auto;" />
                <strong style="font-size:1.1rem; letter-spacing:-0.02em;">NovaCPP</strong>
                <span class="badge badge-mint">v5.0</span>
            </div>
            <nav class="nova-navbar-nav">
                <a href="https://nova-documentation.vercel.app/" target="_blank" rel="noopener" class="nova-nav-link">Docs</a>
                <a href="https://github.com/CfRadar/NovaCPP" target="_blank" rel="noopener" class="nova-nav-link">GitHub</a>
                <a href="https://www.npmjs.com/package/create-novacpp" target="_blank" rel="noopener" class="nova-nav-link">npm</a>
                <button type="button" class="theme-slider" onclick="window.toggleNovaTheme()" aria-label="Toggle light and dark theme" title="Toggle theme">
                    <span class="theme-slider-thumb"></span>
                    <span class="theme-slider-icon theme-slider-sun">
                        <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2"><circle cx="12" cy="12" r="5"/><path d="M12 1v2M12 21v2M4.22 4.22l1.42 1.42M18.36 18.36l1.42 1.42M1 12h2M21 12h2M4.22 19.78l1.42-1.42M18.36 5.64l1.42-1.42"/></svg>
                    </span>
                    <span class="theme-slider-icon theme-slider-moon">
                        <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2"><path d="M21 12.79A9 9 0 1 1 11.21 3 7 7 0 0 0 21 12.79z"/></svg>
                    </span>
                </button>
            </nav>
        </header>

        <!-- Hero Card -->
        <section class="bento-card hero-card nova-starter-card col-12 nova-animate-in nova-delay-2" style="padding:36px 32px;">
            <div class="hero-content" style="display:flex; justify-content:space-between; align-items:center; gap:28px; width:100%;">
                <div class="nova-hero-copy">
                    <span class="badge badge-lavender" style="margin-bottom:14px; display:inline-block;">ISO C++17 &middot; .NOVA SFCs &middot; 0MS SIGNALS &middot; ADAPTIVE SQL &middot; NOVAGRAPH AI</span>
                    <h1 style="margin:0 0 12px 0; font-size:2.4rem; line-height:1.15; letter-spacing:-0.03em;">
                        Your NovaCPP app is live.
                    </h1>
                    <p style="margin:0 0 22px 0; color:var(--text-secondary); font-size:1.05rem; max-width:640px; line-height:1.6;">
                        Full-stack reactive UI, native HTTP/REST backend, Adaptive SQL (SQLite WAL, PostgreSQL, MySQL, ODBC), and Pregel AI agents compiled into a single native binary.
                    </p>
                    <div class="nova-hero-cta" style="display:flex; gap:12px; flex-wrap:wrap; align-items:center;">
                        <a href="https://nova-documentation.vercel.app/" target="_blank" rel="noopener" class="btn-primary">Read Documentation &rarr;</a>
                        <a href="https://github.com/CfRadar/NovaCPP" target="_blank" rel="noopener" class="btn-secondary">View on GitHub</a>
                        <a href="https://www.npmjs.com/package/create-novacpp" target="_blank" rel="noopener" class="btn-secondary">npm: create-novacpp</a>
                    </div>
                </div>
                <div class="nova-logo-stage">
                    <img src="/assets/NovaCPP.png" alt="NovaCPP Logo" />
                </div>
            </div>
        </section>

        <!-- Interactive Starter Component (col-6) -->
    )html";

    np.renderComponent(g_welcomeCard);

    np << R"html(
        <!-- Modular Folder Guide (col-6) -->
        <div class="bento-card col-6 nova-starter-card nova-animate-in nova-delay-3" style="display:flex; flex-direction:column; justify-content:space-between; gap:16px;">
            <div>
                <span class="badge badge-peach" style="margin-bottom:10px; display:inline-block;">MODULAR PROJECT LAYOUT</span>
                <h3 style="margin:0 0 6px 0; font-size:1.2rem;">Start Building in Seconds</h3>
                <p style="margin:0; color:var(--text-secondary); font-size:0.92rem;">
                    CMake auto-discovers every <code>.cpp</code> file you add. Edit these files or prompt your AI coding agent to replace the starter cleanly:
                </p>
            </div>
            <div class="nova-folder-grid">
                <div class="nova-folder-tile">
                    <code>src/components/</code>
                    <div style="color:var(--text-secondary); margin-top:4px;">Reusable UI cards</div>
                </div>
                <div class="nova-folder-tile">
                    <code>src/pages/</code>
                    <div style="color:var(--text-secondary); margin-top:4px;">Full page views</div>
                </div>
                <div class="nova-folder-tile">
                    <code>src/routes/</code>
                    <div style="color:var(--text-secondary); margin-top:4px;">Page &amp; REST routes</div>
                </div>
                <div class="nova-folder-tile">
                    <code>src/backend/</code>
                    <div style="color:var(--text-secondary); margin-top:4px;">SQL, Auth &amp; AI logic</div>
                </div>
            </div>
        </div>

        <!-- Ecosystem Resource Links (3 x col-4) -->
        <a href="https://nova-documentation.vercel.app/" target="_blank" rel="noopener" class="bento-card col-4 nova-link-card nova-animate-in nova-delay-4">
            <span class="badge badge-blue">DOCUMENTATION</span>
            <h3 style="margin:4px 0 0 0; font-size:1.1rem;">Official Docs <span class="nova-link-arrow">&rarr;</span></h3>
            <p style="margin:0; color:var(--text-secondary); font-size:0.9rem; line-height:1.5;">
                Guides for reactive components, Adaptive SQL drivers, NovaGraph AI workflows, and cloud deployment.
            </p>
        </a>

        <a href="https://github.com/CfRadar/NovaCPP" target="_blank" rel="noopener" class="bento-card col-4 nova-link-card nova-animate-in nova-delay-5">
            <span class="badge badge-mint">OPEN SOURCE</span>
            <h3 style="margin:4px 0 0 0; font-size:1.1rem;">GitHub Repository <span class="nova-link-arrow">&rarr;</span></h3>
            <p style="margin:0; color:var(--text-secondary); font-size:0.9rem; line-height:1.5;">
                Explore the C++17 source code, submit issues, view benchmarks, or contribute on GitHub.
            </p>
        </a>

        <a href="https://www.npmjs.com/package/create-novacpp" target="_blank" rel="noopener" class="bento-card col-4 nova-link-card nova-animate-in nova-delay-6">
            <span class="badge badge-lavender">CLI &amp; ECOSYSTEM</span>
            <h3 style="margin:4px 0 0 0; font-size:1.1rem;">npm Package <span class="nova-link-arrow">&rarr;</span></h3>
            <p style="margin:0; color:var(--text-secondary); font-size:0.9rem; line-height:1.5;">
                Scaffold apps with <code>npx create-novacpp@latest</code> and manage 22 built-in AI agent skills.
            </p>
        </a>

    </div>
    )html";
}
