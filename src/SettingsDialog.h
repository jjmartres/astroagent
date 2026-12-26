// The panel's settings: which agent answers, where its program is, what it may use, and where the tools write.
// Kept in PixInsight's module settings; the agents themselves are defined in agents.json (see AgentConfig.h).

#ifndef __SettingsDialog_h
#define __SettingsDialog_h

#include <pcl/Dialog.h>
#include <pcl/Sizer.h>
#include <pcl/Label.h>
#include <pcl/ComboBox.h>
#include <pcl/Edit.h>
#include <pcl/CheckBox.h>
#include <pcl/PushButton.h>
#include <pcl/ToolButton.h>
#include <pcl/GroupBox.h>

#include "AgentConfig.h"

#include <map>
#include <string>

namespace pcl
{

struct PanelSettings
{
   std::string                        agent;       // the label of the agent that answers
   std::map<std::string, std::string> agentPaths;  // label -> the agent's program, when not the default
   bool                               toolsOnly = true;
   bool                               webAccess = true;   // with toolsOnly: the agent's web tools (agents.json webTools)
   std::string                        npx;         // a folder searched first for the adapter and Node.js, empty: the usual ones
   bool                               allowScripts = false;   // run_pjsr offered to the agent (each call approved)
   bool                               sendPreviews = true;    // save_preview's image goes to the agent too
   int                                dataConsent = 0;        // 1: the user agreed to what goes to the agent
   std::string                        workspace;   // where the tools write, empty: <home>/Astroagent
   std::string                        author;      // the PixInsight projects' author, empty: none
   bool                               soundWhenWaiting = true;   // a chime when the agent waits for the user
   bool                               tidyWorkspace = true;   // console hidden, working view in front (WorkspaceTidy.h)

   std::string AgentPath( const std::string& label ) const;
   // toolsOnlyDefault: agents.json's astroagentToolsOnly, used until the user has chosen in Settings.
   void Load( bool toolsOnlyDefault );
   void Save() const;
   bool operator ==( const PanelSettings& ) const = default;
};

class SettingsDialog : public Dialog
{
public:

   // agents: the agents of agents.json; npxFound and workspaceDefault are shown for the empty fields;
   // editAgents opens agents.json.
   SettingsDialog( const astroagent::AgentConfig& agents, const PanelSettings& settings,
                   const String& npxFound, const String& workspaceDefault, void (*editAgents)() );

   const PanelSettings& Settings() const { return m_settings; }

private:

   const astroagent::AgentConfig& m_agents;
   PanelSettings                  m_settings;
   int                            m_shown = -1;   // the agent whose path the Path edit shows
   void (*m_editAgents)();

   VerticalSizer   Global_Sizer;
   GroupBox        Agent_GroupBox;
   VerticalSizer   AgentGroup_Sizer;
      HorizontalSizer Agent_Sizer;
         Label           Agent_Label;
         ComboBox        Agent_ComboBox;
      HorizontalSizer Path_Sizer;
         Label           Path_Label;
         Edit            Path_Edit;
         ToolButton      Path_ToolButton;
      HorizontalSizer PathHint_Sizer;
         Label           PathHint_Label;
      HorizontalSizer ToolsOnly_Sizer;
         CheckBox        ToolsOnly_CheckBox;
      HorizontalSizer ToolsOnlyHint_Sizer;
         Label           ToolsOnlyHint_Label;
      HorizontalSizer WebAccess_Sizer;
         CheckBox        WebAccess_CheckBox;
      HorizontalSizer WebAccessHint_Sizer;
         Label           WebAccessHint_Label;
   GroupBox        Env_GroupBox;
   VerticalSizer   EnvGroup_Sizer;
      HorizontalSizer Npx_Sizer;
         Label           Npx_Label;
         Edit            Npx_Edit;
         ToolButton      Npx_ToolButton;
      HorizontalSizer NpxHint_Sizer;
         Label           NpxHint_Label;
      HorizontalSizer Workspace_Sizer;
         Label           Workspace_Label;
         Edit            Workspace_Edit;
         ToolButton      Workspace_ToolButton;
      HorizontalSizer WorkspaceHint_Sizer;
         Label           WorkspaceHint_Label;
      HorizontalSizer Author_Sizer;
         Label           Author_Label;
         Edit            Author_Edit;
      HorizontalSizer AuthorHint_Sizer;
         Label           AuthorHint_Label;
      HorizontalSizer Tidy_Sizer;
         CheckBox        Tidy_CheckBox;
      HorizontalSizer Sound_Sizer;
         CheckBox        Sound_CheckBox;
      HorizontalSizer Scripts_Sizer;
         CheckBox        Scripts_CheckBox;
      HorizontalSizer Previews_Sizer;
         CheckBox        Previews_CheckBox;
      HorizontalSizer Buttons_Sizer;
         PushButton      EditAgents_PushButton;
         PushButton      OK_PushButton;
         PushButton      Cancel_PushButton;

   void ShowAgent( int index );
   void ShowWebAccess();
   void KeepShownPath();
   void e_AgentSelected( ComboBox&, int );
   void e_Click( Button&, bool );
};

} // namespace pcl

#endif // __SettingsDialog_h
