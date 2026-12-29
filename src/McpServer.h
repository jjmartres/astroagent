// McpServer.h: the module's tools, offered to any agent over MCP (Streamable HTTP, JSON responses).
// Portable C++ with no PCL: it listens on 127.0.0.1 only, and every request must carry the bearer token made
// at start. Tool calls arrive on the server's thread; they are queued and run by ProcessPending(), which the host
// calls on its main thread (in PixInsight, the GUI thread, where scripts must run).
//
// Jobs: a tools/call with "async": true starts a job and answers at once with its id; the job runs at the next
// ProcessPending(). job_status and cancel_job are answered on the server's thread, so they work while a job keeps
// the main thread busy. While a job is queued or running, every other tool call is refused (PixInsight runs one
// thing at a time). A running job learns of a cancel, and reports progress, through two files (JobContext).

#ifndef __McpServer_h
#define __McpServer_h

#include "MiniJSON.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace astroagent
{

struct ToolResult
{
   std::string text;
   bool        isError = false;
   std::string imageBase64;   // optional image content (e.g. a JPEG preview), base64
   std::string imageMime;
};

// What a running job is given: the file its code writes progress text to, and the file whose existence means
// that cancel_job was called. nullptr for a call that is not a job.
struct JobContext
{
   int         id = 0;
   std::string progressPath;
   std::string cancelPath;
};

// A job that ended (done or failed, not cancelled) and whose result the agent has not collected with job_status.
struct EndedJob
{
   int         id = 0;
   std::string tool;
   std::string state;           // done, failed
   int         elapsedSec = 0;
   ToolResult  result;
};

// The tools that change the user's Nebulis library: each call waits for the user's approval.
inline bool ChangesNebulis( const std::string& tool )
{
   return tool == "nebulis_review" || tool == "nebulis_publish" || tool == "nebulis_upload_project" ||
          tool == "nebulis_set_notes";
}

// A tool call that waits for the user's approval (see McpServer::SetApprovalPolicy).
struct ApprovalRequest
{
   int         id = 0;
   std::string tool;
   std::string code;   // run_pjsr's code, or another tool's arguments (JSON), for the user to read
};

// The running (or queued) job, for the host's display.
struct JobSnapshot
{
   int         id = 0;          // 0: no job queued or running
   std::string tool;
   std::string state;           // queued, running
   int         elapsedSec = 0;
   std::string progress;
   bool        cancelRequested = false;
};

class McpServer
{
public:

   // name, arguments, job (nullptr unless the call is a job) -> result. Runs on the thread that calls ProcessPending().
   using Executor = std::function<ToolResult( const std::string&, const mjson::Value&, const JobContext* )>;

   McpServer();
   ~McpServer();

   // Listens on 127.0.0.1:port (0 = any free port). False if the port cannot be bound.
   bool Start( int port );
   void Stop();
   bool IsRunning() const { return m_port > 0; }

   int Port() const { return m_port; }
   std::string Url() const;                     // http://127.0.0.1:<port>/mcp
   const std::string& Token() const { return m_token; }
   // Lets the panel page cancel the running job over HTTP (POST /panel/cancel, the token as body):
   // while a job runs the module reads nothing from the page, but this server's thread still answers.
   const std::string& PanelToken() const { return m_panelToken; }
   std::string PanelCancelUrl() const;

   void SetServerInfo( const std::string& name, const std::string& version );
   void SetInstructions( const std::string& text ) { m_instructions = text; }
   void SetToolsJSON( const std::string& toolsArray ) { m_toolsJSON = toolsArray; }  // the tools/list array
   void SetExecutor( Executor e ) { m_executor = std::move( e ); }

   // Approval: a tool call for which policy(name, args) returns true waits, on the server's thread and before it is
   // queued or started as a job, until the host calls Decide(). policy runs on the server's thread.
   using ApprovalPolicy = std::function<bool( const std::string&, const mjson::Value& )>;
   void SetApprovalPolicy( ApprovalPolicy p ) { m_approvalPolicy = std::move( p ); }
   // Runs before the approval, on the server's thread: may complete a call's arguments (the user approves them as they
   // will be sent) or refuse the call (a non-empty text, returned as the call's error).
   using ArgsFilter = std::function<std::string( const std::string&, mjson::Value& )>;
   void SetArgsFilter( ArgsFilter f ) { m_argsFilter = std::move( f ); }
   // Tools that always run as a job, with or without "async" (run_wbpp). Set before Start().
   void SetJobTools( std::vector<std::string> names ) { m_jobTools = std::move( names ); }
   // The calls that started waiting since the last call (main thread: the host shows them to the user).
   std::vector<ApprovalRequest> TakeApprovalRequests();
   // The user's answer. False if no call waits with this id (answered, timed out or gone).
   bool Decide( int id, bool allow );
   // Declines every waiting call (the stop button, a new conversation). Returns how many.
   int  DeclineAllApprovals();
   // How long a call may wait for the user's answer, in seconds.
   int approvalTimeout = 600;

   // Where the jobs' progress and cancel files go (a temporary folder).
   void SetJobDirectory( const std::string& dir ) { m_jobDir = dir; }

   // Runs the queued tool calls, then a queued job. Returns how many ran. Does nothing when called again from inside
   // a call it is running (PixInsight processes events, and so fires the host's timer, while a script runs).
   int ProcessPending();

   // True while ProcessPending() is running a call or a job (main thread only).
   bool Executing() const { return m_inExecutor; }

   // The job queued or running, if any.
   JobSnapshot ActiveJob();

   // The jobs that ended since the last call and whose result job_status has not returned: the host sends them to the
   // agent, which may have ended its turn after starting the job. Each one is returned once.
   std::vector<EndedJob> TakeUncollectedResults();

   // Cancels the job queued or running, if any (the panel's Stop button). False if there was none.
   bool CancelActiveJob();

   // How many agents connected (initialize requests) since start.
   int Connections() const { return m_connections; }

   // How long a tool call may wait for ProcessPending(), in seconds.
   int callTimeout = 600;

private:

   struct Call
   {
      std::string  name;
      mjson::Value args;
      ToolResult   result;
      bool         done = false;
   };

   struct Job
   {
      int          id = 0;
      std::string  tool;
      mjson::Value args;
      std::string  state = "queued";   // queued, running, done, failed, cancelled
      std::chrono::steady_clock::time_point started, finished;
      bool         cancelRequested = false;
      bool         collected = false;   // job_status returned its result, or the host took it
      ToolResult   result;
      JobContext   context;
   };

   struct Approval
   {
      int          id = 0;
      std::string  tool;
      mjson::Value args;
      bool         shown = false;
      bool         decided = false;
      bool         allowed = false;
   };

   struct Impl;
   std::unique_ptr<Impl> m_impl;
   std::thread           m_thread;
   int                   m_port = 0;
   std::string           m_token;
   std::string           m_panelToken;
   std::string           m_name = "astroagent";
   std::string           m_version = "0";
   std::string           m_instructions;
   std::string           m_toolsJSON = "[]";
   std::vector<std::string> m_jobTools;
   Executor              m_executor;

   std::mutex                         m_mutex;
   std::condition_variable            m_cv;
   std::deque<std::shared_ptr<Call>>  m_queue;
   bool                               m_stopping = false;
   std::atomic<int>                   m_connections { 0 };
   std::deque<std::shared_ptr<Job>>   m_jobs;        // in start order; the last 20 finished ones are kept
   std::shared_ptr<Job>               m_activeJob;   // queued or running
   int                                m_jobSeq = 0;
   std::string                        m_jobDir;
   bool                               m_inExecutor = false;   // main thread only
   ApprovalPolicy                     m_approvalPolicy;
   ArgsFilter                         m_argsFilter;
   std::deque<std::shared_ptr<Approval>> m_approvals;   // waiting for the user
   int                                m_approvalSeq = 0;

   std::string Handle( const std::string& body, int& status );
   std::string HandleOne( const mjson::Value& msg, bool& isNotification );
   ToolResult  RunOnMainThread( const std::string& name, const mjson::Value& args );
   ToolResult  CallTool( const std::string& name, const mjson::Value& args );
   // Waits for the user's answer; empty if allowed, else why not.
   std::string AwaitApproval( const std::string& name, const mjson::Value& args );
   ToolResult  StartJob( const std::string& name, const mjson::Value& args );
   ToolResult  JobStatus( const mjson::Value& args );
   ToolResult  CancelJob( const mjson::Value& args );
   void        RunJob( std::shared_ptr<Job> job );
   std::shared_ptr<Job> FindJob( const mjson::Value& args, bool activeOnly );   // m_mutex held
   std::string JobReport( const Job& job );                                      // m_mutex held
   void        RequestCancel( Job& job );                                        // m_mutex held
};

} // namespace astroagent

#endif // __McpServer_h
