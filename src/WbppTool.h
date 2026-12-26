// WbppTool.h: run_wbpp and wbpp_status. WeightedBatchPreprocessing runs in the panel's own PixInsight, as a job, in
// automation mode (BatchPreprocessing/BPP-Automation.js reads its parameters from jsArguments): the console command
// run -a="param=value" ... "<WBPP.js>". WBPP's execution monitor shows in the same window. The argument building is
// ported from pixinsight-connector 2.5.6 src/tools/wbpp.mjs (MIT, see THIRD_PARTY.md).
//
// Portable C++ with no PCL, so it is tested without PixInsight (make jobs-test).

#ifndef __WbppTool_h
#define __WbppTool_h

#include "McpServer.h"   // ToolResult
#include "MiniJSON.h"

#include <string>
#include <vector>

namespace astroagent
{

struct WbppPaths
{
   std::string wbppScript;   // <PXI_SRCDIR>/scripts/BatchPreprocessing/WBPP.js
   std::string runsDir;      // where pipeline-builder scripts go: <state>/scratch/wbpp
   std::string outputRoot;   // output_dir must lie inside outputRoot or stateRoot
   std::string stateRoot;
};

// The tools' MCP definitions (two objects, comma-separated, for the tools/list array).
const char* WbppToolsJSON();

struct WbppPrepared
{
   std::string error;                    // the call is refused when set
   std::string outputDir;
   std::vector<std::string> arguments;   // param=value, one per -a
};

// Checks a run_wbpp call and builds its arguments (and its pipeline-builder script, when one is needed).
WbppPrepared PrepareWbpp( const mjson::Value& args, const WbppPaths& paths );
// The console command that runs it: run -a="..." ... "<WBPP.js>".
std::string WbppConsoleCommand( const WbppPrepared& w, const std::string& script );
// What the output folder holds; an error when there is no master.
ToolResult WbppReport( const std::string& outputDir );
ToolResult WbppStatus( const mjson::Value& args, const WbppPaths& paths );

// The -r value (WBPP.js path then param=value pairs); empty with error set when an argument is refused.
std::string WbppArgs( const mjson::Value& args, const std::string& script, const std::string& outputDir,
                      const std::string& builderPath, std::string& error );

} // namespace astroagent

#endif // __WbppTool_h
