#ifndef __AstroagentModule_h
#define __AstroagentModule_h

#include <pcl/MetaModule.h>

namespace pcl
{

class AstroagentModule : public MetaModule
{
public:

   AstroagentModule();

   const char* Version() const override;
   IsoString Name() const override;
   String Description() const override;
   String Company() const override;
   String Author() const override;
   String Copyright() const override;
   String TradeMarks() const override;
   String OriginalFileName() const override;
   void GetReleaseDate( int& year, int& month, int& day ) const override;
   void OnUnload() override;
};

} // namespace pcl

#endif // __AstroagentModule_h
