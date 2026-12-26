#!/usr/bin/env python3
"""Build the astroagent site into _site/: one page per language (en at the root, fr/es/it in subfolders).

Run from the repository root: python3 site/build.py
"""
import html
import json
import re
import shutil
from pathlib import Path

from i18n import LANGS
from usage import USAGE, SESSION, resolve

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "_site"
REPO = "https://github.com/jjmartres/astroagent"
SITE = "https://jjmartres.github.io/astroagent/"
ORDER = ["en", "fr", "es", "it"]
CURRENT = ' aria-current="true"'


def esc(s):
    return html.escape(s, quote=True)


def symbol_inline(cls="mark"):
    """The symbol with the frame in currentColor and the star in the OIII token."""
    svg = (ROOT / "brand" / "astroagent-symbol.svg").read_text()
    paths = re.findall(r'<path fill="([^"]+)"((?: fill-rule="evenodd")?) d="([^"]+)"/>', svg)
    out = []
    for i, (_, rule, d) in enumerate(paths):
        fill = "var(--oiii)" if i == len(paths) - 1 else "currentColor"
        out.append(f'<path fill="{fill}"{rule} d="{d}"/>')
    return f'<svg class="{cls}" viewBox="0 0 256 256" aria-hidden="true">{"".join(out)}</svg>'


def split_tool(call):
    """'astroagent - x(args)' -> ('astroagent - x', '(args)'); a call without arguments keeps its whole name."""
    i = call.find("(")
    return (call, "") if i < 0 else (call[:i], call[i:])


def render_card(questions, u):
    """A choice box as the panel shows it (ask_user): the options, the recommended one marked, the user's choice selected."""
    out = []
    for header, question, options, chosen in questions:
        badge = '<span class="rec">Recommended</span>'
        opts = "".join(
            f'<span class="opt{" sel" if k == chosen else ""}">{esc(resolve(label, u))}{badge if rec else ""}</span>'
            for k, (label, rec) in enumerate(options))
        out.append(f'<div class="q"><p><span class="hd">{esc(resolve(header, u))}</span>{esc(resolve(question, u))}</p>'
                   f'<div class="opts">{opts}<span class="other">Other…</span></div></div>')
    return f'<div class="perm ask">{"".join(out)}<span class="pbtn allow send">Send</span></div>'


def render_session(u):
    """The conversation in the panel's own markup (src/PanelPage.h): messages, tool lines, choice and approval boxes."""
    out = []
    for kind, payload in SESSION:
        if kind == "user":
            out.append(f'<div class="msg user">{esc(resolve(payload, u))}</div>')
        elif kind == "ans":
            out.append(f'<div class="msg user ans">{esc(resolve(payload, u))}</div>')
        elif kind == "card":
            out.append(render_card(payload, u))
        elif kind == "approve":
            tool, text, detail = payload
            out.append(f'<div class="perm approve"><p><b>{esc(tool)}</b> {esc(resolve(text, u))}</p><pre>{esc(detail)}</pre>'
                       f'<p class="why">Approve only if it is what you agreed to.</p>'
                       f'<span class="pbtn allow">Approve</span><span class="pbtn reject">Decline</span></div>')
        elif kind == "job":
            bar, result = payload
            out.append(f'<div class="note job" data-bar="{esc(bar)}">{esc(result)}</div>')
        elif kind == "think":
            out.append(f'<div class="think" data-text="{esc(resolve(payload, u))}"></div>')
        elif kind == "say":
            out.append(f'<div class="msg agent"><p>{esc(resolve(payload, u))}</p></div>')
        elif kind == "note":
            out.append(f'<div class="note sep">{esc(resolve(payload, u))}</div>')
        elif kind == "ws":
            show, hide = payload
            out.append(f'<div class="ws" data-show="{show}" data-hide="{hide}"></div>')
        else:
            name, args = split_tool(payload[0])
            out.append(f'<div class="tool"><span class="lbl">{esc(name)} <span class="st">· completed</span></span>'
                       f'<div class="tdet"><div class="ts">{esc(args)}</div><pre>{esc(chr(10).join(payload[1]))}</pre></div></div>')
    return "\n".join(out)


# PixInsight's explorer windows, docked as vertical tabs on the left of the workspace: (label, icon colour)
TABS = "".join(f'<span><i style="background:{c}"></i>{t}</span>' for t, c in [
    ("Process Console", "#5B8DEF"), ("Process Explorer", "#E0A33B"), ("File Explorer", "#6CBF5A"),
    ("Object Explorer", "#C46FD8"), ("Script Editor", "#E5484D"), ("History Explorer", "#3CC6C2")])
TOOLBAR = "".join(f'<i style="background:{c}"></i>' + ('<b></b>' if k in (3, 7, 11) else "") for k, c in enumerate(
    ["#8A9099", "#8A9099", "#8A9099", "#8A9099", "#5B8DEF", "#E0A33B", "#6CBF5A", "#C46FD8",
     "#8A9099", "#8A9099", "#3CC6C2", "#E5484D", "#8A9099", "#8A9099"]))

PHOTO = "SH2-112_HOO_2026-11-16.jpg"  # the final image of the Sh2-112 run, 2048 × 1132


def win(view_id, inner, cls, group, end=""):
    """An image window of PixInsight's workspace: its title bar (view id, close, iconize, shade, maximize) and the image."""
    end_attr = f' data-end="{end}"' if end else ""
    return (f'<div class="pi-win {cls}" data-group="{group}"{end_attr}>'
            f'<div class="pi-wt"><span>{esc(view_id)}</span><i>×</i><i>—</i><i>▲</i><i>□</i></div>'
            f'<div class="pi-wi">{inner}</div></div>')


def workspace(pre):
    img = lambda cls="": f'<img src="{pre}results/{PHOTO}" alt="" width="2048" height="1132" class="{cls}" decoding="async">'
    def compare(labels, cls):
        return "".join(f'<figure class="pi-crop {cls}{k}">{img()}<figcaption>{esc(l)}</figcaption></figure>'
                       for k, l in enumerate(labels, 1))
    return "".join([
        win("D1", img("d1"), "w-d1", "masters"),
        win("D2", img("d2"), "w-d2", "masters"),
        win("D1", img("d1") + '<span class="pi-grid"></span><span class="pi-tag">astrometric solution</span>', "w-solved", "solved"),
        win("__aa_compare", compare(["s1", "s2", "s3"], "st"), "w-cmp", "compare", "hidden"),
        win("__aa_compare", compare(["HOO", "SHO", "Foraxx"], "pa"), "w-cmp", "palettes", "hidden"),
        win("SH2_112_HOO", img(), "w-final", "final"),
    ])


NEBULIS_URL = "https://nebulis.app/"
TELESCOPE_LIVE_URL = "https://telescope.live/"
PIXINSIGHT_URL = "https://pixinsight.com/"
# Product names linked in the page text: (word, pattern, url)
LINKS = [
    ("Nebulis", r"\bNebulis\b(?! Connector)", NEBULIS_URL),
    ("Telescope.live", r"Telescope\.live", TELESCOPE_LIVE_URL),
    ("PixInsight", r"\bPixInsight\b", PIXINSIGHT_URL),
]
SKIP = ("a", "b", "pre", "code", "script", "style", "button", "svg", "title", "textarea")


def link_names(html):
    """Link every visible mention of Nebulis, Telescope.live and PixInsight, except inside links, code, the PixInsight mock-up and the head."""
    head, sep, body = html.partition("<body")
    parts = re.split(r"(<[^>]+>)", body)
    depth, in_cc = 0, 0  # in_cc: how many figures deep inside the mock-up (it holds figures of its own)
    for i, part in enumerate(parts):
        if part.startswith("<"):
            m = re.match(r"</?([a-zA-Z0-9]+)", part)
            tag = m.group(1).lower() if m else ""
            closing = part.startswith("</")
            if tag == "figure" and (in_cc or 'class="pi"' in part):
                in_cc += -1 if closing else 1
            elif tag in SKIP and not part.endswith("/>"):
                depth += -1 if closing else 1
        elif depth == 0 and not in_cc and i > 0:
            for word, pattern, url in LINKS:
                if word in parts[i]:
                    parts[i] = re.sub(pattern, f'<a class="ext" href="{url}">{word}</a>', parts[i])
    return head + sep + "".join(parts)


ICONS = {  # 24 px stroke icons for the gains grid
    "g1": '<rect x="3" y="4" width="18" height="16" rx="2"/><path d="M15 4v16M18 8h0M18 11h0"/>',
    "g2": '<path d="M4 5h16v11H10l-4 4v-4H4z"/><path d="M8 10h8M8 13h5"/>',
    "g3": '<path d="M4 7h9M17 7h3M4 17h3M11 17h9"/><circle cx="15" cy="7" r="2"/><circle cx="9" cy="17" r="2"/>',
    "g4": '<path d="M5 12.5l4.5 4.5L19 7.5"/>',
    "g5": '<rect x="5" y="11" width="14" height="10" rx="2"/><path d="M8 11V8a4 4 0 0 1 8 0v3"/>',
    "g6": '<path d="M4 12a8 8 0 1 0 2.4-5.7"/><path d="M4 4v4h4M12 8v4l3 2"/>',
}


def icon(k):
    return f'<svg class="ic" viewBox="0 0 24 24" aria-hidden="true">{ICONS[k]}</svg>'


def markup(s):
    """Escape an install step, set `code` in code and menu paths (Script → Development → CodeSign) in bold."""
    s = esc(s)
    s = re.sub(r"`([^`]+)`", r"<code>\1</code>", s)
    s = re.sub(r"((?:[A-Z]\w*(?: [A-Z]\w*)* → )+[A-Z]\w*(?: [A-Z]\w*)*)", r"<b>\1</b>", s)
    return s


def code_block(t, text):
    return (f'<div class="code"><pre><code>{esc(text)}</code></pre>'
            f'<button type="button" class="copy" data-copied="{esc(t["copied"])}">{esc(t["copy"])}</button></div>')


BUILD_GUIDE = f"{REPO}/blob/main/docs/BUILD.md"
CLASSIC = "https://github.com/jjmartres/astroagent-classic"
INSTALL_MAKE = "make"
INSTALL_ADAPTER = "npm install --prefix ~/.astroagent/adapters @agentclientprotocol/claude-agent-acp"


# Final images of real runs, in site/results/ (the web JPEG of each run, 2048 px wide)
# (image, width, height, second version or None); a run with a second version spans the row
RESULTS = [("NGC891_RGB_2026-11-15.jpg", 2048, 1088, None), ("SH2-112_HOO_2026-11-16.jpg", 2048, 1132, None),
           ("M16_SHO_2026-11-17.jpg", 2048, 1991, "M16_HOO_2026-11-17.jpg"), ("NGC3521_LRGB_2026-11-18.jpg", 2048, 1355, None)]


def page(lang):
    t = LANGS[lang]
    u = USAGE[lang]
    pre = "" if lang == "en" else "../"
    url = SITE if lang == "en" else f"{SITE}{lang}/"
    alts = "".join(
        f'<link rel="alternate" hreflang="{l}" href="{SITE if l == "en" else SITE + l + "/"}">' for l in ORDER)
    switch = "".join(
        f'<a href="{pre}{"" if l == "en" else l + "/"}" hreflang="{l}" lang="{l}"'
        f'{CURRENT if l == lang else ""}>{l.upper()}</a>' for l in ORDER)
    phases = [("ph1", [1, 2, 3, 4]), ("ph2", [5]), ("ph3", [6, 7, 8]), ("ph4", [9, 10, 11, 12])]
    stages = "".join(
        f'<li><h4>{esc(t[pk])}</h4><ol start="{steps[0]}">'
        + "".join(f'<li><span class="num">{n:02d}</span>{esc(t[f"s{n}"])}</li>' for n in steps)
        + "</ol></li>" for pk, steps in phases)
    gains = "".join(f'<article class="gain">{icon(f"g{i}")}<h3>{esc(t[f"g{i}"])}</h3><p>{esc(t[f"g{i}d"])}</p></article>'
                    for i in range(1, 7))
    know = "".join(f'<li><h4>{esc(t[f"f{i}"])}</h4><p>{esc(t[f"f{i}d"])}</p></li>' for i in range(1, 7))
    loop = "".join(f'<li><span class="step">{i}</span><h3>{esc(t[f"l{i}"])}</h3><p>{esc(t[f"l{i}d"])}</p></li>' for i in range(1, 4))
    chat = render_session(u)
    def result(i, img, w, h, alt):
        k = f"r{i}"
        badge = f'<span class="source">{esc(t[k + "_badge"])}</span>' if k + "_badge" in t else ""
        specs = "".join(f"<div><dt>{esc(a)}</dt><dd>{esc(b)}</dd></div>" for a, b in zip(t["r_spec"], t[k + "_specs"]))
        links = f'<a href="{pre}results/{img}">{esc(t["r_open"])} ↗</a>'
        if alt:
            links += f'<a href="{pre}results/{alt}">{esc(t["r_alt"])} ↗</a>'
        return (f'<article class="result"><a class="shot" href="{pre}results/{img}" aria-label="{esc(t[k + "_title"])}: {esc(t["r_open"])}">'
                f'<img src="{pre}results/{img}" width="{w}" height="{h}" loading="lazy" alt="{esc(t[k + "_title"])}">{badge}</a>'
                f'<div class="result-body"><h3>{esc(t[k + "_title"])}</h3>'
                f'<ul class="facts">{"".join(f"<li>{esc(m)}</li>" for m in t[k + "_meta"])}</ul>'
                f'<dl class="specs">{specs}</dl>'
                f'<ul class="points">{"".join(f"<li>{esc(m)}</li>" for m in t[k + "_points"])}</ul>'
                f'<p class="open">{links}</p></div></article>')
    results = "".join(result(i, *r) for i, r in enumerate(RESULTS, 1))
    tips = "".join(f'<li><h4>{esc(h)}</h4><p>{esc(p)}</p></li>' for h, p in u["tips"])
    reqs = "".join(f"<li>{esc(r)}</li>" for r in t["rq"])
    sign_steps = "".join(f"<li>{markup(s)}</li>" for s in t["in3_steps"])
    codes = {2: INSTALL_MAKE, 5: INSTALL_ADAPTER}
    def step(n):
        body = f'<p class="small">{markup(t[f"in{n}d"])}</p>'
        if n in codes:
            body = code_block(t, codes[n]) + body
        if n == 3:
            body += f'<ol class="sub-steps">{sign_steps}</ol>'
        return f'<li><span class="step">{n}</span><div><h3>{esc(t[f"in{n}"])}</h3>{body}</div></li>'
    steps = "".join(step(n) for n in range(1, 7))
    return f"""<!DOCTYPE html>
<html lang="{lang}" data-theme="dark">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{esc(t["title"])}</title>
<meta name="description" content="{esc(t["meta"])}">
<link rel="canonical" href="{url}">
{alts}<link rel="alternate" hreflang="x-default" href="{SITE}">
<meta property="og:title" content="astroagent">
<meta property="og:description" content="{esc(t["meta"])}">
<meta property="og:image" content="{SITE}og.png">
<meta property="og:url" content="{url}">
<meta name="twitter:card" content="summary_large_image">
<link rel="icon" href="{pre}favicon.ico" sizes="48x48">
<link rel="icon" href="{pre}favicon.svg" type="image/svg+xml">
<link rel="apple-touch-icon" href="{pre}apple-touch-icon.png">
<link rel="manifest" href="{pre}site.webmanifest">
<meta name="theme-color" content="#0B1220">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link href="https://fonts.googleapis.com/css2?family=IBM+Plex+Mono:wght@400;500&family=IBM+Plex+Sans:wght@400;500;600&family=Sora:wght@600&display=swap" rel="stylesheet">
<link rel="stylesheet" href="{pre}style.css">
<script>try{{var s=localStorage.getItem('aa-theme');if(s)document.documentElement.dataset.theme=s;}}catch(e){{}}</script>
</head>
<body>
<header class="top">
  <div class="wrap bar">
    <a class="brand" href="{pre}{"" if lang == "en" else lang + "/"}">{symbol_inline()}<span>astroagent</span></a>
    <nav aria-label="Main">
      <a href="#gains">{esc(t["nav_gains"])}</a>
      <a href="#how">{esc(t["nav_how"])}</a>
      <a href="#install">{esc(t["nav_install"])}</a>
      <a href="#results">{esc(t["nav_results"])}</a>
    </nav>
    <div class="tools">
      <div class="langs" role="group" aria-label="{esc(t["lang_switch"])}">{switch}</div>
      <button type="button" class="theme" aria-label="{esc(t["theme"])}" title="{esc(t["theme"])}">
        <svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 3a9 9 0 1 0 9 9 7 7 0 0 1-9-9z"/></svg>
      </button>
      <a class="gh" href="{REPO}" aria-label="GitHub"><svg viewBox="0 0 16 16" aria-hidden="true"><path d="M8 0a8 8 0 0 0-2.53 15.59c.4.07.55-.17.55-.38v-1.33c-2.23.48-2.7-1.07-2.7-1.07-.36-.92-.89-1.17-.89-1.17-.73-.5.06-.49.06-.49.8.06 1.23.83 1.23.83.71 1.22 1.87.87 2.33.66.07-.52.28-.87.5-1.07-1.78-.2-3.65-.89-3.65-3.95 0-.87.31-1.59.82-2.15-.08-.2-.36-1.02.08-2.12 0 0 .67-.21 2.2.82a7.6 7.6 0 0 1 4 0c1.53-1.04 2.2-.82 2.2-.82.44 1.1.16 1.92.08 2.12.51.56.82 1.28.82 2.15 0 3.07-1.87 3.75-3.66 3.95.29.25.54.73.54 1.48v2.2c0 .21.15.46.55.38A8 8 0 0 0 8 0z"/></svg></a>
    </div>
  </div>
</header>

<main>
<section class="hero">
  <div class="wrap">
    <div class="hero-text">
      <p class="kicker">{esc(t["hero_kicker"])}</p>
      <h1>{esc(t["hero_h1"])}</h1>
      <p class="lead">{esc(t["hero_lead"])}</p>
      <p class="assist"><strong>{esc(t["ai_note_h"])}</strong> {esc(t["ai_note"])}</p>
      <div class="ctas">
        <a class="btn primary" href="#install">{esc(t["cta_install"])}</a>
        <a class="btn" href="{REPO}">{esc(t["cta_github"])}</a>
      </div>
    </div>
    <div class="stage">
      <figure class="pi" aria-label="{esc(u["caption"])}">
        <div class="pi-title"><i></i><i></i><i></i><span>PixInsight 1.9.6</span>
          <span class="pi-ctl"><button type="button" class="pi-replay">↻ {esc(u["replay"])}</button><button type="button" class="pi-skip">⏭ {esc(u["skip"])}</button></span></div>
        <div class="pi-tools" aria-hidden="true">{TOOLBAR}</div>
        <div class="pi-body">
          <div class="pi-tabs" aria-hidden="true">{TABS}</div>
          <div class="pi-ws" aria-hidden="true">{workspace(pre)}</div>
          <div class="pi-panel">
            <div class="pi-wt"><span>Astroagent</span><i>×</i><i>—</i><i>▲</i><i>□</i></div>
            <header>{symbol_inline("pp-mark")}<span class="name">Astroagent</span><span class="status"><span class="dot"></span><span class="txt">Claude · ready</span></span></header>
            <div class="log">{chat}</div>
            <div class="composer">
              <div class="jobbar"><span class="dot"></span><span class="txt"></span></div>
              <div class="box"><span class="ta"><span class="ph">Ask Astroagent...</span><span class="typed"></span></span>
                <span class="go"><svg viewBox="0 0 24 24"><path d="M3.4 20.4 21 12 3.4 3.6 3.4 10l12.6 2-12.6 2z"/></svg></span></div>
              <div class="hint">Return sends · Shift+Return for a new line</div>
            </div>
            <div class="pfoot"><span>© 2026 Jean-Jacques Martrès · v1.0.1 · AI-assisted, not AI-processed</span><span class="links"><u>Help</u><u>Sessions</u><u>Settings</u></span></div>
          </div>
        </div>
      </figure>
      <p class="caption">{esc(u["caption"])}</p>
    </div>
  </div>
</section>

<section id="gains" class="block">
  <div class="wrap">
    <p class="eyebrow">{esc(t["g_eyebrow"])}</p>
    <h2>{esc(t["g_title"])}</h2>
    <div class="gains">{gains}</div>
  </div>
</section>

<section id="how" class="block alt">
  <div class="wrap">
    <p class="eyebrow">{esc(t["how_eyebrow"])}</p>
    <h2>{esc(t["how_title"])}</h2>
    <p class="sub">{esc(t["how_lead"])}</p>
    <div class="how">
      <ol class="loop">{loop}</ol>
      <div class="term" aria-label="{esc(t["ap_example"])}">
        <div class="term-bar"><i></i><i></i><i></i><span>{esc(t["ap_example"])}</span></div>
        <div class="term-body">
          <p><span class="tag">{esc(t["ap_measured"])}</span>{esc(t["ap_ex_measured"])}</p>
          <p><span class="tag">{esc(t["ap_proposal"])}</span>{esc(t["ap_ex_proposal"])}</p>
          <p><span class="tag">{esc(t["ap_why"])}</span>{esc(t["ap_ex_why"])}</p>
          <div class="thumbs"><span class="t1">s1</span><span class="t2">s2</span><span class="t3">s3</span></div>
          <p class="gate">{esc(t["ap_ex_gate"])}</p>
          <p class="ask">&gt; {esc(t["ap_ex_ask"])}<span class="cursor"></span></p>
        </div>
        <p class="note">{esc(t["ap_note"])}</p>
      </div>
    </div>
    <h3 class="minor">{esc(t["stages_title"])}</h3>
    <ol class="stages">{stages}</ol>
    <div class="duo">
      <div><h3 class="minor">{esc(t["talk_title"])}</h3><ul class="cards">{tips}</ul></div>
      <div><h3 class="minor">{esc(t["know_title"])}</h3><ul class="cards">{know}</ul></div>
    </div>
  </div>
</section>

<section id="install" class="block">
  <div class="wrap">
    <p class="eyebrow">{esc(t["in_eyebrow"])}</p>
    <h2>{esc(t["in_title"])}</h2>
    <p class="sub">{esc(t["in_sub"])} <a href="{BUILD_GUIDE}">docs/BUILD.md</a></p>
    <p class="notice"><strong>{esc(t["in_note_h"])}</strong> {esc(t["in_note"])}</p>
    <ol class="steps">{steps}</ol>
    <p class="small after">{esc(t["in_keep"])}</p>
    <p class="small after">{esc(t["in_classic"])} <a href="{CLASSIC}">astroagent-classic</a>.</p>
    <div class="reqs">
      <h3 class="minor">{esc(t["rq_title"])} <a class="badge" href="{REPO}/releases/latest">{esc(t["ver"])} {esc(t["st"])}</a></h3>
      <ul>{reqs}</ul>
    </div>
  </div>
</section>

<section id="results" class="block alt">
  <div class="wrap">
    <p class="eyebrow">{esc(t["r_eyebrow"])}</p>
    <h2>{esc(t["r_title"])}</h2>
    <p class="sub">{esc(t["r_lead"])}</p>
    <div class="results">{results}</div>
  </div>
</section>
</main>

<footer class="foot">
  <div class="wrap">
    <a class="brand" href="{REPO}">{symbol_inline()}<span>astroagent</span></a>
    <p>{esc(t["ft_credits"])} {esc(t["ft_scope"])}</p>
  </div>
</footer>
<script src="{pre}site.js"></script>
</body>
</html>
"""


def main():
    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir()
    src = Path(__file__).resolve().parent
    for f in ("style.css", "site.js"):
        shutil.copy(src / f, OUT / f)
    for f in (ROOT / "brand" / "icons").iterdir():
        shutil.copy(f, OUT / f.name)
    shutil.copytree(ROOT / "brand", OUT / "brand", ignore=shutil.ignore_patterns("icons"))
    shutil.copytree(src / "results", OUT / "results")
    og = src / "og.png"
    if og.exists():
        shutil.copy(og, OUT / "og.png")
    (OUT / "site.webmanifest").write_text(json.dumps({
        "name": "astroagent", "short_name": "astroagent", "start_url": "./", "display": "standalone",
        "theme_color": "#0B1220", "background_color": "#0B1220",
        "icons": [
            {"src": "icon-192.png", "sizes": "192x192", "type": "image/png"},
            {"src": "icon-512.png", "sizes": "512x512", "type": "image/png"},
            {"src": "maskable-512.png", "sizes": "512x512", "type": "image/png", "purpose": "maskable"},
        ]}, indent=2))
    for lang in ORDER:
        d = OUT if lang == "en" else OUT / lang
        d.mkdir(exist_ok=True)
        (d / "index.html").write_text(link_names(page(lang)), encoding="utf-8")
    (OUT / ".nojekyll").write_text("")
    print("built", sorted(str(p.relative_to(OUT)) for p in OUT.rglob("index.html")))


if __name__ == "__main__":
    main()
