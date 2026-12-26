// AcpClient.h: talks to any AI agent through the Agent Client Protocol (JSON-RPC 2.0, one message per line on
// the agent's stdin/stdout). Portable C++ with no PCL: the host starts the agent process, passes its output to
// Feed() and writes what Host::Send() gives to the agent's input.

#ifndef __AcpClient_h
#define __AcpClient_h

#include "MiniJSON.h"

#include <map>
#include <string>
#include <vector>

namespace astroagent
{

struct PermissionOption
{
   std::string id;
   std::string name;
   std::string kind;   // allow_once, allow_always, reject_once, reject_always
};

class AcpClient
{
public:

   class Host
   {
   public:
      virtual ~Host() = default;
      virtual void Send( const std::string& line ) = 0;   // one JSON message, newline included
      virtual void OnReady( const std::string& agentName ) {}
      virtual void OnText( const std::string& chunk ) {}
      virtual void OnThought( const std::string& chunk ) {}
      virtual void OnNotice( const std::string& text ) {}   // a message from the adapter, not the agent's answer
      // A tool call started or changed; status: pending, in_progress, completed, failed.
      virtual void OnToolCall( const std::string& id, const std::string& title, const std::string& status ) {}
      virtual void OnPermission( long long requestId, const std::string& title,
                                 const std::vector<PermissionOption>& options ) {}
      virtual void OnTurnEnd( const std::string& stopReason ) {}
      // Resuming a session (session/load): the agent replays its history as updates (OnText, OnToolCall...) and the
      // user's messages, each one whole (OnUserText). OnResumed comes after the replay, before OnReady; false: the
      // session could not be loaded and a new one is being created instead (why: the agent's error).
      virtual void OnUserText( const std::string& text ) {}
      virtual void OnToolInput( const std::string& id, const std::string& rawInputJSON ) {}
      virtual void OnResumed( bool ok, const std::string& why ) {}
      virtual void OnError( const std::string& message ) {}
   };

   enum State { Idle, Starting, Ready, Prompting, Failed };

   explicit AcpClient( Host& host ) : m_host( host ) {}

   // initialize, then session/new in cwd with these MCP servers (a JSON array). Restarts the state.
   void Begin( const std::string& cwd, const std::string& mcpServersJSON, const std::string& clientVersion );

   // A new session on the same agent (a new conversation).
   void NewSession();

   // The session Begin() loads instead of creating one, when the agent can (agentCapabilities.loadSession); empty:
   // a new session. Set before Begin().
   void SetResumeSession( const std::string& sessionId ) { m_resumeId = sessionId; }
   bool Replaying() const { return m_replaying; }
   bool AgentCanLoadSessions() const { return m_loadSession; }

   // Sends a prompt; queued until the session is ready. False if a turn is already running.
   bool Prompt( const std::string& text );

   void Cancel();
   void AnswerPermission( long long requestId, const std::string& optionId );   // empty = cancelled

   // Bytes from the agent's stdout.
   void Feed( const std::string& bytes );

   State GetState() const { return m_state; }
   bool  IsBusy() const { return m_state == Starting || m_state == Prompting; }
   bool  AgentHasHttpMcp() const { return m_httpMcp; }
   // A JSON object sent as session/new's _meta (empty: none). Set before Begin().
   void  SetSessionMeta( const std::string& metaJSON ) { m_sessionMeta = metaJSON; }
   const std::string& AgentName() const { return m_agentName; }
   const std::string& SessionId() const { return m_sessionId; }

private:

   Host&       m_host;
   State       m_state = Idle;
   std::string m_buffer;
   long long   m_nextId = 0;
   std::map<long long, std::string> m_pending;   // request id -> method
   std::string m_cwd;
   std::string m_mcpServers = "[]";
   std::string m_sessionId;
   std::string m_agentName;
   std::string m_queuedPrompt;
   std::string SessionParams() const;
   bool        m_httpMcp = false;
   std::string m_sessionMeta;
   std::string m_resumeId;
   bool        m_loadSession = false;
   bool        m_replaying = false;
   std::string m_userText;      // the replayed user message being assembled
   void        FlushUserText();

   long long Request( const std::string& method, const std::string& paramsJSON );
   void      Notify( const std::string& method, const std::string& paramsJSON );
   void      Reply( const mjson::Value& id, const std::string& resultJSON );
   void      ReplyError( const mjson::Value& id, int code, const std::string& message );
   void      HandleLine( const std::string& line );
   void      HandleResponse( const mjson::Value& msg );
   void      HandleRequest( const mjson::Value& msg );
   void      HandleUpdate( const mjson::Value& update );
   void      SendPrompt( const std::string& text );
   void      Fail( const std::string& message );
};

} // namespace astroagent

#endif // __AcpClient_h
