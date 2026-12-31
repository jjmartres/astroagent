// ProjectState.cpp: see ProjectState.h.

#include "ProjectState.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

namespace astroagent
{

std::string ProjectStateToolsJSON()
{
   return R"JSON( {"name":"get_project_state","description":"The state of an object's processing, kept by the panel across conversations and PixInsight restarts: the last stage done, each stage's status (done, started, redo) and decisions with the parameters applied. Call it first when the user asks to process or resume an object. Without object: the objects that have a state, with their last stage done.","inputSchema":{"type":"object","properties":{"object":{"type":"string","description":"The object's name as used for its folders, e.g. M20 or NGC6888"}}}},
 {"name":"load_project","description":"Load the object's PixInsight project again (the one the panel saves after each stage done): its images, their processing histories and previews, its process icons. Use it when resuming a processing whose views are no longer open (PixInsight was closed). PixInsight closes the images open now first, asking the user about modified ones: ask the user with ask_user before calling it. Always a job: end your turn after starting it; the panel sends you the result with the images now open.","inputSchema":{"type":"object","properties":{"object":{"type":"string"}},"required":["object"]}},
 {"name":"update_project_state","description":"Record a stage of an object's processing in its state ({state}/work/<OBJECT>/state.json, created at the first call). status started: the stage has begun (e.g. before run_wbpp, with its output_dir); done: its gate passed or its decision was made. Marking a stage done marks the later stages that were done as redo (their inputs changed). decisions: the stage's choices with the parameters applied ({mode, look, source, nights, wbpp_output_dir, masters, crop...}); they are merged into the object's decisions, a later value replacing an earlier one. Needs no approval.","inputSchema":{"type":"object","properties":{"object":{"type":"string"},"stage":{"type":"integer","description":"0 to 12, as in the guide"},"stage_name":{"type":"string"},"status":{"type":"string","enum":["started","done"]},"decisions":{"type":"object"},"note":{"type":"string","description":"One line on what happened"},"capture":{"type":"object","description":"What was captured, merged into the object's capture (stage 1, then whenever a value is learnt): {target, common_name, type, constellation, telescope, focal_mm, aperture_mm, camera, pixel_um, scale_arcsec_px, sensor_temp_c, gain, source, provider, filters: [{filter, subs, exposure_s, product, passes}] (filter: the name the files give it; product: the filter as sold, e.g. Askar ColourMagic D1, 6 nm; passes: the lines or colours it lets through, e.g. [\"Ha\", \"OIII\"]), nights: [\"YYYY-MM-DD\"]}. The project description, the documentation page, the processing notes, astrobin.json and the Reddit post are built from it; never a site's coordinates."},"previews":{"type":"array","items":{"type":"string"},"description":"The preview files save_preview wrote for this stage (paths), shown in the documentation page"}},"required":["object","stage","status"]}})JSON";
}

static bool ValidObject( const std::string& o );
bool ValidObjectName( const std::string& o ) { return ValidObject( o ); }

static bool ValidObject( const std::string& o )
{
   if ( o.empty() || o.size() > 64 || o == "." || o == ".." )
      return false;
   for ( char c : o )
      if ( !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '_' ||
             c == '-' || c == '+' || c == '.') )
         return false;
   return o[0] != '.' && o[0] != ' ';
}

static std::string ReadText( const std::string& path )
{
   std::ifstream f( path, std::ios::binary );
   if ( !f )
      return std::string();
   std::stringstream ss;
   ss << f.rdbuf();
   return ss.str();
}

static void MakeDirs( const std::string& p )
{
   for ( size_t at = 1; at <= p.size(); ++at )
      if ( at == p.size() || p[at] == '/' )
         mkdir( p.substr( 0, at ).c_str(), 0755 );
}

static std::string NowUTC()
{
   char stamp[32];
   time_t now = time( nullptr );
   strftime( stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%SZ", gmtime( &now ) );
   return stamp;
}

static mjson::Value& Field( mjson::Value& obj, const std::string& key )
{
   if ( obj.type != mjson::Value::Object )
   {
      obj = mjson::Value();
      obj.type = mjson::Value::Object;
   }
   for ( auto& kv : obj.o )
      if ( kv.first == key )
         return kv.second;
   obj.o.push_back( { key, mjson::Value() } );
   return obj.o.back().second;
}

static mjson::Value Str( const std::string& s )
{
   mjson::Value v;
   v.type = mjson::Value::String;
   v.s = s;
   return v;
}

static mjson::Value Num( double n )
{
   mjson::Value v;
   v.type = mjson::Value::Number;
   v.n = n;
   return v;
}

static std::string StatePath( const std::string& stateRoot, const std::string& object )
{
   return stateRoot + "/work/" + object + "/state.json";
}

ToolResult GetProjectState( const mjson::Value& args, const std::string& stateRoot )
{
   const std::string& object = args["object"].s;
   if ( object.empty() )
   {
      // Every object that has a state.
      std::string list;
      if ( DIR* d = opendir( (stateRoot + "/work").c_str() ) )
      {
         while ( dirent* e = readdir( d ) )
         {
            std::string n = e->d_name;
            if ( n == "." || n == ".." )
               continue;
            mjson::Value s;
            if ( !mjson::Parse( ReadText( StatePath( stateRoot, n ) ), s ) || !s.IsObject() )
               continue;
            list += std::string( list.empty() ? "" : "," ) + "{\"object\":" + mjson::Quote( n ) + ",\"last_stage_done\":" +
                    mjson::Dump( s["last_stage_done"] ) + ",\"updated\":" + mjson::Dump( s["updated"] ) + "}";
         }
         closedir( d );
      }
      return { list.empty() ? "No object has a processing state yet." : "[" + list + "]", false };
   }
   if ( !ValidObject( object ) )
      return { "object: letters, digits, spaces and _ - + . only (the name used for its folders).", true };
   std::string text = ReadText( StatePath( stateRoot, object ) );
   if ( text.empty() )
      return { "No processing state for " + object + ": a new processing.", false };
   return { text, false };
}

ToolResult UpdateProjectState( const mjson::Value& args, const std::string& stateRoot, const std::string& nowArg )
{
   const std::string& object = args["object"].s;
   if ( !ValidObject( object ) )
      return { "object: letters, digits, spaces and _ - + . only (the name used for its folders).", true };
   if ( !args["stage"].IsNumber() || args["stage"].n < 0 || args["stage"].n > 12 || args["stage"].n != int( args["stage"].n ) )
      return { "stage: a whole number from 0 to 12.", true };
   const std::string& status = args["status"].s;
   if ( status != "started" && status != "done" )
      return { "status: started or done.", true };
   if ( !args["decisions"].IsNull() && !args["decisions"].IsObject() )
      return { "decisions: an object.", true };
   if ( !args["capture"].IsNull() && !args["capture"].IsObject() )
      return { "capture: an object.", true };
   if ( !args["previews"].IsNull() && !args["previews"].IsArray() )
      return { "previews: a list of image files.", true };
   if ( mjson::Dump( args["decisions"] ).size() > 65536 )
      return { "decisions: too large (64 KB at most); keep the parameters, not the data.", true };

   std::string path = StatePath( stateRoot, object );
   std::string now = nowArg.empty() ? NowUTC() : nowArg;
   mjson::Value state;
   if ( !mjson::Parse( ReadText( path ), state ) || !state.IsObject() )
   {
      state = mjson::Value();
      state.type = mjson::Value::Object;
      Field( state, "object" ) = Str( object );
      Field( state, "created" ) = Str( now );
   }
   int stage = int( args["stage"].n );
   std::string key = std::to_string( stage );

   // Every top-level field exists before references into the state are taken (adding one moves the others).
   for ( const char* f : { "last_stage_done", "capture", "decisions", "stages", "updated" } )
      Field( state, f );
   mjson::Value& stages = Field( state, "stages" );
   if ( !stages.IsObject() )
   {
      stages = mjson::Value();
      stages.type = mjson::Value::Object;
   }
   if ( status == "done" )
      for ( auto& kv : stages.o )
         if ( std::atoi( kv.first.c_str() ) > stage && kv.second["status"].s == "done" )
            Field( kv.second, "status" ) = Str( "redo" );

   mjson::Value& entry = Field( stages, key );
   if ( args["stage_name"].IsString() )
      Field( entry, "name" ) = args["stage_name"];
   Field( entry, "status" ) = Str( status );
   Field( entry, "at" ) = Str( now );
   if ( args["note"].IsString() )
      Field( entry, "note" ) = args["note"];
   if ( args["decisions"].IsObject() )
   {
      mjson::Value& d = Field( entry, "decisions" );
      mjson::Value& all = Field( state, "decisions" );   // exists: no reference moves
      for ( const auto& kv : args["decisions"].o )
      {
         Field( d, kv.first ) = kv.second;
         Field( all, kv.first ) = kv.second;
      }
   }
   if ( args["capture"].IsObject() )
   {
      mjson::Value& capture = Field( state, "capture" );   // exists: no reference moves
      for ( const auto& kv : args["capture"].o )
         Field( capture, kv.first ) = kv.second;
   }
   if ( args["previews"].IsArray() )
   {
      mjson::Value& previews = Field( entry, "previews" );
      if ( !previews.IsArray() )
      {
         previews = mjson::Value();
         previews.type = mjson::Value::Array;
      }
      for ( const mjson::Value& p : args["previews"].a )
         if ( p.IsString() && std::none_of( previews.a.begin(), previews.a.end(),
                                            [&]( const mjson::Value& q ) { return q.s == p.s; } ) )
            previews.a.push_back( p );
   }
   if ( status == "done" )
      Field( state, "last_stage_done" ) = Num( stage );
   Field( state, "updated" ) = Str( now );

   // Written whole to a temporary file, then renamed: a crash never leaves half a state.
   MakeDirs( stateRoot + "/work/" + object );
   std::string tmp = path + ".tmp";
   {
      std::ofstream f( tmp, std::ios::binary );
      f << mjson::Dump( state );
      if ( !f )
         return { "Could not write " + tmp + ".", true };
   }
   if ( std::rename( tmp.c_str(), path.c_str() ) != 0 )
      return { "Could not write " + path + ".", true };
   return { "Recorded: " + object + " stage " + key + " " + status + " (" + path + ").", false };
}

// Rewrites the object's state with one top-level field changed by edit (nothing if there is no state).
template <class F>
static void EditState( const std::string& stateRoot, const std::string& object, F edit )
{
   std::string file = StatePath( stateRoot, object );
   mjson::Value state;
   if ( !ValidObject( object ) || !mjson::Parse( ReadText( file ), state ) || !state.IsObject() )
      return;
   edit( state );
   std::string tmp = file + ".tmp";
   {
      std::ofstream f( tmp, std::ios::binary );
      f << mjson::Dump( state );
      if ( !f )
         return;
   }
   std::rename( tmp.c_str(), file.c_str() );
}

void RecordSession( const std::string& stateRoot, const std::string& object, const std::string& agent,
                    const std::string& sessionId, const std::string& nowArg )
{
   if ( agent.empty() || sessionId.empty() )
      return;
   EditState( stateRoot, object, [&]( mjson::Value& state ) {
      mjson::Value s;
      s.type = mjson::Value::Object;
      Field( s, "id" ) = Str( sessionId );
      Field( s, "saved" ) = Str( nowArg.empty() ? NowUTC() : nowArg );
      Field( Field( state, "sessions" ), agent ) = s;
   } );
}

void AddWorkTime( const std::string& stateRoot, const std::string& object, double seconds, int turns )
{
   if ( !(seconds > 0) && turns <= 0 )
      return;
   EditState( stateRoot, object, [&]( mjson::Value& state ) {
      mjson::Value& p = Field( state, "processing" );
      // One field at a time: adding a field moves the others (a reference would no longer hold).
      const double active = p["active_s"].IsNumber() ? p["active_s"].n : 0;
      const double count = p["turns"].IsNumber() ? p["turns"].n : 0;
      Field( p, "active_s" ) = Num( std::round( active + std::max( 0.0, seconds ) ) );
      Field( p, "turns" ) = Num( count + std::max( 0, turns ) );
   } );
}

bool ForgetSession( const std::string& stateRoot, const std::string& object, const std::string& agent,
                    const std::string& sessionId )
{
   bool forgot = false;
   EditState( stateRoot, object, [&]( mjson::Value& state ) {
      for ( auto& kv : state.o )
         if ( kv.first == "sessions" && kv.second.IsObject() )
         {
            auto& list = kv.second.o;
            for ( auto it = list.begin(); it != list.end(); ++it )
               if ( it->first == agent && it->second["id"].s == sessionId )
               {
                  list.erase( it );
                  forgot = true;
                  break;
               }
         }
   } );
   return forgot;
}

std::vector<ObjectSession> ListSessions( const std::string& stateRoot, const std::string& agent )
{
   std::vector<ObjectSession> out;
   if ( DIR* d = opendir( (stateRoot + "/work").c_str() ) )
   {
      while ( dirent* e = readdir( d ) )
      {
         std::string n = e->d_name;
         if ( !ValidObject( n ) )
            continue;
         mjson::Value s;
         if ( !mjson::Parse( ReadText( StatePath( stateRoot, n ) ), s ) || !s.IsObject() )
            continue;
         for ( const auto& kv : s["sessions"].o )
         {
            const mjson::Value& session = kv.second;
            if ( (!agent.empty() && kv.first != agent) || !session["id"].IsString() || session["id"].s.empty() )
               continue;
            out.push_back( { n, kv.first, session["id"].s, session["saved"].s,
                             s["last_stage_done"].IsNumber() ? int( s["last_stage_done"].n ) : -1 } );
         }
      }
      closedir( d );
   }
   std::sort( out.begin(), out.end(), []( const ObjectSession& a, const ObjectSession& b ) { return a.saved > b.saved; } );
   return out;
}

std::string ProjectFilePath( const std::string& outputRoot, const std::string& object )
{
   if ( !ValidObject( object ) )
      return std::string();
   return outputRoot + "/" + object + "/pixinsight/" + object + ".pxiproject";
}

void RecordProjectFile( const std::string& stateRoot, const std::string& object, const std::string& path, int stage,
                        const std::string& nowArg )
{
   std::string file = StatePath( stateRoot, object );
   mjson::Value state;
   if ( !ValidObject( object ) || !mjson::Parse( ReadText( file ), state ) || !state.IsObject() )
      return;
   mjson::Value p;
   p.type = mjson::Value::Object;
   Field( p, "path" ) = Str( path );
   Field( p, "saved" ) = Str( nowArg.empty() ? NowUTC() : nowArg );
   Field( p, "stage" ) = Num( stage );
   Field( state, "pixinsight_project" ) = p;
   std::string tmp = file + ".tmp";
   {
      std::ofstream f( tmp, std::ios::binary );
      f << mjson::Dump( state );
      if ( !f )
         return;
   }
   std::rename( tmp.c_str(), file.c_str() );
}

} // namespace astroagent
