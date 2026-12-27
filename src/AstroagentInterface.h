#ifndef __AstroagentInterface_h
#define __AstroagentInterface_h

#include <pcl/ProcessInterface.h>
#include <pcl/Sizer.h>
#include <pcl/WebView.h>
#include <pcl/Timer.h>
#include <pcl/PushButton.h>
#include <pcl/BitmapBox.h>
#include <pcl/Label.h>
#include <pcl/Control.h>
#include <pcl/ExternalProcess.h>
#include <pcl/ElapsedTime.h>
#include <pcl/NetworkTransfer.h>
#include <pcl/ComboBox.h>

#include "AcpClient.h"
#include "McpServer.h"
#include "AgentConfig.h"
#include "SettingsDialog.h"
#include "WorkspaceTidy.h"

#include <atomic>
#include <chrono>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <vector>

namespace pcl
{

// The docked panel. It runs the user's AI agent (Claude, Pi... any agent that speaks the Agent Client Protocol) as
// an asynchronous ExternalProcess and talks to it over ACP; the agent acts in PixInsight through the module's own MCP
// server (127.0.0.1, a bearer token made at start), whose tool calls run on the GUI thread from the panel's timer.
class AstroagentInterface : public ProcessInterface, public astroagent::AcpClient::Host
{
public:

   AstroagentInterface();
   virtual ~AstroagentInterface();

   // Detaches every event handler and stops the agent, the MCP server and the timer.
   // Called when PixInsight quits (module OnUnload) and from the destructor, so no
   // pending WebView callback reaches a half-destroyed interface.
   void Shutdown();

   IsoString Id() const override;
   MetaProcess* Process() const override;
   String IconImageSVGFile() const override;
   IsoString IconImageSVG() const override;
   InterfaceFeatures Features() const override;
   bool Launch( const MetaProcess&, const ProcessImplementation*, bool& dynamic, unsigned& flags ) override;
   ProcessImplementation* NewProcess() const override;
   bool ValidateProcess( const ProcessImplementation&, String& whyNot ) const override;
   bool RequiresInstanceValidation() const override;
   bool ImportProcess( const ProcessImplementation& ) override;
   // A project loaded with File > Load Project: its images carry the Astroagent:Object property (set before each
   // save), and the panel offers to resume that object's conversation.
   bool WantsImageNotifications() const override { return true; }
   void ImageCreated( const View& view ) override;

private:

   struct GUIData
   {
      GUIData( AstroagentInterface& );

      VerticalSizer   Global_Sizer;
         Control      Header_Control;
         HorizontalSizer Header_Sizer;
            BitmapBox    Logo_BitmapBox;
            Label        Name_Label;
            Label        Status_Label;
         WebView      Log_WebView;      // the conversation and, at its bottom, the composer
         HorizontalSizer Footer_Sizer;
            Label        Footer_Label;
            PushButton   Help_PushButton;       // a link: shows the help page
            PushButton   Sessions_PushButton;   // a link: lists the conversations kept with the objects
            PushButton   Settings_PushButton;   // a link: opens the Settings dialog
            PushButton   New_PushButton;
            PushButton   Quit_PushButton;
      Timer           Outbox_Timer;     // collects what the composer queued (the page cannot call the module)
   };

   GUIData*         GUI = nullptr;
   ExternalProcess* m_process = nullptr; // the agent; created with the GUI: nothing heavy at install time
   std::unique_ptr<astroagent::AcpClient> m_acp;
   std::unique_ptr<astroagent::McpServer> m_mcp;
   int                                    m_shownJob = 0;   // the job the status line shows, 0 if none
   // While a job runs, PixInsight processes events inside the job's script, so the module's handlers run nested
   // there. They then touch neither the page nor the agent: what they would do waits here until the job ends.
   std::string                            m_deferredStdout;
   std::vector<std::string>               m_deferredOutbox;
   bool                                   m_shutDown = false;
   // QtWebEngine runs the callbacks of pending scripts when PixInsight destroys the page (it can crash there, at
   // quit, before the module is told): no script while the panel is hidden, one outbox poll at a time.
   bool                                   m_panelHidden = false;
   bool                                   m_pollPending = false;
   int                                    m_pollWait = 0;          // ticks since the pending poll was sent
   bool                                   m_wakeWebView = false;   // shown again, a long tool, a job or a turn ended: redraw the page
   int                                    m_wakeStep = 0;          // 1 while the panel is one pixel smaller
   // The processing time: each turn's, less the user's approvals, added to the object's state (before the object is
   // known, kept until it is).
   double                                 m_turnWait = 0;          // seconds of this turn spent waiting for the user
   double                                 m_waitFrom = -1;         // m_clock() when an approval was shown, -1 if none
   double                                 m_unassignedWork = 0;
   int                                    m_unassignedTurns = 0;
   void EndWait();
   void RecordTurnWork();
   std::string                            m_statusText;            // the header status's words
   std::string                            m_statusShown;           // what it shows now
   bool                                   m_statusBusy = false;
   void ShowStatus();
   std::string                            m_thought;               // the end of the agent's reasoning, this turn
   bool                                   m_thoughtDirty = false;  // to show on the next tick
   int                                    m_descriptionLines = -1; // the project description keeps its U+2028 line separators: -1 not known yet, 0 no, 1 yes
   bool                                   m_killing = false;   // StopProcess() killed the agent: its exit is no error
   bool InJob() const { return m_mcp && m_mcp->Executing(); }
   void FlushDeferred();
   void HandleOutbox( const std::string& json );
   int              m_agent = 0;         // index in m_agents.agents
   astroagent::AgentConfig m_agents;     // from agents.json (see AgentConfig.h)
   const astroagent::AgentDef& Agent() const { return m_agents.agents[m_agent]; }
   int  AgentCount() const { return int( m_agents.agents.size() ); }
   PanelSettings    m_settings;          // the Settings dialog's choices (module settings)
   // run_pjsr asks the user first with Astroagent's tools only, until allowed for the conversation. Read by the
   // MCP server's thread (its approval policy).
   std::atomic<bool> m_confirmPjsr { true };
   bool             m_pjsrAllowed = false;   // "Allow for this conversation"
   void UpdateApproval() { m_confirmPjsr = m_settings.toolsOnly && !m_pjsrAllowed; }
   void ResetApproval();                     // a new conversation: ask again, decline what waits
   void PublishTools();                      // the tool list the agents see (Settings: scripts)
   std::string      m_toolsJS;               // tools.js's list, asked of PixInsight once
   bool LoadAgents();                    // reads agents.json (writes the defaults first if missing)
   void SelectAgent();                   // m_agent from m_settings.agent
   void OpenSettings();
   void ShowHelp();
   void ShowSessions();
   void IdleStatus();                    // "idle"
   std::string      m_turnText;          // the agent's text in the current message
   std::string      m_stderrTail;        // the end of the agent's stderr, for error messages
   std::map<std::string, std::string> m_toolTitles;
   bool             m_firstPrompt = true;
   bool             m_toolHintShown = false;
   int              m_connectionsAtStart = 0;
   ElapsedTime      m_clock;

   bool             m_pageReady = false;
   std::vector<std::string> m_pendingJS; // calls made before the page has loaded

   // Resuming the last conversation (ACP session/load), after closing the panel or PixInsight.
   std::string      m_displayedSession;     // the session whose conversation the page shows
   bool             m_resumeExpected = false; // StartAgent() asked the agent to load a saved session
   bool             m_replayShown = false;  // the replay is drawn (the page shows another conversation)
   bool             m_replayCleared = false;
   std::string      m_replayAsk;            // a choice box the replayed conversation ended on, unanswered
   bool             m_autoResumeTried = false;
   std::string      m_heldPrompt;           // typed while the agent was starting or resuming
   bool             m_heldAutomatic = false;
   // The PixInsight project of the object being processed, saved by the panel once the agent is idle after a stage
   // was recorded done (update_project_state), so closing PixInsight loses no view.
   std::string      m_projectObject;
   int              m_projectStage = -1;
   bool             m_projectDirty = false;
   bool             m_stageDone = false;      // the pending save follows a stage done (else: a turn that changed images)
   std::vector<std::string> m_compareViews;   // the views of the comparison image (__aa_compare), and their labels
   std::vector<std::string> m_compareLabels;
   std::set<std::string> m_hiddenViews;       // views the panel hid (shown again by arrange_workspace or a tool)
   bool             m_savingProject = false;
   void SaveProjectIfDirty( bool now = false );   // now: inside a tool call (archive_project)
   // The workspace after a tool (WorkspaceTidy.h), and the arrange_workspace tool.
   void TidyAfterTool( const std::string& name, const mjson::Value& args, bool failed,
                       const std::vector<astroagent::WindowInfo>& before );
   astroagent::ToolResult ArrangeWorkspace( const mjson::Value& args );
   std::string BuildCompare( const std::vector<std::string>& views, const std::vector<std::string>& labels );
   bool CloseCompare();
   astroagent::ToolResult ArchiveProject( const mjson::Value& args );
   astroagent::ToolResult ExportLocal( const mjson::Value& args );   // Settings: Export folder
   void WriteSessionSnapshot( const std::string& html );
   void HideIcons();   // Settings: Tidy the workspace; when the agent is ready and after load_project
   std::string      m_chosenResume;         // the project conversation the user chose to resume (resumeChoices)
   void OfferResume();                      // at the panel's first opening: the workspace's project conversations
   std::set<std::string> m_loadedObjects;   // objects whose tagged images appeared (ImageCreated)
   std::set<std::string> m_offeredObjects;  // offered once per PixInsight run
   void OfferLoadedProject();               // a project of the workspace was loaded: resume its conversation?
   bool ReplayDrawn();                      // during a replay: whether to draw it (clears the page first)

   void Js( const std::string& callUTF8 );
   void Add( const std::string& htmlUTF8 );
   void AddNote( const std::string& textUTF8, bool error = false );
   void Status( const std::string& textUTF8, const char* mode = "" );
   void SetBusy( bool );
   bool StartMcp();
   bool StartAgent();
   void StopProcess();
   // header: preprocessor lines (#define, #include) put in the wrapper script before the code is evaluated.
   std::string RunPJSR( const std::string& codeUTF8, const astroagent::JobContext* job = nullptr,
                        const std::string& header = std::string() );
   astroagent::ToolResult RunTool( const std::string& name, const mjson::Value& args, const astroagent::JobContext* job );

   // AcpClient::Host
   void Send( const std::string& line ) override;
   void OnReady( const std::string& agentName ) override;
   void OnText( const std::string& chunk ) override;
   void OnThought( const std::string& chunk ) override;
   void OnNotice( const std::string& text ) override;
   void OnToolCall( const std::string& id, const std::string& title, const std::string& status ) override;
   void OnPermission( long long requestId, const std::string& title,
                      const std::vector<astroagent::PermissionOption>& options ) override;
   void OnTurnEnd( const std::string& stopReason ) override;
   void OnError( const std::string& message ) override;
   void OnUserText( const std::string& text ) override;
   void OnToolInput( const std::string& id, const std::string& rawInputJSON ) override;
   void OnResumed( bool ok, const std::string& why ) override;

   void e_Click( Button& sender, bool checked );
   void SendPrompt( const std::string& promptUTF8, bool automatic = false );
   void WatchJobs();   // sends the agent the results of the jobs it did not collect, once it is idle
   void StopAgent();
   void e_Timer( Timer& );
   void e_ScriptResult( WebView&, const Variant& );
   void e_Stdout( ExternalProcess& );
   void e_Stderr( ExternalProcess& );
   void e_Finished( ExternalProcess&, int exitCode, bool exitOk );
   void e_Error( ExternalProcess&, ExternalProcess::error_code );
   void e_LoadFinished( WebView&, bool ok );
   void e_Shown( Control& );
   void e_Hidden( Control& );
   bool e_FetchData( NetworkTransfer&, const void* buffer, fsize_type size );
   static std::string PlainText( const std::string& body, const std::string& type );
   std::string                            m_fetched;               // fetch_url's download
   static constexpr size_t                FETCH_LIMIT = 5 * 1024 * 1024;
   void e_Resized( Control&, int newWidth, int newHeight, int oldWidth, int oldHeight );

   friend struct GUIData;
};

extern AstroagentInterface* TheAstroagentInterface;

} // namespace pcl

#endif // __AstroagentInterface_h
