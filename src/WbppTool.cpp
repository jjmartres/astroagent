#include "WbppTool.h"

#include <algorithm>
#include <ctime>
#include <dirent.h>
#include <fstream>
#include <regex>
#include <sstream>
#include <sys/stat.h>
#include <vector>


namespace astroagent
{

static const char* KEYWORD_MODES[] = { "pre", "post", "prepost" };
static const char* REJECTION[] = { "PercentileClip", "WinsorizedSigma", "LinearFit", "ESD", "RCR", "Auto" };
// rejection_4 takes the ImageIntegration constant itself, not WBPP's list index (its automation help says 0..5, but
// WBPP stores the value as engine.rejection, an ImageIntegration.Rejection_* constant; 3 is SigmaClip). Auto is
// WBPP's own BPP.REJECTION_AUTO.
static const int REJECTION_VALUE[] = { 2 /* PercentileClip */, 4 /* WinsorizedSigmaClip */, 6 /* LinearFit */,
                                       8 /* Rejection_ESD */, 9 /* Rejection_RCR */, 999 /* BPP.REJECTION_AUTO */ };
static const char* WEIGHTS[] = { "PSFSignal", "PSFSNR", "PSFScaleSNR", "SNREstimate" };                      // subframesWeightsMethod 0..3
static const char* FS_METRICS[] = { "FWHM", "eccentricity", "SNR", "PSFSignalWeight", "median", "numberOfStars" };

template <size_t N>
static int IndexOf( const char* const ( &list )[N], const std::string& v )
{
   for ( size_t i = 0; i < N; ++i )
      if ( v == list[i] )
         return int( i );
   return -1;
}

const char* WbppToolsJSON()
{
   return R"JSON( {"name":"run_wbpp","description":"Run WeightedBatchPreprocessing (WBPP) in this PixInsight over input_dirs, writing into output_dir, which must not hold an earlier WBPP run (refused: ask the user to reuse it or to pick a new output_dir). Always a job: the call returns a job id at once, and PixInsight is busy until WBPP ends; WBPP's own window shows its progress to the user and its Cancel button stops it. When it has ended, the panel sends you a message with the result: end your turn after starting it, do not poll job_status. output_dir must lie inside the workspace's output folder (a relative path is resolved there) or its agentic folder. Only the parameters given are passed; WBPP's own saved settings apply to the rest (a colour camera needs CFA/debayer enabled once in the WBPP dialog). Interactive local normalization and frame selection are turned off, and so is WBPP's automatic integration mode (FastIntegration) unless extra_params sets autoIntegrationMode. optimize_darks and drizzle_scale are set on every light group by a generated pipeline-builder script. extra_params passes further WBPP automation parameters by name.","inputSchema":{"type":"object","properties":{"input_dirs":{"type":"array","items":{"type":"string"},"description":"Absolute folders WBPP scans recursively for lights, darks, flats and bias"},"output_dir":{"type":"string","description":"WBPP output folder: relative to the output folder, or absolute inside the output or agentic folder"},"keywords":{"type":"array","items":{"type":"object","properties":{"name":{"type":"string"},"mode":{"type":"string","enum":["pre","post","prepost"]}}},"description":"Grouping keywords [{name, mode}]"},"reference_image":{"type":"string","description":"Registration reference image file"},"reference":{"type":"string","enum":["auto","auto_by_keyword"],"description":"Automatic registration reference: one for all, or one per value of reference_keyword"},"reference_keyword":{"type":"string"},"image_registration":{"type":"boolean"},"distortion_correction":{"type":"boolean"},"plate_solve":{"type":"boolean"},"local_normalization":{"type":"boolean"},"integrate":{"type":"boolean"},"autocrop":{"type":"boolean"},"generate_rejection_maps":{"type":"boolean"},"rejection":{"type":"string","enum":["PercentileClip","WinsorizedSigma","LinearFit","ESD","RCR","Auto"],"description":"Pixel rejection for lights (rejection_4)."},"weights":{"type":"string","enum":["none","PSFSignal","PSFSNR","PSFScaleSNR","SNREstimate"]},"frame_selection":{"type":"array","items":{"type":"object","properties":{"metric":{"type":"string","enum":["FWHM","eccentricity","SNR","PSFSignalWeight","median","numberOfStars"]},"value":{"type":"number"},"compare":{"type":"string","enum":["less","greater"]}}}},"optimize_darks":{"type":"boolean"},"drizzle_scale":{"type":"number"},"extra_params":{"type":"object","description":"Further WBPP automation parameters, {name: value}"}},"required":["input_dirs","output_dir"]}},
 {"name":"wbpp_status","description":"What a WBPP output folder holds: the masters in <output_dir>/master, the .xisf count in each subfolder of registered and calibrated, and the WBPP log files. output_dir as for run_wbpp; omitted: the last run_wbpp output folder of this session.","inputSchema":{"type":"object","properties":{"output_dir":{"type":"string"}}}})JSON";
}

// ----------------------------------------------------------------------------

static bool Exists( const std::string& p )
{
   struct stat st;
   return stat( p.c_str(), &st ) == 0;
}

static bool IsDir( const std::string& p )
{
   struct stat st;
   return stat( p.c_str(), &st ) == 0 && S_ISDIR( st.st_mode );
}

static void MakeDirs( const std::string& p )
{
   for ( size_t at = 1; at <= p.size(); ++at )
      if ( at == p.size() || p[at] == '/' )
         mkdir( p.substr( 0, at ).c_str(), 0755 );
}

// "/a/b/../c/./d" -> "/a/c/d"; relative paths are joined to base first.
static std::string Normalize( const std::string& path, const std::string& base )
{
   std::string p = (!path.empty() && path[0] == '/') ? path : base + "/" + path;
   std::vector<std::string> parts;
   std::stringstream ss( p );
   for ( std::string part; std::getline( ss, part, '/' ); )
      if ( part.empty() || part == "." )
         continue;
      else if ( part == ".." )
      {
         if ( !parts.empty() )
            parts.pop_back();
      }
      else
         parts.push_back( part );
   std::string out;
   for ( const std::string& part : parts )
      out += "/" + part;
   return out.empty() ? "/" : out;
}

static bool Inside( const std::string& p, const std::string& root )
{
   std::string r = Normalize( root, "/" );
   return p == r || p.compare( 0, r.size() + 1, r + "/" ) == 0;
}

static void WriteFile( const std::string& path, const std::string& text )
{
   std::ofstream( path, std::ios::binary ) << text;
}

static std::vector<std::string> List( const std::string& dir, bool dirs )
{
   std::vector<std::string> out;
   if ( DIR* d = opendir( dir.c_str() ) )
   {
      while ( dirent* e = readdir( d ) )
      {
         std::string n = e->d_name;
         if ( n == "." || n == ".." )
            continue;
         if ( IsDir( dir + "/" + n ) == dirs )
            out.push_back( n );
      }
      closedir( d );
   }
   std::sort( out.begin(), out.end() );
   return out;
}

static std::vector<std::string> Xisf( const std::string& dir )
{
   std::vector<std::string> out;
   for ( const std::string& f : List( dir, false ) )
      if ( f.size() > 5 )
      {
         std::string ext = f.substr( f.size() - 5 );
         std::transform( ext.begin(), ext.end(), ext.begin(), ::tolower );
         if ( ext == ".xisf" )
            out.push_back( f );
      }
   return out;
}

static std::string JsonList( const std::vector<std::string>& v )
{
   std::string o = "[";
   for ( size_t i = 0; i < v.size(); ++i )
      o += (i ? "," : "") + mjson::Quote( v[i] );
   return o + "]";
}

// ----------------------------------------------------------------------------

std::string WbppArgs( const mjson::Value& in, const std::string& script, const std::string& outputDir,
                      const std::string& builderPath, std::string& error )
{
   std::vector<std::string> a;
   // PixInsight splits a -r value on commas, so no value may hold one.
   auto noComma = [&]( const std::string& v, const std::string& label ) -> bool
   {
      if ( v.find( ',' ) == std::string::npos )
         return true;
      error = label + ": WBPP's command line cannot carry a comma (" + v + ")";
      return false;
   };
   static const std::regex paramName( "^[A-Za-z][A-Za-z0-9_.]*$" ), keywordName( "^[A-Za-z][A-Za-z0-9_-]*$" );
   if ( !noComma( script, "WBPP.js path" ) )
      return std::string();
   a.push_back( script );
   a.push_back( "automationMode=true" );
   if ( !in["input_dirs"].IsArray() || in["input_dirs"].a.empty() )
   {
      error = "input_dirs: expected a non-empty array of folders";
      return std::string();
   }
   for ( const mjson::Value& d : in["input_dirs"].a )
   {
      if ( !noComma( d.s, "input_dirs" ) )
         return std::string();
      a.push_back( "dir=" + d.s );
   }
   if ( !noComma( outputDir, "output_dir" ) )
      return std::string();
   a.push_back( "outputDirectory=" + outputDir );
   if ( !in["keywords"].IsNull() )
   {
      if ( !in["keywords"].IsArray() )
      {
         error = "keywords: expected [{name, mode}]";
         return std::string();
      }
      std::string ks;
      for ( size_t i = 0; i < in["keywords"].a.size(); ++i )
      {
         const mjson::Value& k = in["keywords"].a[i];
         std::string mode = k["mode"].IsString() ? k["mode"].s : "pre";
         if ( !std::regex_match( k["name"].s, keywordName ) )
         {
            error = "keywords[" + std::to_string( i ) + "].name: a FITS or path keyword name";
            return std::string();
         }
         if ( IndexOf( KEYWORD_MODES, mode ) < 0 )
         {
            error = "keywords[" + std::to_string( i ) + "].mode: pre, post or prepost";
            return std::string();
         }
         ks += (ks.empty() ? "" : ";") + k["name"].s + " " + mode;
      }
      a.push_back( "keywords=" + ks );
      a.push_back( std::string( "groupingKeywordsEnabled=" ) + (ks.empty() ? "false" : "true") );
   }
   if ( in["reference_image"].IsString() )
   {
      if ( !in["reference"].IsNull() )
      {
         error = "reference_image and reference: give one of them";
         return std::string();
      }
      if ( !noComma( in["reference_image"].s, "reference_image" ) )
         return std::string();
      a.push_back( "referenceImage=" + in["reference_image"].s );
      a.push_back( "bestFrameReferenceMethod=0" );
   }
   else if ( in["reference"].IsString() )
   {
      if ( in["reference"].s == "auto" )
         a.push_back( "bestFrameReferenceMethod=1" );
      else if ( in["reference"].s == "auto_by_keyword" )
      {
         if ( !std::regex_match( in["reference_keyword"].s, paramName ) )
         {
            error = "reference_keyword: needed with reference auto_by_keyword";
            return std::string();
         }
         a.push_back( "bestFrameReferenceMethod=2" );
         a.push_back( "bestFrameReferenceKeyword=" + in["reference_keyword"].s );
      }
      else
      {
         error = "reference: auto or auto_by_keyword";
         return std::string();
      }
   }
   static const std::pair<const char*, const char*> flags[] = {
      { "image_registration", "imageRegistration" }, { "distortion_correction", "distortionCorrection" },
      { "plate_solve", "platesolve" }, { "local_normalization", "localNormalization" }, { "integrate", "integrate" },
      { "autocrop", "autocrop" }, { "generate_rejection_maps", "generateRejectionMaps" } };
   for ( const auto& f : flags )
      if ( !in[f.first].IsNull() )
      {
         if ( !in[f.first].IsBool() )
         {
            error = std::string( f.first ) + ": expected a boolean";
            return std::string();
         }
         a.push_back( std::string( f.second ) + "=" + (in[f.first].b ? "true" : "false") );
      }
   if ( !in["local_normalization"].IsNull() )
      a.push_back( "localNormalizationInteractiveMode=false" );
   if ( !in["rejection"].IsNull() )
   {
      int i = IndexOf( REJECTION, in["rejection"].s );
      if ( i < 0 )
      {
         error = "rejection: PercentileClip, WinsorizedSigma, LinearFit, ESD, RCR or Auto";
         return std::string();
      }
      a.push_back( "rejection_4=" + std::to_string( REJECTION_VALUE[i] ) );
   }
   if ( !in["weights"].IsNull() )
   {
      if ( in["weights"].s == "none" )
         a.push_back( "subframeWeightingEnabled=false" );
      else
      {
         int i = IndexOf( WEIGHTS, in["weights"].s );
         if ( i < 0 )
         {
            error = "weights: none, PSFSignal, PSFSNR, PSFScaleSNR or SNREstimate";
            return std::string();
         }
         a.push_back( "subframeWeightingEnabled=true" );
         a.push_back( "subframesWeightsMethod=" + std::to_string( i ) );
      }
   }
   if ( !in["frame_selection"].IsNull() )
   {
      const mjson::Value& fs = in["frame_selection"];
      a.push_back( std::string( "frameSelectionEnabled=" ) + (fs.a.empty() ? "false" : "true") );
      a.push_back( "frameSelectionInteractive=false" );
      for ( size_t i = 0; i < fs.a.size(); ++i )
      {
         const mjson::Value& f = fs.a[i];
         if ( IndexOf( FS_METRICS, f["metric"].s ) < 0 || !f["value"].IsNumber() ||
              (f["compare"].s != "less" && f["compare"].s != "greater") )
         {
            error = "frame_selection[" + std::to_string( i ) + "]: {metric, value (a number), compare less or greater}";
            return std::string();
         }
         std::ostringstream v;
         v << f["value"].n;
         a.push_back( "frameSelection." + f["metric"].s + ".enabled=true" );
         a.push_back( "frameSelection." + f["metric"].s + ".value=" + v.str() );
         a.push_back( "frameSelection." + f["metric"].s + ".compareMode=" + (f["compare"].s == "less" ? "0" : "1") );
      }
   }
   // WBPP's automatic integration mode switches large groups to FastIntegration, which gate G2 refuses: off unless
   // extra_params says otherwise.
   bool autoIntegrationGiven = false;
   for ( const auto& kv : in["extra_params"].o )
      autoIntegrationGiven = autoIntegrationGiven || kv.first == "autoIntegrationMode";
   if ( !autoIntegrationGiven )
      a.push_back( "autoIntegrationMode=false" );
   if ( !builderPath.empty() )
   {
      if ( !noComma( builderPath, "pipeline builder path" ) )
         return std::string();
      a.push_back( "usePipelineBuilderScript=true" );
      a.push_back( "pipelineBuilderScriptFile=" + builderPath );
   }
   if ( !in["extra_params"].IsNull() )
   {
      if ( !in["extra_params"].IsObject() )
      {
         error = "extra_params: expected an object of WBPP automation parameters";
         return std::string();
      }
      for ( const auto& kv : in["extra_params"].o )
      {
         if ( !std::regex_match( kv.first, paramName ) )
         {
            error = "extra_params: " + kv.first + " is not a WBPP parameter name";
            return std::string();
         }
         std::string v;
         if ( kv.second.IsString() )
            v = kv.second.s;
         else if ( kv.second.IsBool() )
            v = kv.second.b ? "true" : "false";
         else if ( kv.second.IsNumber() )
         {
            std::ostringstream o;
            o << kv.second.n;
            v = o.str();
         }
         else
         {
            error = "extra_params." + kv.first + ": a string, number or boolean";
            return std::string();
         }
         if ( !noComma( v, "extra_params." + kv.first ) )
            return std::string();
         a.push_back( kv.first + "=" + v );
      }
   }
   std::string r;
   for ( size_t i = 0; i < a.size(); ++i )
      r += (i ? "," : "") + a[i];
   return r;
}

// ----------------------------------------------------------------------------

static std::string s_lastOutput;   // the last run_wbpp output folder, wbpp_status's default

WbppPrepared PrepareWbpp( const mjson::Value& in, const WbppPaths& paths )
{
   WbppPrepared w;
   auto fail = [&]( const std::string& e ) { w.error = e; return w; };
   if ( !Exists( paths.wbppScript ) )
      return fail( "WBPP.js not found at " + paths.wbppScript + "." );
   for ( const mjson::Value& d : in["input_dirs"].a )
      if ( d.s.empty() || d.s[0] != '/' || !IsDir( d.s ) )
         return fail( "input_dirs: folder not found (an absolute path is needed): " + d.s );
   if ( !in["output_dir"].IsString() || in["output_dir"].s.empty() )
      return fail( "output_dir: expected a folder" );
   std::string out = Normalize( in["output_dir"].s, paths.outputRoot );
   if ( !Inside( out, paths.outputRoot ) && !Inside( out, paths.stateRoot ) )
      return fail( "output_dir must be inside " + paths.outputRoot + " or " + paths.stateRoot + "; " + in["output_dir"].s +
                   " resolves to " + out );
   // An earlier run's files: WBPP would not replace them but write its own beside them with a _(2) suffix, and the
   // two runs' masters would mix. The agent asks the user to reuse that run or to pick a new output_dir.
   {
      size_t masters = Xisf( out + "/master" ).size();
      bool frames = !List( out + "/registered", true ).empty() || !List( out + "/calibrated", true ).empty();
      if ( masters > 0 || frames )
         return fail( "Refused: " + out + " already holds an earlier WBPP run (" + std::to_string( masters ) +
                      " master(s)" + ( frames ? ", calibrated or registered frames" : "" ) + "). WBPP would not replace "
                      "these files but write its own beside them with a _(2) suffix, mixing two runs. Ask the user with "
                      "ask_user: reuse that run (wbpp_status shows it; no new run), or run again into a new output_dir "
                      "such as " + in["output_dir"].s + "-<YYYYMMDD-HHMM>. Do not delete or move the earlier run yourself." );
   }
   if ( in["reference_image"].IsString() && !Exists( in["reference_image"].s ) )
      return fail( "reference_image not found: " + in["reference_image"].s );
   if ( !in["drizzle_scale"].IsNull() && !(in["drizzle_scale"].IsNumber() && in["drizzle_scale"].n > 0) )
      return fail( "drizzle_scale: a number > 0" );

   char stamp[32];
   time_t now = time( nullptr );
   strftime( stamp, sizeof stamp, "%Y%m%dT%H%M%SZ", gmtime( &now ) );
   std::string dir = paths.runsDir + "/wbpp_" + stamp;
   MakeDirs( out );

   std::string builder;
   bool optimize = in["optimize_darks"].IsBool() && in["optimize_darks"].b;
   if ( optimize || in["drizzle_scale"].IsNumber() )
   {
      MakeDirs( dir );
      builder = dir + "/pipeline_builder.js";
      std::ostringstream b;
      b << "var __n = 0;\nengine.groupsManager.groups.forEach(function (g) {\n   if (g.imageType != ImageType.Light) return;\n   __n++;\n";
      if ( optimize )
         b << "   g.optimizeMasterDark = true;\n";
      if ( in["drizzle_scale"].IsNumber() )
         b << "   g.setDrizzleData({ enabled: true, scale: " << in["drizzle_scale"].n << " });\n";
      b << "});\nconsole.noteln(\"*** run_wbpp pipeline builder: light groups set: \", __n);\n"
           "engine.pipelineManager.buildPipelineForLight();\n";
      WriteFile( builder, b.str() );
   }
   std::string r = WbppArgs( in, paths.wbppScript, out, builder, w.error );
   if ( r.empty() )
      return w;
   // The arguments, one by one (the -r value is split on commas, none of which can be inside a value), less the script.
   std::stringstream ss( r );
   std::string item;
   std::getline( ss, item, ',' );
   while ( std::getline( ss, item, ',' ) )
   {
      if ( item.find( '"' ) != std::string::npos )
         return fail( "A WBPP argument cannot hold a double quote: " + item );
      w.arguments.push_back( item );
   }
   w.outputDir = out;
   s_lastOutput = out;
   return w;
}

std::string WbppConsoleCommand( const WbppPrepared& w, const std::string& script )
{
   std::string c = "run";
   for ( const std::string& a : w.arguments )
      c += " -a=\"" + a + "\"";
   return c + " \"" + script + "\"";
}

ToolResult WbppReport( const std::string& out )
{
   auto counts = [&]( const std::string& sub )
   {
      std::string o = "{";
      bool first = true;
      for ( const std::string& g : List( out + "/" + sub, true ) )
      {
         o += (first ? "" : ",") + mjson::Quote( g ) + ":" + std::to_string( Xisf( out + "/" + sub + "/" + g ).size() );
         first = false;
      }
      return o + "}";
   };
   std::vector<std::string> logs;
   for ( const std::string& f : List( out + "/logs", false ) )
      logs.push_back( out + "/logs/" + f );
   std::vector<std::string> masters = Xisf( out + "/master" );
   std::string body = "{\"outputDir\":" + mjson::Quote( out ) + ",\"masters\":" + JsonList( masters ) +
                      ",\"registeredPerGroup\":" + counts( "registered" ) + ",\"calibratedPerGroup\":" + counts( "calibrated" ) +
                      ",\"wbppLogs\":" + JsonList( logs ) + "}";
   if ( masters.empty() )
      return { "No master in " + out + "/master: WBPP did not finish, was cancelled or failed (its log says why).\n" + body, true };
   return { body, false };
}

ToolResult WbppStatus( const mjson::Value& in, const WbppPaths& paths )
{
   std::string out = in["output_dir"].IsString() && !in["output_dir"].s.empty() ? Normalize( in["output_dir"].s, paths.outputRoot )
                                                                              : s_lastOutput;
   if ( out.empty() )
      return { "No run_wbpp run yet in this session: give output_dir.", true };
   if ( !Inside( out, paths.outputRoot ) && !Inside( out, paths.stateRoot ) )
      return { "output_dir must be inside " + paths.outputRoot + " or " + paths.stateRoot + ".", true };
   if ( !IsDir( out ) )
      return { "No such folder: " + out, true };
   return WbppReport( out );
}

} // namespace astroagent
