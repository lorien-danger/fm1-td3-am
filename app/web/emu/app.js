// SPDX-License-Identifier: MPL-2.0
// Behringer TD-3-AM Acid Yellow Theme & Control Silkscreen Overlay for the FM-1 Browser Emulator.

(function applyTd3Theme() {
  // 1. Acid Yellow + Jet Black TD-3-AM page & LED color styling
  const style = document.createElement("style");
  style.textContent = `
    :root, :root[data-theme="dark"] {
      --ground: #181612;
      --ink: #fbba0d;
      --muted: #d6b662;
      --rule: #3a311e;
      --accent: #ff3624;
      --teal: #fbba0d;
      --card: #221e16;
      --panel-lit: #ff3022;
      --panel-lit-ink: #ffffff;
      --panel-lit-white: #ff4428;
      --panel-lit-black: #ff8818;
      --panel-dim: #785510;
      --panel-dim-white: #f2cf66;
      --panel-dim-black: #c99714;
    }
    header h1 {
      letter-spacing: 0.08em;
      text-transform: uppercase;
    }
    .start button {
      background: #fbba0d !important;
      color: #141416 !important;
      border: 3px solid #141416 !important;
      font-weight: 700 !important;
      box-shadow: 0 6px 24px rgba(251, 186, 13, 0.45);
    }
    .td3-sub {
      font-size: 11px;
      font-weight: 700;
      letter-spacing: 0.04em;
      pointer-events: none;
    }
    .td3-guide {
      margin-top: 1.25rem;
      padding: 1rem 1.2rem;
      background: #fbba0d;
      color: #141416;
      border: 2px solid #141416;
      border-radius: 12px;
      font-size: 0.92rem;
    }
    .td3-guide h2 {
      margin: 0 0 0.5rem;
      font: 700 1.05rem "Barlow Semi Condensed", sans-serif;
      letter-spacing: 0.06em;
      text-transform: uppercase;
      border-bottom: 2px solid #141416;
      padding-bottom: 0.3rem;
    }
    .td3-grid {
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(13.5rem, 1fr));
      gap: 0.45rem 1.2rem;
    }
    .td3-guide kbd {
      background: #141416;
      color: #fbba0d;
      border: 0;
      padding: 0.05em 0.4em;
    }
  `;
  document.head.appendChild(style);

  // Update page heading
  const h1 = document.querySelector("header h1");
  if (h1) h1.textContent = "TD-3-AM  ·  Analog Bass Line Synthesizer (M-VAVE FM-1)";

  // 2. Repaint the FM-1 SVG panel in signature Behringer TD-3-AM Acid Yellow & Metallic Silver!
  const svg = document.getElementById("panel");
  if (svg) {
    const NS = "http://www.w3.org/2000/svg";
    const el = (tag, attrs, parent = svg) => {
      const e = document.createElementNS(NS, tag);
      for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
      parent.appendChild(e);
      return e;
    };

    // Paint chassis body Acid Yellow with dark bevel border
    const rects = svg.querySelectorAll(":scope > rect");
    if (rects[0]) {
      rects[0].setAttribute("fill", "#fbba0d");
      rects[0].setAttribute("stroke", "#141416");
      rects[0].setAttribute("stroke-width", "4");
    }
    // Paint tray recesses dark acid-charcoal
    for (let i = 1; i < rects.length; i++) {
      const fill = rects[i].getAttribute("fill");
      if (fill === "#26282c") {
        rects[i].setAttribute("fill", "#23211d");
        rects[i].setAttribute("stroke", "#141416");
        rects[i].setAttribute("stroke-width", "2");
      }
    }
    // Style knobs as brushed metallic aluminum Behringer TD-3 caps!
    svg.querySelectorAll(".knobface").forEach((c) => {
      c.setAttribute("fill", "#c4c8cc");
      c.setAttribute("stroke", "#2a2824");
      c.setAttribute("stroke-width", "4");
    });
    svg.querySelectorAll(".ctl.knob line").forEach((l) => {
      l.setAttribute("stroke", "#141416");
      l.setAttribute("stroke-width", "4");
    });
    // Make knob printed labels jet black on yellow chassis
    svg.querySelectorAll(".ctl.knob text").forEach((t) => {
      t.setAttribute("fill", "#141416");
    });

    // Add TD-3-AM secondary silkscreen labels under each knob!
    const knobSub = {
      MASTER: "VOLUME",
      SELECT: "PATTERN",
      PRESETS: "TEMPO",
      ALGORITHM: "ACCENT",
      KNOB1: "CUTOFF",
      KNOB2: "RESO",
      KNOB3: "ENV MOD",
      KNOB4: "DECAY",
    };
    svg.querySelectorAll(".ctl.knob").forEach((g) => {
      const lbl = g.querySelector("text");
      if (!lbl) return;
      const name = lbl.textContent.trim();
      const sub = knobSub[name];
      if (!sub) return;
      const cx = +lbl.getAttribute("x");
      const cy = +lbl.getAttribute("y") + 74;
      const t = el("text", {
        x: cx, y: cy, "text-anchor": "middle",
        "font-family": "'Barlow Semi Condensed', sans-serif",
        fill: "#141416", class: "td3-sub",
      }, g);
      t.textContent = sub;
    });

    // Add crisp TD-3-AM Acid Smiley badge on the left bezel margin
    const sm = el("g", { opacity: "0.92" });
    el("circle", { cx: 34, cy: 152, r: 18, fill: "none", stroke: "#141416", "stroke-width": "2.8" }, sm);
    el("ellipse", { cx: 28, cy: 147, rx: 2.3, ry: 4.5, fill: "#141416" }, sm);
    el("ellipse", { cx: 40, cy: 147, rx: 2.3, ry: 4.5, fill: "#141416" }, sm);
    el("path", { d: "M 23 155 Q 34 168 45 155", fill: "none", stroke: "#141416", "stroke-width": "2.6", "stroke-linecap": "round" }, sm);
    el("line", { x1: 21, y1: 156, x2: 25, y2: 153, stroke: "#141416", "stroke-width": "2.2" }, sm);
    el("line", { x1: 47, y1: 156, x2: 43, y2: 153, stroke: "#141416", "stroke-width": "2.2" }, sm);
  }

  // 3. Add a crisp Acid Yellow TD-3-AM quick-start control guide under the bar
  const main = document.querySelector("main");
  if (main) {
    const guide = document.createElement("section");
    guide.className = "td3-guide";
    guide.innerHTML = `
      <h2>TD-3-AM Quick Control Map</h2>
      <div class="td3-grid">
        <div><kbd>PLAY</kbd> Start / Stop acid sequencer</div>
        <div><kbd>KNOB 1–4</kbd> Cutoff · Resonance · Env Mod · Decay</div>
        <div><kbd>ALGORITHM</kbd> Accent amount (C13 + VCA punch)</div>
        <div><kbd>PRESETS</kbd> Tempo BPM (<kbd>SEL</kbd> + turn = Tune)</div>
        <div><kbd>SELECT</kbd> Pattern I-1A..IV-8B (64 patterns)</div>
        <div><kbd>EDIT</kbd> Flip Waveform: Sawtooth ↔ Square</div>
        <div><kbd>ENV</kbd> Toggle DS-1 Distortion ON / OFF</div>
        <div><kbd>FX</kbd> Distortion panel + Live Oscilloscope</div>
        <div><kbd>SEQ</kbd> 16-Step Grid · Pitch Write · Time Mode</div>
        <div><kbd>ARP</kbd> RAND — Generate instant Acid pattern</div>
        <div><kbd>LFO</kbd> Chain Sections A + B (32-step loop)</div>
        <div><kbd>SAVE</kbd> Save all patches &amp; 64 patterns</div>
      </div>`;
    const speak = document.getElementById("speak");
    if (speak) main.insertBefore(guide, speak);
    else main.appendChild(guide);
  }
})();

export function attach() {}
export function message() {}
