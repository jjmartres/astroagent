#include "AstroagentProcess.h"
#include "AstroagentInterface.h"
#include "PanelPage.h"

namespace pcl
{

AstroagentProcess* TheAstroagentProcess = nullptr;

AstroagentProcess::AstroagentProcess()
{
   TheAstroagentProcess = this;
}

IsoString AstroagentProcess::Id() const
{
   return "Astroagent";
}

IsoString AstroagentProcess::Category() const
{
   return "Astroagent";
}

uint32 AstroagentProcess::Version() const
{
   return 0x100;
}

String AstroagentProcess::Description() const
{
   return "<html><p>Runs a coding agent (Claude Code, headless) on the PixInsight session, from a docked panel. "
          "PixInsight stays free while the agent works; the agent acts in PixInsight through PJSR actions.</p></html>";
}

IsoString AstroagentProcess::IconImageSVG() const
{
   return panelpage::APP_ICON_SVG;
}

ProcessInterface* AstroagentProcess::DefaultInterface() const
{
   return TheAstroagentInterface;
}

ProcessImplementation* AstroagentProcess::Create() const
{
   return new AstroagentInstance( this );
}

ProcessImplementation* AstroagentProcess::Clone( const ProcessImplementation& p ) const
{
   const AstroagentInstance* instance = dynamic_cast<const AstroagentInstance*>( &p );
   return (instance != nullptr) ? new AstroagentInstance( *instance ) : nullptr;
}

bool AstroagentProcess::CanProcessViews() const
{
   return false;
}

bool AstroagentProcess::CanProcessGlobal() const
{
   return true;
}

// ----------------------------------------------------------------------------

AstroagentInstance::AstroagentInstance( const MetaProcess* m ) : ProcessImplementation( m )
{
}

AstroagentInstance::AstroagentInstance( const AstroagentInstance& x ) : ProcessImplementation( x )
{
}

void AstroagentInstance::Assign( const ProcessImplementation& )
{
}

bool AstroagentInstance::CanExecuteOn( const View&, String& whyNot ) const
{
   whyNot = "Astroagent does not process views: open its panel instead.";
   return false;
}

bool AstroagentInstance::CanExecuteGlobal( String& ) const
{
   return true;
}

bool AstroagentInstance::ExecuteGlobal()
{
   return true;
}

} // namespace pcl
