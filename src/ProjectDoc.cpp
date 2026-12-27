// ProjectDoc.cpp: see ProjectDoc.h.

#include "ProjectDoc.h"
#include "ProjectState.h"

#include <algorithm>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <cstdlib>
#include <initializer_list>
#include <ctime>
#include <dirent.h>
#include <fstream>
#include <map>
#include <sstream>
#include <sys/stat.h>
#include <vector>

namespace astroagent
{

static const char* STAGE_NAMES[] = { "Setup", "Target and nights", "Sub review", "Calibration plan", "Download",
                                     "Stack (WBPP)", "Masters: open, crop, correct, solve", "Gradient",
                                     "Linear processing", "Stars out, stretch", "Composition and finishing", "Export",
                                     "Summary and publish" };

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

static std::string Esc( const std::string& s )
{
   std::string r;
   for ( char c : s )
      switch ( c )
      {
      case '&': r += "&amp;"; break;
      case '<': r += "&lt;"; break;
      case '>': r += "&gt;"; break;
      case '"': r += "&quot;"; break;
      default: r += c;
      }
   return r;
}

static std::string Fmt( double v, int decimals )
{
   char b[64];
   snprintf( b, sizeof b, "%.*f", decimals, v );
   return b;
}

static std::string Num( const mjson::Value& v )
{
   if ( v.IsNumber() )
      return v.n == double( (long long)v.n ) ? std::to_string( (long long)v.n ) : Fmt( v.n, 2 );
   return v.s;
}

// A decision's value as text: scalars as they are, lists of scalars joined, anything else as compact JSON.
static std::string Text( const mjson::Value& v, size_t max = 400 )
{
   std::string t;
   if ( v.IsString() )
      t = v.s;
   else if ( v.IsNumber() )
      t = Num( v );
   else if ( v.IsBool() )
      t = v.b ? "yes" : "no";
   else if ( v.IsArray() && std::all_of( v.a.begin(), v.a.end(), []( const mjson::Value& x ) {
                return x.IsString() || x.IsNumber() || x.IsBool(); } ) )
   {
      for ( size_t i = 0; i < v.a.size(); ++i )
         t += (i ? ", " : "") + Text( v.a[i], max );
   }
   else if ( !v.IsNull() )
      t = mjson::Dump( v );
   if ( t.size() > max )
      t = t.substr( 0, max ) + "\xE2\x80\xA6";
   return t;
}

static std::string Label( std::string key )
{
   std::replace( key.begin(), key.end(), '_', ' ' );
   if ( !key.empty() && key[0] >= 'a' && key[0] <= 'z' )
      key[0] = char( key[0] - 'a' + 'A' );
   return key;
}

struct FilterLine
{
   std::string name;
   double subs = 0, exposure = 0;
   double Hours() const { return subs * exposure / 3600; }
};

static std::vector<FilterLine> Filters( const mjson::Value& capture )
{
   std::vector<FilterLine> out;
   for ( const mjson::Value& f : capture["filters"].a )
   {
      FilterLine l;
      l.name = f["filter"].IsString() ? f["filter"].s : f["name"].s;
      l.subs = f["subs"].n;
      l.exposure = f["exposure_s"].n;
      if ( !l.name.empty() )
         out.push_back( l );
   }
   return out;
}

static std::vector<std::string> Nights( const mjson::Value& capture )
{
   std::vector<std::string> n;
   for ( const mjson::Value& v : capture["nights"].a )
      if ( v.IsString() && !v.s.empty() )
         n.push_back( v.s );
   std::sort( n.begin(), n.end() );
   return n;
}

static std::string StageName( const mjson::Value& entry, int n )
{
   if ( entry["name"].IsString() && !entry["name"].s.empty() )
      return entry["name"].s;
   return n >= 0 && n <= 12 ? STAGE_NAMES[n] : "Stage";
}

// Characters, not bytes, for the columns of the monospaced field.
static size_t Width( const std::string& s )
{
   size_t n = 0;
   for ( unsigned char ch : s )
      n += (ch & 0xC0) != 0x80;
   return n;
}

// Spaces after text, to the given column (one at least).
static std::string Pad( const std::string& s, size_t column )
{
   return s + std::string( Width( s ) < column ? column - Width( s ) : 1, ' ' );
}

// A duration as people say it: "48 min", "5 h 12 min", "under a minute".
std::string WorkDuration( double seconds )
{
   long m = long( seconds / 60 + 0.5 );
   if ( m < 1 )
      return "under a minute";
   if ( m < 60 )
      return std::to_string( m ) + " min";
   return std::to_string( m / 60 ) + " h" + (m % 60 ? " " + std::to_string( m % 60 ) + " min" : std::string());
}

// The days of the processing: from the state's creation to its last stage done (or update).
static std::string WorkDays( const mjson::Value& state )
{
   std::string first = state["created"].s.substr( 0, 10 ), last;
   for ( const auto& kv : state["stages"].o )
      if ( kv.second["at"].IsString() && kv.second["at"].s.substr( 0, 10 ) > last )
         last = kv.second["at"].s.substr( 0, 10 );
   if ( last.empty() )
      last = state["updated"].s.substr( 0, 10 );
   if ( first.empty() )
      return last;
   return last.empty() || last == first ? first : first + " to " + last;
}

// The processing time, on one line: the work recorded (agent and PixInsight), its turns, the days.
std::string WorkTime( const mjson::Value& state )
{
   const mjson::Value& p = state["processing"];
   std::string t;
   if ( p["active_s"].IsNumber() && p["active_s"].n > 0 )
   {
      t = WorkDuration( p["active_s"].n ) + " of work";
      if ( p["turns"].IsNumber() && p["turns"].n > 0 )
         t += " in " + Num( p["turns"] ) + (p["turns"].n == 1 ? " turn" : " turns");
   }
   std::string days = WorkDays( state );
   if ( !days.empty() )
      t += (t.empty() ? "" : ", ") + days;
   return t;
}

// The latest stage's decision of that name (the stages' decisions, then the state's own).
static const mjson::Value* Decision( const mjson::Value& state, const std::string& key )
{
   const mjson::Value* found = nullptr;
   int best = -1;
   for ( const auto& kv : state["stages"].o )
   {
      const mjson::Value& d = kv.second["decisions"];
      int n = std::atoi( kv.first.c_str() );
      if ( d.IsObject() && !d[key.c_str()].IsNull() && n >= best )
      {
         best = n;
         found = &d[key.c_str()];
      }
   }
   if ( found == nullptr && !state["decisions"][key.c_str()].IsNull() )
      found = &state["decisions"][key.c_str()];
   return found;
}

// A decision as short text: a string, or the named fields of an object.
static std::string Short( const mjson::Value* v, std::initializer_list<const char*> fields = {}, size_t max = 160 )
{
   if ( v == nullptr )
      return std::string();
   if ( !v->IsObject() )
      return Text( *v, max );
   std::string t;
   for ( const char* f : fields )
   {
      std::string x = Text( (*v)[f], max );
      if ( !x.empty() )
         t += (t.empty() ? "" : ", ") + (std::string( f ) == "name" || std::string( f ) == "intent" ? x : std::string( f ) + " " + x);
   }
   return t.size() > max ? t.substr( 0, max ) + "\xE2\x80\xA6" : t;
}

// The description's parts: a title, a subtitle, then sections of label and value rows, then closing lines.
struct DescSection
{
   std::string heading;                                     // e.g. "EQUIPMENT"; with a summary after it
   std::string summary;
   std::vector<std::pair<std::string, std::string>> rows;   // label, value
};

struct DescParts
{
   std::string title, subtitle;
   std::vector<DescSection> sections;
   std::vector<std::string> closing;
};

static DescParts Describe( const mjson::Value& state )
{
   const mjson::Value& c = state["capture"];
   DescParts d;
   d.title = c["target"].IsString() && !c["target"].s.empty() ? c["target"].s : state["object"].s;
   if ( !c["common_name"].s.empty() )
      d.title += " \xC2\xB7 " + c["common_name"].s;
   d.subtitle = c["type"].s;
   if ( !c["constellation"].s.empty() )
      d.subtitle += (d.subtitle.empty() ? "" : " in ") + c["constellation"].s;

   DescSection eq{ "EQUIPMENT", "", {} };
   std::string scope = c["telescope"].s;
   if ( c["focal_mm"].IsNumber() )
      scope += (scope.empty() ? "" : ", ") + Num( c["focal_mm"] ) + " mm";
   if ( c["aperture_mm"].IsNumber() )
      scope += (scope.empty() ? "" : ", ") + Num( c["aperture_mm"] ) + " mm aperture";
   if ( !scope.empty() )
      eq.rows.push_back( { "Telescope", scope } );
   std::string cam = c["camera"].s;
   if ( c["pixel_um"].IsNumber() )
      cam += (cam.empty() ? "" : ", ") + Num( c["pixel_um"] ) + " \xC2\xB5m pixels";
   if ( c["scale_arcsec_px"].IsNumber() )
      cam += (cam.empty() ? "" : ", ") + Num( c["scale_arcsec_px"] ) + "\xE2\x80\xB3/px";
   if ( c["sensor_temp_c"].IsNumber() )
      cam += (cam.empty() ? "" : ", ") + Num( c["sensor_temp_c"] ) + " \xC2\xB0" "C";
   if ( !Num( c["gain"] ).empty() )
      cam += (cam.empty() ? "" : ", ") + std::string( "gain " ) + Num( c["gain"] );
   if ( !cam.empty() )
      eq.rows.push_back( { "Camera", cam } );
   std::string data = c["provider"].s;
   if ( c["source"].s == "nebulis" )
      data += (data.empty() ? "" : ", ") + std::string( "from Nebulis" );
   else if ( c["source"].s == "local" )
      data += (data.empty() ? "" : ", ") + std::string( "local files" );
   if ( !data.empty() )
      eq.rows.push_back( { "Data", data } );
   if ( !eq.rows.empty() )
      d.sections.push_back( eq );

   std::vector<FilterLine> filters = Filters( c );
   std::vector<std::string> nights = Nights( c );
   double total = 0, subs = 0;
   for ( const FilterLine& f : filters )
   {
      total += f.Hours();
      subs += f.subs;
   }
   if ( !filters.empty() || !nights.empty() )
   {
      DescSection acq{ "ACQUISITION", "", {} };
      if ( !filters.empty() )
         acq.summary = Fmt( total, 1 ) + " h \xC2\xB7 " + Fmt( subs, 0 ) + " subs";
      if ( !nights.empty() )
         acq.summary += (acq.summary.empty() ? "" : " \xC2\xB7 ") + std::to_string( nights.size() ) +
                        (nights.size() == 1 ? " night, " + nights[0] : " nights, " + nights.front() + " to " + nights.back());
      for ( const FilterLine& f : filters )
      {
         // The hours in a column (the field is monospaced).
         acq.rows.push_back( { f.name, Pad( Fmt( f.subs, 0 ) + " \xC3\x97 " + Fmt( f.exposure, 0 ) + " s", 14 ) +
                                          Fmt( f.Hours(), 1 ) + " h" } );
      }
      d.sections.push_back( acq );
   }

   DescSection pr{ "PROCESSING", "", {} };
   std::string cal = Short( Decision( state, "calibration" ) );
   if ( !cal.empty() )
      pr.rows.push_back( { "Calibration", cal } );
   std::string stack = Short( Decision( state, "wbpp_settings" ), { "rejection", "weights" } );
   if ( stack.empty() && Decision( state, "rejection" ) != nullptr )
      stack = "rejection " + Short( Decision( state, "rejection" ) );
   if ( Decision( state, "wbpp_output_dir" ) != nullptr || !stack.empty() )
      pr.rows.push_back( { "Stacking", "WBPP (PixInsight)" + (stack.empty() ? std::string() : ", " + stack) } );
   std::string palette = Short( Decision( state, "palette" ), { "name", "R", "G", "B" } );
   if ( !palette.empty() )
      pr.rows.push_back( { "Palette", palette } );
   std::string look = Short( Decision( state, "look" ), { "intent", "strength" } );
   if ( !look.empty() )
      pr.rows.push_back( { "Look", look } );
   if ( state["last_stage_done"].IsNumber() )
      pr.rows.push_back( { "Stages", Num( state["last_stage_done"] ) + " of 12 done" } );
   std::string time = WorkTime( state );
   if ( !time.empty() )
      pr.rows.push_back( { state["processing"]["active_s"].IsNumber() ? "Time" : "Dates", time } );
   if ( !pr.rows.empty() )
      d.sections.push_back( pr );

   d.closing.push_back( "Processed in PixInsight \xC2\xB7 AI-assisted, not AI-processed" );
   d.closing.push_back( "Documentation: File \xE2\x86\x92 Project Documentation" );
   return d;
}

const char* const LINE_SEPARATOR = "\xE2\x80\xA8";

// One line as the console may take it: no double quote, no line break, never a command character first.
static std::string ConsoleSafe( std::string line )
{
   for ( char& ch : line )
      if ( ch == '"' || ch == '\n' || ch == '\r' )
         ch = ch == '"' ? '\'' : ' ';
   size_t first = line.find_first_not_of( ' ' );
   while ( first != std::string::npos && std::string( "!#/>" ).find( line[first] ) != std::string::npos )
   {
      line.erase( first, 1 );
      first = line.find_first_not_of( ' ' );
   }
   return line;
}

std::string ProjectDescription( const mjson::Value& state )
{
   DescParts d = Describe( state );
   std::vector<std::string> l;
   l.push_back( d.title );
   if ( !d.subtitle.empty() )
      l.push_back( d.subtitle );
   for ( const DescSection& s : d.sections )
   {
      l.push_back( "" );
      l.push_back( s.heading + (s.summary.empty() ? "" : "  " + s.summary) );
      for ( const auto& r : s.rows )
         l.push_back( "  " + Pad( r.first, 13 ) + r.second );
   }
   l.push_back( "" );
   for ( const std::string& x : d.closing )
      l.push_back( x );
   std::string out;   // U+2028 LINE SEPARATOR between lines: a line break for Qt, none for the console
   for ( size_t i = 0; i < l.size(); ++i )
      out += (i ? LINE_SEPARATOR : "") + ConsoleSafe( l[i] );
   return out;
}

std::string ProjectDescriptionLine( const mjson::Value& state )
{
   DescParts d = Describe( state );
   std::vector<std::string> parts{ d.title };
   if ( !d.subtitle.empty() )
      parts.push_back( d.subtitle );
   for ( const DescSection& s : d.sections )
   {
      if ( !s.summary.empty() )
         parts.push_back( s.summary );
      for ( const auto& r : s.rows )
      {
         std::string v = r.second;   // the column padding, as one space
         for ( size_t at; (at = v.find( "  " )) != std::string::npos; )
            v.erase( at, 1 );
         parts.push_back( r.first + ": " + v );
      }
   }
   for ( const std::string& x : d.closing )
      parts.push_back( x );
   std::string out;
   for ( const std::string& p : parts )
      out += (out.empty() ? "" : " \xC2\xB7 ") + p;
   return ConsoleSafe( out );
}

static const char* CSS = R"CSS(
:root { --sky:#F4F6F9; --surface:#FFFFFF; --surface2:#EEF2F6; --line:#D8E0EA; --text:#0E1A2B; --muted:#536173;
  --oiii:#14A3A0; --oiii-text:#0B7C79; --ha:#C9363B; }
* { box-sizing:border-box; }
body { margin:0; background:var(--sky); color:var(--text); font:14px/1.5 "IBM Plex Sans",system-ui,-apple-system,"Segoe UI",sans-serif; }
header { background:linear-gradient(135deg,#0E1A2B,#16324A); color:#fff; padding:28px 32px 22px; }
header h1 { margin:0; font:600 30px/1.2 "Sora","Avenir Next",system-ui,sans-serif; }
header .sub { margin-top:6px; color:#B9C6D6; }
header .credit { margin-top:10px; font-size:12px; color:#8FA3BA; }
main { max-width:1040px; margin:0 auto; padding:22px 24px 40px; }
.cards { display:grid; grid-template-columns:repeat(auto-fit,minmax(160px,1fr)); gap:12px; margin-bottom:22px; }
.card { background:var(--surface); border:1px solid var(--line); border-radius:10px; padding:12px 14px; }
.card .k { color:var(--muted); font-size:12px; text-transform:uppercase; letter-spacing:.04em; }
.card .v { font:600 20px/1.3 "Sora","Avenir Next",system-ui,sans-serif; color:var(--oiii-text); margin-top:2px; }
h2 { font:600 18px/1.3 "Sora","Avenir Next",system-ui,sans-serif; margin:26px 0 10px; padding-bottom:6px; border-bottom:2px solid var(--oiii); }
table { width:100%; border-collapse:collapse; background:var(--surface); border:1px solid var(--line); border-radius:8px; overflow:hidden; }
th, td { text-align:left; padding:7px 12px; border-bottom:1px solid var(--line); vertical-align:top; }
th { background:var(--surface2); font-weight:600; width:32%; }
td.num, th.num { text-align:right; font-family:"IBM Plex Mono",ui-monospace,Menlo,Consolas,monospace; }
.nights { display:flex; flex-wrap:wrap; gap:6px; }
.nights span { background:var(--surface); border:1px solid var(--line); border-radius:12px; padding:2px 10px; font:12px "IBM Plex Mono",ui-monospace,Menlo,monospace; }
.stage { background:var(--surface); border:1px solid var(--line); border-radius:10px; padding:14px 16px; margin:12px 0; }
.stage h3 { margin:0 0 4px; font:600 15px/1.3 "Sora","Avenir Next",system-ui,sans-serif; }
.stage .meta { color:var(--muted); font-size:12px; margin-bottom:8px; }
p.meta { color:var(--muted); font-size:13px; margin:-4px 0 14px; }
.badge { display:inline-block; border-radius:9px; padding:0 8px; font-size:11px; margin-left:6px; border:1px solid; vertical-align:2px; }
.badge.done { color:var(--oiii-text); border-color:var(--oiii); }
.badge.started { color:#8A6A00; border-color:#D9B23A; }
.badge.redo { color:var(--ha); border-color:var(--ha); }
.stage table th { width:28%; }
.previews { display:grid; grid-template-columns:repeat(auto-fill,minmax(220px,1fr)); gap:10px; margin-top:10px; }
.previews figure { margin:0; }
.previews img { width:100%; border-radius:6px; border:1px solid var(--line); background:#000; }
.previews figcaption { font-size:11px; color:var(--muted); margin-top:3px; word-break:break-all; }
footer { color:var(--muted); font-size:12px; text-align:center; padding:20px; }
)CSS";

std::string ProjectDocHTML( const mjson::Value& state, const std::string& author, const std::string& now )
{
   const mjson::Value& c = state["capture"];
   std::string object = state["object"].s;
   std::ostringstream h;
   h << "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><title>" << Esc( object )
     << "</title><style>" << CSS << "</style></head><body>\n<header><h1>" << Esc( object );
   if ( !c["common_name"].s.empty() )
      h << " <span style=\"font-weight:400;color:#B9C6D6\">" << Esc( c["common_name"].s ) << "</span>";
   h << "</h1>";
   std::string sub;
   for ( const char* k : { "type", "constellation" } )
      if ( !c[k].s.empty() )
         sub += (sub.empty() ? "" : " \xC2\xB7 ") + c[k].s;
   if ( !sub.empty() )
      h << "<div class=\"sub\">" << Esc( sub ) << "</div>";
   h << "<div class=\"credit\">" << (author.empty() ? "" : Esc( author ) + " \xC2\xB7 ")
     << "Processed in PixInsight \xC2\xB7 AI-assisted, not AI-processed</div></header>\n<main>\n";

   // Cards: integration, filters, nights, stage reached.
   std::vector<FilterLine> filters = Filters( c );
   std::vector<std::string> nights = Nights( c );
   double total = 0, subs = 0;
   for ( const FilterLine& l : filters )
      total += l.Hours(), subs += l.subs;
   h << "<div class=\"cards\">";
   if ( total > 0 )
      h << "<div class=\"card\"><div class=\"k\">Integration</div><div class=\"v\">" << Fmt( total, 1 ) << " h</div></div>";
   if ( subs > 0 )
      h << "<div class=\"card\"><div class=\"k\">Subframes</div><div class=\"v\">" << Fmt( subs, 0 ) << "</div></div>";
   if ( !filters.empty() )
      h << "<div class=\"card\"><div class=\"k\">Filters</div><div class=\"v\">" << filters.size() << "</div></div>";
   if ( !nights.empty() )
      h << "<div class=\"card\"><div class=\"k\">Nights</div><div class=\"v\">" << nights.size() << "</div></div>";
   if ( state["last_stage_done"].IsNumber() )
      h << "<div class=\"card\"><div class=\"k\">Stage reached</div><div class=\"v\">" << Num( state["last_stage_done"] )
        << " / 12</div></div>";
   if ( state["processing"]["active_s"].IsNumber() && state["processing"]["active_s"].n > 0 )
      h << "<div class=\"card\"><div class=\"k\">Processing time</div><div class=\"v\">"
        << Esc( WorkDuration( state["processing"]["active_s"].n ) ) << "</div></div>";
   h << "</div>\n";
   if ( !WorkTime( state ).empty() )
      h << "<p class=\"meta\">Processing: " << Esc( WorkTime( state ) ) << " (the time the agent and PixInsight "
           "worked; your reading and choices are not counted).</p>\n";

   // Acquisition.
   static const std::pair<const char*, const char*> rows[] = {
      { "telescope", "Telescope" }, { "focal_mm", "Focal length (mm)" }, { "aperture_mm", "Aperture (mm)" },
      { "camera", "Camera" }, { "pixel_um", "Pixel size (\xC2\xB5m)" }, { "scale_arcsec_px", "Image scale (\"/px)" },
      { "sensor_temp_c", "Sensor temperature (\xC2\xB0""C)" }, { "gain", "Gain" }, { "source", "Data source" },
      { "provider", "Provider" } };
   std::string acq;
   for ( const auto& r : rows )
      if ( !c[r.first].IsNull() )
         acq += "<tr><th>" + Esc( r.second ) + "</th><td>" + Esc( Text( c[r.first] ) ) + "</td></tr>";
   if ( !acq.empty() || !filters.empty() || !nights.empty() )
      h << "<h2>Acquisition</h2>\n";
   if ( !acq.empty() )
      h << "<table>" << acq << "</table>\n";
   if ( !filters.empty() )
   {
      h << "<h2>Integration per filter</h2>\n<table><tr><th>Filter</th><th class=\"num\">Subframes</th>"
           "<th class=\"num\">Exposure (s)</th><th class=\"num\">Total (h)</th></tr>";
      for ( const FilterLine& l : filters )
         h << "<tr><td>" << Esc( l.name ) << "</td><td class=\"num\">" << Fmt( l.subs, 0 ) << "</td><td class=\"num\">"
           << Fmt( l.exposure, 0 ) << "</td><td class=\"num\">" << Fmt( l.Hours(), 2 ) << "</td></tr>";
      h << "<tr><th>Total</th><td class=\"num\">" << Fmt( subs, 0 ) << "</td><td></td><td class=\"num\">"
        << Fmt( total, 2 ) << "</td></tr></table>\n";
   }
   if ( !nights.empty() )
   {
      h << "<h2>Nights</h2>\n<div class=\"nights\">";
      for ( const std::string& n : nights )
         h << "<span>" << Esc( n ) << "</span>";
      h << "</div>\n";
   }

   // Processing, stage by stage.
   std::vector<std::pair<int, const mjson::Value*>> stages;
   for ( const auto& kv : state["stages"].o )
      stages.push_back( { std::atoi( kv.first.c_str() ), &kv.second } );
   std::sort( stages.begin(), stages.end(), []( const auto& a, const auto& b ) { return a.first < b.first; } );
   if ( !stages.empty() )
      h << "<h2>Processing</h2>\n";
   for ( const auto& st : stages )
   {
      const mjson::Value& e = *st.second;
      std::string status = e["status"].s;
      h << "<div class=\"stage\"><h3>Stage " << st.first << " \xE2\x80\x94 " << Esc( StageName( e, st.first ) )
        << "<span class=\"badge " << Esc( status ) << "\">" << Esc( status ) << "</span></h3>";
      if ( !e["at"].s.empty() )
         h << "<div class=\"meta\">" << Esc( e["at"].s ) << "</div>";
      if ( !e["note"].s.empty() )
         h << "<p>" << Esc( e["note"].s ) << "</p>";
      if ( e["decisions"].IsObject() && !e["decisions"].o.empty() )
      {
         h << "<table>";
         for ( const auto& kv : e["decisions"].o )
            h << "<tr><th>" << Esc( Label( kv.first ) ) << "</th><td>" << Esc( Text( kv.second ) ) << "</td></tr>";
         h << "</table>";
      }
      if ( e["preview_files"].IsArray() && !e["preview_files"].a.empty() )
      {
         h << "<div class=\"previews\">";
         for ( const mjson::Value& p : e["preview_files"].a )
            h << "<figure><img src=\"img/" << Esc( p.s ) << "\" alt=\"" << Esc( p.s ) << "\"><figcaption>"
              << Esc( p.s ) << "</figcaption></figure>";
         h << "</div>";
      }
      h << "</div>\n";
   }
   h << "</main>\n<footer>Generated in PixInsight on " << Esc( now ) << "</footer>\n</body></html>\n";
   return h.str();
}

static bool CopyFile( const std::string& from, const std::string& to )
{
   std::ifstream in( from, std::ios::binary );
   if ( !in )
      return false;
   std::ofstream out( to, std::ios::binary );
   out << in.rdbuf();
   return bool( out );
}

static std::string Lower( std::string s )
{
   std::transform( s.begin(), s.end(), s.begin(), []( unsigned char ch ) { return char( std::tolower( ch ) ); } );
   return s;
}

ProjectDoc BuildProjectDoc( const std::string& stateRoot, const std::string& workspaceRoot, const std::string& object,
                            const std::string& author, const std::string& nowArg )
{
   ProjectDoc d;
   if ( !ValidObjectName( object ) )
      return d.error = "object: not a valid name", d;
   mjson::Value state;
   if ( !mjson::Parse( ReadText( stateRoot + "/work/" + object + "/state.json" ), state ) || !state.IsObject() )
      return d.error = "no state for " + object, d;
   std::string now = nowArg;
   if ( now.empty() )
   {
      char stamp[32];
      time_t t = time( nullptr );
      strftime( stamp, sizeof stamp, "%Y-%m-%d %H:%M UTC", gmtime( &t ) );
      now = stamp;
   }
   d.dir = stateRoot + "/work/" + object + "/doc";
   std::string img = d.dir + "/img";
   MakeDirs( img );
   // The previews of earlier builds go; each build copies the current ones.
   if ( DIR* dir = opendir( img.c_str() ) )
   {
      while ( dirent* e = readdir( dir ) )
         if ( e->d_name[0] != '.' )
            std::remove( (img + "/" + e->d_name).c_str() );
      closedir( dir );
   }
   std::string root = workspaceRoot + "/";
   static std::vector<mjson::Member> none;
   std::vector<mjson::Member>* stages = &none;
   for ( auto& kv : state.o )
      if ( kv.first == "stages" && kv.second.IsObject() )
         stages = &kv.second.o;
   for ( auto& kv : *stages )
   {
      mjson::Value files;
      files.type = mjson::Value::Array;
      int n = 0;
      for ( const mjson::Value& p : kv.second["previews"].a )
      {
         const std::string& src = p.s;
         std::string ext = Lower( src.substr( src.find_last_of( '.' ) == std::string::npos ? src.size() : src.find_last_of( '.' ) ) );
         struct stat st;
         if ( src.compare( 0, root.size(), root ) != 0 || src.find( "/../" ) != std::string::npos ||
              (ext != ".jpg" && ext != ".jpeg" && ext != ".png") || stat( src.c_str(), &st ) != 0 ||
              st.st_size > 20 * 1024 * 1024 )
            continue;
         std::string base = src.substr( src.find_last_of( '/' ) + 1 );
         char prefix[16];
         snprintf( prefix, sizeof prefix, "s%02d_%02d_", std::atoi( kv.first.c_str() ), ++n );
         std::string name = prefix + base;
         if ( CopyFile( src, img + "/" + name ) )
         {
            mjson::Value v;
            v.type = mjson::Value::String;
            v.s = name;
            files.a.push_back( v );
         }
      }
      kv.second.o.push_back( { "preview_files", files } );
   }
   d.description = ProjectDescription( state );
   d.descriptionLine = ProjectDescriptionLine( state );
   std::ofstream f( d.dir + "/index.html", std::ios::binary );
   f << ProjectDocHTML( state, author, now );
   if ( !f )
      d.error = "could not write " + d.dir + "/index.html";
   return d;
}

// ---- The Nebulis processing report (format nebulis-processing-report, version 1), at nebulis/report.json.

static std::string Clip( const std::string& text, size_t n )
{
   std::string t;
   bool space = false;
   for ( char ch : text )
   {
      if ( ch == '\n' || ch == '\r' || ch == '\t' || ch == ' ' )
      {
         space = !t.empty();
         continue;
      }
      if ( space )
         t += ' ';
      space = false;
      t += ch;
   }
   if ( Width( t ) <= n )
      return t;
   size_t cut = 0, chars = 0;
   while ( cut < t.size() && chars < n - 1 )
   {
      ++cut;
      while ( cut < t.size() && (static_cast<unsigned char>( t[cut] ) & 0xC0) == 0x80 )
         ++cut;
      ++chars;
   }
   return t.substr( 0, cut ) + "\xE2\x80\xA6";
}

std::string NebulisReport( const mjson::Value& state, const std::vector<std::string>& archived,
                           const std::string& toolVersion, const std::string& nowArg )
{
   auto in = [&archived]( const std::string& name ) {
      return std::find( archived.begin(), archived.end(), name ) != archived.end();
   };
   std::string now = nowArg;
   if ( now.empty() )
   {
      char stamp[32];
      time_t t = time( nullptr );
      strftime( stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%SZ", gmtime( &t ) );
      now = stamp;
   }
   const mjson::Value& c = state["capture"];
   std::string target = c["target"].IsString() && !c["target"].s.empty() ? c["target"].s : state["object"].s;
   std::string summary = ProjectDescription( state );
   for ( size_t at; (at = summary.find( LINE_SEPARATOR )) != std::string::npos; )
      summary.replace( at, 3, "\n" );

   std::vector<std::pair<int, const mjson::Value*>> order;
   for ( const auto& kv : state["stages"].o )
      order.push_back( { std::atoi( kv.first.c_str() ), &kv.second } );
   std::stable_sort( order.begin(), order.end(), []( const auto& a, const auto& b ) { return a.first < b.first; } );
   std::string stages;
   for ( const auto& st : order )
   {
      const mjson::Value& e = *st.second;
      std::string m;
      size_t count = 0;
      for ( const auto& kv : e["decisions"].o )
      {
         std::string v = Clip( Text( kv.second, 1000 ), 200 );
         if ( v.empty() || count >= 200 )
            continue;
         m += std::string( count++ ? "," : "" ) + "{\"label\":" + mjson::Quote( Clip( Label( kv.first ), 200 ) ) +
              ",\"value\":" + mjson::Quote( v ) + "}";
      }
      std::string entry = "{\"name\":" + mjson::Quote( Clip( std::to_string( st.first ) + ". " + StageName( e, st.first ), 200 ) ) +
                          ",\"measurements\":[" + m + "]";
      if ( e["status"].s == "done" )
         entry += ",\"decision\":\"accepted\"";
      else if ( e["status"].s == "skipped" )
         entry += ",\"decision\":\"skipped\"";
      if ( !e["note"].s.empty() )
         entry += ",\"decisionNote\":" + mjson::Quote( e["note"].s.substr( 0, 20000 ) );
      char prefix[8];
      snprintf( prefix, sizeof prefix, "s%02d_", st.first );
      for ( const std::string& a : archived )   // the stage's first preview in the archive's documentation
         if ( a.compare( 0, 8, "doc/img/" ) == 0 && a.compare( 8, 4, prefix ) == 0 )
         {
            entry += ",\"preview\":" + mjson::Quote( "../" + a );
            break;
         }
      stages += (stages.empty() ? "" : ",") + entry + "}";
   }
   std::string palette = Short( Decision( state, "palette" ), { "name" } );
   std::string finals;
   for ( const std::string& a : archived )
   {
      if ( a.compare( 0, 6, "final/" ) != 0 || a.find( '/', 6 ) != std::string::npos )
         continue;
      std::string lower = a;
      std::transform( lower.begin(), lower.end(), lower.begin(), []( unsigned char ch ) { return char( std::tolower( ch ) ); } );
      auto ends = [&lower]( const char* x ) { size_t n = strlen( x ); return lower.size() >= n && lower.compare( lower.size() - n, n, x ) == 0; };
      const char* kind = ends( "_web.jpg" ) ? "JPEG for the web" : ends( ".jpg" ) || ends( ".jpeg" ) ? "JPEG" :
                         ends( ".tif" ) || ends( ".tiff" ) ? "TIFF, 16-bit" : ends( ".xisf" ) ? "XISF, 32-bit" : nullptr;
      if ( kind == nullptr )
         continue;
      finals += std::string( finals.empty() ? "" : "," ) + "{\"path\":" + mjson::Quote( "../" + a ) + ",\"title\":" +
                mjson::Quote( (palette.empty() ? target : palette) + " final (" + kind + ")" ) + "}";
   }
   std::string out = "{\"format\":\"nebulis-processing-report\",\"version\":1,\"tool\":{\"name\":\"PixInsight\","
                     "\"version\":" + mjson::Quote( toolVersion ) + "},\"target\":{\"name\":" + mjson::Quote( target ) +
                     "},\"createdAt\":" + mjson::Quote( now ) + ",\"summary\":" + mjson::Quote( summary.substr( 0, 20000 ) ) +
                     ",\"stages\":[" + stages + "],\"finals\":[" + finals + "]";
   std::string log;
   for ( const std::string& a : archived )   // the conversation, as the panel showed it
      if ( a.compare( 0, 21, "session/conversation-" ) == 0 && in( a ) )
         log = a;
   if ( !log.empty() )
      out += ",\"log\":" + mjson::Quote( "../" + log );
   return out + "}";
}

// ---- The local export (export_local): astrobin.json and reddit_post.md, from the state. Never a site's
// coordinates, never the panel's name: the image was processed in PixInsight.

static std::string Hm( double seconds )
{
   long m = long( seconds / 60 + 0.5 );
   char b[32];
   snprintf( b, sizeof b, "%ld h %02ld min", m / 60, m % 60 );
   return b;
}

std::string AstrobinJSON( const mjson::Value& state, const LocalExportText& t, const std::string& pixinsightVersion )
{
   const mjson::Value& c = state["capture"];
   std::vector<FilterLine> filters = Filters( c );
   std::vector<std::string> nights = Nights( c );
   std::string remote = c["provider"].s;
   std::string out = "{\n  \"title\": " + mjson::Quote( t.title ) + ",\n  \"description\": " + mjson::Quote( t.description ) +
                     ",\n  \"link\": \"\",\n  \"image_file\": " + mjson::Quote( t.imageFile ) +
                     ",\n  \"subject_type\": " + mjson::Quote( t.subjectType.empty() ? "DEEP_SKY" : t.subjectType ) +
                     ",\n  \"data_source\": " + mjson::Quote( !t.dataSource.empty() ? t.dataSource : remote.empty() ? "BACKYARD" : "AMATEUR_HOSTING" ) +
                     ",\n  \"remote_source\": " + mjson::Quote( remote ) + ",\n  \"imaging_telescopes\": [";
   if ( !c["telescope"].s.empty() )
   {
      out += "\n    {\"name\": " + mjson::Quote( c["telescope"].s );
      if ( c["aperture_mm"].IsNumber() )
         out += ", \"aperture\": " + Num( c["aperture_mm"] );
      if ( c["focal_mm"].IsNumber() )
         out += ", \"focal_length\": " + Num( c["focal_mm"] );
      out += "}\n  ";
   }
   out += "],\n  \"imaging_cameras\": [";
   if ( !c["camera"].s.empty() )
   {
      out += "\n    {\"name\": " + mjson::Quote( c["camera"].s );
      if ( c["pixel_um"].IsNumber() )
         out += ", \"pixel_size_um\": " + Num( c["pixel_um"] );
      out += "}\n  ";
   }
   out += "],\n  \"filters\": [";
   for ( size_t i = 0; i < filters.size(); ++i )
      out += std::string( i ? "," : "" ) + "\n    {\"name\": " + mjson::Quote( filters[i].name ) + "}";
   out += std::string( filters.empty() ? "" : "\n  " ) + "],\n  \"software\": [\n    {\"name\": \"PixInsight\", \"version\": " +
          mjson::Quote( pixinsightVersion ) + "}";
   if ( c["source"].s == "nebulis" )
      out += ",\n    {\"name\": \"Nebulis\"}";
   out += "\n  ],\n  \"first_acquisition_date\": " + mjson::Quote( nights.empty() ? "" : nights.front() ) +
          ",\n  \"last_acquisition_date\": " + mjson::Quote( nights.empty() ? "" : nights.back() ) +
          ",\n  \"nights\": [";
   for ( size_t i = 0; i < nights.size(); ++i )
      out += std::string( i ? ", " : "" ) + mjson::Quote( nights[i] );
   out += "],\n  \"acquisition_details\": [";
   for ( size_t i = 0; i < filters.size(); ++i )
   {
      const FilterLine& f = filters[i];
      out += std::string( i ? "," : "" ) + "\n    {\"filter\": " + mjson::Quote( f.name ) + ", \"number\": " + Fmt( f.subs, 0 ) +
             ", \"duration\": " + Fmt( f.exposure, f.exposure == double( (long long)f.exposure ) ? 0 : 2 );
      if ( !Num( c["gain"] ).empty() )
         out += ", \"gain\": " + (c["gain"].IsNumber() ? Num( c["gain"] ) : mjson::Quote( c["gain"].s ));
      if ( c["sensor_temp_c"].IsNumber() )
         out += ", \"sensor_cooling\": " + Num( c["sensor_temp_c"] );
      out += "}";
   }
   return out + std::string( filters.empty() ? "" : "\n  " ) + "]\n}\n";
}

// A decision fit for a public post: no file or folder, no raw JSON, numbers rounded.
static bool PublicDecision( const std::string& key, const mjson::Value& v )
{
   static const char* hidden[] = { "_dir", "_file", "_files", "_folder", "_path", "file", "folder", "path", "views",
                                   "masters", "input", "id" };
   for ( const char* h : hidden )
      if ( key.size() >= strlen( h ) && key.compare( key.size() - strlen( h ), strlen( h ), h ) == 0 )
         return false;
   if ( v.IsObject() )
      return false;
   if ( v.IsArray() )
      return std::all_of( v.a.begin(), v.a.end(), []( const mjson::Value& x ) { return x.IsString() || x.IsNumber(); } );
   if ( v.IsString() )
   {
      const std::string& s = v.s;
      return !s.empty() && s[0] != '/' && s[0] != '~' && s[0] != '{' && s[0] != '[' &&
             s.find( ":/" ) == std::string::npos && s.find( ":\\" ) == std::string::npos && s.find( "/Users/" ) == std::string::npos &&
             s.find( "/home/" ) == std::string::npos;
   }
   return v.IsNumber() || v.IsBool();
}

std::string RedditPost( const mjson::Value& state, const LocalExportText& t, const std::string& pixinsightVersion )
{
   const mjson::Value& c = state["capture"];
   std::vector<FilterLine> filters = Filters( c );
   std::vector<std::string> nights = Nights( c );
   std::string m = "# Reddit post \xE2\x80\x94 r/astrophotography\n\n";
   if ( !t.imageFile.empty() )
      m += "**Post type:** image post (upload `" + t.imageFile + "` in the post itself, no external links)\n\n";
   m += "## Title\n\n" + t.title + "\n\n## Body (post text, or first comment right after posting)\n\n" +
        (t.description.empty() ? std::string( "[A few lines in your own words: the target, why you chose it, what was hard.]" ) : t.description) +
        "\n\n**Acquisition**\n\n";
   std::string scope = c["telescope"].s;
   std::string optics;
   if ( c["aperture_mm"].IsNumber() )
      optics = Num( c["aperture_mm"] ) + " mm";
   if ( c["focal_mm"].IsNumber() )
   {
      optics += (optics.empty() ? "" : ", ") + Num( c["focal_mm"] ) + " mm";
      if ( c["aperture_mm"].IsNumber() && c["aperture_mm"].n > 0 )
         optics += " f/" + Fmt( c["focal_mm"].n / c["aperture_mm"].n, 1 );
   }
   if ( !scope.empty() )
      m += "- Telescope: " + scope + (optics.empty() ? "" : (!scope.empty() && scope.back() == ')' ? ", " + optics : " (" + optics + ")")) + "\n";
   if ( !c["camera"].s.empty() )
      m += "- Camera: " + c["camera"].s + (c["sensor_temp_c"].IsNumber() ? ", cooled to " + Num( c["sensor_temp_c"] ) + " \xC2\xB0" "C" : "") + "\n";
   if ( !c["provider"].s.empty() )
      m += "- Data: " + c["provider"].s + "\n";
   double total = 0, subs = 0;
   for ( const FilterLine& f : filters )
   {
      total += f.subs * f.exposure;
      subs += f.subs;
   }
   if ( !filters.empty() )
   {
      m += "- Lights: " + Fmt( subs, 0 ) + " subs, " + Hm( total );
      if ( !nights.empty() )
         m += ", " + std::to_string( nights.size() ) + (nights.size() == 1 ? " night (" + nights.front() + ")" :
              " nights (" + nights.front() + " to " + nights.back() + ")");
      m += "\n";
      for ( const FilterLine& f : filters )
         m += "    - " + f.name + ": " + Fmt( f.subs, 0 ) + " \xC3\x97 " + Fmt( f.exposure, 0 ) + " s" +
              (Num( c["gain"] ).empty() ? "" : ", gain " + Num( c["gain"] )) + " = " + Hm( f.subs * f.exposure ) + "\n";
   }
   std::string cal = Short( Decision( state, "calibration" ) );
   if ( !cal.empty() )
      m += "- Calibration: " + cal + "\n";
   m += "\n**Processing**\n\n- Software: PixInsight " + pixinsightVersion +
        (c["source"].s == "nebulis" ? ", Nebulis" : "") + "\n";
   std::vector<std::pair<int, const mjson::Value*>> order;
   for ( const auto& kv : state["stages"].o )
      order.push_back( { std::atoi( kv.first.c_str() ), &kv.second } );
   std::stable_sort( order.begin(), order.end(), []( const auto& a, const auto& b ) { return a.first < b.first; } );
   for ( const auto& st : order )
   {
      const mjson::Value& e = *st.second;
      if ( st.first == 0 || st.first == 12 || e["status"].s == "skipped" || e["status"].s == "redo" )
         continue;
      std::string what = e["note"].s;
      if ( what.find( "/Users/" ) != std::string::npos || what.find( "/home/" ) != std::string::npos ||
           what.find( ":\\" ) != std::string::npos )
         what.clear();   // a note naming the user's folders stays out of a public post
      if ( what.empty() )
      {
         size_t n = 0;
         for ( const auto& kv : e["decisions"].o )
         {
            if ( !PublicDecision( kv.first, kv.second ) || n >= 4 )
               continue;
            std::string v = Clip( Text( kv.second, 200 ), 120 );
            if ( v.empty() )
               continue;
            what += std::string( n++ ? "; " : "" ) + Label( kv.first ) + " " + v;
         }
      }
      if ( !what.empty() )
         m += "- " + StageName( e, st.first ) + ": " + Clip( what, 600 ) + "\n";
   }
   return m;
}

} // namespace astroagent
