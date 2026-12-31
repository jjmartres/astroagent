// mcp_jobs_test.cpp: tests McpServer's jobs without PixInsight. The main thread plays PixInsight's GUI thread
// (it calls ProcessPending); a client thread plays the agent over HTTP. Build: make jobs-test.

#include "../src/McpServer.h"
#include "../src/WbppTool.h"
#include "../src/ProjectState.h"
#include "../src/ProjectDoc.h"
#include "../src/AgentConfig.h"
#include "../src/WorkspaceTidy.h"
#include "../src/ZipWriter.h"
#include <sys/stat.h>
#include "../src/3rdparty/httplib.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <thread>

using namespace astroagent;

static std::atomic<bool> g_guiPaused { false };
static std::atomic<bool> g_done { false };
// Approval: quick and slow wait for the user while g_ask is set; the GUI loop answers with g_answer
// (1 allow, 2 decline, 0 leave waiting) and counts the requests it was shown.
static std::atomic<bool> g_ask { false };
static std::atomic<int>  g_answer { 0 };
static std::atomic<int>  g_shown { 0 };
static int g_failures = 0;

static void Check( bool ok, const std::string& what )
{
   printf( "%s %s\n", ok ? "ok  " : "FAIL", what.c_str() );
   if ( !ok )
      ++g_failures;
}

static bool Exists( const std::string& path )
{
   struct stat st;
   return stat( path.c_str(), &st ) == 0;
}

// A tool call over HTTP; returns the text of the result and sets isError.
static std::string Call( httplib::Client& c, const std::string& token, const std::string& name,
                         const std::string& argsJSON, bool& isError )
{
   static int id = 0;
   std::string body = "{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string( ++id ) +
                      ",\"method\":\"tools/call\",\"params\":{\"name\":" + mjson::Quote( name ) + ",\"arguments\":" + argsJSON + "}}";
   httplib::Headers h = { { "Authorization", "Bearer " + token } };
   auto res = c.Post( "/mcp", h, body, "application/json" );
   isError = true;
   if ( !res )
      return "(no response)";
   mjson::Value v;
   if ( !mjson::Parse( res->body, v ) )
      return "(bad JSON) " + res->body;
   const mjson::Value& r = v["result"];
   isError = r["isError"].b;
   std::string text;
   for ( const mjson::Value& c : r["content"].a )
      if ( c["type"].s == "text" )
         text += c["text"].s;
   return text;
}

static bool Has( const std::string& s, const std::string& part ) { return s.find( part ) != std::string::npos; }

// The workspace after a tool: the view worked on in front, checkpoints and the other views as icons.
static void ZipTests()
{
   using namespace astroagent;
   Check( Crc32( "123456789", 9 ) == 0xCBF43926u, "CRC-32 of 123456789" );
   Check( Crc32( "56789", 5, Crc32( "1234", 4 ) ) == 0xCBF43926u, "CRC-32 continued over two parts" );
   char tmpl[] = "/tmp/aa_zip_XXXXXX";
   std::string dir = mkdtemp( tmpl );
   std::system( ( "mkdir -p '" + dir + "/proj/M20.pxiproject/M20.data' && printf 'xosm' > '" + dir +
                  "/proj/M20.pxiproject/M20.xosm' && printf 'pixels' > '" + dir +
                  "/proj/M20.pxiproject/M20.data/image01.xisf' && printf 'state' > '" + dir + "/state.json'" ).c_str() );
   std::vector<ZipSource> files;
   AddZipTree( files, dir + "/proj/M20.pxiproject", "pixinsight/M20.pxiproject/" );
   AddZipTree( files, dir + "/state.json", "session/" );
   AddZipTree( files, dir + "/missing", "x/" );
   Check( files.size() == 3 && files[0].name == "pixinsight/M20.pxiproject/M20.data/image01.xisf" &&
          files[2].name == "session/state.json", "AddZipTree: a folder, a file, a missing path" );
   ZipResult z = WriteStoredZip( dir + "/out/M20_processing.zip", files );
   Check( z.ok && z.files == 3, "WriteStoredZip writes three files" );
   if ( std::system( "command -v unzip >/dev/null 2>&1" ) == 0 )
      Check( std::system( ( "unzip -tq '" + dir + "/out/M20_processing.zip' >/dev/null" ).c_str() ) == 0 &&
             std::system( ( "unzip -p '" + dir + "/out/M20_processing.zip' session/state.json | grep -qx state" ).c_str() ) == 0,
             "unzip tests the archive and reads a file back" );
   Check( std::system( ( "test ! -e '" + dir + "/out/M20_processing.zip.part'" ).c_str() ) == 0, "no .part left" );
   files.push_back( { dir + "/gone", "gone" } );
   Check( !WriteStoredZip( dir + "/out/bad.zip", files ).ok &&
          std::system( ( "test ! -e '" + dir + "/out/bad.zip.part' && test ! -e '" + dir + "/out/bad.zip'" ).c_str() ) == 0,
          "a missing file fails and leaves nothing" );
   std::system( ( "rm -rf '" + dir + "'" ).c_str() );
}

static void CompareTests()
{
   using namespace astroagent;
   CompareLayout l = PlanCompare( { { 6000, 4000 }, { 6000, 4000 }, { 6000, 4000 } } );
   Check( l.height <= 2048 && l.widths.size() == 3 && l.totalWidth <= 4096 && l.widths[0] == l.widths[2],
          "three 6000x4000 candidates fit in 4096 px, same width" );
   l = PlanCompare( { { 800, 600 }, { 400, 300 } } );
   Check( l.height == 300 && l.widths[0] == 400 && l.widths[1] == 400, "the smallest view sets the height" );
   l = PlanCompare( { { 100, 0 } } );
   Check( l.widths.empty() && l.height == 0, "an empty view gives no layout" );
   Check( PlanCompare( {} ).widths.empty(), "no views, no layout" );
}

static void TidyTests()
{
   using namespace astroagent;
   using V = std::vector<std::string>;
   std::vector<WindowInfo> before = { { "Ha", false }, { "OIII", false }, { "SII", true }, { "G", false } };
   // A process on a named view: it goes in front, the other views and icons are hidden.
   TidyPlan p = PlanTidy( "run_bxt", false, before, before, { "G" } );
   Check( p.hideConsole && p.focus == "G" && !p.fitFocus && p.hide == V{ "Ha", "OIII", "SII" },
          "run_bxt on G: G in front, Ha, OIII and the SII icon hidden" );
   // clone_image: the source stays in front, the new checkpoint is hidden with the others.
   std::vector<WindowInfo> after = before;
   after.push_back( { "G_cp08", false } );
   p = PlanTidy( "clone_image", false, before, after, { "G" } );
   Check( p.focus == "G" && p.hide == V{ "Ha", "OIII", "SII", "G_cp08" }, "clone_image: checkpoint hidden" );
   // Hidden views stay hidden (not listed again); a hidden view the tool names comes to the front.
   std::vector<WindowInfo> withHidden = before;
   withHidden.push_back( { "Ha_cp07", false, true } );
   withHidden.push_back( { "S2", false, true } );
   p = PlanTidy( "run_nxt", false, withHidden, withHidden, { "S2" } );
   Check( p.focus == "S2" && p.hide == V{ "Ha", "OIII", "SII", "G" }, "a hidden named view in front, hidden ones left" );
   // A window the tool created (not a checkpoint, not temporary) goes in front and is fitted.
   after = before;
   after.push_back( { "__aa_preview_tmp", false } );
   after.push_back( { "HOO", false } );
   p = PlanTidy( "run_pjsr", false, before, after, {} );
   Check( p.focus == "HOO" && p.fitFocus && p.hide == V{ "Ha", "OIII", "SII", "G" },
          "a new image in front, the temporary view untouched" );
   // A run_pjsr that only read: console hidden, nothing moved; with a new checkpoint, only that one is hidden.
   p = PlanTidy( "run_pjsr", false, before, before, {} );
   Check( p.hideConsole && p.focus.empty() && p.hide.empty(), "run_pjsr that only read: layout kept" );
   after = before;
   after.push_back( { "G_cp08", false } );
   p = PlanTidy( "run_pjsr", false, before, after, {} );
   Check( p.focus.empty() && p.hide == V{ "G_cp08" }, "no view in front: only the new checkpoint hidden" );
   // The view in front closed (a clone): the newest hidden view comes back, not a checkpoint.
   std::vector<WindowInfo> closing = { { "M20_HOG", false, true }, { "M20_HOG_cp10c", false, true }, { "M20_HOG_clone", false } };
   std::vector<WindowInfo> closed = { { "M20_HOG", false, true }, { "M20_HOG_cp10c", false, true } };
   p = PlanTidy( "close_image", false, closing, closed, { "M20_HOG_clone" } );
   Check( p.focus == "M20_HOG" && !p.fitFocus && p.hide.empty(), "the clone closed: M20_HOG shown again" );
   closed[0].hidden = false;
   p = PlanTidy( "close_image", false, closing, closed, { "M20_HOG_clone" } );
   Check( p.focus.empty() && p.hide.empty(), "a view still shown: nothing brought back" );
   // A failed tool changes nothing (its message stays in the console); ask_user leaves even the console.
   p = PlanTidy( "run_bxt", true, before, before, { "G" } );
   Check( !p.hideConsole && p.focus.empty() && p.hide.empty(), "failed tool: nothing changed" );
   p = PlanTidy( "ask_user", false, before, before, {} );
   Check( !p.hideConsole && p.focus.empty(), "ask_user: nothing changed" );
   // Measures, previews, a loaded project and WBPP keep the layout; only the console is hidden.
   for ( const char* t : { "measure_ringing", "save_preview", "load_project", "run_wbpp", "get_image_stats" } )
   {
      p = PlanTidy( t, false, before, before, { "G" } );
      Check( p.hideConsole && p.focus.empty() && p.hide.empty(), std::string( t ) + ": layout kept" );
   }
   // A named view that is a checkpoint or does not exist is not put in front.
   p = PlanTidy( "restore_from_clone", false, before, before, { "G_cp08", "Ha" } );
   Check( p.focus == "Ha", "a checkpoint name is skipped for the next named view" );
   Check( IsCheckpointView( "G_cp08" ) && IsCheckpointView( "Ha_cp5_b" ) && !IsCheckpointView( "M20_cpu" ) &&
          !IsCheckpointView( "_cp1" ), "checkpoint names" );
   Check( IconsToHide( { { "SHO", false }, { "Ha", true }, { "__aa_x", true }, { "G_cp08", true }, { "S", false, true } } ) ==
          V{ "Ha", "G_cp08" }, "icons to hide: icons only, not temporary views, shown or hidden windows" );
   Check( ChangesImages( "run_bxt" ) && ChangesImages( "run_pjsr" ) && ChangesImages( "clone_image" ) &&
          !ChangesImages( "measure_stars" ) && !ChangesImages( "save_preview" ) && !ChangesImages( "ask_user" ) &&
          !ChangesImages( "load_project" ), "which tools change images" );
}

// Web access: Claude's web tools join its empty built-in tools list; other agents and files are left as they are.
static void WebAccessTests()
{
   using namespace astroagent;
   const std::string meta = R"({"claudeCode":{"options":{"tools":[],"strictMcpConfig":true}}})";
   std::string m = WithWebTools( meta, { "WebSearch", "WebFetch" } );
   Check( Has( m, R"("tools":["WebSearch","WebFetch"])" ) && Has( m, R"("strictMcpConfig":true)" ), "web tools added: " + m );
   Check( WithWebTools( m, { "WebSearch" } ) == m, "web tools not added twice" );
   Check( WithWebTools( R"({"other":{}})", { "WebSearch" } ) == R"({"other":{}})", "no tools list: unchanged" );
   Check( WithWebTools( meta, {} ) == meta, "no web tools: unchanged" );
   AgentConfig c;
   std::string error;
   Check( ParseAgentConfig( DefaultAgentsJSON(), c, error ), "default agents.json parses: " + error );
   int claude = -1, pi = -1;
   for ( int i = 0; i < int( c.agents.size() ); ++i )
      ( c.agents[i].label == "Claude" ? claude : c.agents[i].label == "Pi" ? pi : i ) = i;
   Check( claude >= 0 && c.agents[claude].CanWeb() && c.agents[claude].webTools.size() == 2, "Claude can have web tools" );
   Check( pi >= 0 && !c.agents[pi].CanWeb(), "Pi has no web tools" );
   // A file written before webTools: Claude still gets them; "webTools": [] turns them off.
   const std::string old = R"({"agents":[{"label":"Claude","adapter":"@agentclientprotocol/claude-agent-acp",)"
                           R"("toolsOnlySessionMeta":{"claudeCode":{"options":{"tools":[]}}}}]})";
   Check( ParseAgentConfig( old, c, error ) && c.agents[0].CanWeb(), "old agents.json: Claude keeps web tools" );
   const std::string off = R"({"agents":[{"label":"Claude","adapter":"@agentclientprotocol/claude-agent-acp","webTools":[],)"
                           R"("toolsOnlySessionMeta":{"claudeCode":{"options":{"tools":[]}}}}]})";
   Check( ParseAgentConfig( off, c, error ) && !c.agents[0].CanWeb(), "webTools [] turns web tools off" );
}

// run_wbpp's checks, arguments, console command and report (WBPP itself runs only in PixInsight).
static void ProjectStateTests()
{
   char tmpl[] = "/tmp/psttestXXXXXX";
   std::string root = mkdtemp( tmpl );
   auto J = []( const std::string& s ) { mjson::Value v; mjson::Parse( s, v ); return v; };
   Check( Has( GetProjectState( J( "{}" ), root ).text, "No object" ), "get_project_state: no object yet" );
   Check( Has( GetProjectState( J( "{\"object\":\"M20\"}" ), root ).text, "a new processing" ), "get_project_state: a new object" );
   Check( UpdateProjectState( J( "{\"object\":\"../x\",\"stage\":1,\"status\":\"done\"}" ), root ).isError,
          "update_project_state refuses a path as object" );
   Check( UpdateProjectState( J( "{\"object\":\"M20\",\"stage\":13,\"status\":\"done\"}" ), root ).isError,
          "update_project_state refuses stage 13" );
   ToolResult r = UpdateProjectState( J( "{\"object\":\"M20\",\"stage\":0,\"stage_name\":\"Setup\",\"status\":\"done\","
                                         "\"decisions\":{\"mode\":\"step\",\"look\":\"warm\"}}" ), root, "2026-12-24T10:00:00Z" );
   Check( !r.isError && Has( r.text, "stage 0 done" ), "update_project_state records stage 0: " + r.text );
   UpdateProjectState( J( "{\"object\":\"M20\",\"stage\":5,\"status\":\"done\",\"decisions\":{\"wbpp_output_dir\":\"M20/wbpp\"}}" ), root );
   UpdateProjectState( J( "{\"object\":\"M20\",\"stage\":6,\"status\":\"done\",\"decisions\":{\"look\":\"vivid\"}}" ), root );
   mjson::Value s;   // parsed afresh each time (Parse adds to the value it is given)
   Check( mjson::Parse( GetProjectState( J( "{\"object\":\"M20\"}" ), root ).text, s ) && s["last_stage_done"].n == 6 &&
          s["decisions"]["look"].s == "vivid" && s["decisions"]["mode"].s == "step" &&
          s["decisions"]["wbpp_output_dir"].s == "M20/wbpp" && s["stages"]["0"]["name"].s == "Setup" &&
          s["created"].s == "2026-12-24T10:00:00Z",
          "the state keeps every stage and merges the decisions, a later value replacing an earlier one" );
   UpdateProjectState( J( "{\"object\":\"M20\",\"stage\":5,\"status\":\"started\",\"decisions\":{\"wbpp_output_dir\":\"M20/wbpp-2\"}}" ), root );
   s = mjson::Value();
   Check( mjson::Parse( GetProjectState( J( "{\"object\":\"M20\"}" ), root ).text, s ) && s["last_stage_done"].n == 6 &&
          s["stages"]["5"]["status"].s == "started", "a stage started again: shown as started" );
   UpdateProjectState( J( "{\"object\":\"M20\",\"stage\":5,\"status\":\"done\"}" ), root );
   s = mjson::Value();
   Check( mjson::Parse( GetProjectState( J( "{\"object\":\"M20\"}" ), root ).text, s ) && s["last_stage_done"].n == 5 &&
          s["stages"]["6"]["status"].s == "redo", "redoing stage 5 marks stage 6 redo" );
   Check( Has( GetProjectState( J( "{}" ), root ).text, "\"object\":\"M20\",\"last_stage_done\":5" ),
          "get_project_state without object lists the objects" );
   Check( ProjectFilePath( "/ws/output", "M20" ) == "/ws/output/M20/pixinsight/M20.pxiproject" &&
          ProjectFilePath( "/ws/output", "../x" ).empty(), "the project's path, refused for a bad object name" );
   RecordProjectFile( root, "M20", "/ws/output/M20/pixinsight/M20.pxiproject", 5, "2026-12-24T12:00:00Z" );
   s = mjson::Value();
   Check( mjson::Parse( GetProjectState( J( "{\"object\":\"M20\"}" ), root ).text, s ) &&
          s["pixinsight_project"]["stage"].n == 5 && s["last_stage_done"].n == 5 && s["decisions"]["look"].s == "vivid",
          "the saved project is recorded in the state, which keeps the rest" );
   Check( ListSessions( root, "Claude" ).empty(), "no conversation recorded yet" );
   RecordSession( root, "M20", "Claude", "sess-a", "2026-12-24T12:00:00Z" );
   UpdateProjectState( J( "{\"object\":\"M8\",\"stage\":2,\"status\":\"done\"}" ), root );
   RecordSession( root, "M8", "Claude", "sess-b", "2026-12-24T13:00:00Z" );
   RecordSession( root, "M8", "fw", "sess-c", "2026-12-24T14:00:00Z" );
   RecordSession( root, "NGC7000", "Claude", "sess-d" );   // no state: nothing recorded
   {
      std::vector<ObjectSession> l = ListSessions( root, "Claude" );
      Check( l.size() == 2 && l[0].object == "M8" && l[0].sessionId == "sess-b" && l[0].lastStageDone == 2 &&
             l[1].object == "M20" && l[1].lastStageDone == 5, "the conversations of an agent, the most recent first" );
      Check( ListSessions( root, "fw" ).size() == 1, "each agent has its own" );
      std::vector<ObjectSession> all = ListSessions( root, "" );
      Check( all.size() == 3 && all[0].agent == "fw" && all[0].object == "M8" && all[1].agent == "Claude",
             "every agent's conversations, the most recent first" );
      Check( !ForgetSession( root, "M8", "Claude", "sess-old" ) && ListSessions( root, "Claude" ).size() == 2,
             "another session of that agent is not forgotten" );
      Check( ForgetSession( root, "M8", "Claude", "sess-b" ) && ListSessions( root, "Claude" ).size() == 1 &&
             ListSessions( root, "fw" ).size() == 1 && !ForgetSession( root, "M8", "Claude", "sess-b" ),
             "a conversation is forgotten, the other agent's stays" );
      RecordSession( root, "M8", "Claude", "sess-b", "2026-12-24T13:00:00Z" );
   }
   s = mjson::Value();
   Check( mjson::Parse( GetProjectState( J( "{\"object\":\"M20\"}" ), root ).text, s ) &&
          s["sessions"]["Claude"]["id"].s == "sess-a" && s["last_stage_done"].n == 5, "the session is kept in the state" );
   system( ( "rm -rf " + root ).c_str() );
}

static void ProjectDocTests()
{
   char tmpl[] = "/tmp/pdoctestXXXXXX";
   std::string ws = mkdtemp( tmpl ), root = ws + "/agentic";
   auto J = []( const std::string& s ) { mjson::Value v; mjson::Parse( s, v ); return v; };
   system( ( "mkdir -p " + root + "/scratch/previews && printf jpg > " + root + "/scratch/previews/s05_Ha.jpg && "
             "printf x > /tmp/pdoc_outside.jpg" ).c_str() );
   UpdateProjectState( J( "{\"object\":\"M20\",\"stage\":1,\"status\":\"done\",\"capture\":{\"target\":\"M20\","
                          "\"common_name\":\"Trifid Nebula\",\"telescope\":\"CDK24\",\"focal_mm\":3962,\"camera\":\"PL9000\","
                          "\"filters\":[{\"filter\":\"Ha\",\"subs\":26,\"exposure_s\":600},{\"filter\":\"OIII\",\"subs\":27,"
                          "\"exposure_s\":600}],\"nights\":[\"2022-05-02\",\"2022-04-30\"]}}" ), root, "2026-12-24T12:00:00Z" );
   UpdateProjectState( J( "{\"object\":\"M20\",\"stage\":5,\"status\":\"done\",\"note\":\"ESD <ok>\","
                          "\"decisions\":{\"rejection\":\"ESD\",\"masters\":[\"Ha\",\"OIII\"]},\"previews\":[\"" + root +
                          "/scratch/previews/s05_Ha.jpg\",\"/tmp/pdoc_outside.jpg\",\"" + root + "/scratch/previews/s05_Ha.jpg\"]}" ), root, "2026-12-24T12:00:00Z" );
   UpdateProjectState( J( "{\"object\":\"M20\",\"stage\":5,\"status\":\"done\",\"capture\":{\"camera\":\"FLI PL9000\"}}" ), root, "2026-12-24T12:00:00Z" );
   ProjectDoc d = BuildProjectDoc( root, ws, "M20", "A. Author", "2026-12-24 17:00 UTC" );
   Check( d.error.empty() && d.dir == root + "/work/M20/doc", "the documentation folder is built: " + d.error );
   {
      const char* lines[] = { "M20 \xC2\xB7 Trifid Nebula", "", "EQUIPMENT", "  Telescope    CDK24, 3962 mm",
                              "  Camera       FLI PL9000", "", "ACQUISITION  8.8 h \xC2\xB7 53 subs \xC2\xB7 2 nights, 2022-04-30 to 2022-05-02",
                              "  Ha           26 \xC3\x97 600 s    4.3 h", "  OIII         27 \xC3\x97 600 s    4.5 h", "",
                              "PROCESSING", "  Stacking     WBPP (PixInsight), rejection ESD", "  Stages       5 of 12 done",
                              "  Dates        2026-12-24", "",
                              "Processed in PixInsight \xC2\xB7 AI-assisted, not AI-processed",
                              "Documentation: File \xE2\x86\x92 Project Documentation" };
      std::string want;
      for ( size_t i = 0; i < sizeof lines / sizeof *lines; ++i )
         want += (i ? "\xE2\x80\xA8" : "") + std::string( lines[i] );
      Check( d.description == want && d.description.find( '\n' ) == std::string::npos,
             "the description, lines separated by U+2028: " + d.description );
   }
   Check( d.descriptionLine.find( "M20 \xC2\xB7 Trifid Nebula \xC2\xB7 Telescope: CDK24, 3962 mm \xC2\xB7 Camera" ) == 0 &&
          d.descriptionLine.find( '\n' ) == std::string::npos, "the description on one line: " + d.descriptionLine );
   AddWorkTime( root, "M20", 3725.4, 3 );
   AddWorkTime( root, "M20", 60, 1 );
   d = BuildProjectDoc( root, ws, "M20", "A. Author", "2026-12-24 17:00 UTC" );
   Check( d.description.find( "  Time         1 h 3 min of work in 4 turns, 2026-12-24" ) != std::string::npos,
          "the processing time in the description: " + d.descriptionLine );
   Check( WorkDuration( 20 ) == "under a minute" && WorkDuration( 48 * 60 ) == "48 min" && WorkDuration( 7200 ) == "2 h",
          "durations as people say them" );
   {
      std::ifstream sf( root + "/work/M20/state.json" );
      std::stringstream ss;
      ss << sf.rdbuf();
      mjson::Value st, r;
      mjson::Parse( ss.str(), st );
      Check( st["processing"]["active_s"].n == 3785 && st["processing"]["turns"].n == 4, "the work time is kept in the state" );
      std::string json = NebulisReport( st, { "doc/index.html", "doc/img/s05_01_s05_Ha.jpg", "final/M20_web.jpg",
                                              "final/M20.xisf", "final/notes.txt", "session/conversation-abc.html" },
                                        "1.9.6", "2026-12-25T00:00:00Z" );
      Check( mjson::Parse( json, r ) && r["format"].s == "nebulis-processing-report" && r["version"].n == 1 &&
             r["tool"]["name"].s == "PixInsight" && r["target"]["name"].s == "M20" &&
             r["createdAt"].s == "2026-12-25T00:00:00Z" && r["summary"].s.find( "EQUIPMENT\n" ) != std::string::npos,
             "the Nebulis report: format, tool, target, summary on lines: " + json.substr( 0, 300 ) );
      {
         LocalExportText lt;
         lt.title = "Trifid Nebula (M20)";
         lt.imageFile = "M20_HOG_2026-12-25.jpg";
         mjson::Value ab;
         std::string a = AstrobinJSON( st, lt, "1.9.6" ), post = RedditPost( st, lt, "1.9.6" );
         Check( mjson::Parse( a, ab ) && ab["title"].s == "Trifid Nebula (M20)" && ab["subject_type"].s == "DEEP_SKY" &&
                ab["imaging_telescopes"].a.size() == 1 && ab["filters"].a.size() == 2 &&
                ab["acquisition_details"].a.size() == 2 && ab["acquisition_details"].a[0]["number"].n == 26 &&
                ab["software"].a[0]["name"].s == "PixInsight" && ab["first_acquisition_date"].s == "2022-04-30",
                "astrobin.json from the state: " + a.substr( 0, 300 ) );
         Check( post.find( "## Title\n\nTrifid Nebula (M20)" ) != std::string::npos &&
                post.find( "`M20_HOG_2026-12-25.jpg`" ) != std::string::npos &&
                post.find( "Ha: 26 \xC3\x97 600 s" ) != std::string::npos && post.find( "PixInsight 1.9.6" ) != std::string::npos,
                "reddit_post.md from the state: " + post.substr( 0, 400 ) );
         Check( (a + post).find( "Astroagent" ) == std::string::npos && (a + post).find( "astroagent" ) == std::string::npos &&
                (a + post).find( "latitude" ) == std::string::npos, "the local export names neither the panel nor a site" );
         mjson::Value s2;
         mjson::Parse( R"J({"capture":{"telescope":"CDK24 (Telescope.live)","focal_mm":3962},"stages":{
            "5":{"name":"Stack","status":"done","decisions":{"wbpp_output_dir":"/Users/x/Astroagent/output/M20/wbpp",
                 "wbpp_settings":{"weights":"PSFSignal"},"rejection":"ESD","masters":["/Users/x/a.xisf"]}},
            "8":{"name":"Linear","status":"done","note":"saved to /Users/x/Astroagent/agentic/work/M20/linear","decisions":{"nxt_denoise":0.29999999999999999}}}})J", s2 );
         std::string p2 = RedditPost( s2, lt, "1.9.6" );
         Check( p2.find( "/Users/" ) == std::string::npos && p2.find( "{" ) == std::string::npos &&
                p2.find( "- Stack: Rejection ESD" ) != std::string::npos && p2.find( "- Linear: Nxt denoise 0.30" ) != std::string::npos &&
                p2.find( "CDK24 (Telescope.live), 3962 mm" ) != std::string::npos,
                "the post's processing: no folders, no raw JSON, numbers rounded: " + p2 );
      }
      const mjson::Value& stages = r["stages"];
      Check( stages.a.size() == 2 && stages.a[0]["name"].s.compare( 0, 3, "1. " ) == 0 &&
             stages.a[1]["name"].s == "5. Stack (WBPP)" && stages.a[1]["decision"].s == "accepted" &&
             stages.a[1]["decisionNote"].s == "ESD <ok>" && stages.a[1]["preview"].s == "../doc/img/s05_01_s05_Ha.jpg" &&
             stages.a[1]["measurements"].a.size() == 2 && stages.a[1]["measurements"].a[0]["label"].s == "Rejection" &&
             stages.a[1]["measurements"].a[0]["value"].s == "ESD" && stages.a[0]["preview"].IsNull(),
             "the Nebulis report's stages: " + mjson::Dump( stages ).substr( 0, 400 ) );
      Check( r["finals"].a.size() == 2 && r["finals"].a[0]["path"].s == "../final/M20_web.jpg" &&
             r["finals"].a[0]["title"].s == "M20 final (JPEG for the web)" && r["finals"].a[1]["title"].s == "M20 final (XISF, 32-bit)" &&
             r["log"].s == "../session/conversation-abc.html", "the Nebulis report's finals and log" );
   }
   std::ifstream f( d.dir + "/index.html" );
   std::stringstream html;
   html << f.rdbuf();
   std::string h = html.str();
   Check( Has( h, "Trifid Nebula" ) && Has( h, "A. Author" ) && Has( h, "8.8 h" ) && Has( h, ">8.83<" ) &&
          Has( h, "ESD &lt;ok&gt;" ) && Has( h, "Ha, OIII" ) && Has( h, "img/s05_01_s05_Ha.jpg" ) && !Has( h, "outside" ),
          "the page has the capture, the stages, escaped text and the previews from the workspace only" );
   struct stat st;
   Check( stat( ( d.dir + "/img/s05_01_s05_Ha.jpg" ).c_str(), &st ) == 0 && stat( ( d.dir + "/img/s05_02_pdoc_outside.jpg" ).c_str(), &st ) != 0,
          "the workspace preview is copied, the outside one is not, a repeated one once" );
   Check( UpdateProjectState( J( "{\"object\":\"M20\",\"stage\":5,\"status\":\"done\",\"capture\":[1]}" ), root ).isError,
          "capture must be an object" );
   system( ( "rm -rf " + ws + " /tmp/pdoc_outside.jpg" ).c_str() );
}

static void WbppTests()
{
   using namespace astroagent;
   char tmpl[] = "/tmp/wbpptestXXXXXX";
   std::string root = mkdtemp( tmpl );
   WbppPaths p;
   p.wbppScript = root + "/WBPP.js";
   p.stateRoot = root + "/ws/agentic";
   p.outputRoot = root + "/ws/output";
   p.runsDir = p.stateRoot + "/scratch/wbpp";
   system( ( "mkdir -p " + root + "/ws/output " + root + "/lights && touch " + p.wbppScript ).c_str() );
   auto J = []( const std::string& t ) { mjson::Value v; mjson::Parse( t, v ); return v; };
   std::string dirs = "\"input_dirs\":[\"" + root + "/lights\"]";

   std::string err;
   std::string r = WbppArgs( J( "{" + dirs + ",\"rejection\":\"ESD\",\"weights\":\"PSFSignal\",\"local_normalization\":true,"
                                "\"autocrop\":false,\"keywords\":[{\"name\":\"NIGHT\"}],\"extra_params\":{\"x.y\":2}}" ),
                             "/W.js", "/out", "", err );
   Check( Has( r, "/W.js,automationMode=true,dir=" ) && Has( r, ",outputDirectory=/out" ) && Has( r, ",rejection_4=8" ) &&
          Has( r, ",subframesWeightsMethod=0" ) && Has( r, ",localNormalizationInteractiveMode=false" ) &&
          Has( r, ",autocrop=false" ) && Has( r, ",keywords=NIGHT pre,groupingKeywordsEnabled=true" ) && Has( r, ",x.y=2" ) &&
          Has( r, ",autoIntegrationMode=false" ),
          "WbppArgs builds the arguments: " + r );
   WbppArgs( J( "{\"input_dirs\":[\"/a,b\"]}" ), "/W.js", "/out", "", err );
   Check( Has( err, "comma" ), "WbppArgs refuses a comma" );

   Check( Has( PrepareWbpp( J( "{" + dirs + ",\"output_dir\":\"../../etc\"}" ), p ).error, "must be inside" ),
          "run_wbpp refuses an output folder outside the workspace" );
   Check( Has( PrepareWbpp( J( "{\"input_dirs\":[\"" + root + "/nope\"],\"output_dir\":\"M20/wbpp\"}" ), p ).error, "folder not found" ),
          "run_wbpp refuses a missing input folder" );

   WbppPrepared w = PrepareWbpp( J( "{" + dirs + ",\"output_dir\":\"M20/wbpp\",\"drizzle_scale\":2,\"keywords\":[{\"name\":\"NIGHT\"}]}" ), p );
   std::string cmd = WbppConsoleCommand( w, p.wbppScript );
   Check( w.error.empty() && w.outputDir == root + "/ws/output/M20/wbpp" &&
          Has( cmd, "run -a=\"automationMode=true\" -a=\"dir=" + root + "/lights\"" ) &&
          Has( cmd, "-a=\"keywords=NIGHT pre\"" ) && Has( cmd, "-a=\"usePipelineBuilderScript=true\"" ) &&
          Has( cmd, " \"" + p.wbppScript + "\"" ),
          "run_wbpp's console command: " + cmd );

   ToolResult none = WbppStatus( J( "{}" ), p );
   Check( none.isError && Has( none.text, "No master" ), "wbpp_status: no master yet is an error" );
   system( ( "mkdir -p " + w.outputDir + "/master " + w.outputDir + "/registered/Ha && touch " + w.outputDir +
             "/master/masterLight_Ha.xisf " + w.outputDir + "/registered/Ha/a.xisf" ).c_str() );
   ToolResult done = WbppStatus( J( "{}" ), p );
   Check( !done.isError && Has( done.text, "masterLight_Ha.xisf" ) && Has( done.text, "\"Ha\":1" ),
          "wbpp_status reports the masters and registered frames: " + done.text.substr( 0, 100 ) );
   std::string again = PrepareWbpp( J( "{" + dirs + ",\"output_dir\":\"M20/wbpp\"}" ), p ).error;
   Check( Has( again, "Refused" ) && Has( again, "1 master(s)" ) && Has( again, "M20/wbpp-" ),
          "run_wbpp refuses a folder that holds an earlier run: " + again.substr( 0, 120 ) );
   system( ( "rm -rf " + w.outputDir + "/master" ).c_str() );
   Check( Has( PrepareWbpp( J( "{" + dirs + ",\"output_dir\":\"M20/wbpp\"}" ), p ).error, "registered frames" ),
          "run_wbpp refuses a folder with an earlier run's frames but no master (a cancelled run)" );
   Check( PrepareWbpp( J( "{" + dirs + ",\"output_dir\":\"M20/wbpp-2\"}" ), p ).error.empty(),
          "run_wbpp accepts a new output folder" );
   system( ( "rm -rf " + root ).c_str() );
}

// The processing notes (processing_notes, nebulis_publish, nebulis_set_notes), built from real states of earlier
// processings (test/fixtures/states, paths anonymised), and the arguments' filter that completes them before approval.
static mjson::Value Fixture( const std::string& name )
{
   std::ifstream f( "test/fixtures/states/" + name + ".json" );
   std::stringstream ss;
   ss << f.rdbuf();
   mjson::Value v;
   mjson::Parse( ss.str(), v );
   return v;
}

static std::string JoinLines( const std::vector<std::string>& lines )
{
   std::string t;
   for ( const std::string& l : lines )
      t += l + "\n";
   return t;
}

// The rules every built note keeps: 6 to 14 lines (min may be lower for a partial state), each one step of at most
// 160 characters, no list marker, no Markdown, no path, file, coordinate or forbidden word.
static void CheckNoteRules( const std::vector<std::string>& lines, const std::string& what, size_t minLines = 6 )
{
   bool ok = lines.size() >= minLines && lines.size() <= 14;
   for ( const std::string& l : lines )
   {
      size_t chars = 0;
      for ( unsigned char ch : l )
         chars += (ch & 0xC0) != 0x80;
      ok = ok && !l.empty() && chars <= 160 && l.find( '\n' ) == std::string::npos && l[0] != '-' && l[0] != '*' &&
           l[0] != '#' && l.find( "**" ) == std::string::npos && l.find( '`' ) == std::string::npos &&
           l.find( '/' ) == std::string::npos && l.find( '_' ) == std::string::npos && NotesProblems( l ).empty() &&
           l.find( ": " ) != std::string::npos;
   }
   std::string all = JoinLines( lines );
   ok = ok && !Has( all, "stroagent" ) && !Has( all, " agent" ) && !Has( all, "Agent" ) && !Has( all, " AI" ) && !Has( all, "panel " ) &&
        !Has( all, "xisf" ) && !Has( all, "someone" ) && !Has( all, "gate" ) && !Has( all, "G13" ) && !Has( all, "candidate" ) &&
        !Has( all, "checkpoint" ) && !Has( all, "cp0" ) && !Has( all, "Users" );
   Check( ok, what + ": " + std::to_string( lines.size() ) + " lines within the rules\n" + all );
}

static void ProcessingNotesTests()
{
   // A broadband OSC mosaic (2x2), own rig with darks, flats and bias.
   {
      std::vector<std::string> l = ProcessingNoteLines( Fixture( "M45_osc_mosaic" ), "M45_final_v2" );
      CheckNoteRules( l, "M45 mosaic" );
      std::string t = JoinLines( l );
      Check( l.size() > 2 && l[0].rfind( "Calibration and stacking: WBPP (darks, flats, bias;", 0 ) == 0 &&
             Has( t, "ESD rejection, PSF Signal Weight, local normalization" ) && Has( t, "panels stacked separately" ) &&
             Has( t, "Mosaic: 4 panels (2x2) reprojected onto one astrometric canvas" ) && Has( t, "feathered blend" ) &&
             Has( t, "Color calibration: SPCC (G2V white reference)" ) && Has( t, "NoiseXTerminator (denoise 0.75, detail 0.15)" ) &&
             Has( t, "MultiscaleAdaptiveStretch colour with a robust median stretch luminance (target 0.15)" ) &&
             Has( t, "Stars added back: screen blend" ) && Has( t, "Export: sRGB ICC profile" ) && !Has( t, "Palette" ) &&
             !Has( t, "GMM" ) && !Has( t, "flat darks" ),
             "M45: stacking, the mosaic join, the stretch, no rejected candidate" );
      Check( t.find( "Mosaic" ) < t.find( "Gradient" ) && t.find( "Stretch" ) < t.find( "Finishing" ) &&
             t.find( "Finishing" ) < t.find( "Stars added back" ), "M45: the lines in processing order" );
   }
   // Precalibrated Telescope.live data, mono RGB (the state as the panel wrote it, 1.0.x).
   {
      std::vector<std::string> l = ProcessingNoteLines( Fixture( "IC4605_rgb_precalibrated" ), "IC4605_final" );
      CheckNoteRules( l, "IC4605 precalibrated" );
      std::string t = JoinLines( l );
      Check( l[0] == "Stacking: WBPP (lights precalibrated by Telescope.live; ESD rejection, PSF Signal Weight, local normalization)" &&
             Has( t, "Masters: crop, BlurXTerminator correct only, plate solve (ImageSolver, Gaia DR4)" ) &&
             Has( t, "MultiscaleGradientCorrection (MARS, after SPFC, scale 2048)" ) &&
             Has( t, "Deconvolution: BlurXTerminator (stellar 0.5, non-stellar 0.5)" ) && Has( t, "SCNR 0.8" ) &&
             Has( t, "vivid look (strength 0.4)" ) && !Has( t, "darks" ) && !Has( t, "Galaxy) " ),
             "IC4605: the stacking line says the lights were precalibrated, no calibration frames" );
   }
   // Narrowband: SHO published, and the HOO of the same session.
   {
      mjson::Value st = Fixture( "LDN1630_sho" );
      std::vector<std::string> sho = ProcessingNoteLines( st, "LDN1630_final" ), hoo = ProcessingNoteLines( st, "LDN1630_HOO" );
      CheckNoteRules( sho, "LDN1630 SHO" );
      CheckNoteRules( hoo, "LDN1630 HOO" );
      Check( Has( JoinLines( sho ), "Palette: dynamic SHO (Foraxx-style)" ) && Has( JoinLines( hoo ), "Palette: HOO (R = Ha, G = OIII, B = OIII)" ) &&
             !Has( JoinLines( sho ), "HOO" ) && Has( JoinLines( sho ), "GradientCorrection on OIII" ) &&
             !Has( JoinLines( sho ), "LocalHistogramEqualization" ),
             "LDN1630: the published view's palette; the gradient only where applied; the rejected LHE left out" );
      mjson::Value two;
      mjson::Parse( R"J({"object":"M42","capture":{"filters":[{"filter":"Ha","subs":10,"exposure_s":300}]},"stages":{
         "5":{"status":"done","decisions":{"wbpp_settings":{"rejection":"ESD"}}},
         "10":{"status":"done","decisions":{"palettes":{"SHO":{"R":"SII_st","G":"Ha_st","B":"OIII_st"},
                                                       "HOO":{"R":"Ha_st","G":"0.6*OIII_st + 0.4*Ha_st","B":"OIII_st"}},
                                            "palette":{"name":"HOO","R":"Ha_st","G":"OIII_st","B":"OIII_st"}}}}})J", two );
      Check( Has( JoinLines( ProcessingNoteLines( two, "M42_SHO" ) ), "Palette: SHO (R = SII, G = Ha, B = OIII)" ) &&
             Has( JoinLines( ProcessingNoteLines( two, "M42_HOO" ) ), "Palette: HOO (R = Ha, G = 0.6*OIII + 0.4*Ha, B = OIII)" ) &&
             Has( JoinLines( ProcessingNoteLines( two, "M42_final" ) ), "Palette: HOO (R = Ha, G = OIII, B = OIII)" ),
             "two palettes in one session: each view gets its own" );
      CheckNoteRules( ProcessingNoteLines( Fixture( "NGC6188_sho" ), "SHO" ), "NGC6188 SHO" );
      Check( Has( JoinLines( ProcessingNoteLines( Fixture( "NGC6188_sho" ), "SHO" ) ), "Palette: SHO (R = SII, G = Ha, B = OIII)" ),
             "NGC6188: the palette's channels without their view names" );
      std::string hog = JoinLines( ProcessingNoteLines( Fixture( "M20_hog" ), "M20_HOG" ) );
      CheckNoteRules( ProcessingNoteLines( Fixture( "M20_hog" ), "M20_HOG" ), "M20 HOG" );
      Check( Has( hog, "Palette: HOG (R = Ha, G = 0.7*OIII + 0.3*G, B = G)" ) && !Has( hog, "HGO" ) && !Has( hog, "Masters: crop" ),
             "M20: a custom palette, the rejected HGO and the crop that was none left out" );
   }
   // LRGB with a separate luminance, and HaLRGB.
   {
      std::vector<std::string> l = ProcessingNoteLines( Fixture( "NGC5078_lrgb" ), "NGC5078_LRGB" );
      CheckNoteRules( l, "NGC5078 LRGB" );
      std::string t = JoinLines( l );
      Check( Has( t, "LRGB: separate luminance combined with the colour (PixelMath)" ) &&
             Has( t, "SPCC (Average Spiral Galaxy white reference)" ) && Has( t, "denoise 0.5 to 0.7" ) &&
             !Has( t, "MultiscaleGradientCorrection" ), "NGC5078: the luminance's combination; MGC, which failed, left out" );
      std::vector<std::string> h = ProcessingNoteLines( Fixture( "NGC2264_halrgb" ), "NGC2264_final" );
      CheckNoteRules( h, "NGC2264 HaLRGB" );
      Check( Has( JoinLines( h ), "HaLRGB: H-alpha blended into red and luminance" ) &&
             Has( JoinLines( h ), "GradientCorrection on RGB and L; MultiscaleGradientCorrection (MARS, after SPFC, scale 1024) on Ha" ) &&
             Has( JoinLines( h ), "Export: final crop, sRGB ICC profile" ),
             "NGC2264: H-alpha, per-channel gradients, the final crop" );
   }
   // A state missing stages: one stopped after the masters, one with only the merged decisions (an older shape).
   {
      mjson::Value st = Fixture( "IC4605_rgb_precalibrated" );
      mjson::Value merged;   // the state's own decisions hold only what the recorded stages decided
      merged.type = mjson::Value::Object;
      for ( auto& kv : st.o )
         if ( kv.first == "stages" )
         {
            kv.second.o.erase( std::remove_if( kv.second.o.begin(), kv.second.o.end(), []( const mjson::Member& m ) {
               return std::atoi( m.first.c_str() ) > 6; } ), kv.second.o.end() );
            for ( const auto& stage : kv.second.o )
               for ( const auto& d : stage.second["decisions"].o )
                  merged.o.push_back( d );
         }
      for ( auto& kv : st.o )
         if ( kv.first == "decisions" )
            kv.second = merged;
      std::vector<std::string> l = ProcessingNoteLines( st, "" );
      CheckNoteRules( l, "IC4605 stopped at stage 6", 2 );
      Check( l.size() == 2 && !Has( JoinLines( l ), "Deconvolution" ), "a partial state: only the stages it records" );
      mjson::Value old;
      mjson::Parse( R"J({"object":"M31","decisions":{"calibration":"darks and flats","wbpp_settings":{"rejection":"ESD"},
         "bxt":{"sharpen_stellar":0.4,"sharpen_nonstellar":0.6},"nxt":"denoise 0.8, detail 0.2","stretch":"GHS (target 0.2)",
         "masters":["/Users/x/a.xisf"]}})J", old );
      std::vector<std::string> o = ProcessingNoteLines( old, "" );
      CheckNoteRules( o, "decisions without stages", 4 );
      Check( Has( JoinLines( o ), "Calibration and stacking: WBPP (darks, flats; ESD rejection)" ) &&
             Has( JoinLines( o ), "BlurXTerminator (stellar 0.4, non-stellar 0.6)" ) && Has( JoinLines( o ), "GeneralizedHyperbolicStretch (target 0.2)" ),
             "an older state with merged decisions only" );
      mjson::Value empty;
      mjson::Parse( "{\"object\":\"X\"}", empty );
      Check( ProcessingNoteLines( empty, "" ).empty() && ProcessingNotes( empty ).empty(), "no stage, no decision: no notes" );
   }
   // What a public note must never hold.
   {
      const char* bad[] = { "Stacking: /Users/x/Astroagent/output/M20", "Masters: C:\\data\\M20", "Saved in ~/Pictures/M20",
                            "Host 192.168.1.20", "Centre RA 16 39 59, Dec -48 29", "Site: lat 45.2", "Processed with Astroagent",
                            "AI-assisted", "The agent chose it", "Approved in the panel", "From M20_s06.xisf",
                            "Site 45.1234 N", "Centre 05h 35m 17s" };
      bool all = true;
      for ( const char* b : bad )
         all = all && !NotesProblems( b ).empty();
      Check( all, "NotesProblems: paths, files, IP, coordinates and forbidden words found" );
      Check( NotesProblems( "Mosaic: 4 panels (2x2), feathered blend\nFinishing: SCNR 0.7, curves (0.25 to 0.22)\nStretch: 1/2 strength\n"
                            "Stacking: 12h 30m of long 300 s subs" ).empty(),
             "NotesProblems: ordinary steps pass" );
      Check( !NotesProblems( "Processed by Someone", { "someone" } ).empty() && NotesProblems( "Processed", { "someone" } ).empty(),
             "NotesProblems: the account name" );
   }
   // Before approval: given notes are checked and normalised, or built from the state; another language waits for the
   // agent's translation.
   {
      char tmpl[] = "/tmp/notestestXXXXXX";
      std::string root = mkdtemp( tmpl );
      system( ( "mkdir -p " + root + "/work/IC4605 && cp test/fixtures/states/IC4605_rgb_precalibrated.json " + root +
                "/work/IC4605/state.json" ).c_str() );
      auto J = []( const std::string& s ) { mjson::Value v; mjson::Parse( s, v ); return v; };
      mjson::Value a = J( "{\"view_id\":\"IC4605_final\",\"object\":\"IC4605\",\"title\":\"IC 4605\"}" );
      Check( PrepareNebulisNotes( "nebulis_publish", a, root ).empty() && Has( a["notes"].s, "Stacking: WBPP (lights precalibrated" ) &&
             Has( a["notes"].s, "\nExport: sRGB ICC profile" ) && a["title"].s == "IC 4605",
             "nebulis_publish: the notes built from the state, before approval" );
      a = J( "{\"view_id\":\"V\",\"object\":\"IC4605\",\"history\":\"- Stack: WBPP\\n\\n* **Stretch**: GHS\\n\"}" );
      Check( PrepareNebulisNotes( "nebulis_publish", a, root ).empty() && a["notes"].s == "Stack: WBPP\nStretch: GHS",
             "nebulis_publish: the agent's history, as notes, without list markers or blank lines: " + a["notes"].s );
      a = J( "{\"view_id\":\"V\",\"object\":\"IC4605\",\"history\":\"Stack: WBPP in /Users/x/data\"}" );
      std::string why = PrepareNebulisNotes( "nebulis_publish", a, root );
      Check( Has( why, "a file path" ) && a["notes"].IsNull(), "nebulis_publish: notes with a path are refused: " + why );
      a = J( "{\"object\":\"IC4605\",\"image_id\":\"proc_1\",\"notes\":\"Processed by someone\"}" );
      Check( Has( PrepareNebulisNotes( "nebulis_set_notes", a, root, { "someone" } ), "a user name" ), "nebulis_set_notes: the account name refused" );
      a = J( "{\"object\":\"IC4605\",\"image_id\":\"proc_1\"}" );
      Check( PrepareNebulisNotes( "nebulis_set_notes", a, root ).empty() && Has( a["notes"].s, "Deconvolution: BlurXTerminator" ),
             "nebulis_set_notes: the notes built from the state" );
      a = J( "{\"object\":\"NONE\",\"view_id\":\"V\",\"title\":\"T\"}" );
      Check( PrepareNebulisNotes( "nebulis_publish", a, root ).empty() && a["notes"].IsNull(), "no state: no notes, the call goes on" );
      a = J( "{\"object\":\"IC4605\",\"code\":\"x\"}" );
      Check( PrepareNebulisNotes( "run_pjsr", a, root ).empty() && mjson::Dump( a ) == "{\"object\":\"IC4605\",\"code\":\"x\"}",
             "other tools are left alone" );
      system( ( "cd " + root + "/work/IC4605 && sed -i.bak 's/\"publish_language\": \"en\"/\"publish_language\": \"fr\"/' state.json" ).c_str() );
      a = J( "{\"view_id\":\"V\",\"object\":\"IC4605\",\"title\":\"T\"}" );
      why = PrepareNebulisNotes( "nebulis_publish", a, root );
      Check( Has( why, "publish_language is fr" ) && Has( why, "processing_notes" ) && a["notes"].IsNull(),
             "publish_language fr: the agent translates processing_notes' lines first: " + why );
      a = J( "{\"view_id\":\"V\",\"object\":\"IC4605\",\"title\":\"T\",\"history\":\"Empilement : WBPP (rejet ESD)\"}" );
      Check( PrepareNebulisNotes( "nebulis_publish", a, root ).empty() && a["notes"].s == "Empilement : WBPP (rejet ESD)",
             "publish_language fr: the translated history goes" );
      bool isError = true;
      std::string text = ProcessingNotesText( J( "{\"object\":\"IC4605\",\"view_id\":\"IC4605_final\"}" ), root, isError );
      Check( !isError && Has( text, "12 lines" ) && Has( text, "publish_language: fr" ) && Has( text, "Translate the lines" ),
             "processing_notes: the lines, the language and what to do: " + text.substr( 0, 200 ) );
      ProcessingNotesText( J( "{\"object\":\"NONE\"}" ), root, isError );
      Check( isError, "processing_notes: no state" );
      system( ( "rm -rf " + root ).c_str() );
   }
   // The server completes the arguments before approval and before the tool runs, or refuses the call.
   {
      McpServer m;
      m.SetToolsJSON( "[{\"name\":\"echo\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}]" );
      m.SetJobDirectory( "/tmp" );
      m.SetArgsFilter( []( const std::string& name, mjson::Value& a ) -> std::string {
         if ( a["refuse"].IsBool() )
            return "refused: " + name;
         mjson::Value v;
         v.type = mjson::Value::String;
         v.s = "built";
         a.o.push_back( { "notes", v } );
         return std::string();
      } );
      std::atomic<int> shown { 0 };
      std::string approved;
      m.SetApprovalPolicy( []( const std::string&, const mjson::Value& ) { return true; } );
      m.SetExecutor( []( const std::string&, const mjson::Value& a, const JobContext* ) -> ToolResult { return { mjson::Dump( a ), false }; } );
      if ( m.Start( 0 ) )
      {
         std::atomic<bool> done { false };
         std::thread gui( [&]() {
            while ( !done )
            {
               for ( const ApprovalRequest& r : m.TakeApprovalRequests() )
               {
                  approved = r.code;
                  ++shown;
                  m.Decide( r.id, true );
               }
               m.ProcessPending();
               std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
            }
         } );
         httplib::Client c( "127.0.0.1", m.Port() );
         c.set_read_timeout( 30 );
         bool err = true;
         std::string r1 = Call( c, m.Token(), "echo", "{\"object\":\"X\"}", err );
         Check( !err && Has( r1, "\"notes\":\"built\"" ) && Has( approved, "\"notes\":\"built\"" ) && shown == 1,
                "the filter's notes are in the approval and in the call: " + r1 );
         std::string r2 = Call( c, m.Token(), "echo", "{\"refuse\":true}", err );
         Check( err && Has( r2, "refused: echo" ) && shown == 1, "a call the filter refuses waits for no approval: " + r2 );
         done = true;
         gui.join();
         m.Stop();
      }
      else
         Check( false, "the filter's server started" );
   }

   // SH2-112: a colour camera through two dual-band filters the files call H and SII. The state of 2026-12-31 says
   // what they pass only in a stage-1 decision ("H = dual-band Ha/OIII, SII = dual-band SII/OIII"): the notes, the
   // AstroBin fields and the Reddit post say it from there, not "Filters: H, SII".
   {
      mjson::Value st = Fixture( "SH2-112_dualband_hoo_sho" );
      std::vector<std::string> l = ProcessingNoteLines( st, "SH2112_SHO" );
      CheckNoteRules( l, "SH2-112 SHO" );
      Check( !l.empty() && l[0] == "Filters: H = dual-band Ha + OIII, SII = dual-band SII + OIII",
             "SH2-112: the notes open with what each filter passes: " + (l.empty() ? std::string() : l[0]) );
      LocalExportText lt;
      lt.title = "Sh2-112 in Cygnus";
      mjson::Value ab;
      std::string a = AstrobinJSON( st, lt, "1.9.6" ), post = RedditPost( st, lt, "1.9.6" );
      Check( mjson::Parse( a, ab ) && ab["filters"].a.size() == 2 && ab["filters"].a[0]["name"].s == "H (dual-band Ha + OIII)" &&
             ab["acquisition_details"].a[1]["filter"].s == "SII (dual-band SII + OIII)" && ab["acquisition_details"].a[0]["number"].n == 234,
             "SH2-112: astrobin.json ties the subs to what each filter passes: " + a.substr( 0, 400 ) );
      Check( Has( post, "H (dual-band Ha + OIII): 234 \xC3\x97 180 s" ) && Has( post, "SII (dual-band SII + OIII): 68 \xC3\x97 180 s" ),
             "SH2-112: the Reddit post too: " + post.substr( 0, 600 ) );

      // With the filters as sold, recorded in the capture: their names, and the lines they pass.
      {
         std::ifstream f( "test/fixtures/states/SH2-112_dualband_hoo_sho.json" );
         std::stringstream ss;
         ss << f.rdbuf();
         std::string text = ss.str();
         auto put = [&text]( const std::string& from, const std::string& to ) {
            size_t at = text.find( from );
            if ( at != std::string::npos )
               text.replace( at, from.size(), to );
         };
         put( "\"filter\": \"H\",", "\"filter\": \"H\", \"product\": \"Askar ColourMagic D1, 6 nm\", \"passes\": [\"Ha\", \"OIII\"]," );
         put( "\"filter\": \"SII\",", "\"filter\": \"SII\", \"product\": \"Askar ColourMagic D2 (SII + OIII), 6 nm\", \"passes\": \"SII + OIII\"," );
         st = mjson::Value();
         mjson::Parse( text, st );
      }
      l = ProcessingNoteLines( st, "SH2112_SHO" );
      CheckNoteRules( l, "SH2-112 SHO with products" );
      Check( !l.empty() && l[0] == "Filters: H = Askar ColourMagic D1, 6 nm (Ha + OIII), SII = Askar ColourMagic D2 (SII + OIII), 6 nm",
             "SH2-112: the products named, the lines not repeated when the name has them: " + (l.empty() ? std::string() : l[0]) );
      a = AstrobinJSON( st, lt, "1.9.6" );
      post = RedditPost( st, lt, "1.9.6" );
      mjson::Value ab2;
      Check( mjson::Parse( a, ab2 ) && ab2["filters"].a[0]["name"].s == "Askar ColourMagic D1, 6 nm (Ha + OIII)" &&
             ab2["acquisition_details"].a[1]["filter"].s == "Askar ColourMagic D2 (SII + OIII), 6 nm" &&
             Has( post, "Askar ColourMagic D1, 6 nm (Ha + OIII): 234" ) && !Has( post, "    - H: " ) && !Has( post, "    - SII: " ),
             "SH2-112: astrobin.json and the post name the Askar filters: " + post );

      // A filter whose name says what it passes needs no line.
      mjson::Value plain;
      mjson::Parse( R"J({"capture":{"filters":[{"filter":"Ha","subs":10,"exposure_s":300},{"filter":"OIII","subs":10,"exposure_s":300,"passes":"OIII"}]},
                        "stages":{"5":{"name":"Stack","status":"done","decisions":{"wbpp_settings":{"rejection":"ESD"}}}}})J", plain );
      l = ProcessingNoteLines( plain, "HOO" );
      Check( l.empty() || l[0].rfind( "Filters:", 0 ) != 0, "mono line filters: no Filters line" );
   }
}

int main()
{
   McpServer mcp;
   mcp.SetToolsJSON( "[{\"name\":\"slow\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
                     "{\"name\":\"quick\",\"inputSchema\":{\"type\":\"object\",\"properties\":{}}}]" );
   mcp.SetJobDirectory( "/tmp" );
   // slow: 15 steps of 100 ms, writing progress and stopping at a cancel, like mcpProgress() in a script.
   mcp.SetApprovalPolicy( []( const std::string& name, const mjson::Value& ) { return g_ask && (name == "quick" || name == "slow"); } );
   mcp.SetExecutor( []( const std::string& name, const mjson::Value&, const JobContext* job ) -> ToolResult
   {
      if ( name == "quick" )
         return { "quick done", false };
      for ( int i = 1; i <= 15; ++i )
      {
         if ( job != nullptr )
         {
            std::ofstream( job->progressPath ) << "step " << i << " of 15";
            if ( Exists( job->cancelPath ) )
               return { "Error: MCP_CANCELLED: cancel_job was called", true };
         }
         std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );
      }
      return { "slow done", false };
   } );
   if ( !mcp.Start( 0 ) )
   {
      printf( "FAIL could not start the server\n" );
      return 1;
   }

   std::thread agent( [&]()
   {
      httplib::Client c( "127.0.0.1", mcp.Port() );
      c.set_read_timeout( 90 );
      const std::string& token = mcp.Token();
      bool err;

      // tools/list carries the host's tools and the two job tools, as valid JSON.
      {
         httplib::Headers h = { { "Authorization", "Bearer " + token } };
         auto res = c.Post( "/mcp", h, "{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"tools/list\"}", "application/json" );
         mjson::Value v;
         bool parsed = res && mjson::Parse( res->body, v );
         std::string names;
         if ( parsed )
            for ( const mjson::Value& t : v["result"]["tools"].a )
               names += t["name"].s + " ";
         Check( parsed && names == "slow quick job_status cancel_job ", "tools/list: " + names );
      }

      std::string t = Call( c, token, "slow", "{\"async\":true}", err );
      Check( !err && Has( t, "Started job 1" ), "async call starts job 1" );

      t = Call( c, token, "quick", "{}", err );
      Check( err && Has( t, "busy with job 1" ), "another call is refused while the job runs" );

      std::this_thread::sleep_for( std::chrono::milliseconds( 450 ) );
      t = Call( c, token, "job_status", "{}", err );
      Check( !err && Has( t, "\"state\":\"running\"" ) && Has( t, "step " ), "job_status while running: " + t );

      t = Call( c, token, "job_status", "{\"job_id\":\"1\",\"wait_seconds\":10}", err );
      Check( !err && Has( t, "\"state\":\"done\"" ) && Has( t, "slow done" ), "job_status waits for the end and returns the result" );

      t = Call( c, token, "quick", "{}", err );
      Check( !err && t == "quick done", "calls run again once the job has ended" );
      Check( mcp.TakeUncollectedResults().empty(), "a result job_status returned is not sent again by the panel" );

      t = Call( c, token, "slow", "{\"async\":true}", err );
      {
         // Wait for the job to end (15 steps of 100 ms), at most 10 s.
         std::vector<EndedJob> u;
         for ( int i = 0; i < 200 && u.empty(); ++i )
         {
            std::this_thread::sleep_for( std::chrono::milliseconds( 50 ) );
            u = mcp.TakeUncollectedResults();
         }
         Check( u.size() == 1 && u[0].state == "done" && Has( u[0].result.text, "slow done" ),
                "a job nobody polled: its result is handed to the panel" );
         Check( mcp.TakeUncollectedResults().empty(), "and only once" );
      }

      t = Call( c, token, "slow", "{\"async\":true}", err );
      Check( !err && Has( t, "Started job 3" ), "async call starts job 3" );
      std::this_thread::sleep_for( std::chrono::milliseconds( 300 ) );
      t = Call( c, token, "cancel_job", "{}", err );
      Check( !err && Has( t, "Cancel sent to job 3" ), "cancel_job on the running job" );
      t = Call( c, token, "job_status", "{\"wait_seconds\":10}", err );
      Check( Has( t, "\"state\":\"cancelled\"" ), "the cancelled job ends as cancelled: " + t.substr( 0, 120 ) );

      g_guiPaused = true;   // the GUI thread does not pick the next job up
      t = Call( c, token, "slow", "{\"async\":true}", err );
      Check( !err && Has( t, "Started job 4" ), "async call starts job 4 (queued)" );
      t = Call( c, token, "cancel_job", "{\"job_id\":\"4\"}", err );
      Check( !err && Has( t, "had not started" ), "cancel_job on a queued job" );
      g_guiPaused = false;
      std::this_thread::sleep_for( std::chrono::milliseconds( 300 ) );
      t = Call( c, token, "job_status", "{\"job_id\":\"4\"}", err );
      Check( Has( t, "\"state\":\"cancelled\"" ) && Has( t, "did not run" ), "the queued job never ran" );

      t = Call( c, token, "job_status", "{\"job_id\":\"99\"}", err );
      Check( err, "job_status on an unknown job is an error" );
      t = Call( c, token, "cancel_job", "{}", err );
      Check( err && Has( t, "No job is running" ), "cancel_job with no job running" );

      // The panel page's stop button: POST /panel/cancel with the panel token.
      {
         auto pre = c.Options( "/panel/cancel" );
         Check( pre && pre->status == 204 && pre->get_header_value( "Access-Control-Allow-Private-Network" ) == "true",
                "panel cancel preflight allows the page" );
         auto bad = c.Post( "/panel/cancel", "wrong", "text/plain" );
         Check( bad && bad->status == 401, "panel cancel refuses a wrong token" );
         t = Call( c, token, "slow", "{\"async\":true}", err );
         Check( !err && Has( t, "Started job 5" ), "async call starts job 5" );
         std::this_thread::sleep_for( std::chrono::milliseconds( 300 ) );
         auto jb = c.Get( "/panel/job?t=" + mcp.PanelToken() );
         Check( jb && jb->status == 200 && Has( jb->body, "\"id\":5" ) && Has( jb->body, "step " ),
                "panel job line reports the running job and its progress: " + (jb ? jb->body : std::string()) );
         auto jbad = c.Get( "/panel/job?t=wrong" );
         Check( jbad && jbad->status == 401, "panel job line refuses a wrong token" );
         auto ok = c.Post( "/panel/cancel", mcp.PanelToken(), "text/plain" );
         Check( ok && ok->status == 200 && Has( ok->body, "\"cancelled\":true" ), "panel cancel stops the running job" );
         t = Call( c, token, "job_status", "{\"wait_seconds\":10}", err );
         Check( Has( t, "\"state\":\"cancelled\"" ), "job 5 ends as cancelled: " + t.substr( 0, 120 ) );
      }

      // Approval.
      {
         g_ask = true;
         g_answer = 1;
         t = Call( c, token, "quick", "{\"code\":\"1+1\"}", err );
         Check( !err && t == "quick done" && g_shown == 1, "an approved call runs" );
         g_answer = 2;
         t = Call( c, token, "quick", "{}", err );
         Check( err && Has( t, "declined" ) && g_shown == 2, "a declined call does not run" );
         g_answer = 1;
         t = Call( c, token, "slow", "{\"async\":true}", err );
         Check( !err && Has( t, "Started job 6" ), "an approved async call starts its job" );
         t = Call( c, token, "job_status", "{\"wait_seconds\":10}", err );
         Check( Has( t, "\"state\":\"done\"" ), "the approved job runs to its end" );
         g_answer = 0;
         std::atomic<bool> back { false };
         std::string waited;
         bool waitedErr = false;
         std::thread caller( [&]() { httplib::Client c2( "127.0.0.1", mcp.Port() );
                                     waited = Call( c2, token, "quick", "{}", waitedErr ); back = true; } );
         std::this_thread::sleep_for( std::chrono::milliseconds( 300 ) );
         Check( !back, "a call waits while the user has not answered" );
         Check( mcp.DeclineAllApprovals() == 1, "the stop button declines the waiting call" );
         caller.join();
         Check( waitedErr && Has( waited, "declined" ), "the declined waiting call returns an error" );
         mcp.approvalTimeout = 1;
         t = Call( c, token, "quick", "{}", err );
         Check( err && Has( t, "in time" ), "an unanswered call times out" );
         mcp.approvalTimeout = 600;
         Check( !mcp.Decide( 999, true ), "Decide on an unknown request is refused" );
         {
            auto idle = c.Get( "/panel/job?t=" + mcp.PanelToken() );
            Check( idle && Has( idle->body, "\"id\":0" ), "panel job line is empty with no job" );
         }
         g_ask = false;
         t = Call( c, token, "quick", "{}", err );
         Check( !err && t == "quick done", "without the policy a call runs at once" );
      }

      g_done = true;
   } );

   // The GUI thread.
   while ( !g_done )
   {
      for ( const ApprovalRequest& r : mcp.TakeApprovalRequests() )
      {
         ++g_shown;
         if ( g_answer != 0 )
            mcp.Decide( r.id, g_answer == 1 );
      }
      if ( !g_guiPaused )
         mcp.ProcessPending();
      std::this_thread::sleep_for( std::chrono::milliseconds( 20 ) );
   }
   agent.join();
   mcp.Stop();
   WbppTests();
   WebAccessTests();
   TidyTests();
   CompareTests();
   ZipTests();
   ProjectStateTests();
   ProjectDocTests();
   ProcessingNotesTests();
   printf( g_failures ? "\n%d FAILED\n" : "\nall passed\n", g_failures );
   return g_failures ? 1 : 0;
}
