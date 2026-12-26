#include "AcpClient.h"

namespace astroagent
{

static std::string ErrorText( const mjson::Value& error )
{
   std::string m = error["message"].s;
   if ( m.empty() )
      m = "unknown error";
   return m;
}

long long AcpClient::Request( const std::string& method, const std::string& paramsJSON )
{
   long long id = ++m_nextId;
   m_pending[id] = method;
   m_host.Send( "{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string( id ) + ",\"method\":" + mjson::Quote( method ) +
                ",\"params\":" + paramsJSON + "}\n" );
   return id;
}

void AcpClient::Notify( const std::string& method, const std::string& paramsJSON )
{
   m_host.Send( "{\"jsonrpc\":\"2.0\",\"method\":" + mjson::Quote( method ) + ",\"params\":" + paramsJSON + "}\n" );
}

void AcpClient::Reply( const mjson::Value& id, const std::string& resultJSON )
{
   m_host.Send( "{\"jsonrpc\":\"2.0\",\"id\":" + mjson::Dump( id ) + ",\"result\":" + resultJSON + "}\n" );
}

void AcpClient::ReplyError( const mjson::Value& id, int code, const std::string& message )
{
   m_host.Send( "{\"jsonrpc\":\"2.0\",\"id\":" + mjson::Dump( id ) + ",\"error\":{\"code\":" +
                std::to_string( code ) + ",\"message\":" + mjson::Quote( message ) + "}}\n" );
}

void AcpClient::Fail( const std::string& message )
{
   m_state = Failed;
   m_queuedPrompt.clear();
   m_host.OnError( message );
}

void AcpClient::Begin( const std::string& cwd, const std::string& mcpServersJSON, const std::string& clientVersion )
{
   m_state = Starting;
   m_buffer.clear();
   m_pending.clear();
   m_sessionId.clear();
   m_queuedPrompt.clear();
   m_replaying = false;
   m_loadSession = false;
   m_userText.clear();
   m_cwd = cwd;
   m_mcpServers = mcpServersJSON.empty() ? "[]" : mcpServersJSON;
   // No file system or terminal offered to the agent: it uses its own tools, with its own permissions.
   Request( "initialize", "{\"protocolVersion\":1,"
                          "\"clientCapabilities\":{\"fs\":{\"readTextFile\":false,\"writeTextFile\":false},\"terminal\":false},"
                          "\"clientInfo\":{\"name\":\"astroagent\",\"title\":\"Astroagent for PixInsight\",\"version\":" +
                          mjson::Quote( clientVersion ) + "}}" );
}

// session/new's parameters. An agent that does not declare HTTP MCP gets no server: it would refuse the
// session or warn; it reaches the tools from its own configuration (see the agent's toolHint).
std::string AcpClient::SessionParams() const
{
   std::string p = "{\"cwd\":" + mjson::Quote( m_cwd ) + ",\"mcpServers\":" + (m_httpMcp ? m_mcpServers : std::string( "[]" ));
   if ( !m_sessionMeta.empty() )
      p += ",\"_meta\":" + m_sessionMeta;
   return p + "}";
}

void AcpClient::NewSession()
{
   m_resumeId.clear();
   if ( m_state == Failed || m_state == Idle )
      return;
   m_sessionId.clear();
   m_queuedPrompt.clear();
   m_state = Starting;
   Request( "session/new", SessionParams() );
}

bool AcpClient::Prompt( const std::string& text )
{
   if ( m_state == Prompting || m_state == Failed || m_state == Idle )
      return false;
   if ( m_state == Starting )
   {
      if ( !m_queuedPrompt.empty() )
         return false;
      m_queuedPrompt = text;
      return true;
   }
   SendPrompt( text );
   return true;
}

void AcpClient::SendPrompt( const std::string& text )
{
   m_state = Prompting;
   Request( "session/prompt", "{\"sessionId\":" + mjson::Quote( m_sessionId ) +
                              ",\"prompt\":[{\"type\":\"text\",\"text\":" + mjson::Quote( text ) + "}]}" );
}

void AcpClient::Cancel()
{
   if ( !m_sessionId.empty() )
      Notify( "session/cancel", "{\"sessionId\":" + mjson::Quote( m_sessionId ) + "}" );
}

void AcpClient::AnswerPermission( long long requestId, const std::string& optionId )
{
   mjson::Value id;
   id.type = mjson::Value::Number;
   id.n = double( requestId );
   if ( optionId.empty() )
      Reply( id, "{\"outcome\":{\"outcome\":\"cancelled\"}}" );
   else
      Reply( id, "{\"outcome\":{\"outcome\":\"selected\",\"optionId\":" + mjson::Quote( optionId ) + "}}" );
}

void AcpClient::Feed( const std::string& bytes )
{
   m_buffer += bytes;
   for ( size_t nl; (nl = m_buffer.find( '\n' )) != std::string::npos; )
   {
      std::string line = m_buffer.substr( 0, nl );
      m_buffer.erase( 0, nl + 1 );
      if ( !line.empty() && line.back() == '\r' )
         line.pop_back();
      if ( line.find_first_not_of( " \t" ) != std::string::npos )
         HandleLine( line );
   }
}

void AcpClient::HandleLine( const std::string& line )
{
   mjson::Value msg;
   if ( !mjson::Parse( line, msg ) || !msg.IsObject() )
      return;   // agents may print other things; only JSON-RPC matters
   bool hasId = msg["id"].type != mjson::Value::Null;
   bool hasMethod = msg["method"].IsString();
   if ( hasMethod && hasId )
      HandleRequest( msg );
   else if ( hasMethod )
   {
      if ( msg["method"].s == "session/update" )
         HandleUpdate( msg["params"]["update"] );
   }
   else if ( hasId )
      HandleResponse( msg );
}

void AcpClient::HandleResponse( const mjson::Value& msg )
{
   long long id = (long long)msg["id"].n;
   auto it = m_pending.find( id );
   if ( it == m_pending.end() )
      return;
   std::string method = it->second;
   m_pending.erase( it );
   const mjson::Value& error = msg["error"];
   const mjson::Value& result = msg["result"];

   if ( method == "initialize" )
   {
      if ( error.IsObject() )
         return Fail( "The agent did not start: " + ErrorText( error ) );
      m_agentName = result["agentInfo"]["title"].s;
      if ( m_agentName.empty() )
         m_agentName = result["agentInfo"]["name"].s;
      m_httpMcp = result["agentCapabilities"]["mcpCapabilities"]["http"].b;
      m_loadSession = result["agentCapabilities"]["loadSession"].IsBool() && result["agentCapabilities"]["loadSession"].b;
      if ( !m_resumeId.empty() && m_loadSession )
      {
         // session/load: session/new's parameters and the session id. The MCP server's token is this launch's.
         std::string p = SessionParams();
         p.insert( 1, "\"sessionId\":" + mjson::Quote( m_resumeId ) + "," );
         m_replaying = true;
         m_userText.clear();
         Request( "session/load", p );
      }
      else
         Request( "session/new", SessionParams() );
   }
   else if ( method == "session/load" )
   {
      FlushUserText();
      m_replaying = false;
      if ( error.IsObject() )
      {
         m_host.OnResumed( false, ErrorText( error ) );
         m_resumeId.clear();
         Request( "session/new", SessionParams() );
         return;
      }
      m_sessionId = m_resumeId;
      m_state = Ready;
      m_host.OnResumed( true, std::string() );
      m_host.OnReady( m_agentName );
      if ( !m_queuedPrompt.empty() )
      {
         std::string p = m_queuedPrompt;
         m_queuedPrompt.clear();
         SendPrompt( p );
      }
   }
   else if ( method == "session/new" )
   {
      if ( error.IsObject() )
         return Fail( "No session: " + ErrorText( error ) );
      m_sessionId = result["sessionId"].s;
      m_state = Ready;
      m_host.OnReady( m_agentName );
      if ( !m_queuedPrompt.empty() )
      {
         std::string p = m_queuedPrompt;
         m_queuedPrompt.clear();
         SendPrompt( p );
      }
   }
   else if ( method == "session/prompt" )
   {
      m_state = Ready;
      if ( error.IsObject() )
      {
         m_host.OnError( ErrorText( error ) );
         m_host.OnTurnEnd( "error" );
      }
      else
         m_host.OnTurnEnd( result["stopReason"].s );
   }
}

void AcpClient::HandleRequest( const mjson::Value& msg )
{
   const std::string& method = msg["method"].s;
   const mjson::Value& p = msg["params"];
   if ( method == "session/request_permission" )
   {
      std::vector<PermissionOption> options;
      for ( const mjson::Value& o : p["options"].a )
         options.push_back( { o["optionId"].s, o["name"].s, o["kind"].s } );
      std::string title = p["toolCall"]["title"].s;
      if ( title.empty() )
         title = "a tool";
      m_host.OnPermission( (long long)msg["id"].n, title, options );
      return;
   }
   // fs/* and terminal/* are not offered in initialize; anything else is unknown.
   ReplyError( msg["id"], -32601, "Method not supported by Astroagent: " + method );
}

void AcpClient::FlushUserText()
{
   if ( m_userText.empty() )
      return;
   std::string t;
   t.swap( m_userText );
   m_host.OnUserText( t );
}

void AcpClient::HandleUpdate( const mjson::Value& u )
{
   const std::string& kind = u["sessionUpdate"].s;
   if ( kind == "user_message_chunk" )
   {
      // Only a replay sends the user's own messages back; a live turn does not need them.
      if ( m_replaying && u["content"]["type"].s == "text" )
         m_userText += u["content"]["text"].s;
      return;
   }
   FlushUserText();
   if ( kind == "agent_message_chunk" )
   {
      if ( u["content"]["type"].s == "text" )
      {
         // pi-acp sends its notices (updates, MCP warnings) as message chunks marked _meta.piAcp.notify.
         if ( u["_meta"]["piAcp"]["notify"].IsObject() )
            m_host.OnNotice( u["content"]["text"].s );
         else
            m_host.OnText( u["content"]["text"].s );
      }
   }
   else if ( kind == "agent_thought_chunk" )
   {
      if ( u["content"]["type"].s == "text" )
         m_host.OnThought( u["content"]["text"].s );
   }
   else if ( kind == "tool_call" || kind == "tool_call_update" )
   {
      m_host.OnToolCall( u["toolCallId"].s, u["title"].s, u["status"].s );
      if ( u["rawInput"].IsObject() )
         m_host.OnToolInput( u["toolCallId"].s, mjson::Dump( u["rawInput"] ) );
   }
}

} // namespace astroagent
