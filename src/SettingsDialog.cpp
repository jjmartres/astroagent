#include "SettingsDialog.h"

#include <pcl/FileDialog.h>
#include <pcl/Settings.h>

namespace pcl
{

// A settings key for an agent's label (letters and digits only).
static IsoString PathKey( const std::string& label )
{
   IsoString key = "AgentPath/";
   for ( char c : label )
      if ( (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') )
         key += c;
   return key;
}

static std::string ToUTF8( const String& s ) { return std::string( s.ToUTF8().c_str() ); }
static String FromUTF8( const std::string& s ) { return String::UTF8ToUTF16( s.c_str() ); }

std::string PanelSettings::AgentPath( const std::string& label ) const
{
   auto it = agentPaths.find( label );
   return it == agentPaths.end() ? std::string() : it->second;
}

void PanelSettings::Load( bool toolsOnlyDefault )
{
   String s;
   if ( pcl::Settings::Read( "Agent", s ) )
      agent = ToUTF8( s );
   toolsOnly = toolsOnlyDefault;
   bool b;
   if ( pcl::Settings::Read( "ToolsOnly", b ) )
      toolsOnly = b;
   webAccess = true;
   if ( pcl::Settings::Read( "WebAccess", b ) )
      webAccess = b;
   if ( pcl::Settings::Read( "Npx", s ) )
      npx = ToUTF8( s );
   if ( pcl::Settings::Read( "Workspace", s ) )
      workspace = ToUTF8( s );
   if ( pcl::Settings::Read( "Author", s ) )
      author = ToUTF8( s );
   if ( pcl::Settings::Read( "ExportFolder", s ) )
      exportDir = ToUTF8( s );
   tidyWorkspace = true;
   if ( pcl::Settings::Read( "TidyWorkspace", b ) )
      tidyWorkspace = b;
   soundWhenWaiting = true;
   if ( pcl::Settings::Read( "SoundWhenWaiting", b ) )
      soundWhenWaiting = b;
}

void PanelSettings::Save() const
{
   pcl::Settings::Write( "Agent", FromUTF8( agent ) );
   pcl::Settings::Write( "ToolsOnly", toolsOnly );
   pcl::Settings::Write( "WebAccess", webAccess );
   pcl::Settings::Write( "Npx", FromUTF8( npx ) );
   pcl::Settings::Write( "Workspace", FromUTF8( workspace ) );
   pcl::Settings::Write( "Author", FromUTF8( author ) );
   pcl::Settings::Write( "ExportFolder", FromUTF8( exportDir ) );
   pcl::Settings::Write( "TidyWorkspace", tidyWorkspace );
   pcl::Settings::Write( "SoundWhenWaiting", soundWhenWaiting );
   for ( const auto& p : agentPaths )
      pcl::Settings::Write( PathKey( p.first ), FromUTF8( p.second ) );
}

// ----------------------------------------------------------------------------

static const char* HINT_STYLE = "QLabel { color: #8A96A6; font-size: 11px; }";

SettingsDialog::SettingsDialog( const astroagent::AgentConfig& agents, const PanelSettings& settings,
                                const String& npxFound, const String& workspaceDefault, void (*editAgents)() )
   : m_agents( agents )
   , m_settings( settings )
   , m_editAgents( editAgents )
{
   // The stored paths of every agent, so that switching agents in the list keeps what was typed.
   for ( const astroagent::AgentDef& a : agents.agents )
   {
      String p;
      if ( m_settings.agentPaths.find( a.label ) == m_settings.agentPaths.end() )
         m_settings.agentPaths[a.label] = pcl::Settings::Read( PathKey( a.label ), p ) ? ToUTF8( p ) : std::string();
   }

   int labelWidth = Font().Width( String( "Programs folder:" ) + "MM" );
   int editWidth = Font().Width( String( 'M', 34 ) );

   Agent_Label.SetText( "Agent:" );
   Agent_Label.SetFixedWidth( labelWidth );
   Agent_Label.SetTextAlignment( TextAlign::Right | TextAlign::VertCenter );
   int current = 0;
   for ( size_t i = 0; i < agents.agents.size(); ++i )
   {
      Agent_ComboBox.AddItem( FromUTF8( agents.agents[i].label ) );
      if ( agents.agents[i].label == m_settings.agent )
         current = int( i );
   }
   Agent_ComboBox.SetToolTip( "<p>The AI agent that answers in the panel. It must be installed and signed in.</p>" );
   Agent_ComboBox.OnItemSelected( (ComboBox::item_event_handler)&SettingsDialog::e_AgentSelected, *this );
   Agent_Sizer.SetSpacing( 6 );
   Agent_Sizer.Add( Agent_Label );
   Agent_Sizer.Add( Agent_ComboBox, 100 );

   Path_Label.SetText( "Program:" );
   Path_Label.SetFixedWidth( labelWidth );
   Path_Label.SetTextAlignment( TextAlign::Right | TextAlign::VertCenter );
   Path_Edit.SetMinWidth( editWidth );
   Path_Edit.SetToolTip( "<p>The agent's program, when it is not the one found by default "
                         "(for example a build of your own, or one outside the PATH).</p>" );
   Path_ToolButton.SetIcon( ScaledResource( ":/browser/select-file.png" ) );
   Path_ToolButton.SetScaledFixedSize( 22, 22 );
   Path_ToolButton.SetToolTip( "<p>Choose the agent's program.</p>" );
   Path_ToolButton.OnClick( (Button::click_event_handler)&SettingsDialog::e_Click, *this );
   Path_Sizer.SetSpacing( 6 );
   Path_Sizer.Add( Path_Label );
   Path_Sizer.Add( Path_Edit, 100 );
   Path_Sizer.Add( Path_ToolButton );
   PathHint_Label.SetStyleSheet( HINT_STYLE );
   PathHint_Label.EnableWordWrapping();
   PathHint_Sizer.AddUnscaledSpacing( labelWidth + LogicalPixelsToPhysical( 6 ) );
   PathHint_Sizer.Add( PathHint_Label, 100 );

   ToolsOnly_CheckBox.SetText( "Astroagent's tools only: no shell, no file access (recommended)" );
   ToolsOnly_CheckBox.SetChecked( m_settings.toolsOnly );
   ToolsOnly_CheckBox.SetToolTip( "<p>The agent acts only through Astroagent's tools in PixInsight. "
                                  "Unchecked, it also keeps its own tools: it can run commands and read or "
                                  "write files on this computer.</p>" );
   ToolsOnly_Sizer.AddUnscaledSpacing( labelWidth + LogicalPixelsToPhysical( 6 ) );
   ToolsOnly_Sizer.Add( ToolsOnly_CheckBox );
   ToolsOnly_Sizer.AddStretch();
   ToolsOnlyHint_Label.SetStyleSheet( "QLabel { color: #C9363B; font-size: 11px; }" );
   ToolsOnlyHint_Label.EnableWordWrapping();
   ToolsOnlyHint_Sizer.AddUnscaledSpacing( labelWidth + LogicalPixelsToPhysical( 6 ) );
   ToolsOnlyHint_Sizer.Add( ToolsOnlyHint_Label, 100 );
   ToolsOnly_CheckBox.OnClick( (Button::click_event_handler)&SettingsDialog::e_Click, *this );

   WebAccess_CheckBox.SetText( "Web access: search and read web pages (equipment, filter and sensor curves)" );
   WebAccess_CheckBox.SetChecked( m_settings.webAccess );
   WebAccess_CheckBox.SetToolTip( "<p>With Astroagent's tools only, the agent keeps its web tools (for Claude: "
                                  "WebSearch and WebFetch): it can look up a telescope's page or a filter's curve. "
                                  "Still no shell and no file access. Unchecked, it has no internet access.</p>" );
   WebAccess_Sizer.AddUnscaledSpacing( labelWidth + LogicalPixelsToPhysical( 6 ) );
   WebAccess_Sizer.Add( WebAccess_CheckBox );
   WebAccess_Sizer.AddStretch();
   WebAccessHint_Label.SetStyleSheet( HINT_STYLE );
   WebAccessHint_Label.EnableWordWrapping();
   WebAccessHint_Sizer.AddUnscaledSpacing( labelWidth + LogicalPixelsToPhysical( 6 ) );
   WebAccessHint_Sizer.Add( WebAccessHint_Label, 100 );

   Npx_Label.SetText( "Programs folder:" );
   Npx_Label.SetFixedWidth( labelWidth );
   Npx_Label.SetTextAlignment( TextAlign::Right | TextAlign::VertCenter );
   Npx_Edit.SetText( FromUTF8( m_settings.npx ) );
   Npx_Edit.SetToolTip( "<p>A folder searched first for the agent's ACP adapter (the program you installed, e.g. "
                        "claude-agent-acp) and for Node.js, which adapters written in JavaScript need. The panel never "
                        "downloads or installs anything.</p>" );
   Npx_ToolButton.SetIcon( ScaledResource( ":/browser/select-file.png" ) );
   Npx_ToolButton.SetScaledFixedSize( 22, 22 );
   Npx_ToolButton.SetToolTip( "<p>Choose the folder.</p>" );
   Npx_ToolButton.OnClick( (Button::click_event_handler)&SettingsDialog::e_Click, *this );
   Npx_Sizer.SetSpacing( 6 );
   Npx_Sizer.Add( Npx_Label );
   Npx_Sizer.Add( Npx_Edit, 100 );
   Npx_Sizer.Add( Npx_ToolButton );
   NpxHint_Label.SetText( "Leave empty to search " + npxFound );
   NpxHint_Label.SetStyleSheet( HINT_STYLE );
   NpxHint_Sizer.AddUnscaledSpacing( labelWidth + LogicalPixelsToPhysical( 6 ) );
   NpxHint_Sizer.Add( NpxHint_Label, 100 );

   Workspace_Label.SetText( "Workspace:" );
   Workspace_Label.SetFixedWidth( labelWidth );
   Workspace_Label.SetTextAlignment( TextAlign::Right | TextAlign::VertCenter );
   Workspace_Edit.SetText( FromUTF8( m_settings.workspace ) );
   Workspace_Edit.SetToolTip( "<p>The folder where the tools write: agentic/ (working files and previews) "
                              "and output/ (results). The agent also starts there.</p>" );
   Workspace_ToolButton.SetIcon( ScaledResource( ":/browser/select-file.png" ) );
   Workspace_ToolButton.SetScaledFixedSize( 22, 22 );
   Workspace_ToolButton.SetToolTip( "<p>Choose the workspace folder.</p>" );
   Workspace_ToolButton.OnClick( (Button::click_event_handler)&SettingsDialog::e_Click, *this );
   Workspace_Sizer.SetSpacing( 6 );
   Workspace_Sizer.Add( Workspace_Label );
   Workspace_Sizer.Add( Workspace_Edit, 100 );
   Workspace_Sizer.Add( Workspace_ToolButton );
   WorkspaceHint_Label.SetText( "Leave empty to use " + workspaceDefault );
   WorkspaceHint_Label.SetStyleSheet( HINT_STYLE );
   WorkspaceHint_Sizer.AddUnscaledSpacing( labelWidth + LogicalPixelsToPhysical( 6 ) );
   WorkspaceHint_Sizer.Add( WorkspaceHint_Label, 100 );

   Export_Label.SetText( "Export folder:" );
   Export_Label.SetFixedWidth( labelWidth );
   Export_Label.SetTextAlignment( TextAlign::Right | TextAlign::VertCenter );
   Export_Edit.SetText( FromUTF8( m_settings.exportDir ) );
   Export_Edit.SetToolTip( "<p>At the end of a processing, the final files (XISF, TIFF, full-size and web JPEG), "
                           "astrobin.json and reddit_post.md are copied to &lt;folder&gt;/&lt;object&gt;/. "
                           "{year} in the path is replaced by the year, e.g. ~/Astro/library/{year}.</p>" );
   Export_ToolButton.SetIcon( ScaledResource( ":/browser/select-file.png" ) );
   Export_ToolButton.SetScaledFixedSize( 22, 22 );
   Export_ToolButton.SetToolTip( "<p>Choose the export folder.</p>" );
   Export_ToolButton.OnClick( (Button::click_event_handler)&SettingsDialog::e_Click, *this );
   Export_Sizer.SetSpacing( 6 );
   Export_Sizer.Add( Export_Label );
   Export_Sizer.Add( Export_Edit, 100 );
   Export_Sizer.Add( Export_ToolButton );
   ExportHint_Label.SetText( "Optional: the finals, astrobin.json and reddit_post.md in <folder>/<object>/ ({year} allowed)" );
   ExportHint_Label.SetStyleSheet( HINT_STYLE );
   ExportHint_Sizer.AddUnscaledSpacing( labelWidth + LogicalPixelsToPhysical( 6 ) );
   ExportHint_Sizer.Add( ExportHint_Label, 100 );

   Author_Label.SetText( "Author:" );
   Author_Label.SetFixedWidth( labelWidth );
   Author_Label.SetTextAlignment( TextAlign::Right | TextAlign::VertCenter );
   Author_Edit.SetText( FromUTF8( m_settings.author ) );
   Author_Edit.SetToolTip( "<p>Your name, as the author of the PixInsight projects the panel saves and of their "
                           "documentation pages.</p>" );
   Author_Sizer.SetSpacing( 6 );
   Author_Sizer.Add( Author_Label );
   Author_Sizer.Add( Author_Edit, 100 );
   AuthorHint_Label.SetText( "The author of the saved PixInsight projects; leave empty for none" );
   AuthorHint_Label.SetStyleSheet( HINT_STYLE );
   AuthorHint_Sizer.AddUnscaledSpacing( labelWidth + LogicalPixelsToPhysical( 6 ) );
   AuthorHint_Sizer.Add( AuthorHint_Label, 100 );

   Tidy_CheckBox.SetText( "Tidy the workspace: hide the Process Console after each tool, keep the view being "
                          "worked on in front" );
   Tidy_CheckBox.SetChecked( m_settings.tidyWorkspace );
   Tidy_CheckBox.SetToolTip( "<p>After each of the agent's tools, the panel hides the Process Console (it stays "
                             "open after an error), brings the view being worked on to the front, and iconizes "
                             "checkpoints and the other views. It never moves your windows while you work.</p>" );
   Tidy_Sizer.AddUnscaledSpacing( labelWidth + LogicalPixelsToPhysical( 6 ) );
   Tidy_Sizer.Add( Tidy_CheckBox );
   Tidy_Sizer.AddStretch();

   Sound_CheckBox.SetText( "Play a sound when the agent waits for you" );
   Sound_CheckBox.SetChecked( m_settings.soundWhenWaiting );
   Sound_CheckBox.SetToolTip( "<p>A short chime when the agent asks you to choose or to approve a script, and when "
                              "it ends a turn that took more than a few seconds.</p>" );
   Sound_Sizer.AddUnscaledSpacing( labelWidth + LogicalPixelsToPhysical( 6 ) );
   Sound_Sizer.Add( Sound_CheckBox );
   Sound_Sizer.AddStretch();

   EditAgents_PushButton.SetText( String::UTF8ToUTF16( "Edit agents.json\u2026" ) );
   EditAgents_PushButton.SetToolTip( "<p>Open agents.json, where the agents are defined (adapter, command, "
                                     "how each is kept to Astroagent's tools). Reopen Settings after saving it.</p>" );
   EditAgents_PushButton.OnClick( (Button::click_event_handler)&SettingsDialog::e_Click, *this );
   OK_PushButton.SetText( "OK" );
   OK_PushButton.SetDefault();
   OK_PushButton.OnClick( (Button::click_event_handler)&SettingsDialog::e_Click, *this );
   Cancel_PushButton.SetText( "Cancel" );
   Cancel_PushButton.OnClick( (Button::click_event_handler)&SettingsDialog::e_Click, *this );
   Buttons_Sizer.SetSpacing( 8 );
   Buttons_Sizer.Add( EditAgents_PushButton );
   Buttons_Sizer.AddStretch();
   Buttons_Sizer.Add( OK_PushButton );
   Buttons_Sizer.Add( Cancel_PushButton );

   AgentGroup_Sizer.SetMargin( 8 );
   AgentGroup_Sizer.SetSpacing( 4 );
   AgentGroup_Sizer.Add( Agent_Sizer );
   AgentGroup_Sizer.AddSpacing( 2 );
   AgentGroup_Sizer.Add( Path_Sizer );
   AgentGroup_Sizer.Add( PathHint_Sizer );
   AgentGroup_Sizer.AddSpacing( 4 );
   AgentGroup_Sizer.Add( ToolsOnly_Sizer );
   AgentGroup_Sizer.Add( ToolsOnlyHint_Sizer );
   AgentGroup_Sizer.Add( WebAccess_Sizer );
   AgentGroup_Sizer.Add( WebAccessHint_Sizer );
   Agent_GroupBox.SetTitle( "Agent" );
   Agent_GroupBox.SetSizer( AgentGroup_Sizer );

   EnvGroup_Sizer.SetMargin( 8 );
   EnvGroup_Sizer.SetSpacing( 4 );
   EnvGroup_Sizer.Add( Npx_Sizer );
   EnvGroup_Sizer.Add( NpxHint_Sizer );
   EnvGroup_Sizer.AddSpacing( 4 );
   EnvGroup_Sizer.Add( Workspace_Sizer );
   EnvGroup_Sizer.Add( WorkspaceHint_Sizer );
   EnvGroup_Sizer.AddSpacing( 4 );
   EnvGroup_Sizer.Add( Export_Sizer );
   EnvGroup_Sizer.Add( ExportHint_Sizer );
   EnvGroup_Sizer.AddSpacing( 4 );
   EnvGroup_Sizer.Add( Author_Sizer );
   EnvGroup_Sizer.Add( AuthorHint_Sizer );
   EnvGroup_Sizer.AddSpacing( 4 );
   EnvGroup_Sizer.Add( Tidy_Sizer );
   EnvGroup_Sizer.Add( Sound_Sizer );
   Env_GroupBox.SetTitle( "Environment" );
   Env_GroupBox.SetSizer( EnvGroup_Sizer );

   Global_Sizer.SetMargin( 12 );
   Global_Sizer.SetSpacing( 10 );
   Global_Sizer.Add( Agent_GroupBox );
   Global_Sizer.Add( Env_GroupBox );
   Global_Sizer.Add( Buttons_Sizer );

   SetSizer( Global_Sizer );
   SetWindowTitle( "Astroagent Settings" );
   Agent_ComboBox.SetCurrentItem( current );
   ShowAgent( current );
   EnsureLayoutUpdated();
   AdjustToContents();
   SetFixedHeight();
   SetMinWidth();
}

void SettingsDialog::ShowAgent( int index )
{
   m_shown = index;
   const astroagent::AgentDef& a = m_agents.agents[index];
   bool settable = !a.commandEnv.empty();
   Path_Edit.SetText( FromUTF8( m_settings.agentPaths[a.label] ) );
   Path_Edit.Enable( settable );
   Path_ToolButton.Enable( settable );
   std::string hint;
   if ( !settable )
      hint = "The program of " + a.label + " is not set here (see agents.json).";
   else if ( !a.command.empty() )
      hint = "Leave empty to use " + a.command + " from your PATH.";
   else
      hint = "Leave empty to use the program that comes with the adapter.";
   PathHint_Label.SetText( FromUTF8( hint ) );
   // The guard: an agent agents.json cannot restrict keeps its own tools, whatever the box says.
   ToolsOnlyHint_Label.SetText( FromUTF8( "Not available for " + a.label + ": it keeps its own tools "
                                          "(shell, files), within its own sandbox." ) );
   ToolsOnlyHint_Label.SetVisible( !a.CanRestrict() );
   ShowWebAccess();
}

// Web access matters only while the agent keeps to Astroagent's tools; otherwise it has its own tools anyway.
void SettingsDialog::ShowWebAccess()
{
   if ( m_shown < 0 )
      return;
   const astroagent::AgentDef& a = m_agents.agents[m_shown];
   const bool restricted = ToolsOnly_CheckBox.IsChecked() && a.CanRestrict();
   WebAccess_CheckBox.Enable( restricted && a.CanWeb() );
   std::string hint;
   if ( !restricted )
      hint = a.label + " keeps its own tools, web included: this box does not apply.";
   else if ( !a.CanWeb() )
      hint = "Not available for " + a.label + ": no web tools are known for it (agents.json: webTools). "
             "It asks you for what it would look up.";
   WebAccessHint_Label.SetText( FromUTF8( hint ) );
   WebAccessHint_Label.SetVisible( !hint.empty() );
}

void SettingsDialog::KeepShownPath()
{
   if ( m_shown >= 0 )
      m_settings.agentPaths[m_agents.agents[m_shown].label] = ToUTF8( Path_Edit.Text().Trimmed() );
}

void SettingsDialog::e_AgentSelected( ComboBox&, int index )
{
   if ( index < 0 || index >= int( m_agents.agents.size() ) )
      return;
   KeepShownPath();
   ShowAgent( index );
}

void SettingsDialog::e_Click( Button& sender, bool )
{
   if ( sender == ToolsOnly_CheckBox )
   {
      ShowWebAccess();
      return;
   }
   if ( sender == Npx_ToolButton )
   {
      GetDirectoryDialog d;
      d.SetCaption( "Astroagent: programs folder" );
      if ( !Npx_Edit.Text().Trimmed().IsEmpty() )
         d.SetInitialPath( Npx_Edit.Text().Trimmed() );
      if ( d.Execute() )
         Npx_Edit.SetText( d.Directory() );
   }
   else if ( sender == Path_ToolButton )
   {
      Edit& edit = Path_Edit;
      OpenFileDialog d;
      d.SetCaption( "Astroagent: the agent's program" );
      if ( !edit.Text().Trimmed().IsEmpty() )
         d.SetInitialPath( edit.Text().Trimmed() );
      if ( d.Execute() )
         edit.SetText( d.FileName() );
   }
   else if ( sender == Workspace_ToolButton )
   {
      GetDirectoryDialog d;
      d.SetCaption( "Astroagent: workspace folder" );
      if ( !Workspace_Edit.Text().Trimmed().IsEmpty() )
         d.SetInitialPath( Workspace_Edit.Text().Trimmed() );
      if ( d.Execute() )
         Workspace_Edit.SetText( d.Directory() );
   }
   else if ( sender == Export_ToolButton )
   {
      GetDirectoryDialog d;
      d.SetCaption( "Astroagent: export folder" );
      String now = Export_Edit.Text().Trimmed();
      if ( !now.IsEmpty() && now.Find( "{year}" ) == String::notFound )
         d.SetInitialPath( now );
      if ( d.Execute() )
         Export_Edit.SetText( d.Directory() );
   }
   else if ( sender == EditAgents_PushButton )
   {
      if ( m_editAgents != nullptr )
         m_editAgents();
   }
   else if ( sender == OK_PushButton )
   {
      KeepShownPath();
      int index = Agent_ComboBox.CurrentItem();
      if ( index >= 0 && index < int( m_agents.agents.size() ) )
         m_settings.agent = m_agents.agents[index].label;
      m_settings.toolsOnly = ToolsOnly_CheckBox.IsChecked();
      m_settings.webAccess = WebAccess_CheckBox.IsChecked();
      m_settings.npx = ToUTF8( Npx_Edit.Text().Trimmed() );
      m_settings.workspace = ToUTF8( Workspace_Edit.Text().Trimmed() );
      m_settings.author = ToUTF8( Author_Edit.Text().Trimmed() );
      m_settings.exportDir = ToUTF8( Export_Edit.Text().Trimmed() );
      m_settings.tidyWorkspace = Tidy_CheckBox.IsChecked();
      m_settings.soundWhenWaiting = Sound_CheckBox.IsChecked();
      Ok();
   }
   else if ( sender == Cancel_PushButton )
      Cancel();
}

} // namespace pcl
