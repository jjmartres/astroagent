#ifndef __AstroagentProcess_h
#define __AstroagentProcess_h

#include <pcl/MetaProcess.h>
#include <pcl/ProcessImplementation.h>

namespace pcl
{

// The process behind the panel. It has no parameters: the panel is the point, and an instance does nothing.
class AstroagentProcess : public MetaProcess
{
public:

   AstroagentProcess();

   IsoString Id() const override;
   IsoString Category() const override;
   uint32 Version() const override;
   String Description() const override;
   IsoString IconImageSVG() const override;
   ProcessInterface* DefaultInterface() const override;
   ProcessImplementation* Create() const override;
   ProcessImplementation* Clone( const ProcessImplementation& ) const override;
   bool CanProcessViews() const override;
   bool CanProcessGlobal() const override;
};

class AstroagentInstance : public ProcessImplementation
{
public:

   AstroagentInstance( const MetaProcess* );
   AstroagentInstance( const AstroagentInstance& );

   void Assign( const ProcessImplementation& ) override;
   bool CanExecuteOn( const View&, String& whyNot ) const override;
   bool CanExecuteGlobal( String& whyNot ) const override;
   bool ExecuteGlobal() override;
};

extern AstroagentProcess* TheAstroagentProcess;

} // namespace pcl

#endif // __AstroagentProcess_h
