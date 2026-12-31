// PanelPage.h: the HTML page of the panel's conversation view, in the astroagent brand (brand/BRAND.md):
// light background (the site's light theme), night ink text, OIII teal for the star and the agent's accents, H-alpha red for errors only,
// IBM Plex Sans / Mono when installed. The page exposes add(html), setBusy(b), takeOutbox() and clearAll() to the module;
// the composer (the input box at the bottom) queues the user's requests, which the module collects with takeOutbox();
// the header (logo, name, status) and the footer are native controls of the panel.

#ifndef __PanelPage_h
#define __PanelPage_h

#include <string>

namespace panelpage
{

// The symbol (night ink frame and curve, OIII star), for light backgrounds.
static const char* SYMBOL_SVG =
   "<svg viewBox=\"0 0 256 256\" aria-hidden=\"true\">"
   "<path fill=\"#0E1A2B\" fill-rule=\"evenodd\" d=\"M72,20H184A52,52 0 0 1 236,72V184A52,52 0 0 1 184,236H72A52,52 0 0 1 20,184V72A52,52 0 0 1 72,20ZM72,40H184A32,32 0 0 1 216,72V184A32,32 0 0 1 184,216H72A32,32 0 0 1 40,184V72A32,32 0 0 1 72,40Z\"/>"
   "<path fill=\"#0E1A2B\" d=\"M80.96,190.83C85.79,138.64 98.05,115.76 126.18,108.73A9.0,9.0 0 0 0 121.82,91.27C85.95,100.24 68.21,133.36 63.04,189.17A9.0,9.0 0 0 0 80.96,190.83Z\"/>"
   "<path fill=\"#14A3A0\" d=\"M170.00,58.00 Q175.12,84.88 202.00,90.00 Q175.12,95.12 170.00,122.00 Q164.88,95.12 138.00,90.00 Q164.88,84.88 170.00,58.00Z\"/>"
   "</svg>";

// The app icon (night tile, light curve, OIII star), for the process icon in PixInsight.
static const char* APP_ICON_SVG =
   "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 256 256\">"
   "<path fill=\"#0E1A2B\" d=\"M56,0H200A56,56 0 0 1 256,56V200A56,56 0 0 1 200,256H56A56,56 0 0 1 0,200V56A56,56 0 0 1 56,0Z\"/>"
   "<g transform=\"translate(128,128) scale(1.12) translate(-132,-128)\">"
   "<path fill=\"#E9EEF4\" d=\"M89.95,187.21C93.68,144.34 103.34,127.77 124.12,121.38A14.0,14.0 0 0 0 115.88,94.62C84.66,104.23 66.32,135.66 62.05,184.79A14.0,14.0 0 0 0 89.95,187.21Z\"/>"
   "<path fill=\"#14A3A0\" d=\"M172.00,56.00 Q177.76,82.24 204.00,88.00 Q177.76,93.76 172.00,120.00 Q166.24,93.76 140.00,88.00 Q166.24,82.24 172.00,56.00Z\"/>"
   "</g></svg>";

// The same symbol as a standalone SVG document, for Bitmap::FromSVG.
static const char* SYMBOL_SVG_STANDALONE =
   "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 256 256\">"
   "<path fill=\"#0E1A2B\" fill-rule=\"evenodd\" d=\"M72,20H184A52,52 0 0 1 236,72V184A52,52 0 0 1 184,236H72A52,52 0 0 1 20,184V72A52,52 0 0 1 72,20ZM72,40H184A32,32 0 0 1 216,72V184A32,32 0 0 1 184,216H72A32,32 0 0 1 40,184V72A32,32 0 0 1 72,40Z\"/>"
   "<path fill=\"#0E1A2B\" d=\"M80.96,190.83C85.79,138.64 98.05,115.76 126.18,108.73A9.0,9.0 0 0 0 121.82,91.27C85.95,100.24 68.21,133.36 63.04,189.17A9.0,9.0 0 0 0 80.96,190.83Z\"/>"
   "<path fill=\"#14A3A0\" d=\"M170.00,58.00 Q175.12,84.88 202.00,90.00 Q175.12,95.12 170.00,122.00 Q164.88,95.12 138.00,90.00 Q164.88,84.88 170.00,58.00Z\"/>"
   "</svg>";

inline std::string Page()
{
   std::string p = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8">
<style>
:root {
  --sky:#F4F6F9; --surface:#FFFFFF; --surface2:#EEF2F6; --line:#D8E0EA;
  --text:#0E1A2B; --muted:#536173; --oiii:#14A3A0; --oiii-text:#0B7C79; --ha:#C9363B;
  --display:"Sora","Avenir Next",system-ui,sans-serif;
  --body:"IBM Plex Sans",system-ui,-apple-system,"Segoe UI",sans-serif;
  --mono:"IBM Plex Mono",ui-monospace,Menlo,Consolas,monospace;
  color-scheme: light;
}
* { box-sizing: border-box; }
html, body { margin:0; height:100%; overflow:hidden; background:var(--sky); color:var(--text); font:400 13px/1.55 var(--body); }
header { position:sticky; top:0; z-index:2; display:flex; align-items:center; gap:8px; padding:8px 12px;
  background:color-mix(in srgb, var(--sky) 90%, transparent); backdrop-filter:blur(6px); border-bottom:1px solid var(--line); }
header svg { width:22px; height:22px; flex:none; }
header .name { font:600 15px var(--display); letter-spacing:-0.01em; }
#status { margin-left:auto; display:inline-flex; align-items:center; gap:6px; font:500 11px var(--mono); color:var(--muted);
  padding:2px 9px; border:1px solid var(--line); border-radius:999px; }
#status .dot { width:6px; height:6px; border-radius:50%; background:var(--muted); }
#status.busy { color:var(--oiii-text); border-color:color-mix(in srgb, var(--oiii) 45%, transparent);
  background:color-mix(in srgb, var(--oiii) 10%, transparent); }
#status.busy .dot { background:var(--oiii); animation:pulse 1.2s ease-in-out infinite; }
#status.error { color:var(--ha); border-color:color-mix(in srgb, var(--ha) 45%, transparent); }
#status.error .dot { background:var(--ha); }
@keyframes pulse { 50% { opacity:.25; } }
body { display:flex; flex-direction:column; }
main { flex:1; overflow-y:auto; padding:10px 12px 18px; }
.composer { flex:none; padding:8px 10px 10px; border-top:1px solid var(--line); background:var(--sky); }
.box { display:flex; align-items:flex-end; gap:8px; background:var(--surface); border:1px solid var(--line);
  border-radius:12px; padding:8px 8px 8px 12px; transition:border-color .15s, box-shadow .15s; }
.box:focus-within { border-color:var(--oiii); box-shadow:0 0 0 3px color-mix(in srgb, var(--oiii) 18%, transparent); }
textarea { flex:1; border:0; outline:0; resize:none; background:transparent; color:var(--text);
  font:400 13px/1.45 var(--body); min-height:40px; max-height:180px; padding:2px 0; }
textarea::placeholder { color:var(--muted); }
#go { flex:none; width:32px; height:32px; border:0; border-radius:9px; background:var(--oiii); color:#fff; cursor:pointer;
  display:grid; place-items:center; }
#go:disabled { background:var(--line); cursor:default; }
#go svg { width:16px; height:16px; fill:currentColor; }
#go.stop { background:var(--ha); }
#jobbar { display:none; margin:0 0 6px; padding:5px 10px; border:1px solid color-mix(in srgb, var(--oiii) 45%, transparent);
  background:color-mix(in srgb, var(--oiii) 8%, transparent); border-radius:8px; font:11px var(--mono); color:var(--oiii-text);
  white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
#jobbar.on { display:block; }
#jobbar .dot { display:inline-block; width:6px; height:6px; border-radius:50%; background:var(--oiii); margin-right:6px;
  animation:pulse 1.2s ease-in-out infinite; }
.hint { margin:5px 2px 0; font:11px var(--body); color:var(--muted); }
.msg { margin:0 0 12px; }
.user { margin-left:18%; padding:7px 11px; white-space:pre-wrap; background:var(--surface); border:1px solid var(--line); border-radius:10px 10px 2px 10px; }
.agent { padding:2px 0 2px 11px; border-left:2px solid var(--oiii); }
.agent p { margin:0 0 7px; } .agent p:last-child { margin-bottom:0; }
h2, h3, h4 { font-family:var(--display); font-weight:600; letter-spacing:-0.01em; margin:10px 0 6px; }
h2 { font-size:15px; } h3 { font-size:14px; } h4 { font-size:13px; color:var(--muted); }
ul, ol { margin:4px 0 8px; padding-left:20px; } li { margin:2px 0; }
b { font-weight:600; } a { color:var(--oiii-text); }
code { font:12px var(--mono); background:var(--surface2); border:1px solid var(--line); border-radius:4px; padding:0 4px; }
pre { background:var(--surface2); border:1px solid var(--line); border-radius:6px; padding:8px 10px; overflow-x:auto; }
pre code { background:none; border:0; padding:0; }
table { border-collapse:collapse; margin:6px 0 8px; font-size:12px; }
th, td { border:1px solid var(--line); padding:3px 8px; text-align:left; vertical-align:top; }
th { background:var(--surface2); font-weight:600; }
td { font-variant-numeric:tabular-nums; }
details.action { margin:0 0 10px 11px; font:11px var(--mono); color:var(--muted); }
details.action summary { cursor:pointer; list-style:none; }
details.action summary::before { content:"\25B8  "; color:var(--oiii); }
details.action[open] summary::before { content:"\25BE  "; }
details.action pre { font-size:11px; color:var(--text); white-space:pre-wrap; word-break:break-word; margin:4px 0 0; }
details.action.error summary, details.action.error summary::before { color:var(--ha); }
.note { margin:0 0 10px; font:11px var(--mono); color:var(--muted); }
.note.error { color:var(--ha); }
img.preview { display:block; max-width:100%; max-height:420px; margin:0 0 12px 11px; border-radius:6px; border:1px solid var(--line); }
.tool { margin:0 0 8px 11px; font:11px var(--mono); color:var(--muted); }
.tool::before { content:"\2699  "; color:var(--oiii); }
.tool.failed, .tool.failed::before { color:var(--ha); }
.tool .st { opacity:.75; }
.tool.has-detail .lbl { cursor:pointer; }
.tool.has-detail .lbl::after { content:"  \25B8"; color:var(--oiii); }
.tool.has-detail.open .lbl::after { content:"  \25BE"; }
.tool .tdet { display:none; margin-top:4px; }
.tool.open .tdet { display:block; }
.tool .tdet pre { font-size:11px; color:var(--text); white-space:pre-wrap; word-break:break-word; margin:0; }
.tool .tdet .ts { color:var(--muted); margin-bottom:2px; }
.perm { margin:0 0 12px; padding:10px 12px; background:var(--surface); border:1px solid var(--oiii); border-radius:8px; }
.perm p { margin:0 0 8px; }
.perm button { font:12px var(--sans); margin:0 6px 0 0; padding:4px 10px; border-radius:6px; cursor:pointer;
  border:1px solid var(--line); background:var(--surface2); color:var(--text); }
.perm button.allow { border-color:var(--oiii); color:var(--oiii-text); }
.perm button.reject { color:var(--ha); }
.perm.done { border-color:var(--line); color:var(--muted); }
.perm pre { max-height:220px; overflow:auto; font-size:11px; margin:0 0 8px; white-space:pre-wrap; word-break:break-word; }
.perm .why { font-size:11px; color:var(--muted); margin:0 0 8px; }
.ask .q { margin:0 0 10px; }
.ask .hd { display:inline-block; font:10px var(--mono); text-transform:uppercase; letter-spacing:.04em; color:var(--oiii-text);
  border:1px solid color-mix(in srgb, var(--oiii) 45%, transparent); border-radius:4px; padding:1px 5px; margin-right:6px; }
.ask .opts { display:flex; flex-direction:column; gap:5px; margin:6px 0 0; }
.ask .perm-opt, .ask button.opt { display:block; width:100%; text-align:left; margin:0; padding:6px 10px; }
.ask button.opt small { display:block; color:var(--muted); font-size:11px; margin-top:2px; }
.ask .rec { font:10px var(--mono); color:var(--oiii-text); border:1px solid var(--oiii); border-radius:4px; padding:0 4px; margin-left:6px; }
.ask button.opt.sel { border-color:var(--oiii); background:color-mix(in srgb, var(--oiii) 12%, transparent); }
.ask input.other { width:100%; box-sizing:border-box; font:12px var(--sans); padding:5px 8px; border:1px solid var(--line);
  border-radius:6px; background:transparent; color:inherit; }
.ask .send { margin-top:4px; }
.hello { color:var(--muted); padding:28px 6px 6px; text-align:center; }
.hello svg { width:44px; height:44px; display:block; margin:0 auto 10px; }
.hello b { color:var(--text); font-family:var(--display); font-size:15px; }
#help, #sessions { display:none; position:fixed; inset:0; z-index:5; overflow-y:auto; background:var(--sky); padding:12px 16px 20px; }
#help.open, #sessions.open { display:block; }
#help .top, #sessions .top { display:flex; align-items:center; gap:8px; margin:0 0 6px; }
#help .top svg, #sessions .top svg { width:24px; height:24px; flex:none; }
#help .top h2, #sessions .top h2 { margin:0; flex:1; }
#help .close, #sessions .close, #sessions .row button { border:1px solid var(--line); background:var(--surface); color:var(--text);
  border-radius:6px; padding:3px 10px; cursor:pointer; font:12px var(--body); }
#help .close:hover, #sessions .close:hover, #sessions .row button:hover { border-color:var(--oiii); color:var(--oiii-text); }
#sessions p { margin:0 0 8px; color:var(--muted); }
#sessions .row { display:flex; align-items:center; gap:8px; background:var(--surface); border:1px solid var(--line);
  border-radius:8px; padding:7px 10px; margin:0 0 6px; }
#sessions .row .what { flex:1; min-width:0; }
#sessions .row .what b { font-weight:600; }
#sessions .row .what small { display:block; font:11px var(--mono); color:var(--muted); }
#sessions .row .cur { font:10px var(--mono); color:var(--oiii-text); margin-left:6px; }
#sessions .row button.forget.sure { border-color:var(--ha); color:var(--ha); }
#sessions .row button:disabled { opacity:.45; cursor:default; }
#help h3 { margin:14px 0 4px; }
#help p { margin:0 0 6px; }
#help .now { background:var(--surface); border:1px solid var(--line); border-radius:8px; padding:8px 10px; margin:6px 0 4px; }
#help .now div { font:11px var(--mono); color:var(--muted); }
#help .now b { color:var(--text); font-weight:500; }
#help .ex { font-style:italic; color:var(--muted); }
</style></head>
<body>
<main id="log"><div class="hello">@SYMBOL@<b>Process your astro nights by conversation.</b></div></main>
<div id="help">
  <div class="top">@SYMBOL@<h2>Astroagent help</h2><button class="close" onclick="hideHelp()">Close</button></div>
  <p>Astroagent lets an AI agent work in PixInsight while you talk to it. You decide; the agent measures,
  proposes and runs the processes. AI-assisted, not AI-processed.</p>
  <div class="now" id="help-now"></div>

  <h3>Talking to the agent</h3>
  <ul>
    <li><b>Return</b> sends, <b>Shift+Return</b> starts a new line.</li>
    <li>Each message carries what PixInsight shows (the open images, the active view, the project folder), folded
      under <i>PixInsight context sent</i>. &ldquo;This image&rdquo; means the active view.</li>
    <li>The agent's actions appear as small &#9881; lines; a line ending in &#9656; opens on a click to show what
      ran in PixInsight (the parameters and the result). Previews come back as images in the conversation.</li>
    <li>When the agent asks you to choose, a choice box shows the options, the recommended one marked and already
      selected: click an option (or type in <i>Other</i>), then <i>Send</i>. You can also just type your answer.</li>
    <li>While the agent works, the status at the top right says what it is doing (thinking, running a tool in
      PixInsight, waiting for you) and for how long; hovering it shows the last words of its reasoning when the agent
      shares them.</li>
    <li>A short chime tells you when the agent waits for you: a choice, a script to approve, or the end of a turn
      that took more than a few seconds (Settings: <i>Play a sound when the agent waits for you</i>). The panel can
      play it once you have typed or clicked in it.</li>
    <li><b>New conversation</b> clears the panel and starts afresh with the same agent.</li>
  </ul>
  <p class="ex">Try: &ldquo;Start processing M20&rdquo; (the agent follows Astroagent's processing guide, from the
  data to the final image) &middot; &ldquo;What do you see in this image?&rdquo; &middot; &ldquo;Clone it, then give it a gentle
  stretch and show me a preview&rdquo; &middot; &ldquo;Run BlurXTerminator on it as a job&rdquo;.</p>

  <h3>Jobs and the red stop button</h3>
  <p>Long processes (WBPP, BXT, SPCC, MGC, a long script) run as jobs: the bar above the message box shows the job
  and its time, and when it ends the panel sends its result to the agent, which carries on. WBPP runs in this
  PixInsight, its window included; PixInsight is locked while a tool runs.</p>
  <p>While the agent works, the send button turns into a red stop button. It ends the agent's turn and cancels a
  running job.</p>

  <h3>Projects and resuming</h3>
  <ul>
    <li>Each object the agent processes has a project: its state (the stages done and the decisions) is kept in
      <code>agentic/work/&lt;object&gt;/state.json</code>, so the processing resumes at the next stage, in any
      conversation.</li>
    <li>When a stage is done, the panel saves a PixInsight project (<code>output/&lt;object&gt;/pixinsight/</code>)
      with the images, previews and icons, your name as author, a description of the capture and a documentation
      page (<i>File &rarr; Project Documentation</i>). It is saved again at the end of each of the agent's turns that
      changed an image, so closing PixInsight loses nothing.</li>
    <li>The conversation, as the panel shows it, is kept with the object (<code>agentic/work/&lt;object&gt;/session/</code>)
      at the end of each turn. At the end, the agent builds one archive, <code>output/&lt;object&gt;/&lt;name&gt;_processing.zip</code>,
      with the PixInsight project, the final files, the documentation page, the session and a report of the stages
      that Nebulis shows, and stores it in Nebulis with your approval.</li>
    <li>What Nebulis shows (the image's title and history, the archive's title and notes) is in English, or in the
      conversation's language if you choose it: the agent asks once per object, before the first publication. The
      project's description and the report stay in English.</li>
    <li>Nothing published or archived names Astroagent: Nebulis, the project's description, its documentation page,
      the report and the archived conversation say the image was processed in PixInsight.</li>
    <li>Each picture published to Nebulis carries its own processing notes, one step a line, built from what was
      applied to it (never a folder, a site or a coordinate); the approval shows them before anything is sent. A
      picture published earlier with a short PixInsight history can get them with <i>nebulis_set_notes</i>. They need
      a Nebulis connector that sends notes: an older one sends the view's own history, and the agent says so.</li>
    <li>Before an image is shown as finished, <i>measure_colour</i> (Gate G14) judges its colour and its noise as a
      jury does: a lifted or tinted background, noisy faint areas and, for a narrowband palette, a pale brown with one
      hue. The notes, astrobin.json and the Reddit post name each filter as sold and the lines it passes, asked at
      stage 1, not the filter wheel's H or SII.</li>
    <li>The processing time (the time the agent and PixInsight worked, your reading and choices not counted) is kept
      with the object and shown in the project's description, its documentation page and the Nebulis report.</li>
    <li>When the panel opens, a card offers to resume the conversation of a recent project, or to start a new one.
      Opening a saved project with <i>File &rarr; Load Project</i> offers its conversation too.</li>
    <li>The footer's <b>Sessions</b> link lists every conversation kept with an object (agent, stage, date):
      <i>Resume</i> one, or <i>Forget</i> it (click twice). Forgetting removes only the link to the conversation;
      the object's state, project and images stay, and a new conversation picks up where the processing stands.</li>
  </ul>

  <h3>The workspace</h3>
  <p>After each of the agent's tools the panel hides the Process Console (it stays open after an error), brings the
  view being worked on to the front and hides the other views and icons. They stay open: the
  <b>View Explorer</b> (<b>Ctrl+Alt+V</b>, or <i>View &rarr; Explorer Windows &rarr; View Explorer</i>) and the view
  list at the bottom left show them all. The icons of a reopened project are hidden as soon as the agent is ready.
  Ask the agent to show a view or several (&ldquo;show me Ha_s1&rdquo;): the first is in front and the others behind it,
  since PixInsight lets no module place windows side by side. To compare (&ldquo;compare the three stretches&rdquo;), the
  agent builds one image, <b>__aa_compare</b>, with the views side by side and labelled, as you see them; it is closed
  when the next process changes an image, and is never saved in the project. Settings turns this off.</p>

  <h3>Settings</h3>
  <ul>
    <li><b>Agent</b>: the AI that answers (Claude, Pi, fw...). It must be installed and signed in on this computer.</li>
    <li><b>Program</b>: the agent's program when it is not the default one (your own build, or one outside the PATH).</li>
    <li><b>Astroagent's tools only</b> (recommended): the agent acts only through Astroagent's tools in PixInsight,
      with no shell and no access to your files. Unchecked, it keeps its own tools too. Every stage of a processing
      has its own tool (environment check, Nebulis reading and download, local folders, plate solving, mosaics,
      PixelMath, stretches, masks, gates...). What changes your Nebulis library (sub verdicts, publishing, the project archive)
      always waits for your <i>Approve</i>. When no tool does what is needed, the agent writes a script
      (<code>run_pjsr</code>); with Astroagent's tools only, it waits for you: <i>Run once</i>, <i>Allow for this
      conversation</i> or <i>Decline</i>. Some agents (Codex) cannot be kept to Astroagent's tools yet: Settings
      and the conversation say so.</li>
    <li><b>Web access</b> (with Astroagent's tools only): the agent keeps its web search and page reading (for Claude),
      to look up a telescope's page or a filter's curve; still no shell and no file access. An agent without web
      tools asks you instead.</li>
    <li><b>Programs folder</b>: where the agent's ACP adapter and Node.js are, if not in the usual folders.</li>
    <li><b>Workspace</b>: where the tools write: <code>agentic/</code> (working files and previews) and
      <code>output/</code> (results). The agent starts there.</li>
    <li><b>Export folder</b> (optional): at the export stage, the final files (XISF, TIFF, full-size and web JPEG),
      <code>astrobin.json</code> and <code>reddit_post.md</code> are copied to <code>&lt;folder&gt;/&lt;object&gt;/</code>;
      <code>{year}</code> in the path becomes the year. Files already there are kept unless you agree to replace them.</li>
    <li><b>Author</b>: your name, as the author of the saved PixInsight projects.</li>
    <li><b>Tidy the workspace</b>: the console hidden and the view being worked on in front after each tool.</li>
    <li><b>Play a sound when the agent waits for you</b>: a short chime for a choice, a script to approve, or the end
      of a long turn.</li>
    <li><b>Edit agents.json&hellip;</b>: defines the agents (adapter, command, how each is kept to Astroagent's tools).</li>
  </ul>
  <p>A change that affects the agent restarts it at your next message.</p>

  <h3>Setting up an agent</h3>
  <ul>
    <li>With Node.js installed, Astroagent fetches the agent's ACP adapter with <code>npx -y</code> the first time
      (it takes a minute, then npm's cache is used). To install it yourself instead (a faster start, a version you
      choose): <code>npm install --prefix ~/.astroagent/adapters &lt;adapter&gt;</code>, which stays out of your global
      packages, or <code>npm install -g</code> (with asdf, then run <code>asdf reshim nodejs</code>). An installed
      adapter is always used first. The agent itself (Claude Code, Codex, Pi) is yours to install.</li>
    <li><b>Claude</b>: Node.js, a Claude account (sign in once with <code>claude</code>), and the adapter:
      <code>npm install -g @agentclientprotocol/claude-agent-acp</code>.</li>
    <li><b>Codex</b>: a ChatGPT subscription or an OpenAI API key, and the adapter:
      <code>npm install -g @zed-industries/codex-acp</code>; it reads Astroagent's tools
      from <code>~/.codex/config.toml</code> (the panel shows the lines if they did not connect).</li>
    <li><b>Pi</b> and <b>fw</b>: install the agent and <code>npm install -g pi-acp</code>, then give it Astroagent's
      tools once (the panel shows how if they did not connect).</li>
    <li>Any agent that speaks the Agent Client Protocol can be added in agents.json.</li>
  </ul>

  <h3>What leaves your computer, what runs</h3>
  <ul>
    <li><b>To the agent and its AI provider</b> (asked once, before the first conversation): your messages, the
      tools' results (measurements, view, file and folder names, Nebulis object names), the PixInsight context, and
      the previews if you allow them. Nothing goes to Astroagent's author.</li>
    <li><b>Network</b>: the panel listens on <code>127.0.0.1</code> only (port 47820 or the next free one), for the
      agent it started, with a key that changes at each start; nothing outside this computer can reach it. The
      agent connects to its own provider. <code>fetch_url</code> reads a web page only when the agent asks, and the
      conversation shows the address. The Nebulis tools go through your Nebulis connector, to your Nebulis server.</li>
    <li><b>Programs</b>: the agent's ACP adapter you installed (through your login shell when agents.json says so,
      to give it your provider keys), and <code>open</code> to show agents.json in your text editor.</li>
    <li><b>Files</b>: the workspace (Settings), <code>agents.json</code> beside PixInsight's settings, the panel's
      settings through PixInsight, and short-lived files in the system's temporary folder.</li>
  </ul>

  <h3>When something goes wrong</h3>
  <ul>
    <li><i>Could not start</i> or <i>adapter not installed</i>: install the adapter (above), or give its folder in
      Settings: Programs folder.</li>
    <li><i>Did not connect to Astroagent's tools</i>: follow the hint shown in the conversation.</li>
    <li>The agent seems stuck: press the red stop button, then New conversation (the project's state lets it
      resume where the processing stands).</li>
    <li>The agent says it has no internet access: check Settings: Web access (Claude only).</li>
  </ul>
</div>
<div id="sessions">
  <div class="top">@SYMBOL@<h2>Sessions</h2><button class="close" onclick="hideSessions()">Close</button></div>
  <p>The conversations kept with the objects of the workspace. Forget removes only the link to a conversation:
  the object's state, PixInsight project and images stay, and a new conversation picks up where the processing stands.</p>
  <div id="sessions-list"></div>
</div>
<div class="composer">
  <div id="jobbar"></div>
  <div class="box">
    <textarea id="ta" rows="2" placeholder="Ask Astroagent..." autofocus></textarea>
    <button id="go" title="Send (Return)" disabled></button>
  </div>
  <div class="hint">Return sends &middot; Shift+Return for a new line</div>
</div>
<script>
var outbox = [], busy = false, cancelUrl = '', cancelToken = '';
var ICON_SEND = '<svg viewBox="0 0 24 24"><path d="M3.4 20.4 21 12 3.4 3.6 3.4 10l12.6 2-12.6 2z"/></svg>';
var ICON_STOP = '<svg viewBox="0 0 24 24"><rect x="6" y="6" width="12" height="12" rx="2"/></svg>';
var ta = document.getElementById('ta'), go = document.getElementById('go');
function refresh() {
  go.className = busy ? 'stop' : '';
  go.innerHTML = busy ? ICON_STOP : ICON_SEND;
  go.title = busy ? 'Stop the agent' : 'Send (Return)';
  go.disabled = !busy && ta.value.trim() === '';
  ta.style.height = 'auto';
  ta.style.height = Math.min(ta.scrollHeight, 180) + 'px';
}
function send() {
  var t = ta.value.trim();
  if (busy || !t) return;
  closeAsks('answered in the message box');
  document.querySelectorAll('.perm.resume:not(.done)').forEach(function (b) { b.className = 'perm ask resume done'; b.innerHTML = '<p>New conversation.</p>'; });
  outbox.push({t: 'send', text: t});
  ta.value = '';
  refresh();
}
// While a job runs the module reads nothing from this page, so the stop button also cancels the job
// directly through the module's local server; the queued 'stop' then ends the agent's turn.
function setCancel(url, token) { cancelUrl = url; cancelToken = token; }
// The job line: while a job runs the module cannot update the page, so the page asks the module's server.
var jobTimer = null;
function pollJob() {
  if (!cancelUrl) return;
  fetch(cancelUrl.replace(/cancel$/, 'job') + '?t=' + encodeURIComponent(cancelToken)).then(function (r) { return r.json(); })
    .then(function (j) {
      var bar = document.getElementById('jobbar');
      if (!j.id) { bar.className = ''; return; }
      var m = Math.floor(j.elapsed / 60), s = j.elapsed % 60;
      bar.innerHTML = '<span class="dot"></span>Job ' + j.id + ' \u00b7 ' + esc(j.tool) + ' \u00b7 ' +
        (j.cancelling ? 'cancelling' : j.state) + ' ' + m + ':' + (s < 10 ? '0' : '') + s +
        (j.progress ? ' \u00b7 ' + esc(j.progress) : '');
      bar.title = j.progress || '';
      bar.className = 'on';
    }).catch(function () {});
}
function cancelJob() {
  if (!cancelUrl) return;
  fetch(cancelUrl, {method: 'POST', body: cancelToken}).catch(function (e) {
    add('<div class="note error">The stop button could not reach the module: ' + String(e).replace(/</g, '&lt;') + '</div>');
  });
}
go.addEventListener('click', function () {
  if (busy) { workStopped = true; cancelJob(); outbox.push({t: 'stop'}); go.disabled = true; } else send();
});
ta.addEventListener('input', refresh);
ta.addEventListener('keydown', function (e) {
  if (e.key === 'Enter' && !e.shiftKey && !e.isComposing) { e.preventDefault(); send(); }
});
// info: {agent, toolsOnly, web, workspace, agents} from the module.
function showHelp(info) {
  var now = document.getElementById('help-now');
  now.innerHTML = '<div>Agent: <b>' + esc(info.agent) + '</b> &middot; ' +
    (info.toolsOnly ? 'Astroagent\'s tools only' + (info.web ? ', web search and pages' : ', no internet access')
                    : 'its own tools as well as Astroagent\'s') + '</div>' +
    '<div>Workspace: <b>' + esc(info.workspace) + '</b></div>' +
    '<div>Agents: <b>' + esc(info.agents) + '</b></div>';
  var h = document.getElementById('help'); h.className = 'open'; h.scrollTop = 0;
}
function hideHelp() { document.getElementById('help').className = ''; ta.focus(); }
document.addEventListener('keydown', function (e) { if (e.key === 'Escape') { hideHelp(); hideSessions(); } });
// The conversations kept with the objects: resume one (this agent's) or forget it.
function showSessions(info) {
  var list = document.getElementById('sessions-list'), h = '';
  if (!info.items.length) h = '<p>No conversation is kept yet: one is, with its object, once the agent records a stage.</p>';
  info.items.forEach(function (it) {
    var when = (it.saved || '').replace('T', ' ').replace(/:\d\dZ$/, ' UTC');
    var mine = it.agent == info.agent;
    h += '<div class="row" data-object="' + esc(it.object) + '" data-agent="' + esc(it.agent) + '" data-session="' + esc(it.session) + '">' +
      '<div class="what"><b>' + esc(it.object) + '</b>' + (it.current ? '<span class="cur">shown now</span>' : '') +
      '<small>' + esc(it.agent) + ' \u00b7 ' + (it.stage >= 0 ? 'stage ' + it.stage + ' of 12 done' : 'no stage done yet') +
      (when ? ' \u00b7 ' + esc(when) : '') + '</small></div>' +
      '<button class="resume"' + (!mine || it.current || info.busy ? ' disabled' : '') +
      ' title="' + (mine ? (info.busy ? 'The agent is working' : 'Resume this conversation') : 'Kept with ' + esc(it.agent) + ': choose that agent in Settings to resume it') + '">Resume</button>' +
      '<button class="forget"' + (it.current ? ' disabled title="Shown now: it would be kept again. New conversation first."' :
        ' title="Forget this conversation (the object\'s state, project and images stay)"') + '>Forget</button></div>';
  });
  list.innerHTML = h;
  list.querySelectorAll('.row').forEach(function (r) {
    var o = r.getAttribute('data-object'), a = r.getAttribute('data-agent'), s = r.getAttribute('data-session');
    r.querySelector('.resume').addEventListener('click', function () {
      hideSessions(); add('<div class="note">Resuming ' + esc(o) + '\u2026</div>');
      outbox.push({t: 'resume', session: s, object: o});
    });
    var f = r.querySelector('.forget');
    f.addEventListener('click', function () {
      if (!f.classList.contains('sure')) { f.classList.add('sure'); f.textContent = 'Forget it?'; return; }
      outbox.push({t: 'forget', object: o, agent: a, session: s});
    });
  });
  var box = document.getElementById('sessions'); box.className = 'open'; box.scrollTop = 0;
}
function hideSessions() { document.getElementById('sessions').className = ''; }
// The session as shown, for the object's archive: the conversation with the page's style, every detail open.
function snapshotLog() {
  var log = document.getElementById('log').cloneNode(true);
  log.querySelectorAll('.tool .tdet').forEach(function (d) { d.classList.add('open'); });
  log.querySelectorAll('details').forEach(function (d) { d.setAttribute('open', ''); });
  log.querySelectorAll('.ask, .approval, button').forEach(function (b) { b.remove(); });
  // The archived session names the processing, not the tool: MCP prefixes and the panel's name go (paths are kept).
  var walk = document.createTreeWalker(log, NodeFilter.SHOW_TEXT), n;
  while ((n = walk.nextNode()))
    n.nodeValue = n.nodeValue.replace(/mcp__astroagent__/g, '')
      .replace(/(^|[^\/\\\w.-])Astroagent('s)?(?: module| panel)?(?![\/\\\w:])/g, '$1the panel$2');
  var css = document.querySelector('style').textContent +
    'html,body{height:auto;overflow:auto}main{overflow:visible}';
  outbox.push({t: 'log', html: '<!DOCTYPE html><html><head><meta charset="utf-8"><title>Processing session</title><style>' +
    css + '</style></head><body><main id="log">' + log.innerHTML + '</main></body></html>'});
}
function takeOutbox() { var o = JSON.stringify(outbox); outbox = []; return o; }
// A short chime when the agent waits for the user (Settings: Play a sound). Web Audio, no sound file: the page may
// play only after the user's first key or click in it, so the audio starts then.
var soundOn = true, audio = null, workAsked = false, workStopped = false;
function setSound(b) { soundOn = b; }
function unlockAudio() {
  try {
    if (!audio) audio = new (window.AudioContext || window.webkitAudioContext)();
    if (audio.state == 'suspended') audio.resume();
  } catch (e) {}
}
document.addEventListener('keydown', unlockAudio, true);
document.addEventListener('pointerdown', unlockAudio, true);
function chime() {
  if (!soundOn || !audio) return;
  try {
    if (audio.state == 'suspended') audio.resume();
    var t = audio.currentTime + 0.02;
    [[880, 0], [1318.5, 0.13]].forEach(function (n) {
      var o = audio.createOscillator(), g = audio.createGain();
      o.type = 'sine'; o.frequency.value = n[0];
      g.gain.setValueAtTime(0.0001, t + n[1]);
      g.gain.exponentialRampToValueAtTime(0.16, t + n[1] + 0.02);
      g.gain.exponentialRampToValueAtTime(0.0001, t + n[1] + 0.45);
      o.connect(g); g.connect(audio.destination);
      o.start(t + n[1]); o.stop(t + n[1] + 0.5);
    });
  } catch (e) {}
}
// The turn's start, for the chime (the header's status shows what the agent is doing and for how long).
var workStart = 0;
function setBusy(b) {
  if (b && !busy) { workStart = Date.now(); workAsked = false; workStopped = false; }
  // The turn ends: a chime if the agent asks something, or if it worked long enough for the user to look away.
  if (!b && busy && !workStopped && (workAsked || Date.now() - workStart >= 8000)) chime();
  busy = b; refresh(); if (!b) ta.focus();
  if (!b && askPending) { var t = askPending; askPending = null; outbox.push({t: 'send', text: t}); }
  refreshAsks();
  if (b && !jobTimer) jobTimer = setInterval(pollJob, 1000);
  if (!b && jobTimer) { clearInterval(jobTimer); jobTimer = null; document.getElementById('jobbar').className = ''; }
}
refresh();
// The conversation keeps where the user left it: at its bottom (following new messages) or where they scrolled.
// Only the user's own scrolling moves that place: when PixInsight hides the panel, runs a dialog over it or shows
// it again, the web view can drop its scroll position to the top, and it is put back.
var logAtBottom = true, logTop = 0, userScrollUntil = 0;
(function () {
  var log = document.getElementById('log');
  function userScrolls() { userScrollUntil = Date.now() + 1500; }
  ['wheel', 'keydown', 'pointerdown', 'touchmove'].forEach(function (ev) { window.addEventListener(ev, userScrolls, true); });
  log.addEventListener('scroll', function () {
    if (log.clientHeight == 0 || Date.now() > userScrollUntil) return;
    logAtBottom = log.scrollTop + log.clientHeight >= log.scrollHeight - 40;
    logTop = log.scrollTop;
  });
  function keep() {
    if (log.clientHeight == 0 || Date.now() <= userScrollUntil) return;
    var want = logAtBottom ? log.scrollHeight - log.clientHeight : logTop;
    if (Math.abs(log.scrollTop - want) > 4) log.scrollTop = want;
  }
  window.addEventListener('resize', keep);
  document.addEventListener('visibilitychange', keep);
  setInterval(keep, 400);
})();
function add(html) {
  var log = document.getElementById('log'), hello = log.querySelector('.hello');
  if (hello) hello.remove();
  log.insertAdjacentHTML('beforeend', html);
  log.scrollTop = log.scrollHeight; logAtBottom = true;
}
function clearAll() { document.getElementById('log').innerHTML = ''; openAgent = null; askPending = null; lastDetailed = null; }
// Streaming: the module sends the whole message so far, rendered; it fills the open agent message.
var openAgent = null;
function agentText(html) {
  if (!openAgent) { add('<div class="msg agent"></div>'); var all = document.querySelectorAll('#log .msg.agent'); openAgent = all[all.length - 1]; }
  openAgent.innerHTML = html;
  var log = document.getElementById('log'); log.scrollTop = log.scrollHeight; logAtBottom = true;
}
function closeAgent() { openAgent = null; }
function esc(t) { var d = document.createElement('div'); d.textContent = t; return d.innerHTML; }
function toolCall(id, title, status) {
  var el = document.getElementById('tc-' + id);
  var label = esc(title || 'tool') + (status ? ' <span class="st">\u00b7 ' + esc(status.replace('_', ' ')) + '</span>' : '');
  if (!el) {
    add('<div class="tool" id="tc-' + esc(id) + '" data-title="' + esc(title || '') + '"><span class="lbl">' + label + '</span></div>');
    return;
  }
  if (title) el.setAttribute('data-title', title);
  el.querySelector('.lbl').innerHTML = label;
  el.classList.toggle('failed', status == 'failed');
}
// What the module ran for a call (its parameters and result, a preview image): folded into the agent's line for that
// call. Calls run in order, so it is the first line of that tool after the last one that got its details; the
// details may come later than the line (they wait while a job keeps PixInsight busy). No such line: a line of its own.
var lastDetailed = null;
// The lines already there get no details any more (a replayed conversation, or the turns before this one): a new
// turn's details never go to them.
function sealTools() {
  document.querySelectorAll('#log .tool:not(.has-detail)').forEach(function (t) { t.classList.add('sealed'); });
}
function toolDetail(name, failed, summary, body, image) {
  var lines = Array.prototype.slice.call(document.querySelectorAll('#log .tool'));
  var from = lastDetailed ? lines.indexOf(lastDetailed) + 1 : 0, el = null;
  for (var i = Math.max(0, from); i < lines.length && !el; i++) {
    var t = lines[i].getAttribute('data-title') || '';
    if (!lines[i].classList.contains('has-detail') && !lines[i].classList.contains('sealed') && (t == name || t.slice(-name.length - 1) == ':' + name ||
        t.slice(-name.length - 2) == ': ' + name || t.slice(-name.length - 2) == '__' + name)) el = lines[i];
  }
  if (!el) {
    add('<details class="action' + (failed ? ' error' : '') + '"><summary>' + esc(summary) + '</summary>' + body + '</details>' + image);
    return;
  }
  lastDetailed = el;
  el.classList.add('has-detail');
  if (failed) el.classList.add('failed');
  el.insertAdjacentHTML('beforeend', '<div class="tdet"><div class="ts">' + esc(summary) + '</div>' + body + '</div>');
  el.querySelector('.lbl').addEventListener('click', function () { el.classList.toggle('open'); });
  if (image) el.insertAdjacentHTML('afterend', image);
}
// A run_pjsr call waits for the user (Astroagent's tools only): its code, then Run once / Allow for this
// conversation / Decline. The answer goes through the outbox ({t:'approve', id, choice}).
// The one-line record an answered approval folds into.
function approvalRecord(tool, code, choice) {
  return '<details class="action' + (choice == 'once' || choice == 'always' ? '' : ' error') + '"><summary>' + esc(tool) +
    ': ' + (choice == 'once' ? (tool == 'run_pjsr' ? 'approved once' : 'approved') : choice == 'always' ? 'allowed for this conversation' :
    choice == 'stopped' ? 'declined (stopped)' : 'declined') + '</summary><pre>' + esc(code) + '</pre></details>';
}
// The stop button or a new conversation declined what waits: fold the boxes still open.
function closeApprovals() {
  document.querySelectorAll('.perm.appr').forEach(function (el) {
    el.outerHTML = approvalRecord(el.getAttribute('data-tool'), el.getAttribute('data-code'), 'stopped');
  });
}
function approval(id, tool, code) {
  var box = 'appr-' + id;
  chime();
  var script = tool == 'run_pjsr', shown = code;
  if (!script) {
    try {
      // The processing notes a picture carries in Nebulis, as they will read there: one step a line.
      var args = JSON.parse(code), notes = typeof args.notes == 'string' ? args.notes : '';
      if (notes) { delete args.notes; delete args.history; }
      shown = JSON.stringify(args, null, 1) + (notes ? '\n\nProcessing notes sent with it:\n' + notes : '');
    } catch (e) {}
  }
  add('<div class="perm appr" id="' + box + '" data-tool="' + esc(tool) + '" data-code="' + esc(shown).replace(/"/g, '&quot;') + '">' +
      (script ? '<p>The agent wants to run JavaScript in PixInsight (<b>' + esc(tool) +
      '</b>):</p><pre><code>' + esc(code) + '</code></pre><p class="why">Such code can do anything PixInsight can: ' +
      'read or write your files, run programs. Run it only if it does what the agent said.</p>' +
      '<button class="allow" data-c="once">Run once</button><button class="allow" data-c="always">Allow for this conversation</button>'
      : '<p>The agent wants to change your Nebulis library (<b>' + esc(tool) + '</b>):</p><pre><code>' + esc(shown) +
      '</code></pre><p class="why">Approve only if it is what you agreed to.</p>' +
      '<button class="allow" data-c="once">Approve</button>') +
      '<button class="reject" data-c="reject">Decline</button></div>');
  var el = document.getElementById(box);
  el.querySelectorAll('button').forEach(function (b) {
    b.addEventListener('click', function () {
      var c = b.getAttribute('data-c');
      outbox.push({t: 'approve', id: id, choice: c});
      // Once answered, a one-line record, the code folded under it.
      el.outerHTML = approvalRecord(tool, shown, c);
    });
  });
}
// ask_user: a choice box. The tool call has already returned; the choices are sent as the user's next message (held
// until the agent's turn has ended). Typing in the message box instead closes the box.
var askSeq = 0, askPending = null;
function askAnswer(box) {
  var parts = [], ok = true, qs = box.querySelectorAll('.q');
  qs.forEach(function (q) {
    var sel = [];
    q.querySelectorAll('button.opt.sel').forEach(function (b) { sel.push(b.getAttribute('data-label')); });
    var other = q.querySelector('input.other').value.trim();
    if (other) sel.push(other);
    if (!sel.length) ok = false;
    parts.push((qs.length > 1 ? q.getAttribute('data-header') + ': ' : '') + sel.join(', '));
  });
  return ok ? parts.join('\n') : null;
}
function refreshAsks() {
  document.querySelectorAll('.perm.ask:not(.done):not(.resume)').forEach(function (box) {
    var b = box.querySelector('button.send'), a = askAnswer(box);
    b.disabled = !a;
    b.textContent = busy && a ? 'Send when the agent has finished' : 'Send';
  });
}
function closeAsks(why) {
  document.querySelectorAll('.perm.ask:not(.done):not(.resume)').forEach(function (box) {
    box.className = 'perm ask done'; box.innerHTML = '<p>' + esc(box.getAttribute('data-title')) + ': ' + esc(why) + '</p>';
  });
}
function askUser(questions) {
  if (busy) workAsked = true;
  var id = 'ask-' + (++askSeq), h = '';
  questions.forEach(function (q, qi) {
    h += '<div class="q" data-header="' + esc(q.header || '') + '" data-multi="' + (q.multi_select ? 1 : 0) + '"><p>' +
      (q.header ? '<span class="hd">' + esc(q.header) + '</span>' : '') + esc(q.question || '') + '</p><div class="opts">';
    (q.options || []).forEach(function (o) {
      h += '<button class="opt' + (o.recommended ? ' sel' : '') + '" data-label="' + esc(o.label || '') + '">' + esc(o.label || '') +
        (o.recommended ? '<span class="rec">Recommended</span>' : '') +
        (o.description ? '<small>' + esc(o.description) + '</small>' : '') + '</button>';
    });
    h += '<input class="other" placeholder="Other\u2026"></div></div>';
  });
  var title = questions.map(function (q) { return q.header || q.question; }).join(', ');
  add('<div class="perm ask" id="' + id + '" data-title="' + esc(title) + '">' + h + '<button class="allow send" disabled>Send</button></div>');
  var box = document.getElementById(id);
  box.querySelectorAll('.q').forEach(function (q) {
    var multi = q.getAttribute('data-multi') == '1';
    q.querySelectorAll('button.opt').forEach(function (b) {
      b.addEventListener('click', function () {
        // One choice: a click selects this option (A or B, never none); several: a click toggles it.
        if (multi) b.classList.toggle('sel');
        else {
          q.querySelectorAll('button.opt').forEach(function (o) { o.classList.toggle('sel', o === b); });
          q.querySelector('input.other').value = '';
        }
        refreshAsks();
      });
    });
    q.querySelector('input.other').addEventListener('input', function () {
      // One choice: typing your own answer replaces the selected option.
      if (!multi && this.value.trim()) q.querySelectorAll('button.opt').forEach(function (o) { o.classList.remove('sel'); });
      refreshAsks();
    });
  });
  box.querySelector('button.send').addEventListener('click', function () {
    var a = askAnswer(box);
    if (!a) return;
    box.className = 'perm ask done';
    box.innerHTML = '<p>' + esc(a).replace(/\n/g, '<br>') + (busy ? ' <i>(sent when the agent has finished)</i>' : '') + '</p>';
    if (busy) askPending = a; else outbox.push({t: 'send', text: a});
  });
  refreshAsks();
}
// The workspace's project conversations, offered when the panel first opens (the module only offers those whose
// project still exists). A click resumes one; New conversation, or typing a message, leaves them.
function resumeChoices(items, agent, loaded) {
  var h = '<div class="perm ask resume"><p><span class="hd">Resume</span>' + (loaded ?
    'The project of ' + esc(items[0].object) + ' is open in PixInsight. Resume its conversation with ' + esc(agent) + '?' :
    'Resume a processing with ' + esc(agent) + '?') + '</p><div class="opts">';
  items.forEach(function (it, i) {
    var when = (it.saved || '').replace('T', ' ').replace(/:\d\dZ$/, ' UTC');
    h += '<button class="opt' + (i == 0 ? ' sel' : '') + '" data-session="' + esc(it.session) + '" data-object="' + esc(it.object) + '">' +
      esc(it.object) + (i == 0 ? '<span class="rec">' + (loaded ? 'Recommended' : 'Most recent') + '</span>' : '') +
      '<small>' + (it.stage >= 0 ? 'Stage ' + it.stage + ' of 12 done' : 'No stage done yet') + (when ? ' \u00b7 ' + esc(when) : '') + '</small></button>';
  });
  h += loaded ? '<button class="opt" data-session="">Not now<small>Keep the conversation shown</small></button>' :
    '<button class="opt" data-session="">New conversation<small>Start afresh; the projects stay in the workspace</small></button>';
  add(h + '</div><button class="allow send">Continue</button></div>');
  var all = document.querySelectorAll('.perm.resume:not(.done)'), box = all[all.length - 1];
  box.querySelectorAll('button.opt').forEach(function (b) {
    b.addEventListener('click', function () {
      box.querySelectorAll('button.opt').forEach(function (o) { o.classList.toggle('sel', o === b); });
    });
  });
  box.querySelector('button.send').addEventListener('click', function () {
    var b = box.querySelector('button.opt.sel');
    if (!b) return;
    var session = b.getAttribute('data-session'), object = b.getAttribute('data-object');
    box.className = 'perm ask resume done';
    box.innerHTML = '<p>' + (session ? 'Resuming ' + esc(object) + '\u2026' : loaded ? 'Not resumed.' : 'New conversation.') + '</p>';
    if (session) outbox.push({t: 'resume', session: session, object: object});
  });
}
function permission(id, title, options) {
  chime();
  var h = '<div class="perm" id="perm-' + id + '"><p>The agent asks to use <b>' + esc(title) + '</b>.</p>';
  options.forEach(function (o) {
    h += '<button class="' + (o.kind.indexOf('allow') == 0 ? 'allow' : 'reject') + '" data-id="' + esc(o.id) +
         '" data-name="' + esc(o.name) + '">' + esc(o.name) + '</button>';
  });
  add(h + '</div>');
  var box = document.getElementById('perm-' + id);
  box.querySelectorAll('button').forEach(function (b) {
    b.addEventListener('click', function () {
      outbox.push({t: 'perm', id: id, option: b.getAttribute('data-id')});
      box.className = 'perm done';
      box.innerHTML = '<p>' + esc(title) + ': ' + esc(b.getAttribute('data-name')) + '</p>';
    });
  });
}
</script>
</body></html>)HTML";
   for ( size_t k; (k = p.find( "@SYMBOL@" )) != std::string::npos; )
      p.replace( k, 8, SYMBOL_SVG );
   return p;
}

} // namespace panelpage

#endif // __PanelPage_h
