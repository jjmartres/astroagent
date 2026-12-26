// The agents the panel can run, from the user's agents.json (written with the defaults below on first use).
//
// Every agent speaks the Agent Client Protocol through an ACP adapter: the one the user installed,
// else the npm package fetched with npx -y. By default
// (astroagentToolsOnly) an agent gets Astroagent's MCP tools and none of its own: no shell, no file
// access outside PixInsight. Each agent says how to restrict it:
//   toolsOnlySessionMeta  merged into session/new as _meta (the Claude adapter takes SDK options there);
//   commandEnv            the environment variable through which the adapter takes the agent's program
//                         (Settings: Program; Claude: CLAUDE_CODE_EXECUTABLE, pi-acp: PI_ACP_PI_COMMAND);
//   commandEnv + command + toolsOnlyArgs
//                         the adapter runs the agent named by the environment variable commandEnv
//                         (pi-acp reads PI_ACP_PI_COMMAND); the panel points it at a small wrapper that adds
//                         toolsOnlyArgs (Pi and fw: --tools mcp__astroagent__*, an allowlist that keeps only
//                         Astroagent's MCP tools: no built-in, extension or other MCP tool).

#ifndef __AgentConfig_h
#define __AgentConfig_h

#include "MiniJSON.h"

#include <string>
#include <vector>

namespace astroagent
{

struct AgentDef
{
   std::string              label;
   std::string              adapter;               // the ACP adapter the user installed: its npm package or program (AdapterProgram)
   bool                     loginShell = false;    // started from the user's login shell (their provider keys)
   std::string              prelude;               // bash run before the adapter (loginShell only)
   std::string              commandEnv;            // environment variable naming the agent's command, for the adapter
   std::string              command;               // the agent's command
   std::vector<std::string> toolsOnlyArgs;         // added to command when restricted to Astroagent's tools
   std::string              sessionMeta;           // JSON object: session/new _meta when not restricted
   std::string              toolsOnlySessionMeta;  // JSON object: session/new _meta when restricted
   std::string              toolHint;              // how to give the agent Astroagent's tools if it did not connect
   std::vector<std::string> webTools;              // built-in tools kept with Astroagent's when Web access is on

   // Whether agents.json says how to keep this agent to Astroagent's tools. When it does not, the agent keeps its
   // own tools even with astroagentToolsOnly, and the panel says so.
   bool CanRestrict() const { return !toolsOnlySessionMeta.empty() || !toolsOnlyArgs.empty(); }
   // Whether Web access can give this agent web tools while it keeps to Astroagent's (see WithWebTools).
   bool CanWeb() const { return !webTools.empty() && !toolsOnlySessionMeta.empty(); }
};

// The tools-only _meta with the web tools added to its claudeCode.options.tools, the Claude adapter's list of
// built-in tools (empty: none): web search and page reading, no shell, no files. Unchanged without such a list.
inline std::string WithWebTools( const std::string& meta, const std::vector<std::string>& tools )
{
   mjson::Value root;
   if ( tools.empty() || !mjson::Parse( meta, root ) )
      return meta;
   auto field = []( mjson::Value* v, const char* key ) -> mjson::Value*
   {
      if ( v == nullptr || !v->IsObject() )
         return nullptr;
      for ( auto& kv : v->o )
         if ( kv.first == key )
            return &kv.second;
      return nullptr;
   };
   mjson::Value* list = field( field( field( &root, "claudeCode" ), "options" ), "tools" );
   if ( list == nullptr || !list->IsArray() )
      return meta;
   for ( const std::string& t : tools )
   {
      bool there = false;
      for ( const mjson::Value& v : list->a )
         there = there || (v.IsString() && v.s == t);
      if ( !there )
      {
         mjson::Value v;
         v.type = mjson::Value::String;
         v.s = t;
         list->a.push_back( v );
      }
   }
   return mjson::Dump( root );
}

struct AgentConfig
{
   bool                  toolsOnly = true;   // astroagentToolsOnly: the default until chosen in Settings
   std::vector<AgentDef> agents;
};

// Codex, through Zed's ACP adapter. No tools-only method is known for it yet: it keeps its own tools (within
// Codex's sandbox) and the panel says so. Added to an existing agents.json once (see AstroagentInterface::LoadAgents).
#define CODEX_AGENT_JSON R"(    {
      "label": "Codex",
      "adapter": "@zed-industries/codex-acp",
      "loginShell": true,
      "toolHint": "add to ~/.codex/config.toml: [mcp_servers.astroagent] url = \"http://127.0.0.1:47820/mcp\", bearer_token_env_var = \"ASTROAGENT_MCP_TOKEN\""
    })"

// The program of an adapter as agents.json names it: an absolute path as it is; an npm package's name without its
// scope and version ("@agentclientprotocol/claude-agent-acp@1.2" -> "claude-agent-acp"), which is the program that
// "npm install -g" puts on the PATH. When it is not installed, the panel fetches the package with npx -y.
inline std::string AdapterProgram( const std::string& adapter )
{
   if ( adapter.empty() || adapter[0] == '/' || adapter.find( ':' ) == 1 )
      return adapter;
   std::string name = adapter;
   if ( name[0] == '@' )
   {
      size_t slash = name.find( '/' );
      if ( slash != std::string::npos )
         name = name.substr( slash + 1 );
   }
   size_t at = name.find( '@' );
   if ( at != std::string::npos && at > 0 )
      name = name.substr( 0, at );
   return name;
}

// The file written on first use; the user edits it (Settings: Edit agents.json...).
inline const char* DefaultAgentsJSON()
{
   return R"({
  "astroagentToolsOnly": true,
  "agents": [
    {
      "label": "Claude",
      "adapter": "@agentclientprotocol/claude-agent-acp",
      "commandEnv": "CLAUDE_CODE_EXECUTABLE",
      "toolsOnlySessionMeta": { "claudeCode": { "options": { "tools": [], "strictMcpConfig": true } } },
      "webTools": ["WebSearch", "WebFetch"]
    },
    {
      "label": "fw",
      "adapter": "pi-acp",
      "loginShell": true,
      "prelude": "eval \"$(fw --print-env | sed \"s/^/export /\")\";",
      "commandEnv": "PI_ACP_PI_COMMAND",
      "command": "fw",
      "toolsOnlyArgs": ["--tools", "mcp__astroagent__*"],
      "toolHint": "add astroagent to ~/.config/farnswrth/mcp.json: url http://127.0.0.1:47820/mcp, header Authorization: Bearer ${ASTROAGENT_MCP_TOKEN}"
    },
    {
      "label": "Pi",
      "adapter": "pi-acp",
      "loginShell": true,
      "commandEnv": "PI_ACP_PI_COMMAND",
      "command": "pi",
      "toolsOnlyArgs": ["--tools", "mcp__astroagent__*"],
      "toolHint": "register them once in a terminal: pi mcp add astroagent --url http://127.0.0.1:47820/mcp --bearer-token-env-var ASTROAGENT_MCP_TOKEN"
    },
)" CODEX_AGENT_JSON R"(
  ]
}
)";
}

// Parses agents.json; on failure returns false with a message in error and leaves config unchanged.
inline bool ParseAgentConfig( const std::string& text, AgentConfig& config, std::string& error )
{
   mjson::Value root;
   if ( !mjson::Parse( text, root ) || !root.IsObject() )
   {
      error = "agents.json is not valid JSON";
      return false;
   }
   AgentConfig c;
   if ( root["astroagentToolsOnly"].IsBool() )
      c.toolsOnly = root["astroagentToolsOnly"].b;
   for ( const mjson::Value& a : root["agents"].a )
   {
      AgentDef d;
      d.label = a["label"].s;
      d.adapter = a["adapter"].s;
      if ( d.label.empty() || d.adapter.empty() )
      {
         error = "every agent in agents.json needs a label and an adapter";
         return false;
      }
      d.loginShell = a["loginShell"].b;
      d.prelude = a["prelude"].s;
      d.commandEnv = a["commandEnv"].s;
      d.command = a["command"].s;
      // The Claude adapter runs the Claude Code named by CLAUDE_CODE_EXECUTABLE (Settings: Program), even in a
      // file written before that line was in the defaults.
      if ( d.commandEnv.empty() && d.adapter == "@agentclientprotocol/claude-agent-acp" )
         d.commandEnv = "CLAUDE_CODE_EXECUTABLE";
      for ( const mjson::Value& arg : a["toolsOnlyArgs"].a )
         if ( arg.IsString() )
            d.toolsOnlyArgs.push_back( arg.s );
      if ( a["sessionMeta"].IsObject() )
         d.sessionMeta = mjson::Dump( a["sessionMeta"] );
      if ( a["toolsOnlySessionMeta"].IsObject() )
         d.toolsOnlySessionMeta = mjson::Dump( a["toolsOnlySessionMeta"] );
      d.toolHint = a["toolHint"].s;
      for ( const mjson::Value& t : a["webTools"].a )
         if ( t.IsString() && !t.s.empty() )
            d.webTools.push_back( t.s );
      // Claude's web tools, even in a file written before webTools was in the defaults ("webTools": [] for none).
      if ( !a["webTools"].IsArray() && d.adapter == "@agentclientprotocol/claude-agent-acp" )
         d.webTools = { "WebSearch", "WebFetch" };
      if ( d.loginShell && d.prelude.find( '\'' ) != std::string::npos )
      {
         error = "the prelude of " + d.label + " must not contain a single quote";
         return false;
      }
      c.agents.push_back( d );
   }
   if ( c.agents.empty() )
   {
      error = "agents.json lists no agent";
      return false;
   }
   config = c;
   return true;
}

} // namespace astroagent

#endif // __AgentConfig_h
