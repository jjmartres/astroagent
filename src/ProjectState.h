// ProjectState.h: get_project_state and update_project_state. One processing per object keeps its state in
// {state}/work/<OBJECT>/state.json: the last stage done, each stage's status and decisions (mode, look, nights, the
// WBPP folder, the masters, the crop...), so a processing resumes from where it stood with any agent, in a new
// conversation, after PixInsight was closed.
//
// Portable C++ with no PCL, so it is tested without PixInsight (make jobs-test).

#ifndef __ProjectState_h
#define __ProjectState_h

#include "McpServer.h"   // ToolResult
#include "MiniJSON.h"

#include <string>
#include <vector>

namespace astroagent
{

// The two tools' tools/list entries, comma-separated, without brackets.
std::string ProjectStateToolsJSON();

// stateRoot: the workspace's agentic folder ({state}). now: an ISO 8601 UTC time, for the tests (empty: the clock).
ToolResult GetProjectState( const mjson::Value& args, const std::string& stateRoot );
ToolResult UpdateProjectState( const mjson::Value& args, const std::string& stateRoot, const std::string& now = std::string() );

// The object's PixInsight project, which the panel saves after each stage done: {output}/<OBJECT>/pixinsight/
// <OBJECT>.pxiproject. Empty if the object's name is not valid.
std::string ProjectFilePath( const std::string& outputRoot, const std::string& object );
bool ValidObjectName( const std::string& object );
// Records the saved project in the object's state (pixinsight_project: {path, saved, stage}).
void RecordProjectFile( const std::string& stateRoot, const std::string& object, const std::string& path, int stage,
                        const std::string& now = std::string() );

// The agent's conversation about an object, kept in its state (sessions: {<agent label>: {id, saved}}): the panel
// resumes a conversation only through a project of the workspace, so a deleted workspace brings none back.
void RecordSession( const std::string& stateRoot, const std::string& object, const std::string& agent,
                    const std::string& sessionId, const std::string& now = std::string() );

struct ObjectSession
{
   std::string object;
   std::string agent;       // the agent's label
   std::string sessionId;
   std::string saved;       // ISO 8601 UTC
   int         lastStageDone = -1;
};

// The objects of the workspace that have a conversation with this agent (empty: with any agent), the most recent first.
std::vector<ObjectSession> ListSessions( const std::string& stateRoot, const std::string& agent );

// Adds one turn's work to the object's state: processing.active_s (the time the agent and PixInsight worked, the
// user's approvals left out) and processing.turns. Nothing if the object has no state.
void AddWorkTime( const std::string& stateRoot, const std::string& object, double seconds, int turns = 1 );

// Forgets the object's conversation with that agent, if it is still that session. The object's state, project and
// images stay. False if there was no such conversation.
bool ForgetSession( const std::string& stateRoot, const std::string& object, const std::string& agent,
                    const std::string& sessionId );

} // namespace astroagent

#endif // __ProjectState_h
