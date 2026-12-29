# What the Astroagent module sends, connects to, runs and writes

This page lists every network connection, every external program and every storage place outside PixInsight's installation that the Astroagent module uses (PixInsight's CPD Program Rules, 6.1). The panel's Help shows the same list.

## What goes to the agent and its AI provider

The agent the user chose (Claude, Codex, Pi...) runs on the user's computer and talks to its own AI provider under that provider's terms. The panel sends to the agent:

- the user's messages, and the results of the tools the agent calls in PixInsight (measurements, view names, file and folder names, the names of Nebulis objects and nights);
- the PixInsight context: the active view and the open images' names, sizes and files;
- small JPEG previews of images (`save_preview`), so the agent can look at its work.

Nothing is sent to Astroagent's author. There is no telemetry.

## Network

- **A local server on 127.0.0.1** (port 47820, or the next free one): the Model Context Protocol endpoint through which the agent started by the panel calls Astroagent's tools. It listens on the loopback interface only, so nothing outside the computer can reach it, and every request needs a key that changes at each start and reaches the agent through its environment, never its command line.
- **`fetch_url`**: reads a web page (HTTP or HTTPS, GET, at most 5 MB) only when the agent calls it; the conversation shows the address. For agents without their own web tools.
- **Nebulis**: the Nebulis tools call the user's Nebulis connector (`NebulisCore.js`, installed separately in PixInsight), which talks to the user's own Nebulis server with the connector's settings. `nebulis_review`, `nebulis_publish`, `nebulis_set_notes` and `nebulis_upload_project` change the library and wait, each call, for the user's approval in the panel; the processing notes a picture carries are built in the module from the object's state, and checked for paths, coordinates and the user's account name, before that approval.
- The agent's own connection to its AI provider is the agent's, not the module's.

## Programs

- **The agent's ACP adapter**, for example `claude-agent-acp`, `codex-acp`, `pi-acp`. The module runs the one it finds in `~/.astroagent/adapters/node_modules/.bin` (where `npm install --prefix ~/.astroagent/adapters <adapter>` puts it), in the usual program folders, or in Settings: *Programs folder*. When none is installed, it runs `npx -y <adapter>`, which downloads the npm package from the npm registry on first use and then takes it from npm's cache. Adapters written in JavaScript run on the user's Node.js. The module never installs or updates the agent itself.
- **The user's login shell**, when `agents.json` says so for an agent, only to start that adapter with the user's environment (their provider keys).
- **`open`** (macOS), to show `agents.json` in the user's text editor when they ask.

## Code the agent writes

`run_pjsr` runs JavaScript the agent wrote, for what no dedicated tool does. With *Astroagent's tools only*, the first script waits for the user's approval, with its code shown (*Run once*, *Allow for this conversation* or *Decline*).

## Files outside PixInsight's installation

- The workspace (Settings; default `~/Astroagent`): `agentic/` for working files and previews, `output/` for results. The tools write only there, and in the export folder when the user sets one (Settings: *Export folder*): `export_local` copies the finals there with `astrobin.json` and `reddit_post.md`, never overwriting a file unless the user agrees.
- `~/.astroagent/agents.json`: the agents' definitions, which the user edits.
- The panel's settings, through PixInsight's settings API.
- Short-lived files in the system's temporary folder (scripts the panel runs, job results, a wrapper for some agents).
