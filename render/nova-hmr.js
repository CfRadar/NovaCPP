/**
 * NovaCPP Dev-Only HMR & Fast Refresh Client
 * Loaded exclusively in development mode (never shipped or connected in production).
 */
(function () {
    'use strict';
    if (typeof EventSource === 'undefined') return;

    function removeBuildErrorOverlay() {
        const existing = document.getElementById('nova-build-error-overlay');
        if (existing) existing.remove();
    }

    function escapeHtml(str) {
        return String(str)
            .replace(/&/g, '&amp;')
            .replace(/</g, '&lt;')
            .replace(/>/g, '&gt;')
            .replace(/"/g, '&quot;')
            .replace(/'/g, '&#39;');
    }

    function renderBuildErrorOverlay(errorText) {
        removeBuildErrorOverlay();
        const overlay = document.createElement('div');
        overlay.id = 'nova-build-error-overlay';
        overlay.className = 'nova-build-error-overlay';
        overlay.innerHTML = `
            <div class="nova-error-dialog">
                <div class="nova-error-header">
                    <div class="nova-error-badge">C++ Build Error</div>
                    <div class="nova-error-title">Compilation Failed during Fast Refresh</div>
                    <button class="nova-error-close" id="nova-error-close-btn" aria-label="Dismiss">&times;</button>
                </div>
                <pre class="nova-error-body"><code>${escapeHtml(errorText)}</code></pre>
                <div class="nova-error-footer">
                    <span>Save file to hot-recompile &bull; NovaCPP Fast Refresh</span>
                </div>
            </div>
        `;
        document.body.appendChild(overlay);
        const closeBtn = document.getElementById('nova-error-close-btn');
        if (closeBtn) closeBtn.addEventListener('click', removeBuildErrorOverlay);
    }

    window.renderBuildErrorOverlay = renderBuildErrorOverlay;
    window.removeBuildErrorOverlay = removeBuildErrorOverlay;

    let hmrSource = null;
    let isReconnecting = false;

    function connect() {
        try {
            hmrSource = new EventSource('/nova/hmr');

            hmrSource.onopen = () => {
                console.log('[Nova HMR] Connected to live reload stream.');
                if (isReconnecting) {
                    isReconnecting = false;
                    console.log('[Nova HMR] Reconnected! Fast Refreshing current view...');
                    removeBuildErrorOverlay();
                    if (window.novaNavigateTo) window.novaNavigateTo(window.location.pathname, true);
                }
            };

            hmrSource.addEventListener('build-error', (e) => {
                try {
                    const data = JSON.parse(e.data || '{}');
                    renderBuildErrorOverlay(data.error || 'Compilation failed.');
                } catch (err) {
                    renderBuildErrorOverlay(e.data || 'Compilation failed.');
                }
            });

            hmrSource.addEventListener('build-success', () => {
                removeBuildErrorOverlay();
            });

            hmrSource.addEventListener('style-update', () => {
                console.log('[Nova HMR] Hot-reloading styles...');
                document.querySelectorAll('link[rel="stylesheet"]').forEach((link) => {
                    const url = new URL(link.href, window.location.origin);
                    url.searchParams.set('t', Date.now());
                    link.href = url.toString();
                });
            });

            hmrSource.addEventListener('component-update', async (e) => {
                try {
                    const data = JSON.parse(e.data || '{}');
                    const targetId = data.target;
                    if (targetId) {
                        console.log(`[Nova HMR] Fast Refreshing component: #${targetId}`);
                        const response = await fetch('/nova/poll', {
                            method: 'POST',
                            headers: { 'X-Nova-Target': targetId },
                            credentials: 'same-origin'
                        });
                        if (response.ok) {
                            const html = await response.text();
                            const el = document.getElementById(targetId);
                            if (el && window.novaMorphInnerHtml) {
                                window.novaMorphInnerHtml(el, html);
                                if (window.novaSetupPolling) window.novaSetupPolling();
                                if (window.novaSetupWidgets) window.novaSetupWidgets(el);
                                if (window.novaSetupStreams) window.novaSetupStreams(el);
                                if (window.novaSetupSignals) window.novaSetupSignals(el);
                                if (window.novaTriggerServerEffects) window.novaTriggerServerEffects(el);
                                return;
                            }
                        }
                    }
                    if (window.novaNavigateTo) window.novaNavigateTo(window.location.pathname, true);
                } catch (err) {
                    console.error('[Nova HMR] Fast refresh error:', err);
                }
            });

            hmrSource.addEventListener('reload', () => {
                removeBuildErrorOverlay();
                console.log('[Nova HMR] Fast Refreshing view on reload signal...');
                if (window.novaNavigateTo) window.novaNavigateTo(window.location.pathname, true);
            });

            hmrSource.addEventListener('stream-token', (e) => {
                const target = document.getElementById('agent-live-tokens') || document.querySelector('[data-nova-stream]');
                if (target) {
                    target.textContent += (e.data || '');
                    target.scrollTop = target.scrollHeight;
                }
            });

            hmrSource.addEventListener('stream-swap', (e) => {
                try {
                    const data = JSON.parse(e.data || '{}');
                    if (data.target && data.html && window.novaMorphInnerHtml) {
                        const el = document.getElementById(data.target);
                        if (el) window.novaMorphInnerHtml(el, data.html);
                    }
                } catch (err) {}
            });

            hmrSource.onerror = () => {
                isReconnecting = true;
                if (hmrSource) hmrSource.close();
                setTimeout(connect, 400);
            };
        } catch (err) {
            setTimeout(connect, 1000);
        }
    }

    if (document.readyState === 'loading') {
        document.addEventListener('DOMContentLoaded', connect);
    } else {
        connect();
    }
})();
