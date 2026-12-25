# Anti-Slop Design & Dual-Viewport Responsive Engineering

This reference governs visual craft, typography, layout, copy, and mobile+desktop responsiveness for every NovaCPP frontend. Follow these rules before writing HTML or CSS so generated UIs look intentionally designed rather than generic "AI slop."

---

## 1. Anti-Slop Visual Guardrails

### Color & Atmosphere
- **NEVER** default to dark slate (`#0f172a` / `#09090b`) + indigo-to-purple-to-cyan gradients, blurred radial hero orbs, neon button glows, or decorative dot-grid backdrops.
- Derive a restrained palette from the product's domain **before** writing CSS: `1` canvas surface, `1` elevated surface, `1` primary ink, `1` muted ink, and `1` deliberate brand accent.
- Enforce **WCAG 2.2 SC 1.4.3** contrast ratios: `>= 4.5:1` for body text and `>= 3:1` for large text. Never use ultra-thin (`100–200`) low-opacity (`30%`) headlines.

### Typography & Copy
- **NEVER** default to `Inter` alone at uniform sizes or drop a single colored italicized word into a sans-serif headline by habit. Pair a deliberate display typeface with a readable body face and clear scale contrast.
- **NEVER** use raw Unicode emojis (`🚀`, `✨`, `⚡`, `🔒`, `🎁`) as UI icons on buttons or navbars. Use a consistent inline SVG icon set with uniform stroke width (`1.5px–1.8px`).
- **NEVER** ship AI copy clichés: `"Not X, but Y"`, 3-word punchy triads (`"Simple. Fast. Efficient."`), self-answering rhetorical questions (`"The result? ..."`), `"Unlock/Supercharge/Streamline"`, or em-dash (`—`) spam.
- **NEVER** invent fake KPIs (`"10,000+ users"`, `"99.9%"`), fake revenue charts, or fabricated testimonials (`"Sarah, Marketing Director"`). Display real data or display none.
- **The Logo Test:** If swapping the brand logo with a competitor's still makes the headline and layout fit word-for-word, rewrite the copy and hierarchy to be unmistakably specific to this product.

### Layout, Hierarchy & Motion
- **Break the default template:** Do not default to `[Eyebrow Pill -> Centered H1 -> Gray Subtitle -> 2 Buttons -> 3 Equal Cards / Bento Grid]`. Use asymmetric splits, whitespace, hairline rules, and unequal visual weight (give primary actions and product views clear dominance).
- **The 50% Card Test:** Never wrap every stat, feature, or list item in nested bordered cards (`card inside card`) with identical corner radii. Remove unnecessary borders; separate content with whitespace, rules, and typographic scale.
- **Zero decorative noise:** Do not add glassmorphism where there is nothing meaningful behind it, do not add `hover:scale-105` to non-interactive cards, do not add fake pulsing status dots, and do not animate every block on scroll (**WCAG 2.2 SC 2.3.3** — always respect `@media (prefers-reduced-motion: reduce)`).

---

## 2. Mandatory Dual-Viewport Engineering (Phone + Desktop)

Every page MUST be engineered and verified for **both** Phone (`375px–430px`) and Desktop (`1280px–1440px`) viewports before shipping.

### Zero Horizontal Overflow & Safe Grids
- Set `*, *::before, *::after { box-sizing: border-box; }` and `html, body { overflow-x: clip; }`.
- Every auto-filling CSS Grid MUST use `minmax(min(100%, <min-col>), 1fr)` (e.g. `repeat(auto-fill, minmax(min(100%, 260px), 1fr))`) so narrow screens never overflow horizontally.
- Never hardcode fixed pixel widths (`width: 440px`) without `max-width: 100%` or `width: min(100%, 440px)`.

### Bulletproof Text Wrapping & Flex/Grid Children
- Add `min-width: 0` on **every** flex or grid child that contains text, inputs, or URLs so long strings cannot blow out the column width.
- Apply `overflow-wrap: anywhere; word-break: break-word;` to all user-generated content (names, tree/post titles, notes, URLs) so a single 40-character string never breaks mobile layout.
- Use `text-wrap: balance;` on display headings (`h1`, `h2`) and `text-wrap: pretty;` on body copy to prevent ugly single-word orphan lines.
- Use fluid `clamp()` sizing for display headings (e.g. `font-size: clamp(2rem, 4.5vw, 3.2rem);`) so headlines never clip on 375px phones.

### Mobile Viewport, Touch & Form Ergonomics
- Use `100dvh` (`min-height: 100dvh`) instead of `100vh` so mobile browser chrome (iOS Safari / Android Chrome URL bar) never clips bottom controls.
- Respect device notches and home indicators with `env(safe-area-inset-top)` and `env(safe-area-inset-bottom)`.
- All interactive tap targets (buttons, icon buttons, list rows) MUST be at least **`44×44px`** on touch viewports (`@media (max-width: 768px)`).
- Set **`font-size: 16px`** on `<input>`, `<select>`, and `<textarea>` on mobile viewports so iOS Safari does not auto-zoom the page on input focus.
- Never let a sticky/fixed header crowd >5 items into a single horizontal row on phones — hide secondary text labels or collapse secondary actions cleanly below `768px`, and keep `z-index` layers cleanly ordered so fixed headers never overlap modals or scrolled content.
