// nova.js
// This script acts as the bridge between the browser DOM and our C++ backend.

// Global interval tracking to prevent duplicate polling loops during Fast Refresh
window._novaPollIntervals = window._novaPollIntervals || {};

// Registries for declarative npm effects and visualizer widgets
window.NovaEffects = window.NovaEffects || {};
window.NovaWidgets = window.NovaWidgets || {};

// Built-in default effects
window.NovaEffects['confetti'] = function(el) {
    if (typeof window.triggerNovaConfetti === 'function') {
        window.triggerNovaConfetti();
    }
};

// Mount visual widgets (charts, pickers, 3D, code highlighters) automatically
function setupWidgets(root = document) {
    if (!root) return;

    function mountSingle(el) {
        if (!el || !el.getAttribute) return;
        const name = el.getAttribute('data-nova-widget');
        if (name && window.NovaWidgets && window.NovaWidgets[name] && !el._novaWidgetMounted) {
            try {
                const propsRaw = el.getAttribute('data-nova-props') || '{}';
                const props = JSON.parse(propsRaw);
                window.NovaWidgets[name].mount(el, props);
                el._novaWidgetMounted = true;
            } catch (err) {
                console.error(`[NovaCPP] Error mounting widget '${name}':`, err);
            }
        }
    }

    mountSingle(root);

    if (root.querySelectorAll) {
        const widgets = root.querySelectorAll('[data-nova-widget]');
        widgets.forEach(el => mountSingle(el));
    }
}

// Unmount visual widgets cleanly before DOM nodes are detached or replaced
function unmountWidgets(container) {
    if (!container) return;

    function unmountSingle(el) {
        if (!el || !el.getAttribute) return;
        const name = el.getAttribute('data-nova-widget');
        if (name && el._novaWidgetMounted && window.NovaWidgets && window.NovaWidgets[name] && typeof window.NovaWidgets[name].unmount === 'function') {
            try {
                window.NovaWidgets[name].unmount(el);
            } catch (err) {
                console.error(`[NovaCPP] Error unmounting widget '${name}':`, err);
            }
        }
        el._novaWidgetMounted = false;
    }

    unmountSingle(container);

    if (container.querySelectorAll) {
        const widgets = container.querySelectorAll('[data-nova-widget]');
        widgets.forEach(el => unmountSingle(el));
    }
}
window.unmountWidgets = unmountWidgets;


// Trigger declarative effects dispatched from C++ server responses
function triggerServerEffects(root = document) {
    const triggers = root.querySelectorAll('[data-nova-trigger-effect]');
    triggers.forEach(el => {
        const effect = el.getAttribute('data-nova-trigger-effect');
        if (window.NovaEffects && typeof window.NovaEffects[effect] === 'function') {
            window.NovaEffects[effect](el);
        }
        el.remove(); // Clean up transient trigger marker
    });
}

// Morph an existing DOM node into target node cleanly without destroying parent nodes,
// GPU compositing layers, or transient user state (like .is-flipped, active input focus, selection)
function morphElement(existingNode, targetNode) {
    if (!existingNode || !targetNode) return;

    // 1. Text node morph: in-place value update without layout destruction or flicker
    if (existingNode.nodeType === Node.TEXT_NODE && targetNode.nodeType === Node.TEXT_NODE) {
        if (existingNode.nodeValue !== targetNode.nodeValue) {
            existingNode.nodeValue = targetNode.nodeValue;
        }
        return;
    }

    // 1b. Comment node morph
    if (existingNode.nodeType === Node.COMMENT_NODE && targetNode.nodeType === Node.COMMENT_NODE) {
        if (existingNode.nodeValue !== targetNode.nodeValue) {
            existingNode.nodeValue = targetNode.nodeValue;
        }
        return;
    }

    // 2. If node types or tag names differ, replace node directly
    if (existingNode.nodeType !== targetNode.nodeType || existingNode.nodeName !== targetNode.nodeName) {
        if (existingNode.parentNode) {
            unmountWidgets(existingNode);
            existingNode.parentNode.replaceChild(targetNode.cloneNode(true), existingNode);
        }
        return;
    }

    // 3. Element node morph
    if (existingNode.nodeType === Node.ELEMENT_NODE) {
        // If this element was a mounted widget, but target is no longer the same widget, unmount it cleanly
        if (existingNode._novaWidgetMounted) {
            const targetWidget = targetNode.getAttribute ? targetNode.getAttribute('data-nova-widget') : null;
            const existingWidget = existingNode.getAttribute('data-nova-widget');
            if (!targetWidget || targetWidget !== existingWidget) {
                unmountWidgets(existingNode);
            }
        }

        const wasFlipped = existingNode.classList && existingNode.classList.contains('is-flipped');

        // Synchronize attributes from target to existing
        const targetAttrs = targetNode.attributes;
        for (let i = 0; i < targetAttrs.length; i++) {
            const attr = targetAttrs[i];
            if (attr.name === 'class' && wasFlipped) {
                const newClasses = attr.value.split(/\s+/).filter(Boolean);
                if (!newClasses.includes('is-flipped')) {
                    newClasses.push('is-flipped');
                }
                const mergedClass = newClasses.join(' ');
                if (existingNode.getAttribute('class') !== mergedClass) {
                    existingNode.setAttribute('class', mergedClass);
                }
            } else if (existingNode.getAttribute(attr.name) !== attr.value) {
                existingNode.setAttribute(attr.name, attr.value);
            }
        }

        // Remove attributes not present on target
        for (let i = existingNode.attributes.length - 1; i >= 0; i--) {
            const attr = existingNode.attributes[i];
            if (!targetNode.hasAttribute(attr.name)) {
                existingNode.removeAttribute(attr.name);
            }
        }

        // Preserve focused input element values
        if ((existingNode.nodeName === 'INPUT' || existingNode.nodeName === 'TEXTAREA') &&
            document.activeElement !== existingNode && existingNode.value !== targetNode.value) {
            existingNode.value = targetNode.value;
        }

        // Synchronize child nodes
        const existingChildren = Array.from(existingNode.childNodes);
        const targetChildren = Array.from(targetNode.childNodes);
        const maxLen = Math.max(existingChildren.length, targetChildren.length);

        for (let i = 0; i < maxLen; i++) {
            const existingChild = existingChildren[i];
            const targetChild = targetChildren[i];

            if (!existingChild && targetChild) {
                existingNode.appendChild(targetChild.cloneNode(true));
            } else if (existingChild && !targetChild) {
                unmountWidgets(existingChild);
                existingNode.removeChild(existingChild);
            } else if (existingChild && targetChild) {
                morphElement(existingChild, targetChild);
            }
        }
    }
}

// Morphs the inner HTML of a container element cleanly to eliminate visual flickering
function morphInnerHtml(container, newHtml) {
    if (!container) return;
    if (container.innerHTML === newHtml) return;

    if (typeof document !== 'undefined' && document.body && !document.body.classList.contains('page-ready')) {
        document.body.classList.add('page-ready');
    }

    const template = document.createElement('template');
    template.innerHTML = newHtml.trim();
    const fragment = template.content;

    const existingElements = Array.from(container.children);
    const targetElements = Array.from(fragment.children);

    if (existingElements.length === 1 && targetElements.length === 1 &&
        existingElements[0].nodeName === targetElements[0].nodeName) {
        morphElement(existingElements[0], targetElements[0]);
    } else {
        const temp = document.createElement('div');
        temp.appendChild(fragment);
        const existingList = Array.from(container.childNodes);
        const targetList = Array.from(temp.childNodes);
        const maxLen = Math.max(existingList.length, targetList.length);
        for (let i = 0; i < maxLen; i++) {
            const ex = existingList[i];
            const tg = targetList[i];
            if (!ex && tg) {
                container.appendChild(tg.cloneNode(true));
            } else if (ex && !tg) {
                unmountWidgets(ex);
                container.removeChild(ex);
            } else if (ex && tg) {
                morphElement(ex, tg);
            }
        }
    }
}

// Fetches background component update and surgically swaps DOM
async function fetchPollUpdate(targetId) {
    try {
        const response = await fetch('/nova/poll', {
            method: 'POST',
            headers: { 'X-Nova-Target': targetId },
            credentials: 'same-origin'
        });

        if (response.ok) {
            const html = await response.text();
            const targetEl = document.getElementById(targetId);
            if (targetEl) {
                morphInnerHtml(targetEl, html);
                setupWidgets(targetEl);
                triggerServerEffects(targetEl);
            }
        }
    } catch (error) {
        // Suppress transient errors during server restart
    }
}

// Automatically fetch live components in the background with adaptive Page Visibility throttling
function setupPolling(isThrottled = null) {
    if (isThrottled === null) {
        isThrottled = typeof document !== 'undefined' && document.hidden;
    }

    const pollElements = document.querySelectorAll('[nova-poll]');
    pollElements.forEach(el => {
        const intervalMs = parseInt(el.getAttribute('nova-poll'));
        const targetId = el.id;

        if (intervalMs && targetId) {
            // Clear any prior interval for this element before setting up a new one
            if (window._novaPollIntervals[targetId]) {
                clearInterval(window._novaPollIntervals[targetId]);
            }

            el.setAttribute('nova-poll-active', 'true');

            // When tab is hidden in the background, throttle polling to 15s or 10x interval to save battery and network
            const effectiveInterval = isThrottled ? Math.max(intervalMs * 10, 15000) : intervalMs;

            window._novaPollIntervals[targetId] = setInterval(() => {
                fetchPollUpdate(targetId);
            }, effectiveInterval);
        }
    });
}

// Handle SPA navigation dynamically with standards-compliant scroll history restoration
async function navigateTo(path, isHMR = false, resetScroll = false) {
    try {
        const scrollX = window.scrollX;
        const scrollY = window.scrollY;

        const headers = { 'X-Nova-Path': path };
        if (isHMR) {
            headers['X-Nova-HMR'] = 'true';
        }

        const response = await fetch('/nova/navigate', {
            method: 'POST',
            headers: headers,
            credentials: 'same-origin'
        });

        if (response.ok) {
            const html = await response.text();
            const root = document.getElementById('root');
            if (root) {
                unmountWidgets(root);
                morphInnerHtml(root, html);
                if (resetScroll) {
                    window.scrollTo(0, 0);
                } else if (!isHMR) {
                    window.scrollTo(scrollX, scrollY);
                }
                setupPolling();
                setupWidgets(root);
                triggerServerEffects(root);
                setupSwipeGestures();
                updateSwipeUi();
            }
        }
    } catch (error) {
        console.error('NovaCPP navigation error:', error);
    }
}

// Export core runtime hooks for dev-only nova-hmr.js
window.novaNavigateTo = navigateTo;
window.novaMorphInnerHtml = morphInnerHtml;
window.novaSetupPolling = setupPolling;
window.novaSetupWidgets = setupWidgets;
window.novaTriggerServerEffects = triggerServerEffects;

// Applies surgical single-target, multi-target, or full-page DOM updates
function applyDomUpdates(html, targetId, isMultiTarget) {
    if (isMultiTarget) {
        const parser = new DOMParser();
        const doc = parser.parseFromString(html, 'text/html');
        const templates = doc.querySelectorAll('template[data-nova-swap]');
        templates.forEach(tpl => {
            const id = tpl.getAttribute('data-nova-swap');
            const el = document.getElementById(id);
            if (el) {
                morphInnerHtml(el, tpl.innerHTML);
                setupPolling();
                setupWidgets(el);
                setupStreams(el);
                setupSignals(el);
                triggerServerEffects(el);
            }
        });
        return;
    }

    if (targetId) {
        const el = document.getElementById(targetId);
        if (el) {
            morphInnerHtml(el, html);
            setupPolling();
            setupWidgets(el);
            setupStreams(el);
            setupSignals(el);
            triggerServerEffects(el);
        } else {
            console.error('NovaCPP: Target component ' + targetId + ' not found in DOM.');
        }
    } else {
        const root = document.getElementById('root');
        if (root) {
            morphInnerHtml(root, html);
            setupPolling();
            setupWidgets(root);
            setupStreams(root);
            setupSignals(root);
            triggerServerEffects(root);
            setupSwipeGestures();
            updateSwipeUi();
        }
    }
}

// ============================================================================
// HORIZONTAL SWIPE CAROUSEL & SECTION NAVIGATION
// ============================================================================
window._novaCurrentSlide = window._novaCurrentSlide || 0;

function getSlideCount() {
    const track = document.querySelector('.nova-swipe-track');
    return track ? track.children.length : 3;
}

function updateSwipeUi() {
    const track = document.querySelector('.nova-swipe-track');
    const tabs = document.querySelectorAll('.nav-tab-slider .tab-btn');
    const pill = document.querySelector('.nav-tab-slider .nav-tab-pill');
    const prevBtn = document.querySelector('.swipe-arrow-prev');
    const nextBtn = document.querySelector('.swipe-arrow-next');

    if (!track) return;

    const total = getSlideCount();
    let current = window._novaCurrentSlide || 0;
    if (current < 0) current = 0;
    if (current >= total) current = total - 1;
    window._novaCurrentSlide = current;

    // Slide track: each slide is 100% of viewport, track is total * 100% wide
    track.style.transform = `translateX(-${current * (100 / total)}%)`;

    tabs.forEach((tab, idx) => {
        const isActive = idx === current;
        tab.classList.toggle('active', isActive);
        tab.setAttribute('aria-selected', isActive ? 'true' : 'false');
    });

    if (pill && tabs[current]) {
        const activeTab = tabs[current];
        pill.style.left = `${activeTab.offsetLeft}px`;
        pill.style.width = `${activeTab.offsetWidth}px`;
    }

    if (prevBtn) prevBtn.style.opacity = current === 0 ? '0.35' : '1';
    if (nextBtn) nextBtn.style.opacity = current === total - 1 ? '0.35' : '1';

    const hashes = ['#frontend', '#backend', '#docs'];
    if (window.history && window.history.replaceState && hashes[current]) {
        window.history.replaceState(null, null, hashes[current]);
    }
}

window.goToSlide = function(index) {
    const total = getSlideCount();
    if (index >= 0 && index < total) {
        window._novaCurrentSlide = index;
        updateSwipeUi();
    }
};

window.swipeNext = function() {
    const total = getSlideCount();
    if (window._novaCurrentSlide < total - 1) {
        window.goToSlide(window._novaCurrentSlide + 1);
    }
};

window.swipePrev = function() {
    if (window._novaCurrentSlide > 0) {
        window.goToSlide(window._novaCurrentSlide - 1);
    }
};

function setupSwipeGestures() {
    const viewport = document.querySelector('.nova-viewport');
    if (!viewport || viewport._swipeGestureBound) return;
    viewport._swipeGestureBound = true;

    let touchStartX = 0;
    let touchStartY = 0;
    let touchEndX = 0;
    let touchEndY = 0;

    viewport.addEventListener('touchstart', (e) => {
        touchStartX = e.changedTouches[0].screenX;
        touchStartY = e.changedTouches[0].screenY;
    }, { passive: true });

    viewport.addEventListener('touchend', (e) => {
        touchEndX = e.changedTouches[0].screenX;
        touchEndY = e.changedTouches[0].screenY;

        const deltaX = touchEndX - touchStartX;
        const deltaY = touchEndY - touchStartY;

        if (Math.abs(deltaX) > Math.abs(deltaY) && Math.abs(deltaX) > 40) {
            if (deltaX < 0) {
                window.swipeNext();
            } else {
                window.swipePrev();
            }
        }
    }, { passive: true });
}

function syncSlideFromHash() {
    const hash = window.location.hash.toLowerCase();
    if (hash === '#backend') {
        window._novaCurrentSlide = 1;
    } else if (hash === '#docs' || hash === '#about') {
        window._novaCurrentSlide = 2;
    } else if (hash === '#frontend') {
        window._novaCurrentSlide = 0;
    }
    updateSwipeUi();
}

if (typeof window !== 'undefined' && !window._novaSwipeListenersAttached) {
    window._novaSwipeListenersAttached = true;

    window.addEventListener('keydown', (e) => {
        const activeTag = document.activeElement ? document.activeElement.tagName : '';
        if (activeTag === 'INPUT' || activeTag === 'TEXTAREA' || (document.activeElement && document.activeElement.isContentEditable)) {
            return;
        }

        if (e.key === 'ArrowRight') {
            window.swipeNext();
        } else if (e.key === 'ArrowLeft') {
            window.swipePrev();
        }
    });

    let wheelDebounce = null;
    window.addEventListener('wheel', (e) => {
        const viewport = document.querySelector('.nova-viewport');
        if (!viewport) return;

        // If horizontal wheel delta dominates vertical delta and exceeds threshold (trackpad swipe)
        if (Math.abs(e.deltaX) > Math.abs(e.deltaY) && Math.abs(e.deltaX) > 40) {
            if (wheelDebounce) return;
            wheelDebounce = setTimeout(() => { wheelDebounce = null; }, 400);
            if (e.deltaX > 0) {
                window.swipeNext();
            } else {
                window.swipePrev();
            }
        }
    }, { passive: true });

    window.addEventListener('hashchange', () => {
        syncSlideFromHash();
    });

    window.addEventListener('resize', () => {
        updateSwipeUi();
    });
}

// Run setup polling, widgets, and effects on initial page load (HMR is loaded separately via nova-hmr.js in dev mode)
window.addEventListener('DOMContentLoaded', () => {
    setupPolling();
    setupWidgets();
    triggerServerEffects();
    setupSwipeGestures();
    syncSlideFromHash();
    setTimeout(() => {
        if (document.body) {
            document.body.classList.add('page-ready');
        }
    }, 650);
});

window.addEventListener('load', () => {
    updateSwipeUi();
    if (document.body) {
        document.body.classList.add('page-ready');
    }
});

if (typeof document !== 'undefined' && document.fonts && document.fonts.ready) {
    document.fonts.ready.then(() => {
        updateSwipeUi();
    });
}

// Handle browser Back/Forward buttons with exact scroll restoration
window.addEventListener('popstate', async (e) => {
    await navigateTo(window.location.pathname, false, false);
    if (e && e.state && typeof e.state.scrollY === 'number') {
        window.scrollTo(e.state.scrollX || 0, e.state.scrollY);
    }
});

// Page Visibility API: throttle background polling when tab is inactive, resume immediately on focus
if (typeof document !== 'undefined') {
    document.addEventListener('visibilitychange', () => {
        const isVisible = !document.hidden;
        if (isVisible) {
            // Instant Wakeup: immediately refresh all active polling components to eliminate stale data
            document.querySelectorAll('[nova-poll-active="true"]').forEach(el => {
                fetchPollUpdate(el.id);
            });
            // Re-arm standard declared polling intervals
            setupPolling(false);
        } else {
            // Tab moved to background: throttle polling intervals to conserve power and server load
            setupPolling(true);
        }
    });
}

// Intercept form submissions via nova-form (with nova-confirm + loading state + double-submit protection)
document.addEventListener('submit', async (e) => {
    const form = e.target.closest('[nova-form]');
    if (!form) return;

    e.preventDefault();
    const confirmMsg = form.getAttribute('nova-confirm');
    if (confirmMsg && !window.confirm(confirmMsg)) return;
    if (form.dataset.novaBusy === '1') return;

    const actionName = form.getAttribute('nova-form');
    const targetId = form.getAttribute('nova-target');
    const submitBtn = e.submitter || form.querySelector('[type="submit"]');

    const formData = new FormData(form);
    if (submitBtn && submitBtn.name && !formData.has(submitBtn.name)) {
        formData.append(submitBtn.name, submitBtn.value || '');
    }
    const payload = {};
    formData.forEach((value, key) => {
        if (payload.hasOwnProperty(key)) {
            if (Array.isArray(payload[key])) {
                payload[key].push(value);
            } else {
                payload[key] = [payload[key], value];
            }
        } else {
            payload[key] = value;
        }
    });

    const modeled = form.querySelectorAll('[nova-model][name]');
    modeled.forEach(input => {
        const name = input.getAttribute('name');
        if (!payload.hasOwnProperty(name)) {
            payload[name] = input.type === 'checkbox' ? (input.checked ? 'true' : 'false') : input.value;
        }
    });

    form.dataset.novaBusy = '1';
    form.classList.add('nova-loading');
    form.setAttribute('aria-busy', 'true');
    if (submitBtn) submitBtn.disabled = true;

    const loadingSignal = form.getAttribute('nova-loading-signal');
    const formSignalScope = typeof window._novaFindSignalScope === 'function' ? window._novaFindSignalScope(form) : null;
    if (loadingSignal && formSignalScope && formSignalScope._novaSignals) {
        formSignalScope._novaSignals[loadingSignal] = true;
        window._novaRenderSignals(formSignalScope);
    }

    try {
        const headers = { 'Content-Type': 'application/json' };
        if (targetId) headers['X-Nova-Target'] = targetId;

        const response = await fetch('/nova/form/' + actionName, {
            method: 'POST',
            headers: headers,
            body: JSON.stringify(payload),
            credentials: 'same-origin'
        });

        if (response.ok) {
            const isMulti = response.headers.get('X-Nova-Multi-Target') === 'true';
            const html = await response.text();
            applyDomUpdates(html, targetId, isMulti);
        } else {
            console.error('NovaCPP form submit failed:', response.status);
        }
    } catch (error) {
        console.error('NovaCPP form submit error:', error);
    } finally {
        delete form.dataset.novaBusy;
        form.classList.remove('nova-loading');
        form.removeAttribute('aria-busy');
        if (submitBtn) submitBtn.disabled = false;
        if (formSignalScope && formSignalScope._novaSignals) {
            let changed = false;
            if (loadingSignal && formSignalScope._novaSignals[loadingSignal] === true) {
                formSignalScope._novaSignals[loadingSignal] = false;
                changed = true;
            }
            if (formSignalScope._novaSignals.sending === true) {
                formSignalScope._novaSignals.sending = false;
                changed = true;
            }
            if (changed) window._novaRenderSignals(formSignalScope);
        }
    }
});

document.addEventListener('click', async (e) => {
    // 1. Intercept SPA routing links (handles nested elements like spans, icons, and text)
    const linkEl = e.target.closest('[nova-link]');
    if (linkEl && linkEl.tagName === 'A') {
        e.preventDefault();
        const path = linkEl.getAttribute('href');
        if (path) {
            // Save current scroll position to current history entry before leaving
            if (window.history && window.history.replaceState) {
                window.history.replaceState({ scrollX: window.scrollX, scrollY: window.scrollY }, "");
            }
            // Push to browser history with initial scroll position at top
            window.history.pushState({ scrollX: 0, scrollY: 0 }, "", path);
            await navigateTo(path, false, true);
            return;
        }
    }

    // 2. Intercept declarative npm effects
    const effectEl = e.target.closest('[data-nova-effect]');
    if (effectEl) {
        const effect = effectEl.getAttribute('data-nova-effect');
        if (window.NovaEffects && typeof window.NovaEffects[effect] === 'function') {
            window.NovaEffects[effect](effectEl);
        }
    }

    // 3. Intercept component interactions (with nova-confirm + nova-optimistic + loading state + double-click lock)
    const clickEl = e.target.closest('[nova-click]');
    if (clickEl) {
        const confirmMsg = clickEl.getAttribute('nova-confirm');
        if (confirmMsg && !window.confirm(confirmMsg)) return;
        if (clickEl.dataset.novaBusy === '1') return;

        const actionName = clickEl.getAttribute('nova-click');
        const targetId = clickEl.getAttribute('nova-target');
        const optimisticExpr = clickEl.getAttribute('nova-optimistic');

        // Snapshot & apply 0ms optimistic signal mutation if configured
        let optimisticScope = null;
        let optimisticSnapshot = null;
        if (optimisticExpr && typeof window._novaApplySignalExpr === 'function') {
            optimisticScope = window._novaFindSignalScope(clickEl);
            if (optimisticScope && optimisticScope._novaSignals) {
                optimisticSnapshot = { ...optimisticScope._novaSignals };
                window._novaApplySignalExpr(optimisticScope, optimisticExpr);
            }
        }

        clickEl.dataset.novaBusy = '1';
        clickEl.classList.add('nova-loading');
        clickEl.setAttribute('aria-busy', 'true');

        try {
            const headers = {};
            if (targetId) headers['X-Nova-Target'] = targetId;
            if (typeof window._novaCollectSignals === 'function') {
                const sigs = window._novaCollectSignals(clickEl);
                if (sigs && Object.keys(sigs).length > 0) {
                    headers['X-Nova-Signals'] = JSON.stringify(sigs);
                }
            }

            const response = await fetch('/nova/action/' + actionName, {
                method: 'POST',
                headers: headers,
                credentials: 'same-origin'
            });

            if (response.ok) {
                const isMulti = response.headers.get('X-Nova-Multi-Target') === 'true';
                const html = await response.text();
                const useTransition = clickEl.hasAttribute('nova-transition');
                const apply = () => applyDomUpdates(html, targetId, isMulti);
                if (useTransition && typeof window._novaRunViewTransition === 'function') {
                    window._novaRunViewTransition(apply);
                } else {
                    apply();
                }
            } else {
                // Automatic optimistic rollback on server rejection
                if (optimisticScope && optimisticSnapshot) {
                    optimisticScope._novaSignals = optimisticSnapshot;
                    window._novaRenderSignals(optimisticScope);
                }
                console.error('NovaCPP action failed:', response.status);
            }
        } catch (error) {
            if (optimisticScope && optimisticSnapshot) {
                optimisticScope._novaSignals = optimisticSnapshot;
                window._novaRenderSignals(optimisticScope);
            }
            console.error('NovaCPP fetch error:', error);
        } finally {
            delete clickEl.dataset.novaBusy;
            clickEl.classList.remove('nova-loading');
            clickEl.removeAttribute('aria-busy');
        }
    }
});


// ============================================================================
// REAL-TIME SSE STREAMING & SURGICAL DOM HYDRATION ([nova-stream])
// Connects declarative [nova-stream="/api/..."] elements via EventSource and
// handles stream-token, node-start, node-end, tool-update, and stream-swap.
// ============================================================================
const _novaStreams = new Map();

function setupStreams(scope = document) {
    const streamEls = scope.querySelectorAll('[nova-stream]');
    streamEls.forEach(el => {
        const url = el.getAttribute('nova-stream');
        if (!url || el.dataset.novaStreamBound === url) return;
        el.dataset.novaStreamBound = url;

        if (_novaStreams.has(el)) {
            try { _novaStreams.get(el).close(); } catch (_) {}
        }

        const es = new EventSource(url);
        _novaStreams.set(el, es);

        const statusEl = el.querySelector('[data-nova-stream-status]') ||
            (el.id ? document.querySelector(`[data-nova-stream-status-for="${el.id}"]`) : null);

        es.addEventListener('stream-token', (ev) => {
            const outputEl = el.querySelector('[data-nova-stream-output]') || el;
            let token = ev.data || '';
            try {
                const parsed = JSON.parse(token);
                if (parsed && typeof parsed.token === 'string') token = parsed.token;
                else if (parsed && typeof parsed.content === 'string') token = parsed.content;
            } catch (_) {}
            outputEl.appendChild(document.createTextNode(token));
            el.dispatchEvent(new CustomEvent('nova:stream-token', { detail: { token, raw: ev.data }, bubbles: true }));
        });

        es.addEventListener('node-start', (ev) => {
            if (statusEl) statusEl.textContent = ev.data || 'Running...';
            el.dispatchEvent(new CustomEvent('nova:node-start', { detail: ev.data, bubbles: true }));
        });

        es.addEventListener('node-end', (ev) => {
            if (statusEl) statusEl.textContent = '';
            el.dispatchEvent(new CustomEvent('nova:node-end', { detail: ev.data, bubbles: true }));
        });

        es.addEventListener('tool-update', (ev) => {
            el.dispatchEvent(new CustomEvent('nova:tool-update', { detail: ev.data, bubbles: true }));
        });

        es.addEventListener('stream-swap', (ev) => {
            try {
                const payload = JSON.parse(ev.data);
                const targetId = payload.target || el.getAttribute('nova-target') || el.id;
                const html = payload.html || payload.content || '';
                if (targetId && html) {
                    applyDomUpdates(html, targetId, false);
                }
            } catch (_) {
                if (el.id) applyDomUpdates(ev.data, el.id, false);
            }
        });

        es.addEventListener('signal-patch', (ev) => {
            try {
                const payload = JSON.parse(ev.data);
                const targetEl = payload.target ? document.getElementById(payload.target) : el;
                const scopeEl = window._novaFindSignalScope ? window._novaFindSignalScope(targetEl) : null;
                if (scopeEl && scopeEl._novaSignals && payload.patch && typeof payload.patch === 'object') {
                    Object.assign(scopeEl._novaSignals, payload.patch);
                    window._novaRenderSignals(scopeEl);
                }
            } catch (_) {}
        });

        es.onerror = () => {
            // Browser EventSource handles automatic reconnect
        };
    });
}

window.novaSetupStreams = setupStreams;
document.addEventListener('DOMContentLoaded', () => setupStreams(document));


// ============================================================================
// NOVA SIGNALS v5 — ZERO-LATENCY CLIENT REACTIVITY & VIEW TRANSITIONS
// Datastar-inspired fine-grained client signals: nova-signals, nova-show,
// nova-text, nova-bind, nova-class, nova-on-click, nova-optimistic.
// Zero eval() — uses a safe, deterministic expression parser.
// ============================================================================
function _novaRunViewTransition(fn) {
    const prefersReduced = window.matchMedia && window.matchMedia('(prefers-reduced-motion: reduce)').matches;
    if (!prefersReduced && typeof document.startViewTransition === 'function') {
        document.startViewTransition(fn);
    } else {
        fn();
    }
}
window._novaRunViewTransition = _novaRunViewTransition;

function _novaFindSignalScope(el) {
    return el && el.closest ? el.closest('[nova-signals]') : null;
}
window._novaFindSignalScope = _novaFindSignalScope;

function _novaCollectSignals(el) {
    const merged = {};
    let cur = el && el.closest ? el.closest('[nova-signals]') : null;
    const chain = [];
    while (cur) {
        chain.unshift(cur);
        cur = cur.parentElement ? cur.parentElement.closest('[nova-signals]') : null;
    }
    chain.forEach(node => {
        if (node._novaSignals) Object.assign(merged, node._novaSignals);
    });
    return merged;
}
window._novaCollectSignals = _novaCollectSignals;

function _novaParseLiteral(raw, state) {
    const t = raw.trim();
    if (t === 'true') return true;
    if (t === 'false') return false;
    if (t === 'null') return null;
    if ((t.startsWith("'") && t.endsWith("'")) || (t.startsWith('"') && t.endsWith('"'))) {
        return t.slice(1, -1);
    }
    if (/^-?\d+(\.\d+)?$/.test(t)) return Number(t);
    if (t.startsWith('!')) return !_novaEvalExpr(t.slice(1), state);
    if (Object.prototype.hasOwnProperty.call(state, t)) return state[t];
    return undefined;
}

function _novaIndexOfOutsideQuotes(str, op) {
    let quote = null;
    for (let i = 0; i <= str.length - op.length; i++) {
        const ch = str[i];
        if (quote) {
            if (ch === '\\') { i++; continue; }
            if (ch === quote) quote = null;
            continue;
        }
        if (ch === "'" || ch === '"') {
            quote = ch;
            continue;
        }
        if (str.startsWith(op, i)) return i;
    }
    return -1;
}

function _novaSplitOutsideQuotes(str, sep) {
    const parts = [];
    let quote = null;
    let start = 0;
    for (let i = 0; i < str.length; i++) {
        const ch = str[i];
        if (quote) {
            if (ch === '\\') { i++; continue; }
            if (ch === quote) quote = null;
            continue;
        }
        if (ch === "'" || ch === '"') {
            quote = ch;
            continue;
        }
        if (ch === sep) {
            parts.push(str.slice(start, i));
            start = i + 1;
        }
    }
    parts.push(str.slice(start));
    return parts;
}

function _novaEvalExpr(expr, state) {
    const s = String(expr || '').trim();
    if (!s) return undefined;

    // Comparisons: ===, !==, >=, <=, >, < (quote-aware so operators inside strings are preserved)
    for (const op of ['===', '!==', '>=', '<=', '>', '<']) {
        const idx = _novaIndexOfOutsideQuotes(s, op);
        if (idx !== -1) {
            const lhs = _novaEvalExpr(s.slice(0, idx), state);
            const rhs = _novaEvalExpr(s.slice(idx + op.length), state);
            if (op === '===') return lhs === rhs;
            if (op === '!==') return lhs !== rhs;
            if (op === '>=') return lhs >= rhs;
            if (op === '<=') return lhs <= rhs;
            if (op === '>')  return lhs > rhs;
            if (op === '<')  return lhs < rhs;
        }
    }

    // Simple binary arithmetic: + and - (quote-aware)
    const plusIdx = _novaIndexOfOutsideQuotes(s, ' + ');
    if (plusIdx !== -1) {
        const a = _novaEvalExpr(s.slice(0, plusIdx), state);
        const b = _novaEvalExpr(s.slice(plusIdx + 3), state);
        return (typeof a === 'number' && typeof b === 'number') ? a + b : String(a ?? '') + String(b ?? '');
    }
    const minusIdx = _novaIndexOfOutsideQuotes(s, ' - ');
    if (minusIdx !== -1) {
        return Number(_novaEvalExpr(s.slice(0, minusIdx), state)) - Number(_novaEvalExpr(s.slice(minusIdx + 3), state));
    }

    return _novaParseLiteral(s, state);
}

function _novaApplySignalExpr(scopeEl, expr) {
    if (!scopeEl || !scopeEl._novaSignals) return;
    const stmts = _novaSplitOutsideQuotes(String(expr || ''), ';').map(x => x.trim()).filter(Boolean);
    const merged = _novaCollectSignals(scopeEl);

    stmts.forEach(stmt => {
        const eqIdx = _novaIndexOfOutsideQuotes(stmt, '=');
        if (eqIdx > 0 && stmt[eqIdx - 1] !== '!' && stmt[eqIdx - 1] !== '=' && stmt[eqIdx + 1] !== '=') {
            const key = stmt.slice(0, eqIdx).trim();
            const rhs = stmt.slice(eqIdx + 1).trim();
            const val = _novaEvalExpr(rhs, merged);
            scopeEl._novaSignals[key] = val;
            merged[key] = val;
        }
    });
    _novaRenderSignals(scopeEl);
}
window._novaApplySignalExpr = _novaApplySignalExpr;

function _novaRenderSignals(scopeEl) {
    if (!scopeEl || !scopeEl._novaSignals) return;
    const state = _novaCollectSignals(scopeEl);

    // nova-show
    scopeEl.querySelectorAll('[nova-show]').forEach(el => {
        const visible = Boolean(_novaEvalExpr(el.getAttribute('nova-show'), state));
        el.hidden = !visible;
        el.style.display = visible ? '' : 'none';
    });

    // nova-text
    scopeEl.querySelectorAll('[nova-text]').forEach(el => {
        const val = _novaEvalExpr(el.getAttribute('nova-text'), state);
        if (val !== undefined) el.textContent = String(val);
    });

    // nova-bind (sync state -> input)
    scopeEl.querySelectorAll('[nova-bind]').forEach(el => {
        const key = el.getAttribute('nova-bind').trim();
        if (!Object.prototype.hasOwnProperty.call(state, key)) return;
        if (el.type === 'checkbox') {
            el.checked = Boolean(state[key]);
        } else if (document.activeElement !== el) {
            el.value = state[key] == null ? '' : String(state[key]);
        }
    });

    // nova-class="active:tab === 'home'; highlight:count > 0"
    scopeEl.querySelectorAll('[nova-class]').forEach(el => {
        const pairs = el.getAttribute('nova-class').split(';').map(x => x.trim()).filter(Boolean);
        pairs.forEach(pair => {
            const colon = pair.indexOf(':');
            if (colon > 0) {
                const cls = pair.slice(0, colon).trim();
                const cond = pair.slice(colon + 1).trim();
                el.classList.toggle(cls, Boolean(_novaEvalExpr(cond, state)));
            }
        });
    });
}
window._novaRenderSignals = _novaRenderSignals;

function setupSignals(root = document) {
    const scopes = [];
    if (root && root.hasAttribute && root.hasAttribute('nova-signals')) scopes.push(root);
    if (root && root.querySelectorAll) {
        root.querySelectorAll('[nova-signals]').forEach(el => scopes.push(el));
    }

    scopes.forEach(scopeEl => {
        if (!scopeEl._novaSignals) {
            try {
                scopeEl._novaSignals = JSON.parse(scopeEl.getAttribute('nova-signals') || '{}');
            } catch (e) {
                console.error('[NovaCPP] Invalid nova-signals JSON:', e);
                scopeEl._novaSignals = {};
            }
        }

        // Wire two-way input bindings once
        scopeEl.querySelectorAll('[nova-bind]').forEach(el => {
            if (el.dataset.novaBindReady === '1') return;
            el.dataset.novaBindReady = '1';
            const key = el.getAttribute('nova-bind').trim();
            const evt = (el.type === 'checkbox' || el.tagName === 'SELECT') ? 'change' : 'input';
            el.addEventListener(evt, () => {
                scopeEl._novaSignals[key] = (el.type === 'checkbox') ? el.checked : el.value;
                _novaRenderSignals(scopeEl);
            });
        });

        _novaRenderSignals(scopeEl);
    });
}

// Delegated 0ms client click handler for [nova-on-click]
document.addEventListener('click', (e) => {
    const el = e.target.closest('[nova-on-click]');
    if (!el) return;
    const scopeEl = _novaFindSignalScope(el);
    if (scopeEl) {
        _novaApplySignalExpr(scopeEl, el.getAttribute('nova-on-click'));
    }
});

// Close [nova-signals] dialogs cleanly on Escape key
document.addEventListener('keydown', (e) => {
    if (e.key !== 'Escape') return;
    document.querySelectorAll('[nova-signals]').forEach(scopeEl => {
        if (scopeEl._novaSignals && scopeEl._novaSignals.open === true) {
            scopeEl._novaSignals.open = false;
            _novaRenderSignals(scopeEl);
        }
    });
});

window.novaSetupSignals = setupSignals;
document.addEventListener('DOMContentLoaded', () => setupSignals(document));
