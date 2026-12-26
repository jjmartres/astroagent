// acp_harness: runs AcpClient and McpServer outside PixInsight, against a real ACP agent, with a fake pjsr tool.
//   make -C module harness && module/build/acp_harness "<prompt>" npx -y @agentclientprotocol/claude-agent-acp
// macOS/Linux only (posix_spawn); the module itself uses PCL's ExternalProcess.

#include "../src/AcpClient.h"
#include "../src/McpServer.h"

#include <cstdio>
#include <cstdlib>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <chrono>
#include <string>
#include <vector>

extern char** environ;

using namespace astroagent;

struct Harness : AcpClient::Host
{
   int  in = -1;      // agent stdin
   bool turnOver = false;
   bool failed = false;
   std::string text;
   int toolRuns = 0;

   void Send( const std::string& line ) override
   {
      ::write( in, line.data(), line.size() );
   }
   void OnReady( const std::string& name ) override
   {
      printf( "[ready] %s session %s\n", name.c_str(), client ? client->SessionId().c_str() : "" );
   }
   void OnUserText( const std::string& t ) override { printf( "\n[replayed user] %s\n", t.substr( 0, 200 ).c_str() ); }
   void OnToolInput( const std::string& id, const std::string& raw ) override
   {
      printf( "[tool input] %s %s\n", id.c_str(), raw.substr( 0, 120 ).c_str() );
   }
   void OnResumed( bool ok, const std::string& why ) override
   {
      printf( "\n[resumed] %s %s\n", ok ? "yes" : "no", why.c_str() );
      text.clear();
   }
   void OnText( const std::string& c ) override { text += c; printf( "%s", c.c_str() ); fflush( stdout ); }
   void OnThought( const std::string& ) override {}
   void OnToolCall( const std::string& id, const std::string& title, const std::string& status ) override
   {
      printf( "\n[tool] %s | %s | %s\n", id.c_str(), title.c_str(), status.c_str() );
   }
   void OnPermission( long long req, const std::string& title, const std::vector<PermissionOption>& opts ) override
   {
      printf( "\n[permission] %s ->", title.c_str() );
      std::string pick;
      for ( const auto& o : opts )
      {
         printf( " %s(%s)", o.name.c_str(), o.kind.c_str() );
         if ( pick.empty() && o.kind == "allow_once" )
            pick = o.id;
      }
      printf( " => %s\n", pick.c_str() );
      client->AnswerPermission( req, pick );
   }
   void OnTurnEnd( const std::string& reason ) override { printf( "\n[turn end] %s\n", reason.c_str() ); turnOver = true; }
   void OnError( const std::string& m ) override { printf( "\n[error] %s\n", m.c_str() ); failed = true; }

   AcpClient* client = nullptr;
};

int main( int argc, char** argv )
{
   if ( argc < 3 )
   {
      fprintf( stderr, "usage: acp_harness <prompt> <agent command...>\n" );
      return 2;
   }
   McpServer mcp;
   mcp.SetServerInfo( "astroagent", "test" );
   mcp.SetInstructions( "Tools of the Astroagent panel in PixInsight." );
   mcp.SetToolsJSON( R"([{"name":"pjsr","description":"Run JavaScript (PJSR) in PixInsight; returns the value of the last expression as JSON.","inputSchema":{"type":"object","properties":{"code":{"type":"string"}},"required":["code"]}}])" );
   Harness h;
   mcp.SetExecutor( [&h]( const std::string& name, const mjson::Value& args, const JobContext* ) -> ToolResult
   {
      ++h.toolRuns;
      printf( "\n[mcp] %s code=%s\n", name.c_str(), args["code"].s.c_str() );
      return { "[\"M83_RGB\",\"Ha_master\"]", false };
   } );
   const char* port = getenv( "HARNESS_PORT" );
   if ( !mcp.Start( port ? atoi( port ) : 0 ) )
   {
      fprintf( stderr, "cannot bind\n" );
      return 1;
   }
   printf( "[mcp] %s\n", mcp.Url().c_str() );
   setenv( "ASTROAGENT_MCP_TOKEN", mcp.Token().c_str(), 1 );   // for agents that read their MCP servers from their own config

   int toAgent[2], fromAgent[2];
   pipe( toAgent );
   pipe( fromAgent );
   posix_spawn_file_actions_t fa;
   posix_spawn_file_actions_init( &fa );
   posix_spawn_file_actions_adddup2( &fa, toAgent[0], 0 );
   posix_spawn_file_actions_adddup2( &fa, fromAgent[1], 1 );
   posix_spawn_file_actions_addclose( &fa, toAgent[1] );
   posix_spawn_file_actions_addclose( &fa, fromAgent[0] );
   pid_t pid;
   if ( posix_spawnp( &pid, argv[2], &fa, nullptr, argv + 2, environ ) != 0 )
   {
      perror( "spawn" );
      return 1;
   }
   close( toAgent[0] );
   close( fromAgent[1] );
   h.in = toAgent[1];

   AcpClient client( h );
   h.client = &client;
   std::string servers = "[{\"type\":\"http\",\"name\":\"astroagent\",\"url\":" + mjson::Quote( mcp.Url() ) +
                         ",\"headers\":[{\"name\":\"Authorization\",\"value\":" + mjson::Quote( "Bearer " + mcp.Token() ) + "}]}]";
   char cwd[1024];
   getcwd( cwd, sizeof cwd );
   if ( const char* meta = getenv( "HARNESS_SESSION_META" ) )   // e.g. the toolsOnlySessionMeta of agents.json
      client.SetSessionMeta( meta );
   if ( const char* resume = getenv( "HARNESS_RESUME" ) )   // a session id from an earlier run: session/load
      client.SetResumeSession( resume );
   client.Begin( cwd, servers, "test" );
   client.Prompt( argv[1] );

   auto start = std::chrono::steady_clock::now();
   char buf[65536];
   while ( !h.turnOver && !h.failed )
   {
      pollfd p { fromAgent[0], POLLIN, 0 };
      int r = poll( &p, 1, 50 );
      if ( r > 0 )
      {
         ssize_t n = read( fromAgent[0], buf, sizeof buf );
         if ( n <= 0 )
         {
            printf( "\n[agent exited]\n" );
            break;
         }
         client.Feed( std::string( buf, size_t( n ) ) );
      }
      mcp.ProcessPending();
      if ( std::chrono::steady_clock::now() - start > std::chrono::seconds( 240 ) )
      {
         printf( "\n[timeout]\n" );
         break;
      }
   }
   double secs = std::chrono::duration<double>( std::chrono::steady_clock::now() - start ).count();
   printf( "[done] %.1f s, tool runs %d, agent http MCP %s\n", secs, h.toolRuns, client.AgentHasHttpMcp() ? "yes" : "no" );
   kill( pid, SIGTERM );
   waitpid( pid, nullptr, 0 );
   mcp.Stop();
   return h.failed ? 1 : 0;
}
