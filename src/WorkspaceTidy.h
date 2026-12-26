// Keeping PixInsight's workspace tidy while the agent works: which windows to show, hide or leave, decided from
// the windows before and after a tool. Pure logic (no PCL), so it is tested with the portable tests; the interface
// applies the plan with ImageWindow and Console.

#ifndef __WorkspaceTidy_h
#define __WorkspaceTidy_h

#include <algorithm>
#include <set>
#include <string>
#include <vector>

namespace astroagent
{

struct WindowInfo
{
   std::string id;           // the main view's identifier
   bool        iconic = false;
   bool        hidden = false;   // neither shown nor an icon (a checkpoint the panel hid)
};

struct TidyPlan
{
   bool                     hideConsole = false;
   std::string              focus;      // brought to front (deiconized if needed), empty: none
   bool                     fitFocus = false;   // zoom it to fit (a window the tool created)
   std::vector<std::string> hide;       // out of the way, still in the View Explorer and the view list
};

// A temporary view of a tool (save_preview's __aa_preview_tmp...): never touched, the tool closes it.
inline bool IsTemporaryView( const std::string& id ) { return id.compare( 0, 5, "__aa_" ) == 0; }

// A checkpoint: <view>_cp<stage>[...] (clone_image before a destructive step, guide ground rule 7).
inline bool IsCheckpointView( const std::string& id )
{
   for ( size_t p = id.find( "_cp" ); p != std::string::npos; p = id.find( "_cp", p + 1 ) )
      if ( p > 0 && p + 3 < id.size() && id[p + 3] >= '0' && id[p + 3] <= '9' )
         return true;
   return false;
}

// Tools that do not run anything in PixInsight: the workspace is left as it is, the console too.
inline bool LeavesWorkspace( const std::string& tool )
{
   static const std::set<std::string> none = {
      "ask_user", "get_guide", "pixinsight_context", "get_project_state", "update_project_state", "job_status",
      "cancel_job", "arrange_workspace", "archive_project" };
   return none.count( tool ) > 0;
}

// Whether a tool may have changed an image (or made one): the project is saved at the end of that turn.
inline bool ChangesImages( const std::string& tool );

// Tools that run in PixInsight but keep the layout: read-only measures and files, and the ones that bring their own
// layout (a loaded project, WBPP). Only the console is hidden after them.
inline bool KeepsLayout( const std::string& tool )
{
   static const std::set<std::string> keep = {
      "load_project", "run_wbpp", "wbpp_status", "save_preview", "export_image", "list_open_images", "find_filters",
      "ensure_dir", "get_image_dimensions", "get_image_stats", "astroagent_selftest" };
   return keep.count( tool ) > 0 || tool.compare( 0, 8, "measure_" ) == 0;
}

inline bool ChangesImages( const std::string& tool )
{
   return !LeavesWorkspace( tool ) && !KeepsLayout( tool );
}

// The icons to hide when the agent is ready or a project was loaded: every icon but temporary views. The shown
// windows stay as they are (a comparison the agent set up before PixInsight was closed).
inline std::vector<std::string> IconsToHide( const std::vector<WindowInfo>& windows )
{
   std::vector<std::string> ids;
   for ( const WindowInfo& w : windows )
      if ( w.iconic && !IsTemporaryView( w.id ) )
         ids.push_back( w.id );
   return ids;
}

// The plan after a tool. before/after: the image windows; argViews: the views the call named (view_id, target...),
// in that order. In front: the newest window the tool created (not a checkpoint), else the first named view that
// exists, else, when no image would be shown (the view in front was closed), the newest other view. The other views
// (and icons) are hidden, so the one being worked on is alone with the panel; without a view in front, only new
// checkpoints are hidden.
// A failed tool changes nothing: its message stays in the console.
inline TidyPlan PlanTidy( const std::string& tool, bool failed, const std::vector<WindowInfo>& before,
                          const std::vector<WindowInfo>& after, const std::vector<std::string>& argViews )
{
   TidyPlan plan;
   if ( failed || LeavesWorkspace( tool ) )
      return plan;
   plan.hideConsole = true;
   if ( KeepsLayout( tool ) )
      return plan;
   std::set<std::string> old;
   for ( const WindowInfo& w : before )
      old.insert( w.id );
   std::set<std::string> now;
   for ( const WindowInfo& w : after )
      now.insert( w.id );
   for ( const WindowInfo& w : after )   // newest last
      if ( !old.count( w.id ) && !IsTemporaryView( w.id ) && !IsCheckpointView( w.id ) )
      {
         plan.focus = w.id;
         plan.fitFocus = true;
      }
   if ( plan.focus.empty() )
      for ( const std::string& v : argViews )
         if ( now.count( v ) && !IsTemporaryView( v ) && !IsCheckpointView( v ) )
         {
            plan.focus = v;
            break;
         }
   if ( plan.focus.empty() )
   {
      // The tool closed the view in front (a clone closed...): no image would be shown. The newest view the panel
      // hid (not a checkpoint) comes back.
      bool shown = false;
      for ( const WindowInfo& w : after )
         shown = shown || (!w.hidden && !w.iconic && !IsTemporaryView( w.id ));
      if ( !shown )
         for ( const WindowInfo& w : after )
            if ( !IsTemporaryView( w.id ) && !IsCheckpointView( w.id ) )
               plan.focus = w.id;
   }
   for ( const WindowInfo& w : after )
   {
      if ( w.hidden || IsTemporaryView( w.id ) || w.id == plan.focus )
         continue;
      if ( !plan.focus.empty() || (IsCheckpointView( w.id ) && !old.count( w.id )) )
         plan.hide.push_back( w.id );
   }
   return plan;
}

// The comparison image of arrange_workspace (compare): the views side by side at one height, no larger than any of
// them, the whole at most maxWidth wide; a gap between the panels and a band above them for the labels.
struct CompareLayout
{
   int height = 0;              // of each panel
   std::vector<int> widths;     // of each panel
   int gap = 0;
   int band = 0;                // the label band above the panels
   int totalWidth = 0;
};

inline CompareLayout PlanCompare( const std::vector<std::pair<int, int>>& sizes,   // width, height of each view
                                  int maxWidth = 4096, int maxHeight = 2048 )
{
   CompareLayout l;
   if ( sizes.empty() )
      return l;
   double aspects = 0;
   int h = maxHeight;
   for ( const auto& s : sizes )
   {
      if ( s.first <= 0 || s.second <= 0 )
         return l;
      h = std::min( h, s.second );
      aspects += double( s.first ) / s.second;
   }
   const int n = int( sizes.size() );
   int gap = std::max( 4, h / 100 );
   if ( h * aspects + gap * (n - 1) > maxWidth )
   {
      h = int( (maxWidth - gap * (n - 1)) / aspects );
      gap = std::max( 4, h / 100 );
   }
   h = std::max( h, 16 );
   l.height = h;
   l.gap = gap;
   l.band = std::max( 24, h / 14 );
   l.totalWidth = gap * (n - 1);
   for ( const auto& s : sizes )
   {
      int w = std::max( 1, int( double( h ) * s.first / s.second + 0.5 ) );
      w = std::min( w, s.first );
      l.widths.push_back( w );
      l.totalWidth += w;
   }
   return l;
}

} // namespace astroagent

#endif // __WorkspaceTidy_h
