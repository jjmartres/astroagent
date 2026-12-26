// AstroagentModule.cpp: the astroagent module for PixInsight.
// A docked panel that runs Claude Code headless (claude -p) as an asynchronous external process: PixInsight stays
// free while the agent thinks, and the agent acts in PixInsight through PJSR actions the panel runs.

#include "Version.h"   // keep ASTROAGENT_PANEL_VERSION in step with MODULE_VERSION_*

#define MODULE_RELEASE_YEAR      2026
#define MODULE_RELEASE_MONTH     12
#define MODULE_RELEASE_DAY       22

#include "AstroagentModule.h"
#include "AstroagentProcess.h"
#include "AstroagentInterface.h"

namespace pcl
{

AstroagentModule::AstroagentModule()
{
}

const char* AstroagentModule::Version() const
{
   return PCL_MODULE_VERSION_S( MODULE_VERSION_MAJOR,
                                MODULE_VERSION_MINOR,
                                MODULE_VERSION_REVISION,
                                MODULE_VERSION_BUILD,
                                MODULE_VERSION_LANGUAGE,
                                MODULE_VERSION_STATUS );
}

IsoString AstroagentModule::Name() const
{
   return "Astroagent";
}

String AstroagentModule::Description() const
{
   return "astroagent: a panel that runs a coding agent (Claude Code) on your PixInsight session.";
}

String AstroagentModule::Company() const
{
   return String();
}

String AstroagentModule::Author() const
{
   return "Jean-Jacques Martres";
}

String AstroagentModule::Copyright() const
{
   return "Copyright (c) 2026 Jean-Jacques Martres";
}

String AstroagentModule::TradeMarks() const
{
   return "PixInsight";
}

String AstroagentModule::OriginalFileName() const
{
#ifdef __PCL_MACOSX
   return "Astroagent-pxm.dylib";
#endif
#ifdef __PCL_LINUX
   return "Astroagent-pxm.so";
#endif
#ifdef __PCL_WINDOWS
   return "Astroagent-pxm.dll";
#endif
#ifdef __PCL_FREEBSD
   return "Astroagent-pxm.so";
#endif
}

void AstroagentModule::GetReleaseDate( int& year, int& month, int& day ) const
{
   year  = MODULE_RELEASE_YEAR;
   month = MODULE_RELEASE_MONTH;
   day   = MODULE_RELEASE_DAY;
}

void AstroagentModule::OnUnload()
{
   // PixInsight is quitting: stop the agent and detach the panel's handlers before
   // the core destroys the panel's widgets (pending WebView callbacks crashed on quit).
   if ( TheAstroagentInterface != nullptr )
      TheAstroagentInterface->Shutdown();
}

// ----------------------------------------------------------------------------

} // namespace pcl

PCL_MODULE_EXPORT int InstallPixInsightModule( int mode )
{
   new pcl::AstroagentModule;

   if ( mode == pcl::InstallMode::FullInstall )
   {
      new pcl::AstroagentProcess;
      new pcl::AstroagentInterface;
   }

   return 0;
}
