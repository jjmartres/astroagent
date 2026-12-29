#include <algorithm>
#include "McpServer.h"

#define CPPHTTPLIB_NO_EXCEPTIONS
#include "3rdparty/httplib.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <random>

namespace astroagent
{

// The job tools, served by the server itself; appended to the host's tools (closes the tools/list array).
static const char* JOB_TOOLS_JSON = R"(
 {"name":"job_status","description":"Report on a job (a tool call made with async true): its state (queued, running, done, failed, cancelled), elapsed time, its latest progress text, and once it has ended its result (text and any image). Without job_id: the running job, else the most recent one. wait_seconds (up to 45) waits for the job to end before answering. It does not use PixInsight, so it answers while a job runs.","inputSchema":{"type":"object","properties":{"job_id":{"type":"string","description":"The id the async call returned. Omit for the running or most recent job."},"wait_seconds":{"type":"integer","description":"Wait up to this many seconds (at most 45) for the job to end before answering."}}}},
 {"name":"cancel_job","description":"Stop a job. A job that has not started is removed and never runs. A running job stops at its next mcpProgress() call (or when its code sees mcpCancelRequested()); a native process in progress cannot be interrupted, so the stop takes effect after it returns, and what the job already changed stays changed. Without job_id: the running job. job_status reports the outcome.","inputSchema":{"type":"object","properties":{"job_id":{"type":"string","description":"The id the async call returned. Omit for the running job."}}}}
])";

struct McpServer::Impl
{
   httplib::Server server;
};

static std::string RandomToken()
{
   std::random_device rd;
   static const char* hex = "0123456789abcdef";
   std::string t;
   for ( int i = 0; i < 32; ++i )
      t += hex[rd() & 15];
   return t;
}

static std::string RpcResult( const mjson::Value& id, const std::string& resultJSON )
{
   return "{\"jsonrpc\":\"2.0\",\"id\":" + mjson::Dump( id ) + ",\"result\":" + resultJSON + "}";
}

static std::string RpcError( const mjson::Value& id, int code, const std::string& message )
{
   return "{\"jsonrpc\":\"2.0\",\"id\":" + mjson::Dump( id ) + ",\"error\":{\"code\":" + std::to_string( code ) +
          ",\"message\":" + mjson::Quote( message ) + "}}";
}

McpServer::McpServer() : m_impl( new Impl )
{
}

McpServer::~McpServer()
{
   Stop();
}

void McpServer::SetServerInfo( const std::string& name, const std::string& version )
{
   m_name = name;
   m_version = version;
}

std::string McpServer::Url() const
{
   return "http://127.0.0.1:" + std::to_string( m_port ) + "/mcp";
}

std::string McpServer::PanelCancelUrl() const
{
   return "http://127.0.0.1:" + std::to_string( m_port ) + "/panel/cancel";
}

bool McpServer::Start( int port )
{
   if ( IsRunning() )
      return true;
   m_token = RandomToken();
   m_panelToken = RandomToken();
   {
      std::lock_guard<std::mutex> lock( m_mutex );
      m_stopping = false;
   }
   httplib::Server& s = m_impl->server;
   s.Post( "/mcp", [this]( const httplib::Request& req, httplib::Response& res )
   {
      if ( req.get_header_value( "Authorization" ) != "Bearer " + m_token )
      {
         res.status = 401;
         res.set_content( "{\"error\":\"unauthorized\"}", "application/json" );
         return;
      }
      int status = 200;
      std::string out = Handle( req.body, status );
      res.status = status;
      if ( !out.empty() )
         res.set_content( out, "application/json" );
   } );
   // The panel page (an opaque origin, loaded with SetHTML) cancels the running job here. The token only
   // allows a cancel; CORS and Private Network Access headers let the page reach the loopback address.
   auto cors = []( httplib::Response& res )
   {
      res.set_header( "Access-Control-Allow-Origin", "*" );
      res.set_header( "Access-Control-Allow-Methods", "POST" );
      res.set_header( "Access-Control-Allow-Headers", "Content-Type" );
      res.set_header( "Access-Control-Allow-Private-Network", "true" );
   };
   s.Options( "/panel/cancel", [cors]( const httplib::Request&, httplib::Response& res )
   {
      cors( res );
      res.status = 204;
   } );
   s.Post( "/panel/cancel", [this, cors]( const httplib::Request& req, httplib::Response& res )
   {
      cors( res );
      if ( req.body != m_panelToken )
      {
         res.status = 401;
         res.set_content( "{\"error\":\"unauthorized\"}", "application/json" );
         return;
      }
      bool cancelled = CancelActiveJob();
      res.set_content( cancelled ? "{\"cancelled\":true}" : "{\"cancelled\":false}", "application/json" );
   } );
   // The panel page's job line: while a job runs the module updates nothing in the page, so the page asks here
   // (GET /panel/job?t=<panel token>) for the active job, every second.
   s.Get( "/panel/job", [this, cors]( const httplib::Request& req, httplib::Response& res )
   {
      cors( res );
      if ( req.get_param_value( "t" ) != m_panelToken )
      {
         res.status = 401;
         res.set_content( "{\"error\":\"unauthorized\"}", "application/json" );
         return;
      }
      JobSnapshot j = ActiveJob();
      res.set_content( "{\"id\":" + std::to_string( j.id ) + ",\"tool\":" + mjson::Quote( j.tool ) + ",\"state\":" +
                       mjson::Quote( j.state ) + ",\"elapsed\":" + std::to_string( j.elapsedSec ) + ",\"progress\":" +
                       mjson::Quote( j.progress ) + ",\"cancelling\":" + (j.cancelRequested ? "true" : "false") + "}",
                       "application/json" );
   } );
   // No server-initiated stream: GET is not offered (the spec allows 405).
   s.Get( "/mcp", []( const httplib::Request&, httplib::Response& res ) { res.status = 405; } );
   s.Delete( "/mcp", []( const httplib::Request&, httplib::Response& res ) { res.status = 200; } );

   if ( port > 0 )
   {
      if ( !s.bind_to_port( "127.0.0.1", port ) )
         return false;
      m_port = port;
   }
   else
   {
      int p = s.bind_to_any_port( "127.0.0.1" );
      if ( p <= 0 )
         return false;
      m_port = p;
   }
   m_thread = std::thread( [this]() { m_impl->server.listen_after_bind(); } );
   return true;
}

void McpServer::Stop()
{
   if ( !IsRunning() )
      return;
   {
      std::lock_guard<std::mutex> lock( m_mutex );
      m_stopping = true;
      if ( m_activeJob )
         RequestCancel( *m_activeJob );
   }
   m_cv.notify_all();
   m_impl->server.stop();
   if ( m_thread.joinable() )
      m_thread.join();
   m_port = 0;
}

int McpServer::ProcessPending()
{
   if ( m_inExecutor )
      return 0;
   m_inExecutor = true;
   int n = 0;
   for ( ;; )
   {
      std::shared_ptr<Call> call;
      {
         std::lock_guard<std::mutex> lock( m_mutex );
         if ( m_queue.empty() )
            break;
         call = m_queue.front();
         m_queue.pop_front();
      }
      ToolResult r;
      try
      {
         r = m_executor ? m_executor( call->name, call->args, nullptr ) : ToolResult{ "No tool executor.", true };
      }
      catch ( ... )
      {
         r = { "The tool failed.", true };
      }
      {
         std::lock_guard<std::mutex> lock( m_mutex );
         call->result = r;
         call->done = true;
      }
      m_cv.notify_all();
      ++n;
   }
   std::shared_ptr<Job> job;
   {
      std::lock_guard<std::mutex> lock( m_mutex );
      if ( m_activeJob && m_activeJob->state == "queued" )
         job = m_activeJob;
   }
   if ( job )
   {
      RunJob( job );
      ++n;
   }
   m_inExecutor = false;
   return n;
}

static int Seconds( std::chrono::steady_clock::duration d )
{
   return int( std::chrono::duration_cast<std::chrono::seconds>( d ).count() );
}

static std::string ReadSmallFile( const std::string& path )
{
   std::ifstream f( path, std::ios::binary );
   if ( !f )
      return std::string();
   std::ostringstream o;
   o << f.rdbuf();
   std::string t = o.str();
   return t.size() > 2000 ? t.substr( 0, 2000 ) : t;
}

void McpServer::RunJob( std::shared_ptr<Job> job )
{
   {
      std::lock_guard<std::mutex> lock( m_mutex );
      job->state = "running";
   }
   m_cv.notify_all();
   ToolResult r;
   try
   {
      r = m_executor ? m_executor( job->tool, job->args, &job->context ) : ToolResult{ "No tool executor.", true };
   }
   catch ( ... )
   {
      r = { "The tool failed.", true };
   }
   {
      std::lock_guard<std::mutex> lock( m_mutex );
      job->result = r;
      job->finished = std::chrono::steady_clock::now();
      bool cancelled = job->cancelRequested && (r.isError || r.text.find( "MCP_CANCELLED" ) != std::string::npos);
      job->state = cancelled ? "cancelled" : r.isError ? "failed" : "done";
      if ( m_activeJob == job )
         m_activeJob.reset();
      std::remove( job->context.cancelPath.c_str() );
      std::remove( job->context.progressPath.c_str() );
      // Keep the last 20 finished jobs.
      size_t finished = 0;
      for ( const auto& j : m_jobs )
         if ( j->state != "queued" && j->state != "running" )
            ++finished;
      while ( finished > 20 && !m_jobs.empty() )
      {
         m_jobs.pop_front();
         --finished;
      }
   }
   m_cv.notify_all();
}

JobSnapshot McpServer::ActiveJob()
{
   std::lock_guard<std::mutex> lock( m_mutex );
   JobSnapshot s;
   if ( !m_activeJob )
      return s;
   s.id = m_activeJob->id;
   s.tool = m_activeJob->tool;
   s.state = m_activeJob->state;
   s.elapsedSec = Seconds( std::chrono::steady_clock::now() - m_activeJob->started );
   s.progress = ReadSmallFile( m_activeJob->context.progressPath );
   s.cancelRequested = m_activeJob->cancelRequested;
   return s;
}

void McpServer::RequestCancel( Job& job )
{
   job.cancelRequested = true;
   if ( job.state == "queued" )
   {
      job.state = "cancelled";
      job.finished = std::chrono::steady_clock::now();
      job.result = { "Cancelled before it started: it did not run.", true };
      if ( m_activeJob.get() == &job )
         m_activeJob.reset();
      return;
   }
   std::ofstream( job.context.cancelPath ) << "cancel";
}

std::vector<EndedJob> McpServer::TakeUncollectedResults()
{
   std::lock_guard<std::mutex> lock( m_mutex );
   std::vector<EndedJob> out;
   for ( const auto& j : m_jobs )
      if ( !j->collected && (j->state == "done" || j->state == "failed") )
      {
         j->collected = true;
         out.push_back( { j->id, j->tool, j->state, Seconds( j->finished - j->started ), j->result } );
      }
   return out;
}

bool McpServer::CancelActiveJob()
{
   {
      std::lock_guard<std::mutex> lock( m_mutex );
      if ( !m_activeJob )
         return false;
      RequestCancel( *m_activeJob );
   }
   m_cv.notify_all();
   return true;
}

std::shared_ptr<McpServer::Job> McpServer::FindJob( const mjson::Value& args, bool activeOnly )
{
   const mjson::Value& idv = args["job_id"];
   if ( idv.IsString() || idv.IsNumber() )
   {
      int id = idv.IsNumber() ? int( idv.n ) : std::atoi( idv.s.c_str() );
      for ( const auto& j : m_jobs )
         if ( j->id == id )
            return j;
      return nullptr;
   }
   if ( m_activeJob || activeOnly )
      return m_activeJob;
   return m_jobs.empty() ? nullptr : m_jobs.back();
}

std::string McpServer::JobReport( const Job& job )
{
   bool ended = job.state != "queued" && job.state != "running";
   auto end = ended ? job.finished : std::chrono::steady_clock::now();
   std::string r = "{\"job_id\":\"" + std::to_string( job.id ) + "\",\"tool\":" + mjson::Quote( job.tool ) +
                   ",\"state\":\"" + job.state + "\",\"elapsed_s\":" + std::to_string( Seconds( end - job.started ) );
   if ( !ended )
   {
      if ( job.cancelRequested )
         r += ",\"cancel_requested\":true";
      std::string progress = ReadSmallFile( job.context.progressPath );
      if ( !progress.empty() )
         r += ",\"progress\":" + mjson::Quote( progress );
   }
   return r + "}";
}

ToolResult McpServer::StartJob( const std::string& name, const mjson::Value& args )
{
   std::lock_guard<std::mutex> lock( m_mutex );
   auto job = std::make_shared<Job>();
   job->id = ++m_jobSeq;
   job->tool = name;
   job->args = args;
   job->started = std::chrono::steady_clock::now();
   std::string base = (m_jobDir.empty() ? std::string( "/tmp" ) : m_jobDir) + "/astroagent-job-" + std::to_string( job->id );
   job->context = { job->id, base + "-progress.txt", base + "-cancel" };
   std::remove( job->context.progressPath.c_str() );
   std::remove( job->context.cancelPath.c_str() );
   m_jobs.push_back( job );
   m_activeJob = job;
   return { "Started job " + std::to_string( job->id ) + " (" + name + "). It runs in PixInsight in the background. "
            "End your turn: when it has ended, the panel sends you its result. (job_status reports on it and returns "
            "its result, wait_seconds waits for it to end, for a job of a few seconds; cancel_job stops it.) "
            "Other calls that use PixInsight are refused until it ends.", false };
}

ToolResult McpServer::JobStatus( const mjson::Value& args )
{
   // At most 45 s: MCP clients give up on a request after 60 s (Claude's did, at exactly 60 s).
   int wait = args["wait_seconds"].IsNumber() ? std::max( 0, std::min( 45, int( args["wait_seconds"].n ) ) ) : 0;
   std::unique_lock<std::mutex> lock( m_mutex );
   std::shared_ptr<Job> job = FindJob( args, false );
   if ( !job )
      return { args["job_id"].IsNull() ? "No job has been started in this session." :
               "No such job (finished jobs are kept for the last 20).", true };
   if ( wait > 0 )
      m_cv.wait_for( lock, std::chrono::seconds( wait ),
                     [&]() { return m_stopping || (job->state != "queued" && job->state != "running"); } );
   ToolResult r;
   r.text = JobReport( *job );
   if ( job->state != "queued" && job->state != "running" )
   {
      r.text += "\n\nResult" + std::string( job->result.isError ? " (error)" : "" ) + ":\n" + job->result.text;
      job->collected = true;
      r.imageBase64 = job->result.imageBase64;
      r.imageMime = job->result.imageMime;
   }
   return r;
}

ToolResult McpServer::CancelJob( const mjson::Value& args )
{
   std::string text;
   {
      std::lock_guard<std::mutex> lock( m_mutex );
      std::shared_ptr<Job> job = FindJob( args, true );
      if ( !job )
         return { args["job_id"].IsNull() ? "No job is running." : "No such job.", true };
      if ( job->state != "queued" && job->state != "running" )
         return { "Job " + std::to_string( job->id ) + " already ended: " + job->state + ". Nothing was cancelled.", false };
      bool queued = job->state == "queued";
      RequestCancel( *job );
      text = queued ? "Job " + std::to_string( job->id ) + " had not started: it is cancelled and will not run."
                    : "Cancel sent to job " + std::to_string( job->id ) + ", which is running: it stops at its next "
                      "mcpProgress() call (or when its code sees mcpCancelRequested()), after any native process in "
                      "progress returns; what it already changed stays changed. job_status reports when it has ended.";
   }
   m_cv.notify_all();
   return { text, false };
}

ToolResult McpServer::CallTool( const std::string& name, const mjson::Value& given )
{
   mjson::Value args = given;
   if ( m_argsFilter )
   {
      std::string why = m_argsFilter( name, args );
      if ( !why.empty() )
         return { why, true };
   }
   if ( name == "job_status" )
      return JobStatus( args );
   if ( name == "cancel_job" )
      return CancelJob( args );
   {
      std::lock_guard<std::mutex> lock( m_mutex );
      if ( m_activeJob )
         return { "PixInsight is busy with job " + std::to_string( m_activeJob->id ) + " (" + m_activeJob->tool + ", " +
                  m_activeJob->state + " for " + std::to_string( Seconds( std::chrono::steady_clock::now() - m_activeJob->started ) ) +
                  " s), so this call was not run. job_status reports on the job (wait_seconds waits for it); cancel_job stops it.", true };
   }
   if ( m_approvalPolicy && m_approvalPolicy( name, args ) )
   {
      std::string why = AwaitApproval( name, args );
      if ( !why.empty() )
         return { why, true };
   }
   if ( (args["async"].IsBool() && args["async"].b) ||
        std::find( m_jobTools.begin(), m_jobTools.end(), name ) != m_jobTools.end() )
      return StartJob( name, args );
   return RunOnMainThread( name, args );
}

std::string McpServer::AwaitApproval( const std::string& name, const mjson::Value& args )
{
   std::unique_lock<std::mutex> lock( m_mutex );
   if ( m_stopping )
      return "The Astroagent panel is closing.";
   auto a = std::make_shared<Approval>();
   a->id = ++m_approvalSeq;
   a->tool = name;
   a->args = args;
   m_approvals.push_back( a );
   m_cv.wait_for( lock, std::chrono::seconds( approvalTimeout ), [&]() { return a->decided || m_stopping; } );
   for ( auto it = m_approvals.begin(); it != m_approvals.end(); ++it )
      if ( *it == a )
      {
         m_approvals.erase( it );
         break;
      }
   if ( a->decided && a->allowed )
      return std::string();
   if ( a->decided )
      return "The user declined this " + name + " call in the Astroagent panel, so it did not run. Do not send it again "
             "unchanged: use a dedicated tool, or ask the user what they want.";
   return m_stopping ? "The Astroagent panel is closing." : "The user did not answer the approval request in time.";
}

std::vector<ApprovalRequest> McpServer::TakeApprovalRequests()
{
   std::vector<ApprovalRequest> out;
   std::lock_guard<std::mutex> lock( m_mutex );
   for ( auto& a : m_approvals )
      if ( !a->shown && !a->decided )
      {
         a->shown = true;
      {
         // The libraries the code includes are named first: they ship with the module, the code is the agent's.
         std::string with;
         for ( const mjson::Value& lib : a->args["include"].a )
            with += (with.empty() ? "" : ", ") + lib.s;
         if ( a->tool == "run_pjsr" )
            out.push_back( { a->id, a->tool, (with.empty() ? "" : "// with Astroagent's libraries: " + with + "\n") + a->args["code"].s } );
         else
            out.push_back( { a->id, a->tool, mjson::Dump( a->args ) } );
      }
      }
   return out;
}

bool McpServer::Decide( int id, bool allow )
{
   bool found = false;
   {
      std::lock_guard<std::mutex> lock( m_mutex );
      for ( auto& a : m_approvals )
         if ( a->id == id && !a->decided )
         {
            a->decided = true;
            a->allowed = allow;
            found = true;
         }
   }
   m_cv.notify_all();
   return found;
}

int McpServer::DeclineAllApprovals()
{
   int n = 0;
   {
      std::lock_guard<std::mutex> lock( m_mutex );
      for ( auto& a : m_approvals )
         if ( !a->decided )
         {
            a->decided = true;
            a->allowed = false;
            ++n;
         }
   }
   m_cv.notify_all();
   return n;
}

ToolResult McpServer::RunOnMainThread( const std::string& name, const mjson::Value& args )
{
   auto call = std::make_shared<Call>();
   call->name = name;
   call->args = args;
   std::unique_lock<std::mutex> lock( m_mutex );
   if ( m_stopping )
      return { "The Astroagent panel is closing.", true };
   m_queue.push_back( call );
   bool ok = m_cv.wait_for( lock, std::chrono::seconds( callTimeout ),
                            [&]() { return call->done || m_stopping; } );
   if ( call->done )
      return call->result;
   return { ok ? "The Astroagent panel is closing." : "PixInsight did not run the tool in time.", true };
}

std::string McpServer::Handle( const std::string& body, int& status )
{
   mjson::Value msg;
   if ( !mjson::Parse( body, msg ) )
   {
      status = 400;
      return RpcError( mjson::Value(), -32700, "Parse error" );
   }
   if ( msg.IsArray() )
   {
      std::string out;
      for ( const mjson::Value& m : msg.a )
      {
         bool notification = false;
         std::string r = HandleOne( m, notification );
         if ( !notification )
            out += (out.empty() ? "" : ",") + r;
      }
      if ( out.empty() )
      {
         status = 202;
         return std::string();
      }
      return "[" + out + "]";
   }
   bool notification = false;
   std::string r = HandleOne( msg, notification );
   if ( notification )
   {
      status = 202;
      return std::string();
   }
   return r;
}

std::string McpServer::HandleOne( const mjson::Value& msg, bool& isNotification )
{
   const mjson::Value& id = msg["id"];
   const std::string& method = msg["method"].s;
   isNotification = id.type == mjson::Value::Null;
   if ( isNotification )
      return std::string();   // notifications/initialized, notifications/cancelled...

   if ( method == "initialize" )
   {
      ++m_connections;
      std::string version = msg["params"]["protocolVersion"].s;
      if ( version.empty() )
         version = "2025-06-18";
      return RpcResult( id, "{\"protocolVersion\":" + mjson::Quote( version ) +
                            ",\"capabilities\":{\"tools\":{\"listChanged\":false}}"
                            ",\"serverInfo\":{\"name\":" + mjson::Quote( m_name ) +
                            ",\"version\":" + mjson::Quote( m_version ) + "}"
                            ",\"instructions\":" + mjson::Quote( m_instructions ) + "}" );
   }
   if ( method == "ping" )
      return RpcResult( id, "{}" );
   if ( method == "tools/list" )
   {
      std::string tools = m_toolsJSON;
      size_t close = tools.find_last_of( ']' );
      tools = tools.substr( 0, close ) + (tools.find( '{' ) != std::string::npos ? "," : "") + JOB_TOOLS_JSON;
      return RpcResult( id, "{\"tools\":" + tools + "}" );
   }
   if ( method == "tools/call" )
   {
      const mjson::Value& p = msg["params"];
      ToolResult r = CallTool( p["name"].s, p["arguments"] );
      std::string content = "[";
      if ( !r.imageBase64.empty() )
         content += "{\"type\":\"image\",\"data\":\"" + r.imageBase64 + "\",\"mimeType\":" +
                    mjson::Quote( r.imageMime.empty() ? "image/jpeg" : r.imageMime ) + "},";
      content += "{\"type\":\"text\",\"text\":" + mjson::Quote( r.text ) + "}]";
      return RpcResult( id, "{\"content\":" + content + ",\"isError\":" + (r.isError ? "true" : "false") + "}" );
   }
   if ( method == "resources/list" )
      return RpcResult( id, "{\"resources\":[]}" );
   if ( method == "prompts/list" )
      return RpcResult( id, "{\"prompts\":[]}" );
   return RpcError( id, -32601, "Method not found: " + method );
}

} // namespace astroagent
