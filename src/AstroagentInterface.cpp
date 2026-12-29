#include "AstroagentInterface.h"
#include "AstroagentProcess.h"
#include "MiniJSON.h"
#include "MarkdownLite.h"
#include "PanelPage.h"
#include "Version.h"
#include "WbppTool.h"
#include "ProjectState.h"
#include "ProjectDoc.h"
#include "WorkspaceTidy.h"
#include "ZipWriter.h"

#include <pcl/Version.h>
#include <pcl/Console.h>
#include <pcl/File.h>
#include <pcl/ErrorHandler.h>
#include <pcl/ImageWindow.h>
#include <pcl/View.h>
#include <pcl/Bitmap.h>
#include <pcl/Graphics.h>
#include <pcl/Font.h>
#include <pcl/HistogramTransformation.h>
#include <pcl/Settings.h>
#include <pcl/GlobalSettings.h>
#include <pcl/NetworkTransfer.h>
#include <pcl/MessageBox.h>

#include <algorithm>
#include <iterator>
#include <cstdlib>
#include <chrono>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cctype>
#include <cstring>
#include <pwd.h>
#include <unistd.h>
#include <sys/stat.h>
#include <cstdio>

namespace pcl
{

AstroagentInterface* TheAstroagentInterface = nullptr;

// Where agents.json lives: in the user's home, the same on macOS, Windows and Linux.
static String AgentsFile()
{
   return File::HomeDirectory() + "/.astroagent/agents.json";
}

// Opens agents.json in the system text editor (writes the defaults first if it is missing).
static void OpenAgentsFile()
{
   String path = AgentsFile();
   try
   {
      if ( !File::Exists( path ) )
      {
         File::CreateDirectory( File::ExtractDrive( path ) + File::ExtractDirectory( path ), true );
         File::WriteTextFile( path, IsoString( astroagent::DefaultAgentsJSON() ) );
      }
   }
   catch ( ... ) {}
#if defined( __PCL_MACOSX )
   ExternalProcess::StartProgram( "/usr/bin/open", StringList() << String( "-t" ) << path );
#elif defined( __PCL_WINDOWS )
   ExternalProcess::StartProgram( "notepad.exe", StringList() << path );
#else
   ExternalProcess::StartProgram( "xdg-open", StringList() << path );
#endif
}

// The MCP server's port: fixed, so an agent that reads its MCP servers from its own configuration (Pi) can find it.
static const int MCP_PORT = 47820;

// Told to the agent through the MCP server (its instructions) and at the start of each conversation.
static const char* PANEL_INSTRUCTIONS =
   "You are the agent of the Astroagent panel, docked inside PixInsight; the user types to you there. "
   "Read and change things in PixInsight only through the astroagent MCP tools. Prefer the dedicated tools "
   "(get_image_stats, clone_image, restore_from_clone, robust_median_stretch, save_preview, export_image...); "
   "run_pjsr runs any other JavaScript (PJSR) in PixInsight's V8 engine and returns the value of its last expression "
   "(objects as JSON); no #include, no top-level return. PixInsight is busy while a tool runs. "
   "A tool that has an async parameter (run_pjsr and the long processes: BXT, SXT, NXT, SPCC, SPFC, MGC, ABE, "
   "GradientCorrection, HDRMT, LHE) can run as a job: with async true the call returns a job id at once; tell the user "
   "it has started, then end your turn: when the job has ended, the panel sends you its result as a message. For a job "
   "of a few seconds you may instead call job_status with wait_seconds (up to 45); cancel_job stops a job. "
   "Use async for anything that may take more than a few seconds. "
   "Each run_pjsr call may wait for the user's approval (they read the code): prefer the dedicated tools, keep run_pjsr "
   "for what they cannot do; the tools that change the user's Nebulis "
   "library (nebulis_review, nebulis_publish, nebulis_set_notes, nebulis_upload_project) always wait for their approval, and never use it to read or write files outside PixInsight's images and the workspace, to "
   "run programs or to reach the network. "
   "Each picture published to Nebulis carries its own processing notes: processing_notes builds them from the "
   "object's state for the view to publish; show them to the user, and nebulis_publish sends them. "
   "What Nebulis shows (nebulis_publish's title and history, nebulis_upload_project's title and notes) is written in the "
   "object's publish_language: before the first of them, if the conversation is not in English and the object's state "
   "has no publish_language decision, ask the user with ask_user (English, recommended, or the conversation's language) "
   "and record the answer with update_project_state; keep to it for that object. Never name Astroagent, the panel or "
   "the agent in those texts, in archive names or in the object's state: the image was processed in PixInsight. Write the object's state (capture, "
   "decisions) in English: the project's description, documentation page and Nebulis report are built from it. For facts from the web (a remote telescope's page, filter or sensor curves, "
   "an object's data), use your own web tools if you have them, else fetch_url; when neither finds it, ask the user "
   "with ask_user, saying what to look up and where. If the user declines a call, do not send it again unchanged. In run_pjsr code, mcpProgress(text) reports progress "
   "and stops the script if the job was cancelled; mcpCancelRequested() tells whether it was. "
   "save_preview returns the image itself, so you can look at the result. After each tool the panel may tidy "
   "PixInsight's workspace (the view worked on in front, the other views hidden but open, the console hidden); "
   "arrange_workspace brings back views (one in front, the others behind it: PixInsight lets no module place windows side by side) or a hidden view the user asks for; to compare candidates (stretches, palettes, a before and after), call it with compare true: one image, __aa_compare, holds them side by side with labels. Only that image is side by side. pixinsight_context returns the active view, "
   "the open images and the astroagent project folder. Each user message starts with a [PixInsight context] block the "
   "panel adds: rely on it, do not repeat it back; 'this image' means the active view. Be brief: the panel is small. "
   "To ask the user to choose between options, use ask_user (a choice box) rather than a numbered list. "
   "WBPP runs with run_wbpp, always as a job in this PixInsight: after starting it, end your turn; the panel sends you its result. "
   "When the user asks to process a session or an object (\"start processing M20\"), first call get_guide with topic "
   "workflow and follow it; get_project_state tells where that object's processing stands, and update_project_state "
   "records each stage, so a processing resumes in any conversation.";

// run_pjsr: JavaScript the agent writes, run in PixInsight (approved per call or per conversation with tools only).
static const char* RUN_PJSR_TOOL_JSON = R"({"name":"run_pjsr","description":"Run JavaScript (PJSR, V8 engine) in PixInsight. Returns the value of the last expression; objects come back as JSON. No #include, no top-level return; include loads Astroagent's PJSR libraries first.","inputSchema":{"type":"object","properties":{"code":{"type":"string","description":"The script; its last expression is the result."},"include":{"type":"array","items":{"type":"string","enum":["astro-helpers","nebulis"]},"description":"Libraries loaded before the code: astro-helpers (radialProfile, bgBlocks, colProfile, commonBorders, gaiaReleases, mosaic helpers; plate solving is solve_image), nebulis (the Nebulis connector's NebulisAPI, then nebulisHooks, nebulisWriteJSON, nebulisFeatures, nebulisError, nebulisAnalysisSummary)."},"async":{"type":"boolean","description":"Run as a job: the call returns a job id at once; end your turn and the panel sends you the result when it has ended (job_status returns it too); cancel_job stops it. In the code, mcpProgress(text) reports progress (and ends the script with MCP_CANCELLED once the job is cancelled), mcpCancelRequested() tells whether it was."}},"required":["code"]}})";

// The tools the module implements in C++; the others come from tools/tools.js (AA.list()).
static const char* NATIVE_TOOLS_JSON = R"([
 {"name":"ask_user","description":"Show the user a choice box in the panel: one to four questions, each with two to six options (and a free-text Other). Use it instead of a numbered list whenever you ask the user to choose (work mode, look, which option to take). Put the recommended option first with recommended: true (the panel marks it and preselects it, so one click on Send accepts it). Use it also to confirm a step (e.g. Run WBPP with these settings / Change something). It returns at once: end your turn then; the user's choices come back as their next message (they may also type something else).","inputSchema":{"type":"object","properties":{"questions":{"type":"array","items":{"type":"object","properties":{"header":{"type":"string","description":"A short label, a word or two"},"question":{"type":"string"},"options":{"type":"array","items":{"type":"object","properties":{"label":{"type":"string"},"description":{"type":"string"},"recommended":{"type":"boolean"}},"required":["label"]}},"multi_select":{"type":"boolean"}},"required":["question","options"]}}},"required":["questions"]}},
 {"name":"get_guide","description":"The processing guide: how to process an astrophotography session in this panel (topic workflow: read it first when the user asks to process, stack or start a session), and the references it points to (quality-gates, calibration-rules, narrowband-dualband, broadband, stretch-and-finish, subframe-selection, mosaic, rig, processing-log, nebulis). Without topic: the list of topics.","inputSchema":{"type":"object","properties":{"topic":{"type":"string","description":"A topic name, e.g. workflow."}}}},
 {"name":"solve_image","description":"Plate-solve an image with PixInsight's ImageSolver (its engine, no dialog): the best local Gaia database, or online when none is installed, with distortion correction as set in ImageSolver. Writes the astrometric solution to the view, then copies it to copy_to (views aligned on it, same geometry: the other masters). Gate G3 reads the result.","inputSchema":{"type":"object","properties":{"id":{"type":"string","description":"The view to solve."},"ra":{"type":"number","description":"Approximate centre, right ascension in degrees (default: from the image's metadata)."},"dec":{"type":"number","description":"Approximate centre, declination in degrees."},"focal":{"type":"number","description":"Focal length in mm (default: from the metadata)."},"pixel":{"type":"number","description":"Pixel size in µm, of the image as it is (binning included)."},"copy_to":{"type":"array","items":{"type":"string"},"description":"Views that receive the same solution."},"distortion":{"type":"boolean","description":"Distortion correction (a spline model): default as set in ImageSolver. false for a mosaic's central panel before mosaic_canvas: a distortion model cannot be extended beyond the image, so the canvas would lose the solution."}},"required":["id"]}},
 {"name":"fetch_url","description":"Read a web page or a small text file (http or https, GET): a remote telescope's page, a filter's or a sensor's data. HTML comes back as plain text. For agents without their own web tools; never send the user's data in the URL.","inputSchema":{"type":"object","properties":{"url":{"type":"string","description":"The address, http:// or https://."},"max_chars":{"type":"integer","description":"Longest text returned (default 20000, at most 100000)."}},"required":["url"]}},
 {"name":"archive_project","description":"Build the project archive for Nebulis at stage 12: one .zip (files stored as they are, no size limit) in {output}/<object>/ holding the PixInsight project (saved first if images changed), the final files ({output}/<object>/final), the documentation page and the session: the conversation as the panel shows it and the object's state. Returns the archive's path and the NebulisAPI.uploadProject call to send it, as an async run_pjsr job, once the user approved.","inputSchema":{"type":"object","properties":{"object":{"type":"string","description":"The object, as in update_project_state (default: this conversation's object)."},"name":{"type":"string","description":"The archive's name, without _processing.zip: <OBJECT>_<PALETTE>_<YYYY-MM-DD>, e.g. M20_HOG_2026-12-25 (default: the object)."}}}},
 {"name":"processing_notes","description":"Stage 12, before nebulis_publish or nebulis_set_notes: the processing notes of the picture to publish, built from the object's state (update_project_state): how it was processed, one step a line in English (\"Deconvolution: BlurXTerminator (stellar 0.5, non-stellar 0.5)\"), only what was applied, never a path, a site, a coordinate or the panel's name. view_id: the view to publish (its palette, e.g. LDN1630_HOO, chooses among several palettes of one session). Show them to the user; nebulis_publish sends them itself when the object's publish_language is English, otherwise translate them and pass them as history. Read-only.","inputSchema":{"type":"object","properties":{"object":{"type":"string","description":"The object (default: this conversation's object)."},"view_id":{"type":"string","description":"The view to publish."}}}},
 {"name":"export_local","description":"Stage 11, when the user has set an Export folder in Settings: copy the final files of <name> ({output}/<object>/final/<name>.xisf, .tif, .jpg, _web.jpg) to <export folder>/<object>/ and write astrobin.json (AstroBin's form fields) and reddit_post.md (an r/astrophotography post) there, built from the object's state with your title and description (in the object's publish_language; never name Astroagent, the panel or the agent). Never a site's coordinates. Existing files are kept unless replace is true: ask the user first.","inputSchema":{"type":"object","properties":{"object":{"type":"string","description":"The object (default: this conversation's object)."},"name":{"type":"string","description":"<OBJECT>_<PALETTE>_<YYYY-MM-DD>, as exported."},"title":{"type":"string","description":"The image's title, e.g. Pleiades (M45)."},"description":{"type":"string","description":"A few sentences on the object and the data, for AstroBin's description and the post (empty: a placeholder for the user's own words)."},"subject_type":{"type":"string","description":"AstroBin's subject type (default DEEP_SKY)."},"data_source":{"type":"string","description":"AstroBin's data source (default BACKYARD, or AMATEUR_HOSTING with a remote provider)."},"astrobin":{"type":"boolean","description":"Write astrobin.json (default true)."},"reddit":{"type":"boolean","description":"Write reddit_post.md (default true)."},"replace":{"type":"boolean","description":"Overwrite files already there (default false)."}},"required":["name","title"]}},
 {"name":"arrange_workspace","description":"Arrange PixInsight's workspace for the user: the views in show are brought to the front (the first one on top, the others behind it: they overlap, a module cannot place windows side by side) and zoomed to fit (a hidden view is shown again), the other views are hidden (still open: the View Explorer and pixinsight_context list them), the Process Console is hidden or shown. Display only, never the pixels. After each tool the panel already puts the view being worked on in front (Settings: Tidy the workspace); call this to bring back views the user wants to look at in turn (they overlap: the user switches with the view list), or a view the user asks for; with compare, the views are side by side in one image.","inputSchema":{"type":"object","properties":{"show":{"type":"array","items":{"type":"string"},"description":"View ids, the first one on top."},"hide_others":{"type":"boolean","description":"Hide the other views (default true)."},"fit":{"type":"boolean","description":"Zoom the shown views to fit (default true)."},"console":{"type":"string","enum":["hide","show"],"description":"Hide or show the Process Console."},"compare":{"type":"boolean","description":"Instead, build one image, __aa_compare, holding the views in show side by side (2 to 6, left to right, reduced to one height, each as the user sees it with its screen stretch), and show it alone; the views stay open, hidden. Use it to compare candidates. The panel closes it when a tool next changes an image. Default false."},"labels":{"type":"array","items":{"type":"string"},"description":"With compare: a short label above each view (default its id), e.g. A: arcsinh (recommended)."}},"required":["show"]}},
 {"name":"pixinsight_context","description":"The active view, the open images (size, colour, bit depth, STF, plate solution, file, previews) and the astroagent project folder of the active image.","inputSchema":{"type":"object","properties":{}}}
])";

#include "ToolsJS.h"   // TOOLS_JS, generated from tools/tools.js
#include "Guide.h"     // GUIDES, the processing guide (guide/workflow.md and the skills' references)
#include "LibsJS.h"    // ASTRO_HELPERS_JS, NEBULIS_IO_JS

static std::vector<astroagent::WindowInfo> ImageWindows();   // the image windows, below

// Where the tools write: <workspace>/agentic (state, with scratch/) and <workspace>/output. The workspace is
// <home>/Astroagent unless chosen in Settings.
static String DefaultWorkspaceDir() { return File::HomeDirectory() + "/Astroagent"; }
static String s_workspace;   // from Settings, empty for the default
static String WorkspaceDir() { return s_workspace.IsEmpty() ? DefaultWorkspaceDir() : s_workspace; }

// The workspace's state folder for the server's thread (the notes nebulis_publish sends are built there, before the
// user's approval): set on the main thread whenever the workspace changes.
static std::mutex s_stateRootMutex;
static std::string s_stateRootShared;
static void ShareStateRoot()
{
   std::lock_guard<std::mutex> lock( s_stateRootMutex );
   s_stateRootShared = std::string( WorkspaceDir().ToUTF8().c_str() ) + "/agentic";
}
static std::string SharedStateRoot()
{
   std::lock_guard<std::mutex> lock( s_stateRootMutex );
   return s_stateRootShared;
}
// The user's account name, which a public note never holds.
static std::vector<std::string> AccountNames()
{
   std::vector<std::string> names;
   for ( const char* v : { "USER", "USERNAME", "LOGNAME" } )
      if ( const char* e = getenv( v ) )
         if ( std::find( names.begin(), names.end(), std::string( e ) ) == names.end() )
            names.push_back( e );
   return names;
}

// run_wbpp's paths: WBPP.js from this PixInsight's src folder, and the workspace's folders.
static astroagent::WbppPaths WbppPathsNow()
{
   astroagent::WbppPaths p;
   std::string src;
   if ( const char* e = getenv( "PXI_SRCDIR" ) )
      src = e;
   else
      src = std::string( PixInsightSettings::GlobalString( "Application/SrcDirectory" ).ToUTF8().c_str() );
   p.wbppScript = src + "/scripts/BatchPreprocessing/WBPP.js";
   std::string ws = WorkspaceDir().ToUTF8().c_str();
   p.stateRoot = ws + "/agentic";
   p.outputRoot = ws + "/output";
   p.runsDir = p.stateRoot + "/scratch/wbpp";
   return p;
}

// PixInsight's core settings file, where other modules' preferences live (MGC's MARS files).
static String CoreSettingsFile()
{
#if defined( __PCL_MACOSX )
   return File::HomeDirectory() + "/Library/PixInsight/core-001-pxi.settings";
#elif defined( __PCL_WINDOWS )
   const char* appData = getenv( "APPDATA" );
   return String( appData ? appData : "" ) + "/PixInsight/core-001-pxi.settings";
#else
   return File::HomeDirectory() + "/.PixInsight/core-001-pxi.settings";
#endif
}

// PixInsight's src folder (scripts: WBPP, ImageSolver, the Nebulis connector).
static std::string SrcDir()
{
   if ( const char* e = getenv( "PXI_SRCDIR" ) )
      return e;
   return std::string( PixInsightSettings::GlobalString( "Application/SrcDirectory" ).ToUTF8().c_str() );
}

static std::string ToolsEnvJSON()
{
   std::string ws = WorkspaceDir().ToUTF8().c_str();
   String library;
   try { library = PixInsightSettings::GlobalString( "Application/LibraryDirectory" ); } catch ( ... ) {}
   return "{\"state\":" + mjson::Quote( ws + "/agentic" ) + ",\"scratch\":" + mjson::Quote( ws + "/agentic/scratch" ) +
          ",\"output\":" + mjson::Quote( ws + "/output" ) +
          ",\"library\":" + mjson::Quote( library.ToUTF8().c_str() ) +
          ",\"settings\":" + mjson::Quote( CoreSettingsFile().ToUTF8().c_str() ) +
          ",\"src\":" + mjson::Quote( SrcDir() ) + "}";
}

// What PixInsight shows right now, as plain text put in front of each user message.
static std::string ImageLine( const ImageWindow& w, bool active )
{
   View v = w.MainView();
   ImageVariant img = v.Image();
   IsoString line = "- " + v.Id();
   line.AppendFormat( ": %dx%d, %s, %d-bit %s", img.Width(), img.Height(), v.IsColor() ? "RGB" : "mono",
                      img.BitsPerSample(), img.IsFloatSample() ? "float" : "integer" );
   if ( active )
      line += ", ACTIVE";
   if ( w.IsIconic() )
      line += ", icon";
   else if ( !w.IsVisible() )
      line += ", hidden (arrange_workspace shows it)";
   if ( v.AreScreenTransferFunctionsEnabled() )
      line += ", STF on";
   if ( w.HasAstrometricSolution() )
      line += ", plate-solved";
   if ( w.IsModified() )
      line += ", unsaved changes";
   if ( w.IsNew() )
      line += ", never saved";
   else
      line += ", file " + IsoString( w.FilePath().ToUTF8() );
   Array<View> previews = w.Previews();
   if ( !previews.IsEmpty() )
   {
      line += ", previews";
      for ( const View& p : previews )
         line += " " + p.Id();
   }
   return std::string( line.c_str() ) + "\n";
}

// An astroagent project folder holds rig.json, recipe.json or inputs.json; look up from the image's folder.
static std::string ProjectLines( const String& filePath )
{
   static const char* MARKERS[] = { "rig.json", "recipe.json", "inputs.json", "project.json" };
   String dir = File::ExtractDirectory( filePath );
   for ( int up = 0; up < 5 && !dir.IsEmpty() && dir != "/"; ++up )
   {
      std::string found;
      for ( const char* m : MARKERS )
         if ( File::Exists( dir + '/' + m ) )
            found += std::string( found.empty() ? "" : ", " ) + m;
      if ( !found.empty() )
         return "Project folder: " + std::string( dir.ToUTF8().c_str() ) + " (has " + found + ")\n";
      dir = File::ExtractDirectory( dir );
   }
   return std::string();
}

static std::string PixInsightContext()
{
   std::string out = "[PixInsight context]\n";
   try
   {
      ImageWindow active = ImageWindow::ActiveWindow();
      Array<ImageWindow> windows = ImageWindow::AllWindows();
      if ( windows.IsEmpty() )
         out += "No image is open.\n";
      else
      {
         if ( !active.IsNull() )
         {
            View cur = active.CurrentView();
            out += "Active view: " + std::string( cur.FullId().c_str() ) + "\n";
         }
         out += "Open images:\n";
         int n = 0;
         for ( const ImageWindow& w : windows )
         {
            if ( ++n > 20 )
            {
               out += "- (more not listed)\n";
               break;
            }
            out += ImageLine( w, !active.IsNull() && w == active );
         }
         if ( !active.IsNull() && !active.IsNew() )
            out += ProjectLines( active.FilePath() );
      }
   }
   catch ( ... )
   {
      out += "(could not be read)\n";
   }
   return out + "[/PixInsight context]\n\n";
}

AstroagentInterface::AstroagentInterface()
{
   TheAstroagentInterface = this;
}

AstroagentInterface::~AstroagentInterface()
{
   Shutdown();
   if ( m_process != nullptr )
      delete m_process, m_process = nullptr;
   if ( GUI != nullptr )
      delete GUI, GUI = nullptr;
}

void AstroagentInterface::Shutdown()
{
   if ( m_shutDown )
      return;
   m_shutDown = true;
   if ( GUI != nullptr )
   {
      // QWebEnginePage's destructor runs the callbacks of pending EvaluateScript calls;
      // with the handlers detached they no longer dispatch into this interface.
      GUI->Outbox_Timer.Stop();
      GUI->Outbox_Timer.OnTimer( nullptr, *this );
      GUI->Log_WebView.OnScriptResultAvailable( nullptr, *this );
      GUI->Log_WebView.OnLoadFinished( nullptr, *this );
      OnShow( nullptr, *this );
      OnHide( nullptr, *this );
      OnResize( nullptr, *this );
   }
   if ( m_process != nullptr )
   {
      m_process->OnStandardOutputDataAvailable( nullptr, *this );
      m_process->OnStandardErrorDataAvailable( nullptr, *this );
      m_process->OnFinished( nullptr, *this );
      m_process->OnError( nullptr, *this );
   }
   StopProcess();
   if ( m_mcp )
   {
      m_mcp->CancelActiveJob();
      m_mcp->Stop();
   }
}

IsoString AstroagentInterface::Id() const
{
   return "Astroagent";
}

MetaProcess* AstroagentInterface::Process() const
{
   return TheAstroagentProcess;
}

String AstroagentInterface::IconImageSVGFile() const
{
   return String();
}

IsoString AstroagentInterface::IconImageSVG() const
{
   return panelpage::APP_ICON_SVG;
}

InterfaceFeatures AstroagentInterface::Features() const
{
   // The title bar's maximize button (PixInsight 1.9.6 build 1720 or later), and a window that stays opaque when
   // inactive, so the conversation stays readable while the user works on an image (build 1721 or later; both ignored
   // before). Any feature brings PixInsight's control bar with its Instance Source Code button, which PCL cannot hide.
   // Interface windows have no iconize button: only image windows do.
   return InterfaceFeature::MaximizeButton | InterfaceFeature::OpaqueWindow;
}

bool AstroagentInterface::Launch( const MetaProcess& P, const ProcessImplementation*, bool& dynamic, unsigned& /*flags*/ )
{
   if ( GUI == nullptr )
   {
      GUI = new GUIData( *this );
      SetWindowTitle( "Astroagent" );
      m_process = new ExternalProcess;
      m_process->OnStandardOutputDataAvailable( (ExternalProcess::process_event_handler)&AstroagentInterface::e_Stdout, *this );
      m_process->OnStandardErrorDataAvailable( (ExternalProcess::process_event_handler)&AstroagentInterface::e_Stderr, *this );
      m_process->OnFinished( (ExternalProcess::process_exit_event_handler)&AstroagentInterface::e_Finished, *this );
      m_process->OnError( (ExternalProcess::process_error_event_handler)&AstroagentInterface::e_Error, *this );
      m_acp.reset( new astroagent::AcpClient( *this ) );
      m_mcp.reset( new astroagent::McpServer );
      LoadAgents();
      m_settings.Load( m_agents.toolsOnly );
      s_workspace = String::UTF8ToUTF16( m_settings.workspace.c_str() );
      ShareStateRoot();
      UpdateApproval();
      SelectAgent();
      IdleStatus();
   }
   dynamic = false;
   return &P == TheAstroagentProcess;
}

ProcessImplementation* AstroagentInterface::NewProcess() const
{
   return new AstroagentInstance( TheAstroagentProcess );
}

bool AstroagentInterface::ValidateProcess( const ProcessImplementation& p, String& whyNot ) const
{
   if ( dynamic_cast<const AstroagentInstance*>( &p ) != nullptr )
      return true;
   whyNot = "Not an Astroagent instance.";
   return false;
}

bool AstroagentInterface::RequiresInstanceValidation() const
{
   return true;
}

bool AstroagentInterface::ImportProcess( const ProcessImplementation& )
{
   return true;
}

// ----------------------------------------------------------------------------

void AstroagentInterface::Js( const std::string& call )
{
   if ( GUI == nullptr )
      return;
   if ( !m_pageReady || InJob() || m_panelHidden )
   {
      m_pendingJS.push_back( call );   // sent when the page is ready, the job ended, the panel shown again
      return;
   }
   GUI->Log_WebView.EvaluateScript( String::UTF8ToUTF16( call.c_str() ) );
}

void AstroagentInterface::Add( const std::string& html )
{
   Js( "add(" + mjson::Quote( html ) + ")" );
}

void AstroagentInterface::AddNote( const std::string& text, bool error )
{
   Add( std::string( "<div class=\"note" ) + (error ? " error" : "") + "\">" + mdlite::Escape( text ) + "</div>" );
}

void AstroagentInterface::Status( const std::string& text, const char* mode )
{
   if ( GUI == nullptr )
      return;
   // The brand's light theme: OIII text for work in progress, H-alpha for errors, muted otherwise.
   std::string m( mode );
   const char* fg = m == "busy" ? "#0B7C79" : m == "error" ? "#C9363B" : "#536173";
   const char* bd = m == "busy" ? "#14A3A0" : m == "error" ? "#C9363B" : "#D8E0EA";
   GUI->Status_Label.SetStyleSheet( String().Format(
      "QLabel { color: %s; border: 1px solid %s; border-radius: 9px; padding: 1px 9px; background: #FFFFFF; "
      "font-family: 'IBM Plex Mono', Menlo, monospace; font-size: 11px; }", fg, bd ) );
   // While busy: the words without their seconds; ShowStatus() adds the turn's time and moving dots.
   std::string label = text;
   size_t dot = label.find( " \u00b7 " );
   if ( dot != std::string::npos && label.size() > 2 && label.compare( label.size() - 2, 2, " s" ) == 0 &&
        label.find_first_not_of( "0123456789", dot + 4 ) == label.size() - 2 )
      label.erase( dot );
   m_statusText = m == "busy" ? label : text;
   m_statusBusy = m == "busy";
   m_statusShown.clear();
   ShowStatus();
}

// The header's status: while busy, three dots that move, the words, the time since the turn began.
void AstroagentInterface::ShowStatus()
{
   if ( GUI == nullptr )
      return;
   std::string t = m_statusText;
   if ( m_statusBusy )
   {
      static const char* frames[] = { "\u25CF\u25CB\u25CB", "\u25CB\u25CF\u25CB", "\u25CB\u25CB\u25CF" };
      const double s = m_clock();
      const int secs = int( s );
      t = std::string( frames[int( s * 3 ) % 3] ) + " " + t + " \u00b7 " +
          (secs >= 60 ? std::to_string( secs / 60 ) + " min " + (secs % 60 < 10 ? "0" : "") + std::to_string( secs % 60 ) + " s"
                      : std::to_string( secs ) + " s");
   }
   if ( t == m_statusShown )
      return;
   m_statusShown = t;
   GUI->Status_Label.SetText( String::UTF8ToUTF16( t.c_str() ) );
}

void AstroagentInterface::e_LoadFinished( WebView&, bool )
{
   if ( m_shutDown )
      return;
   m_pageReady = true;
   Js( std::string( "setSound(" ) + (m_settings.soundWhenWaiting ? "true" : "false") + ")" );
   for ( const std::string& call : m_pendingJS )
      GUI->Log_WebView.EvaluateScript( String::UTF8ToUTF16( call.c_str() ) );
   m_pendingJS.clear();
   // PixInsight restarted, or the panel opened for the first time: the workspace's project conversations are offered.
   if ( !m_autoResumeTried )
   {
      m_autoResumeTried = true;
      OfferResume();
   }
}

void AstroagentInterface::SetBusy( bool busy )
{
   GUI->New_PushButton.Enable( !busy );
   m_thought.clear();
   m_thoughtDirty = false;
   GUI->Status_Label.SetToolTip( String() );
   Js( busy ? "setBusy(true)" : "setBusy(false)" );
}

// The folders searched for the agent's adapter (the program the user installed) and for Node.js: the one chosen in
// Settings first (a file there stands for its folder), then where package managers put programs.
static StringList ProgramFolders( const std::string& chosen = std::string() )
{
   String home = File::HomeDirectory();
   StringList dirs;
   if ( !chosen.empty() )
   {
      String c = String::UTF8ToUTF16( chosen.c_str() );
      dirs << (File::Exists( c ) ? File::ExtractDrive( c ) + File::ExtractDirectory( c ) : c);
   }
   // Astroagent's own adapters folder (npm install --prefix ~/.astroagent/adapters ...), then the usual ones.
   dirs << home + "/.astroagent/adapters/node_modules/.bin" << home + "/.asdf/shims" << String( "/opt/homebrew/bin" ) << String( "/usr/local/bin" ) << home + "/.volta/bin"
        << home + "/.npm-global/bin" << home + "/.local/bin" << home + "/.cargo/bin" << String( "/usr/bin" )
        << String( "/bin" ) << String( "/usr/sbin" ) << String( "/sbin" );
   return dirs;
}

// The adapter's program in those folders; empty when it is in none.
static String FindAdapter( const std::string& adapter, const std::string& chosen )
{
   String program = String::UTF8ToUTF16( astroagent::AdapterProgram( adapter ).c_str() );
   if ( program.StartsWith( '/' ) )
      return File::Exists( program ) ? program : String();
   for ( const String& d : ProgramFolders( chosen ) )
      if ( File::Exists( d + '/' + program ) )
         return d + '/' + program;
   return String();
}

// npx in those folders, to fetch an adapter that is not installed (npx -y downloads it on first use, then reuses
// npm's cache); empty when Node.js is in none of them.
static String FindNpx( const std::string& chosen )
{
   for ( const String& d : ProgramFolders( chosen ) )
      if ( File::Exists( d + "/npx" ) )
         return d + "/npx";
   return String();
}

static StringList CleanEnvironment( const std::string& token, const std::string& chosen )
{
   String home = File::HomeDirectory();
   String user = home.Substring( home.FindLast( '/' ) + 1 );
   String path;
   for ( const String& d : ProgramFolders( chosen ) )
      path += (path.IsEmpty() ? "" : ":") + d;
   StringList env;
   env << "HOME=" + home
       << "USER=" + user
       << "LOGNAME=" + user
       << String( "LANG=en_US.UTF-8" )
       << String( "TMPDIR=/tmp" )
       << "PATH=" + path
       << "ASTROAGENT_MCP_TOKEN=" + String( token.c_str() );
   return env;
}

// The user's shell from the account database: SHELL may be missing when PixInsight starts from the Finder.
static String LoginShell()
{
   if ( const passwd* pw = getpwuid( getuid() ) )
      if ( pw->pw_shell != nullptr && *pw->pw_shell != '\0' )
         return String( pw->pw_shell );
   const char* sh = getenv( "SHELL" );
   if ( sh != nullptr && *sh != '\0' )
      return String( sh );
   return "/bin/zsh";
}

// A script that runs the agent's command with its toolsOnlyArgs, for an adapter that takes only a command
// (pi-acp: PI_ACP_PI_COMMAND). Written in the temporary directory at each start.
static std::string AgentWrapper( const astroagent::AgentDef& a )
{
   std::string path = (File::SystemTempDirectory() + "/astroagent-" + String( a.label.c_str() ) + "-tools-only.sh").ToUTF8().c_str();
   std::string body = "#!/bin/sh\nexec " + a.command;
   for ( const std::string& arg : a.toolsOnlyArgs )
      body += " '" + arg + "'";
   body += " \"$@\"\n";
   if ( FILE* f = fopen( path.c_str(), "w" ) )
   {
      fputs( body.c_str(), f );
      fclose( f );
      chmod( path.c_str(), 0755 );
   }
   return path;
}

bool AstroagentInterface::LoadAgents()
{
   String path = AgentsFile();
   try
   {
      if ( !File::Exists( path ) )
      {
         File::CreateDirectory( File::ExtractDrive( path ) + File::ExtractDirectory( path ), true );
         File::WriteTextFile( path, IsoString( astroagent::DefaultAgentsJSON() ) );
      }
      IsoString text = File::ReadTextFile( path );
      {
         // A file still holding the first defaults (Pi and fw with --no-builtin-tools, which keeps their
         // extension and MCP tools) is replaced by the current defaults.
         std::string t( text.c_str() ), from = "\"toolsOnlyArgs\": [\"--no-builtin-tools\"]",
                     to = "\"toolsOnlyArgs\": [\"--tools\", \"mcp__astroagent__*\"]";
         for ( size_t at; (at = t.find( from )) != std::string::npos; )
            t.replace( at, from.size(), to );
         // The defaults of that time had no Codex (added just below, as for any file).
         std::string before = astroagent::DefaultAgentsJSON(), codex = std::string( ",\n" ) + CODEX_AGENT_JSON;
         if ( size_t at = before.find( codex ); at != std::string::npos )
            before.erase( at, codex.size() );
         if ( t != std::string( text.c_str() ) && t == before )
         {
            File::WriteTextFile( path, IsoString( t.c_str() ) );
            text = IsoString( t.c_str() );
            AddNote( "agents.json updated: Pi and fw now keep only Astroagent's tools (--tools mcp__astroagent__*)." );
         }
      }
      {
         // Codex, added to the defaults later, is offered once to a file written before: appended to its agents.
         // Removed afterwards, it stays removed.
         bool offered = false;
         Settings::Read( "CodexOffered", offered );
         std::string t( text.c_str() );
         if ( !offered && t.find( "codex-acp" ) == std::string::npos )
         {
            size_t close = t.rfind( ']' ), last = close == std::string::npos ? close : t.rfind( '}', close );
            if ( last != std::string::npos )
            {
               std::string added = t.substr( 0, last + 1 ) + ",\n" + CODEX_AGENT_JSON + t.substr( last + 1 );
               astroagent::AgentConfig check;
               std::string ignored;
               if ( astroagent::ParseAgentConfig( added, check, ignored ) )
               {
                  File::WriteTextFile( path, IsoString( added.c_str() ) );
                  text = IsoString( added.c_str() );
                  AddNote( "Codex added to the agents (Settings: Agent)." );
               }
            }
         }
         if ( !offered )
            Settings::Write( "CodexOffered", true );
      }
      std::string error;
      if ( astroagent::ParseAgentConfig( std::string( text.c_str() ), m_agents, error ) )
      {
         if ( m_agent >= AgentCount() )
            m_agent = 0;
         return true;
      }
      AddNote( error + " (" + std::string( path.ToUTF8().c_str() ) + "): the previous agents are kept.", true );
   }
   catch ( ... )
   {
      AddNote( "Could not read " + std::string( path.ToUTF8().c_str() ) + ".", true );
   }
   if ( m_agents.agents.empty() )   // nothing loaded yet: the defaults
   {
      std::string error;
      astroagent::ParseAgentConfig( astroagent::DefaultAgentsJSON(), m_agents, error );
   }
   return false;
}

void AstroagentInterface::SelectAgent()
{
   m_agent = 0;
   for ( int i = 0; i < AgentCount(); ++i )
      if ( m_agents.agents[i].label == m_settings.agent )
         m_agent = i;
}

void AstroagentInterface::IdleStatus()
{
   Status( "idle" );
}

void AstroagentInterface::ResetApproval()
{
   m_pjsrAllowed = false;
   UpdateApproval();
   if ( m_mcp )
      m_mcp->DeclineAllApprovals();
   Js( "closeApprovals()" );
}

void AstroagentInterface::ShowHelp()
{
   Js( "showHelp({\"agent\":" + mjson::Quote( Agent().label ) +
       ",\"toolsOnly\":" + (m_settings.toolsOnly ? "true" : "false") +
       ",\"web\":" + (m_settings.toolsOnly && m_settings.webAccess && Agent().CanWeb() ? "true" : "false") +
       ",\"workspace\":" + mjson::Quote( WorkspaceDir().ToUTF8().c_str() ) +
       ",\"agents\":" + mjson::Quote( AgentsFile().ToUTF8().c_str() ) + "})" );
}

void AstroagentInterface::ShowSessions()
{
   if ( !m_pageReady )
      return;
   const std::string shown = m_displayedSession.empty() && m_acp ? m_acp->SessionId() : m_displayedSession;
   const bool busy = m_acp && (m_acp->GetState() == astroagent::AcpClient::Prompting || (m_mcp && m_mcp->ActiveJob().id != 0));
   std::string items = "[";
   for ( const astroagent::ObjectSession& s : astroagent::ListSessions( WbppPathsNow().stateRoot, std::string() ) )
      items += std::string( items.size() > 1 ? "," : "" ) + "{\"object\":" + mjson::Quote( s.object ) + ",\"agent\":" +
               mjson::Quote( s.agent ) + ",\"session\":" + mjson::Quote( s.sessionId ) + ",\"stage\":" +
               std::to_string( s.lastStageDone ) + ",\"saved\":" + mjson::Quote( s.saved ) + ",\"current\":" +
               (s.agent == Agent().label && !shown.empty() && s.sessionId == shown ? "true" : "false") + "}";
   Js( "showSessions({\"agent\":" + mjson::Quote( Agent().label ) + ",\"busy\":" + (busy ? "true" : "false") +
       ",\"items\":" + items + "]})" );
}

void AstroagentInterface::OpenSettings()
{
   if ( InJob() )   // a dialog would run nested inside the job's script
   {
      AddNote( "Settings opens once the job has ended (the stop button cancels it)." );
      return;
   }
   LoadAgents();   // agents.json may have changed since
   SettingsDialog d( m_agents, m_settings, String( "~/.astroagent/adapters, ~/.asdf/shims, /opt/homebrew/bin, /usr/local/bin, ~/.volta/bin, "
                                                   "~/.npm-global/bin, ~/.local/bin, ~/.cargo/bin" ),
                     DefaultWorkspaceDir(), &OpenAgentsFile );
   if ( !d.Execute() )
      return;
   PanelSettings before = m_settings;
   std::string agentBefore = Agent().label, pathBefore = m_settings.AgentPath( agentBefore );
   m_settings = d.Settings();
   m_settings.Save();
   UpdateApproval();
   Js( std::string( "setSound(" ) + (m_settings.soundWhenWaiting ? "true" : "false") + ")" );
   s_workspace = String::UTF8ToUTF16( m_settings.workspace.c_str() );
   ShareStateRoot();
   SelectAgent();
   const bool agentChanged = Agent().label != agentBefore;
   // What the running agent was started with: anything else waits for nothing.
   const bool restart = agentChanged || m_settings.AgentPath( Agent().label ) != pathBefore ||
                        m_settings.toolsOnly != before.toolsOnly || m_settings.webAccess != before.webAccess ||
                        m_settings.npx != before.npx ||
                        m_settings.workspace != before.workspace;
   if ( !restart )
      return;
   const bool wasRunning = m_process->IsRunning();
   StopProcess();
   SetBusy( false );
   if ( agentChanged || m_settings.workspace != before.workspace )
   {
      // Another agent or workspace: the conversation shown is not one it can resume.
      Js( "clearAll()" );
      m_toolTitles.clear();
      m_displayedSession.clear();
      m_projectObject.clear();
   }
   IdleStatus();
   if ( wasRunning || !agentChanged )
      AddNote( "Settings saved: " + Agent().label + " starts with them at your next message." );
}

bool AstroagentInterface::StartMcp()
{
   if ( m_mcp->IsRunning() )
      return true;
   m_mcp->SetServerInfo( "astroagent", ASTROAGENT_PANEL_VERSION );
   m_mcp->SetInstructions( PANEL_INSTRUCTIONS );
   // The tool list: the native tools, then those of tools.js, asked of PixInsight itself.
   PublishTools();
   try
   {
      File::CreateDirectory( WorkspaceDir() + "/agentic/scratch", true );
      File::CreateDirectory( WorkspaceDir() + "/output", true );
   }
   catch ( ... ) {}
   m_mcp->SetJobDirectory( File::SystemTempDirectory().ToUTF8().c_str() );
   m_mcp->SetJobTools( { "run_wbpp", "load_project", "nebulis_download", "nebulis_publish", "nebulis_upload_project" } );
   // run_pjsr waits for the user (Astroagent's tools only, until allowed for the conversation); what changes the
   // user's Nebulis library always does, each call.
   // The notes nebulis_publish and nebulis_set_notes send: checked, or built from the object's state, before the
   // user approves them as they will be sent.
   ShareStateRoot();
   m_mcp->SetArgsFilter( []( const std::string& name, mjson::Value& args )
                         { return astroagent::PrepareNebulisNotes( name, args, SharedStateRoot(), AccountNames() ); } );
   m_mcp->SetApprovalPolicy( [this]( const std::string& name, const mjson::Value& )
                             { return (name == "run_pjsr" && m_confirmPjsr.load()) || astroagent::ChangesNebulis( name ); } );
   m_mcp->SetExecutor( [this]( const std::string& name, const mjson::Value& args, const astroagent::JobContext* job )
                       {
                          std::vector<astroagent::WindowInfo> before = ImageWindows();
                          astroagent::ToolResult r = RunTool( name, args, job );
                          TidyAfterTool( name, args, r.isError, before );
                          // The project is saved at the end of a turn that changed images, not only after a stage
                          // (PixInsight closed in the middle of a stage would lose its work).
                          if ( !r.isError && !m_projectObject.empty() && astroagent::ChangesImages( name ) )
                             m_projectDirty = true;
                          if ( !r.isError && astroagent::ChangesImages( name ) && !m_compareViews.empty() )
                             CloseCompare();   // a comparison image is for one choice
                          return r;
                       } );
   if ( m_mcp->Start( MCP_PORT ) )
      return true;
   if ( m_mcp->Start( 0 ) )
   {
      AddNote( "Port " + std::to_string( MCP_PORT ) + " is taken: Astroagent's tools are on port " +
               std::to_string( m_mcp->Port() ) + " for this session." );
      return true;
   }
   AddNote( "Astroagent's tools could not start (no local port).", true );
   return false;
}

// The tool list the agents see: the native tools (run_pjsr only when Settings allows scripts), WBPP's and the
// project state's, then those of tools.js, asked of PixInsight once. A new conversation reads it again.
void AstroagentInterface::PublishTools()
{
   if ( m_toolsJS.empty() )
   {
      std::string js = RunPJSR( std::string( TOOLS_JS ) + "\nAA.list()" );
      if ( !js.empty() && js[0] == '[' && js.size() > 2 )
         m_toolsJS = js;
      else
         AddNote( "Astroagent's PixInsight tools did not load: " + js.substr( 0, 300 ), true );
   }
   std::string tools = NATIVE_TOOLS_JSON;
   tools = tools.substr( 0, tools.rfind( ']' ) ) + "," + astroagent::WbppToolsJSON() + "," +
           astroagent::ProjectStateToolsJSON() + ",\n " + RUN_PJSR_TOOL_JSON +
           (m_toolsJS.empty() ? "" : "," + m_toolsJS.substr( 1, m_toolsJS.rfind( ']' ) - 1 )) + "\n]";
   m_mcp->SetToolsJSON( tools );
}

bool AstroagentInterface::StartAgent()
{
   if ( m_process->IsRunning() )
      return true;
   if ( !StartMcp() )
      return false;
   PublishTools();   // Settings may have changed run_pjsr since the last conversation
   // The page's stop button cancels a running job straight through the server (see McpServer::PanelToken).
   Js( "setCancel('" + m_mcp->PanelCancelUrl() + "','" + m_mcp->PanelToken() + "')" );
   if ( !LoadAgents() && m_agents.agents.empty() )
      return false;
   const astroagent::AgentDef& a = Agent();
   const bool toolsOnly = m_settings.toolsOnly;
   m_stderrTail.clear();
   m_killing = false;
   ResetApproval();
   m_toolHintShown = false;
   m_connectionsAtStart = m_mcp->Connections();
   m_firstPrompt = true;
   try
   {
      // The adapter the user installed, run as it is. An npm adapter that is not installed is fetched with npx -y
      // (downloaded on first use, then taken from npm's cache), as long as Node.js is found.
      std::string program = astroagent::AdapterProgram( a.adapter );
      bool npmPackage = program != a.adapter || (!program.empty() && program[0] != '/' && program.find( ':' ) != 1);
      String adapter = FindAdapter( a.adapter, m_settings.npx );
      String npx;
      if ( adapter.IsEmpty() && npmPackage )
         npx = FindNpx( m_settings.npx );
      if ( adapter.IsEmpty() && npx.IsEmpty() && !a.loginShell )
      {
         AddNote( a.label + "'s adapter, " + program + ", is not installed, and Node.js (npx) was not found to fetch it. "
                  "Install Node.js, or the adapter once in a terminal" + (npmPackage ? ": npm install --prefix ~/.astroagent/adapters " + a.adapter : std::string()) +
                  ", or give its folder in Settings (Programs folder).", true );
         Status( "error", "error" );
         return false;
      }
      if ( adapter.IsEmpty() && !npx.IsEmpty() )
         AddNote( a.label + "'s adapter is not installed: fetching " + a.adapter + " with npx (the first start takes a minute).", false );
      // The token goes through the environment, never the command line (which ps shows to every user).
      StringList env = CleanEnvironment( m_mcp->Token(), m_settings.npx );
      // The agent's program: the one chosen in Settings, else agents.json's command, else the adapter's own.
      astroagent::AgentDef def = a;
      std::string chosen = m_settings.AgentPath( a.label );
      if ( !chosen.empty() )
         def.command = chosen;
      if ( !def.commandEnv.empty() && !def.command.empty() )
      {
         std::string command = def.command;
         if ( toolsOnly && !def.toolsOnlyArgs.empty() )
            command = AgentWrapper( def );
         env << String::UTF8ToUTF16( (def.commandEnv + "=" + command).c_str() );
      }
      if ( !File::DirectoryExists( WorkspaceDir() ) )
      {
         try { File::CreateDirectory( WorkspaceDir(), true ); }
         catch ( ... ) { AddNote( "Could not create the workspace " + std::string( WorkspaceDir().ToUTF8().c_str() ) + ".", true ); }
      }
      m_process->SetEnvironment( env );
      m_process->SetWorkingDirectory( WorkspaceDir() );
      if ( a.loginShell )
      {
         // The login shell gives the agent the user's provider keys (it keeps the variables above); bash then runs
         // the prelude and the adapter, whatever the login shell is (fish, zsh...). The command is single-quoted.
         // Without an installed adapter, the one on the user's PATH, else npx -y.
         String run = !adapter.IsEmpty() ? "exec \"" + adapter + "\""
                    : npmPackage ? "command -v " + String( program.c_str() ) + " >/dev/null && exec " + String( program.c_str() ) +
                                   " || exec npx -y " + String( a.adapter.c_str() )
                    : "exec \"" + String( program.c_str() ) + "\"";
         String cmd = "exec /bin/bash -c '" + String( a.prelude.c_str() ) + " " + run + "'";
         m_process->Start( LoginShell(), StringList() << String( "-l" ) << String( "-c" ) << cmd );
      }
      else if ( !adapter.IsEmpty() )
         m_process->Start( adapter, StringList() );
      else
         m_process->Start( npx, StringList() << String( "-y" ) << String( a.adapter.c_str() ) );
   }
   catch ( const Exception& x )
   {
      AddNote( std::string( "Could not start " ) + a.label + ": " + x.Message().ToUTF8().c_str() +
               " (Settings: Programs folder and Program)", true );
      Status( "error", "error" );
      return false;
   }
   catch ( ... )
   {
      AddNote( std::string( "Could not start " ) + a.label + ": are its adapter and Node.js installed?", true );
      Status( "error", "error" );
      return false;
   }
   // Written before the process has started, the first message would be lost: wait (a few milliseconds).
   if ( !m_process->WaitForStarted( 10000 ) )
   {
      AddNote( std::string( "Could not start " ) + a.label + ".", true );
      Status( "error", "error" );
      return false;
   }
   std::string servers = "[{\"type\":\"http\",\"name\":\"astroagent\",\"url\":" + mjson::Quote( m_mcp->Url() ) +
                         ",\"headers\":[{\"name\":\"Authorization\",\"value\":" +
                         mjson::Quote( "Bearer " + m_mcp->Token() ) + "}]}]";
   const bool web = toolsOnly && m_settings.webAccess && a.CanWeb();
   m_acp->SetSessionMeta( !toolsOnly ? a.sessionMeta : web ? astroagent::WithWebTools( a.toolsOnlySessionMeta, a.webTools )
                                                          : a.toolsOnlySessionMeta );
   // The conversation loaded again if the agent can (session/load): the project conversation the user chose, else
   // the one the page shows (the panel was closed, not PixInsight). Its replay is drawn only in the first case.
   std::string saved = !m_chosenResume.empty() ? m_chosenResume : m_displayedSession;
   m_chosenResume.clear();
   m_acp->SetResumeSession( saved );
   m_resumeExpected = !saved.empty();
   m_replayShown = m_resumeExpected && saved != m_displayedSession;
   m_replayCleared = false;
   m_replayAsk.clear();
   m_acp->Begin( WorkspaceDir().ToUTF8().c_str(), servers, ASTROAGENT_PANEL_VERSION );
   if ( toolsOnly && !a.CanRestrict() )
      AddNote( a.label + ": Astroagent's tools only is not available for this agent: it keeps its own tools (shell, "
               "files), within its own sandbox. Each run_pjsr call still asks you first." );
   else if ( toolsOnly )
      AddNote( a.label + ": Astroagent's tools only (no shell, no file access)" +
               (web ? std::string( ", with web search and pages" ) : std::string( ", no internet access" )) +
               ". Settings changes it." );
   else
      AddNote( a.label + ": all of its own tools, as well as Astroagent's (Settings: tools only is off)." );
   Status( m_resumeExpected ? "resuming" : "starting", "busy" );
   return true;
}

void AstroagentInterface::StopProcess()
{
   if ( m_process != nullptr && m_process->IsRunning() )
   {
      m_killing = true;
      m_process->Kill();
      m_process->WaitForFinished( 2 );
   }
}

// get_guide: a topic's text with the panel's folders in place of {workspace}, {output} and {state}; without a topic
// (or an unknown one), the list of topics with their first heading.
static std::string Guide( const std::string& topic )
{
   std::string ws = WorkspaceDir().ToUTF8().c_str();
   for ( const GuideTopic& g : GUIDES )
      if ( topic == g.topic )
      {
         std::string t = g.text;
         const std::pair<std::string, std::string> vars[] = { { "{workspace}", ws }, { "{output}", ws + "/output" },
                                                              { "{state}", ws + "/agentic" } };
         for ( const auto& v : vars )
            for ( size_t at; (at = t.find( v.first )) != std::string::npos; )
               t.replace( at, v.first.size(), v.second );
         return t;
      }
   std::string list = topic.empty() ? "Topics of the processing guide:\n" : "No topic " + topic + ". Topics:\n";
   for ( const GuideTopic& g : GUIDES )
   {
      std::string t = g.text, title;
      size_t h = t.find( "\n# " ) != std::string::npos && t.compare( 0, 2, "# " ) != 0 ? t.find( "\n# " ) + 1 : t.find( "# " );
      if ( h != std::string::npos )
         title = t.substr( h + 2, t.find( '\n', h ) - h - 2 );
      list += std::string( "- " ) + g.topic + (title.empty() ? "" : ": " + title) + "\n";
   }
   return list + "Start with workflow.";
}

// The image windows, in PixInsight's order (the newest last), with whether each is an icon.
static std::vector<astroagent::WindowInfo> ImageWindows()
{
   std::vector<astroagent::WindowInfo> windows;
   try
   {
      for ( const ImageWindow& w : ImageWindow::AllWindows() )
         if ( !w.IsNull() )
         {
            const bool iconic = w.IsIconic();
            windows.push_back( { std::string( IsoString( w.MainView().Id() ).c_str() ), iconic, !iconic && !w.IsVisible() } );
         }
   }
   catch ( ... ) {}
   return windows;
}

static ImageWindow WindowOf( const std::string& id )
{
   return ImageWindow::WindowById( IsoString( id.c_str() ) );
}

// Hides an image window. Hide() leaves an icon on the workspace (seen in PixInsight 1.9.6): an icon is deiconized
// first, then hidden.
static void HideWindow( ImageWindow& w )
{
   if ( w.IsIconic() )
      w.Deiconize();
   w.Hide();
}

// After each of the agent's tools (Settings: Tidy the workspace): the console hidden, the view being worked on in
// front, checkpoints and the other views as icons. A failed tool leaves everything, its message in the console.
void AstroagentInterface::TidyAfterTool( const std::string& name, const mjson::Value& args, bool failed,
                                         const std::vector<astroagent::WindowInfo>& before )
{
   if ( !m_settings.tidyWorkspace )
      return;
   try
   {
      std::vector<std::string> named;
      for ( const char* key : { "new_id", "view_id", "target", "source" } )
         if ( args[key].IsString() && !args[key].s.empty() )
            named.push_back( args[key].s );
      astroagent::TidyPlan plan = astroagent::PlanTidy( name, failed, before, ImageWindows(), named );
      if ( name == "load_project" && !failed )
         HideIcons();
      if ( plan.hideConsole )
         Console().Hide();
      for ( const std::string& id : plan.hide )
      {
         ImageWindow w = WindowOf( id );
         if ( !w.IsNull() )
         {
            HideWindow( w );
            m_hiddenViews.insert( id );
         }
      }
      if ( !plan.focus.empty() )
      {
         ImageWindow w = WindowOf( plan.focus );
         if ( !w.IsNull() )
         {
            if ( w.IsIconic() )
               w.Deiconize();
            else if ( !w.IsVisible() )   // a view the panel hid
               w.Show( false );
            m_hiddenViews.erase( plan.focus );
            w.BringToFront();
            if ( plan.fitFocus )
               w.ZoomToFit( true/*optimalFit*/, false/*allowMagnification*/ );
         }
      }
   }
   catch ( ... ) {}
}

// The icons a loaded project brings back (or the user's) are hidden when the agent is ready and after load_project;
// the shown windows stay.
void AstroagentInterface::HideIcons()
{
   if ( !m_settings.tidyWorkspace || InJob() )
      return;
   try
   {
      for ( const std::string& id : astroagent::IconsToHide( ImageWindows() ) )
      {
         ImageWindow w = WindowOf( id );
         if ( !w.IsNull() )
         {
            HideWindow( w );
            m_hiddenViews.insert( id );
         }
      }
   }
   catch ( ... ) {}
}

// The conversation as the panel shows it (the page sends it at each turn's end and after a resume), kept with the
// object: {state}/work/<OBJECT>/session/conversation-<session>.html. archive_project puts it in the archive.
void AstroagentInterface::WriteSessionSnapshot( const std::string& html )
{
   if ( m_projectObject.empty() || html.empty() || !astroagent::ValidObjectName( m_projectObject ) )
      return;
   std::string id = m_displayedSession.empty() ? m_acp->SessionId() : m_displayedSession;
   std::string safe;
   for ( char ch : id )
      if ( std::isalnum( static_cast<unsigned char>( ch ) ) || ch == '-' )
         safe += ch;
   safe = safe.substr( 0, 13 );
   namespace fs = std::filesystem;
   const std::string dir = WbppPathsNow().stateRoot + "/work/" + m_projectObject + "/session";
   std::error_code ec;
   fs::create_directories( fs::path( std::u8string( dir.begin(), dir.end() ) ), ec );
   const std::string file = dir + "/conversation" + (safe.empty() ? std::string() : "-" + safe) + ".html";
   std::ofstream out( fs::path( std::u8string( file.begin(), file.end() ) ), std::ios::binary | std::ios::trunc );
   out << html;
}

// PixInsight's version as people write it: 1.9.6.
static std::string PixInsightVersionText()
{
   return std::to_string( PixInsightVersion::Major() ) + "." + std::to_string( PixInsightVersion::Minor() ) + "." +
          std::to_string( PixInsightVersion::Release() );
}

// export_local: the finals of <name>, astrobin.json and reddit_post.md in <Settings: Export folder>/<object>/.
astroagent::ToolResult AstroagentInterface::ExportLocal( const mjson::Value& args )
{
   std::string root = m_settings.exportDir;
   if ( root.empty() )
      return { "No export folder: the user can choose one in Settings (Export folder). The finals stay in "
               "{output}/<object>/final.", true };
   const std::string object = args["object"].IsString() && !args["object"].s.empty() ? args["object"].s : m_projectObject;
   if ( !astroagent::ValidObjectName( object ) )
      return { "No object: give object (as in update_project_state).", true };
   const std::string name = args["name"].s;
   if ( name.empty() || name.find_first_of( "/\\" ) != std::string::npos || name[0] == '.' )
      return { "Give name, the exported files' name without extension (<OBJECT>_<PALETTE>_<YYYY-MM-DD>).", true };
   if ( root.compare( 0, 2, "~/" ) == 0 )
      root = std::string( File::HomeDirectory().ToUTF8().c_str() ) + root.substr( 1 );
   {
      char year[8];
      time_t t = time( nullptr );
      strftime( year, sizeof year, "%Y", localtime( &t ) );
      for ( size_t at; (at = root.find( "{year}" )) != std::string::npos; )
         root.replace( at, 6, year );
   }
   while ( root.size() > 1 && root.back() == '/' )
      root.pop_back();
   namespace fs = std::filesystem;
   auto P = []( const std::string& s ) { return fs::path( std::u8string( s.begin(), s.end() ) ); };
   std::error_code ec;
   const astroagent::WbppPaths paths = WbppPathsNow();
   const std::string finalDir = paths.outputRoot + "/" + object + "/final";
   std::vector<std::string> finals;   // file names
   for ( fs::directory_iterator it( P( finalDir ), ec ), end; !ec && it != end; it.increment( ec ) )
   {
      if ( !it->is_regular_file( ec ) )
         continue;
      std::u8string u = it->path().filename().u8string();
      std::string f( u.begin(), u.end() );
      if ( f.size() > name.size() && f.compare( 0, name.size(), name ) == 0 && (f[name.size()] == '.' || f[name.size()] == '_') )
         finals.push_back( f );
   }
   std::sort( finals.begin(), finals.end() );
   if ( finals.empty() )
      return { "No final file named " + name + ".* in " + finalDir + ": export them first (stage 11, export_image).", true };
   const bool astrobin = !args["astrobin"].IsBool() || args["astrobin"].b;
   const bool reddit = !args["reddit"].IsBool() || args["reddit"].b;
   const bool replace = args["replace"].IsBool() && args["replace"].b;
   const std::string dest = root + "/" + object;
   std::vector<std::string> writes = finals;
   if ( astrobin )
      writes.push_back( "astrobin.json" );
   if ( reddit )
      writes.push_back( "reddit_post.md" );
   if ( !replace )
   {
      std::string there;
      for ( const std::string& f : writes )
         if ( fs::exists( P( dest + "/" + f ), ec ) )
            there += (there.empty() ? "" : ", ") + f;
      if ( !there.empty() )
         return { "Already in " + dest + ": " + there + ". Nothing was written. Ask the user, then call again with "
                  "replace true to overwrite them, or export under another name.", true };
   }
   fs::create_directories( P( dest ), ec );
   if ( !fs::is_directory( P( dest ), ec ) )
      return { "The export folder " + dest + " could not be created.", true };
   Status( "exporting to " + dest, "busy" );
   std::string written, failed;
   for ( const std::string& f : finals )
   {
      std::error_code e;
      fs::copy_file( P( finalDir + "/" + f ), P( dest + "/" + f ), fs::copy_options::overwrite_existing, e );
      (e ? failed : written) += std::string( (e ? failed : written).empty() ? "" : ", " ) + f;
   }
   if ( astrobin || reddit )
   {
      mjson::Value state;
      std::ifstream in( P( paths.stateRoot + "/work/" + object + "/state.json" ), std::ios::binary );
      std::stringstream ss;
      ss << in.rdbuf();
      mjson::Parse( ss.str(), state );
      astroagent::LocalExportText t;
      t.title = args["title"].s;
      t.description = args["description"].s;
      t.subjectType = args["subject_type"].s;
      t.dataSource = args["data_source"].s;
      t.imageFile = std::find( finals.begin(), finals.end(), name + ".jpg" ) != finals.end() ? name + ".jpg" :
                    std::find( finals.begin(), finals.end(), name + "_web.jpg" ) != finals.end() ? name + "_web.jpg" : std::string();
      const std::string pi = PixInsightVersionText();
      auto write = [&]( const std::string& f, const std::string& text ) {
         std::ofstream out( P( dest + "/" + f ), std::ios::binary | std::ios::trunc );
         out << text;
         (out.good() ? written : failed) += std::string( (out.good() ? written : failed).empty() ? "" : ", " ) + f;
      };
      if ( astrobin )
         write( "astrobin.json", astroagent::AstrobinJSON( state, t, pi ) );
      if ( reddit )
         write( "reddit_post.md", astroagent::RedditPost( state, t, pi ) );
   }
   Status( "thinking", "busy" );
   std::string text = "Exported to " + dest + ": " + (written.empty() ? "nothing" : written) + ".";
   if ( !failed.empty() )
      text += " Not written: " + failed + ".";
   if ( std::find( finals.begin(), finals.end(), name + ".jpg" ) == finals.end() )
      text += " No full-size JPEG (" + name + ".jpg): export_image with quality 95 writes it, then call again with replace true.";
   return { text, !failed.empty() };
}

// archive_project: the PixInsight project, the finals, the documentation page and the session in one stored zip.
astroagent::ToolResult AstroagentInterface::ArchiveProject( const mjson::Value& args )
{
   const std::string object = args["object"].IsString() && !args["object"].s.empty() ? args["object"].s : m_projectObject;
   if ( !astroagent::ValidObjectName( object ) )
      return { "No object: give object (as in update_project_state).", true };
   std::string name = args["name"].IsString() && !args["name"].s.empty() ? args["name"].s : object;
   for ( char& ch : name )
      if ( !(std::isalnum( static_cast<unsigned char>( ch ) ) || ch == '_' || ch == '-' || ch == '.') )
         ch = '_';
   if ( object == m_projectObject )
      SaveProjectIfDirty( true );   // the project as it is now
   const astroagent::WbppPaths paths = WbppPathsNow();
   const std::string project = astroagent::ProjectFilePath( paths.outputRoot, object );
   namespace fs = std::filesystem;
   std::error_code ec;
   if ( project.empty() || !fs::exists( fs::path( std::u8string( project.begin(), project.end() ) ), ec ) )
      return { "The PixInsight project of " + object + " is not saved yet (" + project + "): it is saved at the end of a "
               "turn in which a tool changed images.", true };
   const std::string work = paths.stateRoot + "/work/" + object;
   std::vector<astroagent::ZipSource> files;
   astroagent::AddZipTree( files, project, "pixinsight/" + object + ".pxiproject/" );
   astroagent::AddZipTree( files, paths.outputRoot + "/" + object + "/final", "final/" );
   astroagent::AddZipTree( files, work + "/doc", "doc/" );
   astroagent::AddZipTree( files, work + "/session", "session/" );
   astroagent::AddZipTree( files, work + "/state.json", "session/" );
   {
      // nebulis/report.json: Nebulis shows its stages, previews, finals and log with the archive.
      mjson::Value state;
      std::ifstream in( fs::path( std::u8string( work.begin(), work.end() ) ) / "state.json", std::ios::binary );
      std::stringstream ss;
      ss << in.rdbuf();
      if ( mjson::Parse( ss.str(), state ) && state.IsObject() )
      {
         std::vector<std::string> names;
         for ( const astroagent::ZipSource& f : files )
            names.push_back( f.name );
         const std::string report = work + "/nebulis-report.json";
         std::ofstream out( fs::path( std::u8string( report.begin(), report.end() ) ), std::ios::binary | std::ios::trunc );
         out << astroagent::NebulisReport( state, names, PixInsightVersionText() );
         if ( out.good() )
         {
            out.close();
            files.push_back( { report, "nebulis/report.json" } );
         }
      }
   }
   const std::string zip = paths.outputRoot + "/" + object + "/" + name + "_processing.zip";
   Status( "writing the project archive", "busy" );
   auto t0 = std::chrono::steady_clock::now();
   astroagent::ZipResult z = astroagent::WriteStoredZip( zip, files );
   Status( "thinking", "busy" );
   if ( !z.ok )
      return { "The archive could not be written: " + z.error + ".", true };
   int secs = int( std::chrono::duration_cast<std::chrono::seconds>( std::chrono::steady_clock::now() - t0 ).count() );
   int finals = 0, session = 0;
   for ( const astroagent::ZipSource& f : files )
   {
      finals += f.name.compare( 0, 6, "final/" ) == 0;
      session += f.name.compare( 0, 8, "session/" ) == 0;
   }
   char size[32];
   std::snprintf( size, sizeof size, "%.1f", double( z.bytes ) / 1048576.0 );
   std::string pi = PixInsightSettings::GlobalString( "Application/Version" ).ToUTF8().c_str();
   std::string text = "Wrote " + zip + " (" + size + " MB, " + std::to_string( z.files ) + " files, " +
                      std::to_string( secs ) + " s): the PixInsight project, " + std::to_string( finals ) +
                      " final file(s), the documentation page, " + std::to_string( session ) + " session file(s) "
                      "(the conversation and the object's state) and nebulis/report.json (the stages Nebulis shows).\nTo store it in Nebulis: "
                      "nebulis_upload_project with path " + mjson::Quote( zip ) + ", object " + mjson::Quote( object ) +
                      ", title " + mjson::Quote( name ) + " (the user approves it in the panel; a job).";
   (void)pi;
   return { text, false };
}

// The comparison image of arrange_workspace: the views side by side in one temporary image, as the user sees them.
static const char* COMPARE_ID = "__aa_compare";

// Box average of src into a tw x th image (tw, th no larger than src's): its gray or RGB channels.
static Image Shrink( const Image& src, int tw, int th )
{
   const int sw = src.Width(), sh = src.Height();
   const int nc = src.NumberOfNominalChannels() >= 3 ? 3 : 1;
   Image out( tw, th, nc == 3 ? ColorSpace::RGB : ColorSpace::Gray );
   for ( int c = 0; c < nc; ++c )
      for ( int y = 0; y < th; ++y )
      {
         const int ya = int( int64( y ) * sh / th ), yb = std::max( ya + 1, int( int64( y + 1 ) * sh / th ) );
         float* o = out.ScanLine( y, c );
         for ( int x = 0; x < tw; ++x )
         {
            const int xa = int( int64( x ) * sw / tw ), xb = std::max( xa + 1, int( int64( x + 1 ) * sw / tw ) );
            double sum = 0;
            for ( int yy = ya; yy < yb; ++yy )
            {
               const float* r = src.ScanLine( yy, c );
               for ( int xx = xa; xx < xb; ++xx )
                  sum += r[xx];
            }
            o[x] = float( sum / (double( yb - ya ) * (xb - xa)) );
         }
      }
   return out;
}

bool AstroagentInterface::CloseCompare()
{
   ImageWindow w = WindowOf( COMPARE_ID );
   m_compareViews.clear();
   m_compareLabels.clear();
   if ( w.IsNull() )
      return false;
   w.ForceClose();
   return true;
}

// Builds and shows __aa_compare from the views (each with its screen stretch, if on); "" or why it could not.
std::string AstroagentInterface::BuildCompare( const std::vector<std::string>& views,
                                               const std::vector<std::string>& labels )
{
   CloseCompare();
   std::vector<ImageWindow> wins;
   std::vector<std::pair<int, int>> sizes;
   for ( const std::string& id : views )
   {
      ImageWindow w = WindowOf( id );
      if ( w.IsNull() )
         return "no such view: " + id;
      ImageVariant v = w.MainView().Image();
      wins.push_back( w );
      sizes.push_back( { v.Width(), v.Height() } );
   }
   const astroagent::CompareLayout l = astroagent::PlanCompare( sizes );
   if ( l.widths.empty() )
      return "an empty view";
   const int width = l.totalWidth, height = l.band + l.height;
   Image all( width, height, ColorSpace::RGB );
   all.Fill( 0.06f );
   int x = 0;
   for ( size_t i = 0; i < wins.size(); ++i )
   {
      View view = wins[i].MainView();
      ImageVariant v = view.Image();
      Image small;
      if ( v.IsFloatSample() && v.BitsPerSample() == 32 )
         small = Shrink( static_cast<const Image&>( *v ), l.widths[i], l.height );
      else
      {
         ImageVariant f;
         f.CreateFloatImage( 32 );
         f.CopyImage( v );
         small = Shrink( static_cast<const Image&>( *f ), l.widths[i], l.height );
      }
      if ( view.AreScreenTransferFunctionsEnabled() )   // as the user sees the view
      {
         View::stf_list stf;
         view.GetScreenTransferFunctions( stf );
         for ( int c = 0; c < small.NumberOfNominalChannels() && c < int( stf.Length() ); ++c )
         {
            small.SelectChannel( c );
            stf[c] >> small;
         }
         small.ResetSelections();
      }
      const int nc = small.NumberOfNominalChannels();
      for ( int c = 0; c < 3; ++c )
         for ( int y = 0; y < l.height; ++y )
         {
            const float* s = small.ScanLine( y, nc == 3 ? c : 0 );
            float* d = all.ScanLine( l.band + y, c ) + x;
            for ( int k = 0; k < l.widths[i]; ++k )
               d[k] = s[k];
         }
      x += l.widths[i] + l.gap;
   }
   // The labels, in the band above each panel.
   try
   {
      Bitmap band( width, l.band, BitmapFormat::ARGB32 );
      band.Fill( 0x00000000 );
      Graphics g( band );
      pcl::Font font( FontFamily::SansSerif );
      font.SetPixelSize( std::max( 12, l.band * 3 / 5 ) );
      font.SetBold();
      g.SetFont( font );
      g.SetPen( 0xffffffff );
      x = 0;
      for ( size_t i = 0; i < views.size(); ++i )
      {
         const std::string& text = i < labels.size() && !labels[i].empty() ? labels[i] : views[i];
         g.DrawTextRect( x, 0, x + l.widths[i], l.band, String::UTF8ToUTF16( text.c_str() ), TextAlign::Center );
         x += l.widths[i] + l.gap;
      }
      g.EndPaint();
      all.Blend( band, Point( 0, 0 ) );
   }
   catch ( ... )
   {
   }
   ImageWindow win( width, height, 3, 32, true, true, false, IsoString( COMPARE_ID ) );
   if ( win.IsNull() )
      return "PixInsight did not open the image";
   win.MainView().Image().CopyImage( all );
   win.Show( false );
   win.BringToFront();
   win.ZoomToFit( true, false );
   m_compareViews = views;
   m_compareLabels = labels;
   return std::string();
}

// arrange_workspace: the views to show (the first in front), or one comparison image of them; the others hidden.
astroagent::ToolResult AstroagentInterface::ArrangeWorkspace( const mjson::Value& args )
{
   std::vector<std::string> show, unknown;
   for ( const mjson::Value& v : args["show"].a )
      if ( v.IsString() && !v.s.empty() )
         ( WindowOf( v.s ).IsNull() ? unknown : show ).push_back( v.s );
   if ( !unknown.empty() && show.empty() )
   {
      std::string list;
      for ( const std::string& u : unknown )
         list += (list.empty() ? "" : ", ") + u;
      return { "No such view: " + list + " (pixinsight_context lists the open images).", true };
   }
   const bool hideOthers = !args["hide_others"].IsBool() || args["hide_others"].b;
   const bool fit = !args["fit"].IsBool() || args["fit"].b;
   const bool compare = args["compare"].IsBool() && args["compare"].b;
   CloseCompare();
   if ( compare && (show.size() < 2 || show.size() > 6) )
      return { "compare needs two to six views that exist.", true };
   int hidden = 0;
   if ( hideOthers && !show.empty() )
      for ( const astroagent::WindowInfo& w : ImageWindows() )
         if ( !w.hidden && !astroagent::IsTemporaryView( w.id ) &&
              std::find( show.begin(), show.end(), w.id ) == show.end() )
         {
            ImageWindow win = WindowOf( w.id );
            HideWindow( win );
            m_hiddenViews.insert( w.id );
            ++hidden;
         }
   if ( compare )
   {
      std::vector<std::string> labels;
      for ( const mjson::Value& v : args["labels"].a )
         labels.push_back( v.IsString() ? v.s : std::string() );
      for ( const std::string& id : show )   // the views stay open, behind the comparison image
      {
         ImageWindow w = WindowOf( id );
         if ( w.IsVisible() || w.IsIconic() )
         {
            HideWindow( w );
            m_hiddenViews.insert( id );
         }
      }
      std::string error = BuildCompare( show, labels );
      if ( !error.empty() )
         return { "Could not build the comparison image: " + error + ".", true };
      std::string text = "Shown side by side in one image, " + std::string( COMPARE_ID ) + " (left to right):";
      for ( size_t i = 0; i < show.size(); ++i )
         text += (i ? ", " : " ") + show[i];
      text += ". Each panel is its view as the user sees it (screen stretch included), reduced; the views stay open, "
              "hidden. The panel closes this image when a tool next changes an image.";
      return { text, false };
   }
   for ( auto it = show.rbegin(); it != show.rend(); ++it )   // the first one last, so it ends in front
   {
      ImageWindow w = WindowOf( *it );
      if ( w.IsIconic() )
         w.Deiconize();
      else if ( !w.IsVisible() )   // a checkpoint the panel hid
         w.Show( false );
      m_hiddenViews.erase( *it );
      w.BringToFront();
      if ( fit )
         w.ZoomToFit( true, false );
   }
   const std::string console = args["console"].s;
   if ( console == "hide" )
      Console().Hide();
   else if ( console == "show" )
      Console().Show();
   std::string text = show.empty() ? std::string( "No view shown" ) : "In front: " + show.front();
   for ( size_t i = 1; i < show.size(); ++i )
      text += (i == 1 ? "; also shown: " : ", ") + show[i];
   text += "; " + std::to_string( hidden ) + " other view(s) hidden (in the View Explorer)";
   if ( !console.empty() )
      text += "; console " + std::string( console == "hide" ? "hidden" : "shown" );
   if ( !unknown.empty() )
   {
      text += ". Not found:";
      for ( const std::string& u : unknown )
         text += " " + u;
   }
   return { text + ".", false };
}

astroagent::ToolResult AstroagentInterface::RunTool( const std::string& name, const mjson::Value& args,
                                                    const astroagent::JobContext* job )
{
   if ( name == "arrange_workspace" )
      return ArrangeWorkspace( args );
   if ( name == "fetch_url" )
   {
      const std::string url = args["url"].s;
      if ( url.compare( 0, 7, "http://" ) != 0 && url.compare( 0, 8, "https://" ) != 0 )
         return { "url: http:// or https:// only.", true };
      size_t maxChars = 20000;
      if ( args["max_chars"].IsNumber() )
         maxChars = size_t( std::max( 500.0, std::min( 100000.0, args["max_chars"].n ) ) );
      Status( "fetching a web page", "busy" );
      m_fetched.clear();
      std::string type, error;
      int code = 0;
      try
      {
         NetworkTransfer t;
         t.SetURL( String::UTF8ToUTF16( url.c_str() ) );
         t.SetConnectionTimeout( 30 );
         t.OnDownloadDataAvailable( (NetworkTransfer::download_event_handler)&AstroagentInterface::e_FetchData, *this );
         bool ok = t.Download();
         code = t.ResponseCode();
         type = t.ContentType().ToUTF8().c_str();
         if ( !ok && m_fetched.size() < FETCH_LIMIT )
            error = t.ErrorInformation().ToUTF8().c_str();
      }
      catch ( Exception& x ) { error = x.Message().ToUTF8().c_str(); }
      Status( "thinking", "busy" );
      if ( !error.empty() || code >= 400 )
         return { "Could not read " + url + ": " + (error.empty() ? "HTTP " + std::to_string( code ) : error), true };
      std::string text = PlainText( m_fetched, type );
      m_fetched.clear();
      bool cut = text.size() > maxChars;
      if ( cut )
      {
         size_t n = maxChars;
         while ( n > 0 && (static_cast<unsigned char>( text[n] ) & 0xC0) == 0x80 )
            --n;   // on a UTF-8 boundary
         text = text.substr( 0, n ) + "\n... (cut at " + std::to_string( maxChars ) + " characters)";
      }
      Js( "toolDetail('fetch_url',false," + mjson::Quote( std::string( "fetch_url" ) ) + "," +
          mjson::Quote( "<pre>" + mdlite::Escape( url ) + "\n\n\u2192 " + mdlite::Escape( text.substr( 0, 600 ) ) +
                        (text.size() > 600 ? "..." : "") + "</pre>" ) + ",'')" );
      return { "From " + url + " (" + (type.empty() ? "unknown type" : type) + "):\n" + text, false };
   }
   if ( name == "solve_image" )
   {
      const std::string src = SrcDir();
      const std::string solver = src + "/scripts/ImageSolver/ImageSolver.js";   // PixInsight 1.9.6 and later
      if ( !File::Exists( String::UTF8ToUTF16( solver.c_str() ) ) )
         return { "ImageSolver 6.7 or later was not found (" + solver + "): PixInsight 1.9.6 or later is needed. "
                  "Ask the user to run Script > Image Analysis > ImageSolver on the view.", true };
      // The engine as a library, as BatchPreprocessing loads it (BPP-Solver.js); the user's ImageSolver settings.
      std::string header =
         "#define USE_SOLVER_LIBRARY true\n"
         "#define SETTINGS_MODULE \"SOLVER\"\n"
         "#define STAR_CSV_FILE File.systemTempDirectory + \"/astroagent-stars.csv\"\n"
         "#include \"" + solver + "\"\n";
      std::string code = "var o = " + mjson::Dump( args ) + ";\n" + R"JS(
(function () {
  var w = ImageWindow.windowById(o.id);
  if (w.isNull) throw new Error("no view named " + o.id);
  var e = new ImageSolver();
  e.initialize(w, false);
  var m = e.metadata, c = e.solverCfg;
  c.useActive = true; c.catalogMode = CatalogMode.Automatic;
  c.showStars = false; c.showStarMatches = false; c.showDistortion = false; c.showSimplifiedSurfaces = false;
  c.generateErrorImg = false; c.generateDistortModel = false;
  if (typeof o.distortion == "boolean") { c.distortionCorrection = o.distortion; if (!o.distortion && w.hasAstrometricSolution) w.clearAstrometricSolution(); }
  if (typeof o.ra == "number" && typeof o.dec == "number") { m.ra = o.ra; m.dec = o.dec; e.userSeed.coordinates = true; }
  if (typeof o.pixel == "number") m.xpixsz = o.pixel;
  if (typeof o.focal == "number") { m.focal = o.focal; m.useFocal = true; e.userSeed.scale = true; }
  if (m.useFocal && m.focal > 0 && m.xpixsz > 0) m.resolution = m.ResolutionFromFocal(m.focal);
  if (m.observationTime === null || m.observationTime === undefined) m.observationTime = Date.now() / 86400000 + 2440587.5;
  e.solveImage(w);
  if (!w.hasAstrometricSolution) throw new Error("ImageSolver found no solution for " + o.id + " (see the Process Console)");
  var copied = [];
  (o.copy_to || []).forEach(function (id) {
    var t = ImageWindow.windowById(id);
    if (t.isNull) throw new Error("solved " + o.id + ", but there is no view named " + id + " to copy the solution to");
    t.copyAstrometricSolution(w);
    copied.push(id);
  });
  return { solved: o.id, copiedTo: copied, summary: w.astrometricSolutionSummary().split("\n").filter(function (l) {
    return /Reference catalog|Resolution|Rotation|Projection origin|Control points|Observation|Focal|Pixel size|Spline|Distortion|RMS|error/i.test(l);
  }).map(function (l) { return l.replace(/\s*\.{2,}\s*/, ": ").trim(); }) };
})()
)JS";
      Status( "PixInsight: solve_image", "busy" );
      std::string r = RunPJSR( code, job, header );
      Status( "thinking", "busy" );
      bool failed = r.compare( 0, 6, "Error:" ) == 0;
      Js( "toolDetail('solve_image'," + std::string( failed ? "true" : "false" ) + "," +
          mjson::Quote( std::string( failed ? "solve_image failed" : "solve_image" ) ) + "," +
          mjson::Quote( "<pre>" + mdlite::Escape( mjson::Dump( args ) ) + "\n\n\u2192 " +
                        mdlite::Escape( r.size() > 1500 ? r.substr( 0, 1500 ) + "..." : r ) + "</pre>" ) + ",'')" );
      return { r, failed };
   }
   if ( name == "archive_project" )
      return ArchiveProject( args );
   if ( name == "export_local" )
      return ExportLocal( args );
   if ( name == "processing_notes" )
   {
      mjson::Value a = args;
      if ( !a["object"].IsString() || a["object"].s.empty() )
      {
         mjson::Value o;
         o.type = mjson::Value::String;
         o.s = m_projectObject;
         a.type = mjson::Value::Object;
         a.o.push_back( { "object", o } );
      }
      bool isError = false;
      std::string text = astroagent::ProcessingNotesText( a, WbppPathsNow().stateRoot, isError );
      return { text, isError };
   }
   if ( name == "pixinsight_context" )
      return { PixInsightContext(), false };
   if ( name == "get_guide" )
      return { Guide( args["topic"].s ), false };
   if ( name == "ask_user" )
   {
      const mjson::Value& qs = args["questions"];
      if ( !qs.IsArray() || qs.a.empty() || qs.a.size() > 4 )
         return { "questions: one to four questions", true };
      for ( const mjson::Value& q : qs.a )
         if ( !q["options"].IsArray() || q["options"].a.size() < 2 || q["options"].a.size() > 6 )
            return { "Each question needs two to six options.", true };
      Js( "askUser(" + mjson::Dump( qs ) + ")" );
      return { "The choice box is shown in the panel. End your turn now: the user's choices come back as their next "
               "message (or they type something else).", false };
   }
   if ( name == "run_wbpp" )
   {
      // Always a job (SetJobTools): WBPP runs here, in automation mode, its execution monitor in this window. The agent
      // ended its turn after starting it; the panel sends it the result once it is idle (WatchJobs).
      astroagent::WbppPaths paths = WbppPathsNow();
      astroagent::WbppPrepared w = astroagent::PrepareWbpp( args, paths );
      astroagent::ToolResult r;
      auto t0 = std::chrono::steady_clock::now();
      if ( !w.error.empty() )
         r = { w.error, true };
      else
         try
         {
            Console().ExecuteCommand( String::UTF8ToUTF16( astroagent::WbppConsoleCommand( w, paths.wbppScript ).c_str() ) );
            r = astroagent::WbppReport( w.outputDir );
         }
         catch ( Exception& x )
         {
            r = { "WBPP could not run: " + std::string( x.Message().ToUTF8().c_str() ), true };
         }
      int min = int( std::chrono::duration_cast<std::chrono::seconds>( std::chrono::steady_clock::now() - t0 ).count() / 60 );
      r.text = (r.isError ? "run_wbpp failed" : "WBPP has ended") + std::string( " after " ) + std::to_string( min ) +
               " min.\n" + r.text + (r.isError ? "" : "\nNext: gate G2, read the WBPP log.");
      return r;
   }
   if ( name == "wbpp_status" )
      return astroagent::WbppStatus( args, WbppPathsNow() );
   if ( name == "get_project_state" )
      return astroagent::GetProjectState( args, WbppPathsNow().stateRoot );
   if ( name == "update_project_state" )
   {
      astroagent::ToolResult r = astroagent::UpdateProjectState( args, WbppPathsNow().stateRoot );
      if ( !r.isError )
      {
         // This conversation is the object's: resumed with its project.
         m_projectObject = args["object"].s;
         astroagent::RecordSession( WbppPathsNow().stateRoot, m_projectObject, Agent().label, m_acp->SessionId() );
      }
      if ( !r.isError && args["status"].s == "done" )
      {
         // The PixInsight project is saved once the agent is idle (SaveProjectIfDirty), not inside this call.
         m_projectObject = args["object"].s;
         m_projectStage = int( args["stage"].n );
         m_projectDirty = true;
         m_stageDone = true;
         r.text += " The panel saves the PixInsight project when your turn ends.";
      }
      return r;
   }
   if ( name == "load_project" )
   {
      // Always a job (SetJobTools): loading a large project takes longer than an MCP call may wait.
      std::string path = astroagent::ProjectFilePath( WbppPathsNow().outputRoot, args["object"].s );
      if ( path.empty() )
         return { "object: letters, digits, spaces and _ - + . only.", true };
      if ( !File::DirectoryExists( String::UTF8ToUTF16( path.c_str() ) ) )
         return { "No PixInsight project saved for " + args["object"].s + " (" + path + ").", true };
      try
      {
         Console().ExecuteCommand( String::UTF8ToUTF16( ("project load \"" + path + "\"").c_str() ) );
      }
      catch ( Exception& x )
      {
         return { "The project could not be loaded: " + std::string( x.Message().ToUTF8().c_str() ), true };
      }
      return { "Project loaded (if the user agreed to close the images that were open): " + path + "\n" +
               PixInsightContext(), false };
   }
   if ( name == "run_pjsr" )
   {
      // Libraries first (named, never a path: the user approves the code, the libraries ship with the module).
      std::string prefix;
      for ( const mjson::Value& lib : args["include"].a )
         if ( lib.s == "astro-helpers" )
            prefix += std::string( ASTRO_HELPERS_JS ) + "\n";
         else if ( lib.s == "nebulis" )
            // System.getEnvironmentVariable since 1.9.6 (the global one is deprecated there); the global one before.
            prefix += "eval(File.readTextFile((typeof System !== 'undefined' && System.getEnvironmentVariable ? "
                      "System.getEnvironmentVariable(\"PXI_SRCDIR\") : getEnvironmentVariable(\"PXI_SRCDIR\")) + "
                      "\"/scripts/Nebulis/NebulisCore.js\"));\n" +
                      std::string( NEBULIS_IO_JS ) + "\n";
         else
            return { "Unknown library in include: " + lib.s + " (astro-helpers or nebulis)", true };
      Status( "running in PixInsight", "busy" );
      std::string r = RunPJSR( prefix + args["code"].s, job );
      Status( "thinking", "busy" );
      bool failed = r.compare( 0, 6, "Error:" ) == 0;
      // A job stopped by the user is no failure: shown muted, as cancelled.
      bool cancelled = failed && r.find( "MCP_CANCELLED" ) != std::string::npos;
      // Folded into the agent's own line for this call (toolDetail in the page).
      Js( "toolDetail('run_pjsr'," + std::string( failed && !cancelled ? "true" : "false" ) + "," +
          mjson::Quote( std::string( "PixInsight script " ) + (cancelled ? "cancelled" : failed ? "failed" : "done") ) + "," +
          mjson::Quote( "<pre>" + mdlite::Escape( args["code"].s ) + "\n\n\u2192 " +
                        mdlite::Escape( r.size() > 1500 ? r.substr( 0, 1500 ) + "..." : r ) + "</pre>" ) + ",'')" );
      if ( r.size() > 20000 )
         r = r.substr( 0, 20000 ) + "... (truncated)";
      return { r, failed };
   }

   // A tool of tools.js: the library, then AA.call(), which answers { text, isError, image }.
   Status( "PixInsight: " + name, "busy" );
   std::string argsJSON = mjson::Dump( args );
   // The skills' libraries first: tools.js uses their functions (gates, stretch, look, Nebulis helpers).
   std::string raw = RunPJSR( std::string( ASTRO_HELPERS_JS ) + "\n" + NEBULIS_IO_JS + "\n" + TOOLS_JS + "\nAA.call(" + mjson::Quote( name ) + "," + argsJSON + "," +
                              ToolsEnvJSON() + ")", job );
   Status( "thinking", "busy" );
   astroagent::ToolResult result;
   mjson::Value v;
   if ( !mjson::Parse( raw, v ) || !v.IsObject() )
      result = { raw.empty() ? "The tool returned nothing." : raw, true };
   else
   {
      result.text = v["text"].s;
      result.isError = v["isError"].b;
      if ( v["image"].IsString() && File::Exists( String::UTF8ToUTF16( v["image"].s.c_str() ) ) )
      {
         try
         {
            ByteArray bytes = File::ReadFile( String::UTF8ToUTF16( v["image"].s.c_str() ) );
            result.imageBase64 = IsoString::ToBase64( bytes ).c_str();
            result.imageMime = "image/jpeg";
         }
         catch ( ... ) {}
      }
   }
   std::string shownArgs = argsJSON.size() > 600 ? argsJSON.substr( 0, 600 ) + "..." : argsJSON;
   std::string shownText = result.text.size() > 1500 ? result.text.substr( 0, 1500 ) + "..." : result.text;
   // Folded into the agent's own line for this call (toolDetail in the page); a preview image goes under that line.
   Js( "toolDetail(" + mjson::Quote( name ) + "," + (result.isError ? "true" : "false") + "," +
       mjson::Quote( name + (result.isError ? " failed" : "") ) + "," +
       mjson::Quote( "<pre>" + mdlite::Escape( shownArgs ) + "\n\n\u2192 " + mdlite::Escape( shownText ) + "</pre>" ) + "," +
       mjson::Quote( result.imageBase64.empty() ? std::string()
                     : "<img class=\"preview\" alt=\"preview\" src=\"data:image/jpeg;base64," + result.imageBase64 + "\">" ) + ")" );
   if ( result.text.size() > 20000 )
      result.text = result.text.substr( 0, 20000 ) + "... (truncated)";
   return result;
}

// ----------------------------------------------------------------------------
// AcpClient::Host

void AstroagentInterface::Send( const std::string& line )
{
   if ( m_process != nullptr && m_process->IsRunning() )
      m_process->Write( IsoString( line.c_str() ) );
}

void AstroagentInterface::OnReady( const std::string& )
{
   if ( m_resumeExpected && !m_acp->AgentCanLoadSessions() )
      AddNote( Agent().label + " cannot resume a conversation: a new one has started. A processing resumes from "
               "its project's state, whatever the conversation." );
   m_resumeExpected = false;
   m_displayedSession = m_acp->SessionId();
   HideIcons();
   if ( !m_projectObject.empty() )   // a project conversation resumed, or a new one after a failed resume
      astroagent::RecordSession( WbppPathsNow().stateRoot, m_projectObject, Agent().label, m_acp->SessionId() );
   if ( !m_heldPrompt.empty() )
   {
      std::string p;
      p.swap( m_heldPrompt );
      SendPrompt( p, m_heldAutomatic );
      return;
   }
   if ( !m_acp->IsBusy() )
      Status( "ready" );
}

// The sessions of the earlier versions (PixInsight settings, Session/<agent label>): no longer used, removed.
static void ForgetSettingsSessions( const astroagent::AgentConfig& agents )
{
   for ( const astroagent::AgentDef& a : agents.agents )
   {
      IsoString key = "Session/";
      for ( char c : a.label )
         if ( (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') )
            key += c;
      Settings::Remove( key );
   }
}

void AstroagentInterface::ImageCreated( const View& view )
{
   if ( m_shutDown || !view.IsMainView() )
      return;
   try
   {
      if ( view.HasProperty( "Astroagent:Object" ) )
      {
         std::string o = view.PropertyValue( "Astroagent:Object" ).ToString().ToUTF8().c_str();
         if ( astroagent::ValidObjectName( o ) )
            m_loadedObjects.insert( o );
      }
   }
   catch ( ... )
   {
   }
}

// Images of an object's project appeared (File > Load Project, or its working files opened). Unless this conversation
// is already that object's, offer once to resume the object's own conversation.
void AstroagentInterface::OfferLoadedProject()
{
   // Not before the card of the panel's opening (OfferResume): the images PixInsight restores at startup appear before
   // the page is ready, and the objects that card offers are not offered twice.
   if ( !m_autoResumeTried || m_loadedObjects.empty() || m_agents.agents.empty() || m_acp == nullptr ||
        m_acp->GetState() == astroagent::AcpClient::Prompting || (m_mcp && m_mcp->ActiveJob().id != 0) )
      return;
   std::set<std::string> loaded;
   loaded.swap( m_loadedObjects );
   std::vector<astroagent::ObjectSession> list;
   for ( const std::string& o : loaded )
   {
      if ( o == m_projectObject || m_offeredObjects.count( o ) )
         continue;
      m_offeredObjects.insert( o );
      if ( list.empty() )
         list = astroagent::ListSessions( WbppPathsNow().stateRoot, Agent().label );
      for ( const astroagent::ObjectSession& s : list )
         if ( s.object == o && s.sessionId != m_displayedSession )
            Js( "resumeChoices([{\"object\":" + mjson::Quote( s.object ) + ",\"session\":" + mjson::Quote( s.sessionId ) +
                ",\"stage\":" + std::to_string( s.lastStageDone ) + ",\"saved\":" + mjson::Quote( s.saved ) + "}]," +
                mjson::Quote( Agent().label ) + ",true)" );
   }
}

// A conversation is resumed through a project of the workspace only: the objects whose state records a session with
// this agent. Offered once, when the panel first opens; nothing if the workspace has none (or was deleted).
void AstroagentInterface::OfferResume()
{
   if ( m_agents.agents.empty() )
      return;
   ForgetSettingsSessions( m_agents );
   std::vector<astroagent::ObjectSession> list = astroagent::ListSessions( WbppPathsNow().stateRoot, Agent().label );
   if ( list.empty() )
      return;
   std::string items = "[";
   for ( size_t i = 0; i < list.size() && i < 4; ++i )
   {
      // Offered here, so not again by OfferLoadedProject when PixInsight shows the project's images (restored at
      // startup, or the views of the project still open).
      m_offeredObjects.insert( list[i].object );
      items += std::string( i ? "," : "" ) + "{\"object\":" + mjson::Quote( list[i].object ) + ",\"session\":" +
               mjson::Quote( list[i].sessionId ) + ",\"stage\":" + std::to_string( list[i].lastStageDone ) +
               ",\"saved\":" + mjson::Quote( list[i].saved ) + "}";
   }
   Js( "resumeChoices(" + items + "]," + mjson::Quote( Agent().label ) + ")" );
}

bool AstroagentInterface::ReplayDrawn()
{
   if ( !m_acp->Replaying() )
      return true;
   if ( !m_replayShown )
      return false;
   if ( !m_replayCleared )
   {
      // The first replayed update: the page shows another conversation (or none); it gives way to this one.
      m_replayCleared = true;
      Js( "clearAll()" );
      m_toolTitles.clear();
      m_turnText.clear();
   }
   return true;
}

// What the panel sent, as the agent replays it: the instructions, the PixInsight context, then what the user typed
// or what the panel said (a job's result...).
static std::string ReplayedPrompt( std::string t, bool& automatic )
{
   auto dropBlock = [&t]( const std::string& open, const std::string& close )
   {
      if ( t.compare( 0, open.size(), open ) != 0 )
         return;
      size_t end = t.find( close );
      if ( end == std::string::npos )
         return;
      t.erase( 0, end + close.size() );
      size_t start = t.find_first_not_of( "\r\n" );
      t.erase( 0, start == std::string::npos ? t.size() : start );
   };
   dropBlock( "[Astroagent panel]\n", "[/Astroagent panel]" );
   dropBlock( "[PixInsight context]", "[/PixInsight context]" );
   automatic = t.compare( 0, 18, "[Astroagent panel]" ) == 0;
   return t;
}

void AstroagentInterface::OnUserText( const std::string& text )
{
   if ( !ReplayDrawn() )
      return;
   if ( !m_turnText.empty() )
   {
      m_turnText.clear();
      Js( "closeAgent()" );
   }
   m_replayAsk.clear();   // answered
   bool automatic = false;
   std::string prompt = ReplayedPrompt( text, automatic );
   if ( prompt.find_first_not_of( " \t\r\n" ) == std::string::npos )
      return;
   if ( automatic )
      Add( "<details class=\"action\"><summary>Message from the panel</summary><pre>" + mdlite::Escape( prompt ) +
           "</pre></details>" );
   else
      Add( "<div class=\"msg user\">" + mdlite::Escape( prompt ) + "</div>" );
}

void AstroagentInterface::OnToolInput( const std::string& id, const std::string& rawInputJSON )
{
   // A replayed choice box: shown again at the end of the replay if the conversation stopped on it.
   if ( !m_acp->Replaying() || !m_replayShown || m_toolTitles[id].find( "ask_user" ) == std::string::npos )
      return;
   mjson::Value v;
   if ( mjson::Parse( rawInputJSON, v ) && v["questions"].IsArray() )
      m_replayAsk = mjson::Dump( v["questions"] );
}

void AstroagentInterface::OnResumed( bool ok, const std::string& why )
{
   if ( !ok )
   {
      AddNote( "The last conversation could not be resumed (" + why + "): a new one has started." );
      return;
   }
   if ( !m_turnText.empty() )
   {
      m_turnText.clear();
      Js( "closeAgent()" );
   }
   Js( "sealTools()" );   // replayed lines never get details
   if ( m_replayShown && !m_replayAsk.empty() )
      Js( "askUser(" + m_replayAsk + ")" );
   m_replayAsk.clear();
   AddNote( "Conversation resumed with " + Agent().label + ". New conversation starts another." );
   if ( !m_projectObject.empty() )
      Js( "snapshotLog()" );
}

void AstroagentInterface::OnText( const std::string& chunk )
{
   if ( !ReplayDrawn() )
      return;
   m_turnText += chunk;
   Js( "agentText(" + mjson::Quote( mdlite::ToHTML( m_turnText ) ) + ")" );
   if ( !m_thought.empty() )   // it speaks now: its reasoning so far is no longer what it is doing
   {
      m_thought.clear();
      m_thoughtDirty = true;
   }
}

void AstroagentInterface::OnNotice( const std::string& text )
{
   AddNote( text );
}

void AstroagentInterface::OnThought( const std::string& chunk )
{
   if ( m_acp->Replaying() )
      return;
   m_thought += chunk;
   if ( m_thought.size() > 2000 )
   {
      size_t cut = m_thought.size() - 1500;
      while ( cut < m_thought.size() && (static_cast<unsigned char>( m_thought[cut] ) & 0xC0) == 0x80 )
         ++cut;   // not inside a UTF-8 character
      m_thought.erase( 0, cut );
   }
   m_thoughtDirty = true;
   Status( "thinking \u00b7 " + std::to_string( int( m_clock() ) ) + " s", "busy" );
}

void AstroagentInterface::OnToolCall( const std::string& id, const std::string& title, const std::string& status )
{
   if ( !ReplayDrawn() )
      return;
   std::string& t = m_toolTitles[id];
   if ( !title.empty() )
      t = title;
   if ( !m_turnText.empty() )
   {
      m_turnText.clear();
      Js( "closeAgent()" );
   }
   Js( "toolCall(" + mjson::Quote( id ) + "," + mjson::Quote( t ) + "," + mjson::Quote( status ) + ")" );
}

void AstroagentInterface::OnPermission( long long requestId, const std::string& title,
                                        const std::vector<astroagent::PermissionOption>& options )
{
   std::string opts = "[";
   for ( size_t i = 0; i < options.size(); ++i )
      opts += (i ? "," : "") + std::string( "{\"id\":" ) + mjson::Quote( options[i].id ) + ",\"name\":" +
              mjson::Quote( options[i].name ) + ",\"kind\":" + mjson::Quote( options[i].kind ) + "}";
   opts += "]";
   Js( "permission(" + std::to_string( requestId ) + "," + mjson::Quote( title ) + "," + opts + ")" );
   Status( "waiting for you", "busy" );
}

void AstroagentInterface::EndWait()
{
   if ( m_waitFrom >= 0 )
      m_turnWait += std::max( 0.0, m_clock() - m_waitFrom );
   m_waitFrom = -1;
}

// The turn's work (the agent and PixInsight working) goes to the object's state, for the processing time.
void AstroagentInterface::RecordTurnWork()
{
   EndWait();
   m_unassignedWork += std::max( 0.0, m_clock() - m_turnWait );
   ++m_unassignedTurns;
   m_turnWait = 0;
   if ( m_projectObject.empty() )
      return;
   astroagent::AddWorkTime( WbppPathsNow().stateRoot, m_projectObject, m_unassignedWork, m_unassignedTurns );
   m_unassignedWork = 0;
   m_unassignedTurns = 0;
}

void AstroagentInterface::OnTurnEnd( const std::string& stopReason )
{
   m_turnText.clear();
   m_wakeWebView = true;   // the user reads now: make sure the page shows the end of the turn
   if ( !m_acp->Replaying() )
      RecordTurnWork();
   // After the first answer: if the agent never connected to the tools, say how to give them.
   if ( !m_toolHintShown && m_mcp->Connections() == m_connectionsAtStart )
   {
      m_toolHintShown = true;
      std::string hint = Agent().toolHint;
      AddNote( std::string( Agent().label.c_str() ) + " did not connect to Astroagent's tools" +
               (hint.empty() ? std::string( "." ) : ": " + hint + "."), true );
   }
   Js( "closeAgent()" );
   SetBusy( false );
   if ( !m_projectObject.empty() )
      Js( "snapshotLog()" );   // the session, kept with the object (archive_project)
   if ( stopReason == "cancelled" )
      Status( "stopped" );
   else if ( stopReason == "error" )
      Status( "error", "error" );
   else
   {
      char done[64];
      snprintf( done, sizeof done, "done in %.1f s", m_clock() );
      Status( done );
   }
}

void AstroagentInterface::OnError( const std::string& message )
{
   AddNote( message, true );
   if ( m_acp->GetState() == astroagent::AcpClient::Failed )
   {
      m_heldPrompt.clear();
      SetBusy( false );
      Status( "error", "error" );
   }
}

// ----------------------------------------------------------------------------

std::string AstroagentInterface::RunPJSR( const std::string& code, const astroagent::JobContext* job,
                                          const std::string& header )
{
   String dir = File::SystemTempDirectory();
   String script = dir + "/astroagent-action.js";
   String result = dir + "/astroagent-action.txt";
   // The code goes in a file of its own, read and evaluated by the script: PixInsight runs a script's source
   // through its preprocessor, which broke on the tool library embedded as a string literal.
   String source = dir + "/astroagent-action-code.js";
   // mcpProgress(text) and mcpCancelRequested(): a job's progress text and cancel flag, through the job's files.
   // processEvents() keeps PixInsight (and its Pause/Abort) responsive.
   std::string jobFns = job == nullptr ?
      "function mcpCancelRequested() { return false; }\n"
      "function mcpProgress(text) { CoreApplication.processEvents(); }\n" :
      "function mcpCancelRequested() { return File.exists(" + mjson::Quote( job->cancelPath ) + "); }\n"
      "function mcpProgress(text) {\n"
      "  try { File.writeTextFile(" + mjson::Quote( job->progressPath ) + ", String(text)); } catch (e) {}\n"
      "  CoreApplication.processEvents();\n"
      "  if (mcpCancelRequested()) throw new Error('MCP_CANCELLED: cancel_job was called');\n"
      "}\n";
   std::string js =
      "#engine v8\n" + header + jobFns +
      "var __aa_r;\n"
      "try {\n"
      "  __aa_r = eval(File.readTextFile(" + mjson::Quote( source.ToUTF8().c_str() ) + "));\n"
      "  __aa_r = (typeof __aa_r == 'object' && __aa_r !== null) ? JSON.stringify(__aa_r) : String(__aa_r);\n"
      "} catch (e) { __aa_r = 'Error: ' + e; }\n"
      "File.writeTextFile(" + mjson::Quote( result.ToUTF8().c_str() ) + ", __aa_r);\n";
   try
   {
      if ( File::Exists( result ) )
         File::Remove( result );
      File::WriteTextFile( source, IsoString( code.c_str() ) );
      File::WriteTextFile( script, IsoString( js.c_str() ) );
      Console().ExecuteScript( script );
      if ( !File::Exists( result ) )
         return "Error: the script wrote no result (see the Process Console)";
      IsoString r = File::ReadTextFile( result );
      return std::string( r.c_str() );
   }
   catch ( Exception& x )
   {
      return "Error: " + std::string( x.Message().ToUTF8().c_str() );
   }
   catch ( ... )
   {
      return "Error: the script failed";
   }
}

// ----------------------------------------------------------------------------

void AstroagentInterface::StopAgent()
{
   if ( m_acp && m_acp->GetState() == astroagent::AcpClient::Prompting )
      m_acp->Cancel();
}

void AstroagentInterface::e_Click( Button& sender, bool /*checked*/ )
{
   if ( sender == GUI->Quit_PushButton )
   {
      StopAgent();
      Hide();
   }
   else if ( sender == GUI->Help_PushButton )
      ShowHelp();
   else if ( sender == GUI->Sessions_PushButton )
      ShowSessions();
   else if ( sender == GUI->Settings_PushButton )
      OpenSettings();
   else if ( sender == GUI->New_PushButton )
   {
      Js( "clearAll()" );
      m_toolTitles.clear();
      m_firstPrompt = true;
      if ( m_mcp )
         m_mcp->TakeUncollectedResults();   // the old conversation's jobs: not sent to the new one
      m_heldPrompt.clear();
      m_displayedSession.clear();         // not resumed; a project records the new one when it is processed
      m_unassignedWork = 0;
      m_unassignedTurns = 0;
      m_projectObject.clear();
      m_projectDirty = false;
      ResetApproval();
      if ( m_process->IsRunning() )
         m_acp->NewSession();
      IdleStatus();
   }
}

void AstroagentInterface::SendPrompt( const std::string& prompt, bool automatic )
{
   if ( m_acp == nullptr || m_acp->GetState() == astroagent::AcpClient::Prompting )
      return;
   if ( prompt.find_first_not_of( " \t\r\n" ) == std::string::npos )
      return;
   if ( !StartAgent() )
      return;
   if ( m_acp->GetState() == astroagent::AcpClient::Starting )
   {
      // Starting or resuming (its replay may redraw the page): sent from OnReady().
      if ( m_heldPrompt.empty() )
      {
         m_heldPrompt = prompt;
         m_heldAutomatic = automatic;
      }
      return;
   }
   if ( automatic )
      Add( "<details class=\"action\"><summary>Message from the panel</summary><pre>" + mdlite::Escape( prompt ) +
           "</pre></details>" );
   else
      Add( "<div class=\"msg user\">" + mdlite::Escape( prompt ) + "</div>" );
   // Shown folded, so the user sees exactly what the agent was told about PixInsight.
   std::string context = PixInsightContext();
   Add( "<details class=\"action\"><summary>PixInsight context sent</summary><pre>" + mdlite::Escape( context ) +
        "</pre></details>" );
   std::string text = context + prompt;
   Js( "sealTools()" );   // this turn's tool details go to this turn's lines only
   if ( m_firstPrompt )
      text = std::string( "[Astroagent panel]\n" ) + PANEL_INSTRUCTIONS + "\n[/Astroagent panel]\n\n" + text;
   m_turnText.clear();
   if ( !m_acp->Prompt( text ) )
   {
      AddNote( "The agent is not ready.", true );
      return;
   }
   m_firstPrompt = false;
   m_clock.Reset();
   m_turnWait = 0;
   m_waitFrom = -1;
   SetBusy( true );
   if ( m_acp->GetState() == astroagent::AcpClient::Prompting )
      Status( "thinking", "busy" );
}

// The page queues what the user does in the composer; the module collects the queue here, a few times a second.
// The same timer runs the tool calls the agent made through the MCP server, on the GUI thread.
// The panel shaded (collapsed to its title bar) or hidden, then shown again: Qt WebEngine can keep a frozen page
// that no longer scrolls or takes input until the panel is resized. The next two timer ticks shrink the panel by one
// pixel and restore it (hiding and showing the web view instead sent the conversation back to its top). The page
// also froze while the panel stayed in view, after tools that kept the GUI thread for seconds (a 5.8 GB archive,
// copying the finals): the same two ticks run after such a tool, when a job ends and when the agent's turn ends.
void AstroagentInterface::e_Shown( Control& )
{
   m_panelHidden = false;
   m_wakeWebView = true;
}

void AstroagentInterface::e_Hidden( Control& )
{
   m_panelHidden = true;
}

bool AstroagentInterface::e_FetchData( NetworkTransfer&, const void* buffer, fsize_type size )
{
   if ( m_fetched.size() + size_t( size ) > FETCH_LIMIT )
      return false;   // stops the transfer: more than fetch_url returns anyway
   m_fetched.append( static_cast<const char*>( buffer ), size_t( size ) );
   return true;
}

// fetch_url's text: HTML without its scripts, styles and tags, entities decoded, blank runs collapsed.
std::string AstroagentInterface::PlainText( const std::string& body, const std::string& type )
{
   std::string lower = type;
   for ( char& ch : lower )
      ch = char( std::tolower( static_cast<unsigned char>( ch ) ) );
   bool html = lower.find( "html" ) != std::string::npos ||
               (lower.empty() && body.find( "<html" ) != std::string::npos);
   if ( !html )
      return body;
   std::string out;
   out.reserve( body.size() / 2 );
   size_t i = 0;
   auto startsWith = [&]( size_t at, const char* tag )
   {
      for ( size_t k = 0; tag[k]; ++k )
         if ( at + k >= body.size() || std::tolower( static_cast<unsigned char>( body[at + k] ) ) != tag[k] )
            return false;
      return true;
   };
   while ( i < body.size() )
   {
      if ( body[i] == '<' )
      {
         const char* skipTo = startsWith( i, "<script" ) ? "</script" : startsWith( i, "<style" ) ? "</style" :
                              startsWith( i, "<!--" ) ? "-->" : nullptr;
         if ( skipTo != nullptr )
         {
            size_t j = i + 1;
            while ( j < body.size() && !startsWith( j, skipTo ) )
               ++j;
            i = j;
         }
         bool block = startsWith( i, "<p" ) || startsWith( i, "<br" ) || startsWith( i, "<div" ) || startsWith( i, "<li" ) ||
                      startsWith( i, "<tr" ) || startsWith( i, "<h" ) || startsWith( i, "</p" ) || startsWith( i, "</div" ) ||
                      startsWith( i, "</tr" ) || startsWith( i, "</h" ) || startsWith( i, "<td" ) || startsWith( i, "<th" );
         size_t end = body.find( '>', i );
         i = end == std::string::npos ? body.size() : end + 1;
         out += block ? '\n' : ' ';
         continue;
      }
      if ( body[i] == '&' )
      {
         static const std::pair<const char*, const char*> entities[] = {
            { "&amp;", "&" }, { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&#39;", "'" }, { "&apos;", "'" },
            { "&nbsp;", " " }, { "&deg;", "\u00b0" }, { "&micro;", "\u00b5" }, { "&times;", "\u00d7" } };
         bool done = false;
         for ( const auto& e : entities )
            if ( body.compare( i, std::strlen( e.first ), e.first ) == 0 )
            {
               out += e.second;
               i += std::strlen( e.first );
               done = true;
               break;
            }
         if ( done )
            continue;
      }
      out += body[i++];
   }
   // Collapse blanks: one space inside a line, at most one empty line.
   std::string text;
   text.reserve( out.size() );
   int newlines = 0;
   bool space = false;
   for ( char ch : out )
   {
      if ( ch == '\r' || ch == '\t' || ch == ' ' )
      {
         space = true;
         continue;
      }
      if ( ch == '\n' )
      {
         ++newlines;
         space = false;
         continue;
      }
      if ( newlines > 0 && !text.empty() )
         text += newlines > 1 ? "\n\n" : "\n";
      else if ( space && !text.empty() )
         text += ' ';
      newlines = 0;
      space = false;
      text += ch;
   }
   return text;
}

void AstroagentInterface::e_Resized( Control&, int, int newHeight, int, int oldHeight )
{
   if ( m_wakeStep == 0 && oldHeight < 120 && newHeight >= 120 )   // unshaded
      m_wakeWebView = true;
}

// The last sentence or so of the agent's reasoning, on one line, without markdown emphasis.
static std::string ThoughtLine( const std::string& thought )
{
   std::string t;
   bool space = false;
   for ( char ch : thought )
   {
      if ( ch == '*' || ch == '`' || ch == '#' )
         continue;
      if ( ch == '\n' || ch == '\r' || ch == '\t' || ch == ' ' )
      {
         space = !t.empty();
         continue;
      }
      if ( space )
         t += ' ';
      space = false;
      t += ch;
   }
   if ( t.size() > 220 )
   {
      size_t cut = t.size() - 200;
      while ( cut < t.size() && (static_cast<unsigned char>( t[cut] ) & 0xC0) == 0x80 )
         ++cut;
      size_t word = t.find( ' ', cut );
      t = "\u2026" + t.substr( word != std::string::npos && word < cut + 30 ? word + 1 : cut );
   }
   return t;
}

void AstroagentInterface::e_Timer( Timer& )
{
   if ( m_shutDown )
      return;
   if ( GUI == nullptr )
      return;
   if ( m_wakeStep > 0 )   // second tick: back to the size the user chose
   {
      m_wakeStep = 0;
      m_wakeWebView = false;
      Resize( Width(), Height() + 1 );
   }
   else if ( m_wakeWebView && IsVisible() && Height() >= 120 )
   {
      m_wakeStep = 1;
      Resize( Width(), Height() - 1 );
   }
   if ( m_statusBusy )
      ShowStatus();   // the dots and the seconds move
   if ( InJob() || m_savingProject )
   {
      // Nested inside a running job or a project save: does nothing (both process events).
      return;
   }
   FlushDeferred();
   if ( m_thoughtDirty && m_pageReady )
   {
      m_thoughtDirty = false;
      const std::string line = ThoughtLine( m_thought );
      GUI->Status_Label.SetToolTip( line.empty() ? String() :
                                    "<p>" + String::UTF8ToUTF16( mdlite::Escape( line ).c_str() ) + "</p>" );
   }
   if ( m_mcp )
   {
      // A job queued: announce it before ProcessPending() starts it (and keeps the GUI thread until it ends).
      astroagent::JobSnapshot q = m_mcp->ActiveJob();
      if ( q.id != 0 && q.id != m_shownJob )
      {
         AddNote( q.tool == "run_wbpp" ?
                  "Job " + std::to_string( q.id ) + " started: WBPP. Its window shows the progress and its Cancel button "
                  "stops it; PixInsight is busy until it ends, then the agent carries on." :
                  "Job " + std::to_string( q.id ) + " started: " + q.tool + " (the stop button cancels it)." );
         Status( "job " + std::to_string( q.id ) + " \u00B7 " + q.tool, "busy" );
         m_shownJob = q.id;
      }
      for ( const astroagent::ApprovalRequest& r : m_mcp->TakeApprovalRequests() )
      {
         Js( "approval(" + std::to_string( r.id ) + "," + mjson::Quote( r.tool ) + "," + mjson::Quote( r.code ) + ")" );
         if ( m_waitFrom < 0 )
            m_waitFrom = m_clock();   // the user's time, not the processing's
         Status( "waiting for you", "busy" );
      }
      auto busyFrom = std::chrono::steady_clock::now();
      m_mcp->ProcessPending();
      SaveProjectIfDirty();
      if ( std::chrono::steady_clock::now() - busyFrom > std::chrono::milliseconds( 1500 ) )
         m_wakeWebView = true;   // the GUI thread was held: the page may have stopped drawing
      WatchJobs();
      OfferLoadedProject();
      if ( m_shownJob != 0 && m_mcp->ActiveJob().id == 0 )
      {
         m_shownJob = 0;
         m_wakeWebView = true;
         FlushDeferred();
         if ( m_acp->IsBusy() )
            Status( "thinking", "busy" );
         else
            Status( "ready" );
      }
   }
   if ( m_pageReady && !m_panelHidden && (!m_pollPending || ++m_pollWait > 20) )
   {
      m_pollPending = true;   // until its result comes back (or 3 s, a result lost)
      m_pollWait = 0;
      GUI->Log_WebView.EvaluateScript( "takeOutbox()" );
   }
}

// After a stage done, once the agent is idle and no job runs: PixInsight's project command saves every open image
// (with its processing history and previews) and the process icons to {output}/<OBJECT>/pixinsight/<OBJECT>.pxiproject.
// Replaced at each save (the project is the current one after the first). Process interfaces are not stored: loading
// the project must not touch the panel.
void AstroagentInterface::SaveProjectIfDirty( bool now )
{
   if ( !m_projectDirty || !m_mcp || m_acp == nullptr || m_mcp->ActiveJob().id != 0 ||
        (!now && (m_acp->IsBusy() || m_mcp->Executing())) )
      return;
   m_projectDirty = false;
   const bool stageDone = m_stageDone;
   m_stageDone = false;
   astroagent::WbppPaths paths = WbppPathsNow();
   std::string path = astroagent::ProjectFilePath( paths.outputRoot, m_projectObject );
   if ( m_projectStage < 0 )   // a resumed project: its last stage done, from its state
      for ( const astroagent::ObjectSession& s : astroagent::ListSessions( paths.stateRoot, Agent().label ) )
         if ( s.object == m_projectObject )
            m_projectStage = s.lastStageDone;
   if ( path.empty() || path.find( '"' ) != std::string::npos )
      return;
   namespace fs = std::filesystem;
   std::error_code ec;
   const fs::path dir( std::u8string( path.begin(), path.end() ) );   // UTF-8 on every platform
   fs::create_directories( dir.parent_path(), ec );
   auto newestXosm = [&]() {
      fs::file_time_type t = fs::file_time_type::min();
      for ( const auto& e : fs::directory_iterator( dir, ec ) )
         if ( e.path().extension() == ".xosm" )
            t = std::max( t, e.last_write_time( ec ) );
      return t;
   };
   fs::file_time_type before = newestXosm();
   Status( "saving the PixInsight project", "busy" );
   auto t0 = std::chrono::steady_clock::now();
   // The author (Settings), a description and the documentation page, built from the object's state.
   std::string author = m_settings.author;
   for ( char& c : author )
      if ( c == '"' || c == '\n' || c == '\r' )
         c = c == '"' ? '\'' : ' ';
   astroagent::ProjectDoc doc = astroagent::BuildProjectDoc( paths.stateRoot, WorkspaceDir().ToUTF8().c_str(),
                                                             m_projectObject, author );
   // Every image of the project carries the object's name: loading the project later tells the panel which it is.
   try
   {
      for ( ImageWindow& w : ImageWindow::AllWindows() )
         w.MainView().SetStorablePermanentPropertyValue( "Astroagent:Object",
                                                         String::UTF8ToUTF16( m_projectObject.c_str() ), false );
   }
   catch ( ... )
   {
   }
   // The description's lines are separated by U+2028; whether PixInsight keeps that character is checked on the
   // first save (in the saved project), and the parts are joined on one line if not.
   auto commandWith = [&]( const std::string& description ) {
      std::string command = "project save --force --images --previews --icons --no-interfaces";
      if ( !author.empty() )
         command += " -a \"" + author + "\"";
      if ( doc.error.empty() && doc.dir.find( '"' ) == std::string::npos )
         command += " -d \"" + description + "\" --documentation=\"" + doc.dir + "\"";
      return command + " \"" + path + "\"";
   };
   const bool tryLines = m_descriptionLines != 0 && doc.error.empty();
   std::string command = commandWith( tryLines ? doc.description : doc.descriptionLine );
   m_savingProject = true;
   // The comparison image is not part of the project: closed for the save, built again after it.
   const std::vector<std::string> compareViews = m_compareViews, compareLabels = m_compareLabels;
   const bool rebuildCompare = !compareViews.empty() && CloseCompare();
   // Hidden views are saved as they are: the project records each window's visibility (visible="false").
   for ( auto it = m_hiddenViews.begin(); it != m_hiddenViews.end(); )
      it = WindowOf( *it ).IsNull() ? m_hiddenViews.erase( it ) : std::next( it );
   auto run = [&]( const std::string& cmd ) {
      try
      {
         Console().ExecuteCommand( String::UTF8ToUTF16( cmd.c_str() ) );
      }
      catch ( ... )
      {
      }
   };
   run( command );
   if ( tryLines && m_descriptionLines < 0 )
   {
      // The saved project's description holds the line separators, or the description is saved again on one line.
      std::string xosm, desc;
      {
         std::ifstream in( fs::path( std::u8string( path.begin(), path.end() ) ) / "project.xosm", std::ios::binary );
         std::stringstream ss;
         ss << in.rdbuf();
         xosm = ss.str();
      }
      size_t a = xosm.find( "<description>" ), b = xosm.find( "</description>" );
      if ( a != std::string::npos && b != std::string::npos && b > a )
         desc = xosm.substr( a + 13, b - a - 13 );
      const bool kept = newestXosm() > before && desc.find( "Documentation:" ) != std::string::npos &&
                        (desc.find( astroagent::LINE_SEPARATOR ) != std::string::npos ||
                         desc.find( "&#8232;" ) != std::string::npos || desc.find( "&#x2028;" ) != std::string::npos ||
                         desc.find( "&#X2028;" ) != std::string::npos);
      m_descriptionLines = kept ? 1 : 0;
      if ( !kept )
         run( commandWith( doc.descriptionLine ) );
   }
   if ( m_settings.tidyWorkspace )
      Console().Hide();
   if ( rebuildCompare )
      try
      {
         BuildCompare( compareViews, compareLabels );
      }
      catch ( ... )
      {
      }
   m_savingProject = false;
   int secs = int( std::chrono::duration_cast<std::chrono::seconds>( std::chrono::steady_clock::now() - t0 ).count() );
   if ( newestXosm() > before )
   {
      astroagent::RecordProjectFile( paths.stateRoot, m_projectObject, path, m_projectStage );
      AddNote( "PixInsight project saved (" +
               (stageDone ? "stage " + std::to_string( m_projectStage )
                          : "work after stage " + std::to_string( std::max( m_projectStage, 0 ) )) +
               ", " + std::to_string( secs ) + " s): " + path );
   }
   else
      AddNote( "The PixInsight project could not be saved to " + path + " (the Process Console says why; PixInsight's "
               "project command needs version 1.9.6 or later).", true );
   Status( "ready" );
}

// A job ended and the agent did not collect its result with job_status (it ended its turn after starting the job, as
// told): once the agent is idle, the panel sends the result as a message, which starts the agent's next turn.
void AstroagentInterface::WatchJobs()
{
   if ( !m_mcp || m_acp == nullptr || m_acp->IsBusy() || !m_process->IsRunning() || m_mcp->ActiveJob().id != 0 )
      return;
   std::vector<astroagent::EndedJob> ended = m_mcp->TakeUncollectedResults();
   if ( ended.empty() )
      return;
   std::string n = "[Astroagent panel]";
   bool failed = false;
   for ( const astroagent::EndedJob& j : ended )
   {
      failed = failed || j.state == "failed";
      std::string text = j.result.text.size() > 20000 ? j.result.text.substr( 0, 20000 ) + "\n[cut at 20000 characters]"
                                                      : j.result.text;
      n += "\nJob " + std::to_string( j.id ) + " (" + j.tool + ") has ended: " + j.state + " after " +
           std::to_string( j.elapsedSec / 60 ) + " min " + std::to_string( j.elapsedSec % 60 ) + " s.\n" + text +
           (j.result.imageBase64.empty() ? "" : "\n[It returned an image: job_status with job_id " +
                                                std::to_string( j.id ) + " shows it.]") + "\n";
   }
   n += "\nCarry on with the processing from where it stands" +
        std::string( failed ? " (tell the user what went wrong)." : "." );
   SendPrompt( n, true );
}

// What handlers deferred while a job ran: the page calls, the agent's output, the composer's queue.
void AstroagentInterface::FlushDeferred()
{
   if ( InJob() )
      return;
   if ( m_pageReady && !m_panelHidden && !m_pendingJS.empty() )
   {
      std::vector<std::string> calls;
      calls.swap( m_pendingJS );
      for ( const std::string& call : calls )
         GUI->Log_WebView.EvaluateScript( String::UTF8ToUTF16( call.c_str() ) );
   }
   if ( !m_deferredStdout.empty() )
   {
      std::string out;
      out.swap( m_deferredStdout );
      m_acp->Feed( out );
   }
   if ( !m_deferredOutbox.empty() )
   {
      std::vector<std::string> queues;
      queues.swap( m_deferredOutbox );
      for ( const std::string& q : queues )
         HandleOutbox( q );
   }
}

void AstroagentInterface::e_ScriptResult( WebView&, const Variant& result )
{
   if ( m_shutDown )
      return;
   if ( !result.IsString() )
      return;   // the results of add(), setBusy()... are undefined
   std::string json( result.ToString().ToUTF8().c_str() );
   if ( !json.empty() && json[0] == '[' )
      m_pollPending = false;   // takeOutbox's answer
   if ( InJob() )
      m_deferredOutbox.push_back( json );
   else
      HandleOutbox( json );
}

void AstroagentInterface::HandleOutbox( const std::string& json )
{
   if ( json.empty() || json[0] != '[' || json == "[]" )
      return;
   mjson::Value queue;
   if ( !mjson::Parse( json, queue ) )
      return;
   for ( const mjson::Value& e : queue.a )
      if ( e["t"].s == "send" )
         SendPrompt( e["text"].s );
      else if ( e["t"].s == "log" )
         WriteSessionSnapshot( e["html"].s );
      else if ( e["t"].s == "stop" )
      {
         if ( m_mcp && m_mcp->CancelActiveJob() )
            AddNote( "Stopping the running job." );
         if ( m_mcp )
            m_mcp->DeclineAllApprovals();
         Js( "closeApprovals()" );
         StopAgent();
      }
      else if ( e["t"].s == "approve" )
      {
         EndWait();
         const std::string& c = e["choice"].s;
         if ( c == "always" )
         {
            m_pjsrAllowed = true;
            UpdateApproval();
         }
         if ( m_mcp && !m_mcp->Decide( int( e["id"].n ), c == "once" || c == "always" ) )
            AddNote( "That request was no longer waiting (stopped or timed out): nothing ran." );
         Status( "thinking", "busy" );
      }
      else if ( e["t"].s == "resume" )
      {
         // The user chose a project conversation to resume (resumeChoices). Another conversation running: its agent
         // stops first, and e_Finished starts the chosen one.
         if ( !astroagent::ValidObjectName( e["object"].s ) || e["session"].s.empty() )
            continue;
         if ( m_acp->GetState() == astroagent::AcpClient::Prompting || (m_mcp && m_mcp->ActiveJob().id != 0) )
         {
            AddNote( "The agent is working: wait for it or stop it, then resume " + e["object"].s + " again." );
            m_offeredObjects.erase( e["object"].s );
            continue;
         }
         m_chosenResume = e["session"].s;
         m_projectObject = e["object"].s;
         m_projectDirty = false;
         m_heldPrompt.clear();
         if ( m_process->IsRunning() )
            StopProcess();
         else
            StartAgent();
      }
      else if ( e["t"].s == "forget" )
      {
         // From the Sessions page: the link to that conversation goes; the page shows the list again.
         if ( astroagent::ValidObjectName( e["object"].s ) &&
              astroagent::ForgetSession( WbppPathsNow().stateRoot, e["object"].s, e["agent"].s, e["session"].s ) )
         {
            m_offeredObjects.insert( e["object"].s );   // not offered again when its project is loaded
            AddNote( "Forgot the conversation with " + e["agent"].s + " about " + e["object"].s + " (its state, project "
                     "and images stay)." );
         }
         ShowSessions();
      }
      else if ( e["t"].s == "perm" )
      {
         m_acp->AnswerPermission( (long long)e["id"].n, e["option"].s );
         Status( "thinking", "busy" );
      }
}

void AstroagentInterface::e_Stdout( ExternalProcess& )
{
   if ( m_shutDown )
      return;
   ByteArray b = m_process->StandardOutput();
   std::string out( reinterpret_cast<const char*>( b.Begin() ), b.Length() );
   if ( InJob() )
   {
      m_deferredStdout += out;   // fed to the ACP client once the job has ended
      return;
   }
   m_acp->Feed( out );
   if ( m_acp->GetState() == astroagent::AcpClient::Prompting )
      Status( "thinking \u00b7 " + std::to_string( int( m_clock() ) ) + " s", "busy" );
}

// Adapters log to stderr: kept, not shown, unless the agent stops.
void AstroagentInterface::e_Stderr( ExternalProcess& )
{
   ByteArray b = m_process->StandardError();
   m_stderrTail.append( reinterpret_cast<const char*>( b.Begin() ), b.Length() );
   if ( m_stderrTail.size() > 2000 )
      m_stderrTail.erase( 0, m_stderrTail.size() - 2000 );
}

void AstroagentInterface::e_Finished( ExternalProcess&, int exitCode, bool )
{
   bool wasBusy = m_acp->IsBusy() && !m_killing;
   m_killing = false;
   m_acp.reset( new astroagent::AcpClient( *this ) );
   m_heldPrompt.clear();
   m_resumeExpected = false;
   SetBusy( false );
   if ( !m_chosenResume.empty() )
   {
      // Stopped to resume a project's conversation (resumeChoices).
      StartAgent();
      return;
   }
   if ( wasBusy )
   {
      std::string tail = m_stderrTail.size() > 600 ? m_stderrTail.substr( m_stderrTail.size() - 600 ) : m_stderrTail;
      AddNote( std::string( Agent().label.c_str() ) + " stopped (exit " + std::to_string( exitCode ) + ")." +
               (tail.empty() ? "" : "\n" + tail), true );
      Status( "stopped", "error" );
   }
}

void AstroagentInterface::e_Error( ExternalProcess&, ExternalProcess::error_code error )
{
   if ( m_killing && error != ExternalProcessError::FailedToStart )   // the agent we killed (switch, stop, quit)
      return;
   SetBusy( false );
   Status( "error", "error" );
   AddNote( std::string( "Could not run " ) + Agent().label.c_str() + " (error " + std::to_string( int( error ) ) + ").", true );
}

// ----------------------------------------------------------------------------

AstroagentInterface::GUIData::GUIData( AstroagentInterface& w )
{
   // ".QWidget": the header itself only, not its children (a "QWidget" rule would also paint the combo box's popup).
   Header_Control.SetStyleSheet( ".QWidget { background: #FFFFFF; border-radius: 6px; }" );
   int logo = Header_Control.LogicalPixelsToPhysical( 26 );
   Logo_BitmapBox.SetBitmap( Bitmap::FromSVG( panelpage::SYMBOL_SVG_STANDALONE, logo, logo ) );
   Logo_BitmapBox.SetFixedSize( logo, logo );
   Name_Label.SetText( "Astroagent" );
   Name_Label.SetStyleSheet( "QLabel { color: #0E1A2B; font-family: 'Sora', 'Avenir Next', sans-serif; "
                             "font-size: 17px; font-weight: 600; }" );
   Status_Label.SetTextAlignment( TextAlign::Center | TextAlign::VertCenter );
   Header_Sizer.SetMargin( 8 );
   Header_Sizer.SetSpacing( 8 );
   Header_Sizer.Add( Logo_BitmapBox );
   Header_Sizer.Add( Name_Label );
   Header_Sizer.AddStretch();
   Header_Sizer.Add( Status_Label );
   // Links, not buttons: seldom used.
   // PixInsight paints push buttons with a border-image: every state must drop it.
   const char* linkStyle = "QPushButton, QPushButton:hover, QPushButton:pressed, QPushButton:focus, "
                           "QPushButton:default { border: none; border-image: none; background: transparent; "
                           "background-image: none; color: #14A3A0; text-decoration: underline; "
                           "padding: 0 4px; min-width: 0; min-height: 0; outline: none; }"
                           "QPushButton:hover { color: #0E7C7A; }";
   Help_PushButton.SetText( "Help" );
   Help_PushButton.SetCursor( StdCursor::PointingHand );
   Help_PushButton.SetStyleSheet( linkStyle );
   Help_PushButton.SetToolTip( "<p>How to use the panel, its settings and its agents.</p>" );
   Help_PushButton.OnClick( (Button::click_event_handler)&AstroagentInterface::e_Click, w );
   Sessions_PushButton.SetText( "Sessions" );
   Sessions_PushButton.SetCursor( StdCursor::PointingHand );
   Sessions_PushButton.SetStyleSheet( linkStyle );
   Sessions_PushButton.SetToolTip( "<p>The conversations kept with the objects: resume or forget one.</p>" );
   Sessions_PushButton.OnClick( (Button::click_event_handler)&AstroagentInterface::e_Click, w );
   Settings_PushButton.SetText( "Settings" );
   Settings_PushButton.SetCursor( StdCursor::PointingHand );
   Settings_PushButton.SetStyleSheet( linkStyle );
   Settings_PushButton.SetToolTip( "<p>The agent, its program, what it may use, Node.js and the workspace.</p>" );
   Settings_PushButton.OnClick( (Button::click_event_handler)&AstroagentInterface::e_Click, w );
   New_PushButton.SetText( "New conversation" );
   New_PushButton.SetToolTip( "<p>Clear the panel and start a new conversation with the agent.</p>" );
   New_PushButton.OnClick( (Button::click_event_handler)&AstroagentInterface::e_Click, w );
   Header_Control.SetSizer( Header_Sizer );

   Log_WebView.SetScaledMinSize( 420, 360 );
   Log_WebView.SetBackgroundColor( RGBAColor( 0xF4, 0xF6, 0xF9 ) );
   Log_WebView.OnLoadFinished( (WebView::state_event_handler)&AstroagentInterface::e_LoadFinished, w );
   Log_WebView.SetHTML( String::UTF8ToUTF16( panelpage::Page().c_str() ) );

   Log_WebView.OnScriptResultAvailable( (WebView::result_event_handler)&AstroagentInterface::e_ScriptResult, w );
   Outbox_Timer.SetInterval( 0.15 );
   Outbox_Timer.SetPeriodic( true );
   Outbox_Timer.OnTimer( (Timer::timer_event_handler)&AstroagentInterface::e_Timer, w );
   Outbox_Timer.Start();
   w.OnShow( (Control::event_handler)&AstroagentInterface::e_Shown, w );
   w.OnHide( (Control::event_handler)&AstroagentInterface::e_Hidden, w );
   w.OnResize( (Control::resize_event_handler)&AstroagentInterface::e_Resized, w );

   Footer_Label.SetText( String::UTF8ToUTF16( ASTROAGENT_PANEL_COPYRIGHT " \u00B7 v" ASTROAGENT_PANEL_VERSION " \u00B7 AI-assisted, not AI-processed" ) );
   Footer_Label.SetStyleSheet( "QLabel { color: #536173; font-size: 11px; }" );
   Quit_PushButton.SetText( "Quit" );
   Quit_PushButton.SetToolTip( "<p>Stop the agent if it is running and close the panel.</p>" );
   Quit_PushButton.OnClick( (Button::click_event_handler)&AstroagentInterface::e_Click, w );
   Footer_Label.SetTextAlignment( TextAlign::Left | TextAlign::VertCenter );
   Footer_Sizer.SetSpacing( 8 );
   Footer_Sizer.Add( Footer_Label );
   Footer_Sizer.AddStretch();
   Footer_Sizer.Add( Help_PushButton );
   Footer_Sizer.Add( Sessions_PushButton );
   Footer_Sizer.Add( Settings_PushButton );
   Footer_Sizer.Add( New_PushButton );
   Footer_Sizer.Add( Quit_PushButton );

   Global_Sizer.SetMargin( 8 );
   Global_Sizer.SetSpacing( 6 );
   Global_Sizer.Add( Header_Control );
   Global_Sizer.Add( Log_WebView, 100 );
   Global_Sizer.Add( Footer_Sizer );

   w.SetSizer( Global_Sizer );
   w.EnsureLayoutUpdated();
   w.AdjustToContents();
   w.SetMinSize();
}

} // namespace pcl
