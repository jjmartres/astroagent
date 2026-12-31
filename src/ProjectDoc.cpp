// ProjectDoc.cpp: see ProjectDoc.h.

#include "ProjectDoc.h"
#include "ProjectState.h"

#include <algorithm>
#include <cstdio>
#include <cctype>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <initializer_list>
#include <ctime>
#include <dirent.h>
#include <fstream>
#include <map>
#include <regex>
#include <set>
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

// One filter of the capture. name is what the files and the filter wheel call it (H, SII), which says nothing to a
// reader when the filter is a multi-band one; product is the filter as sold (Askar ColourMagic D1, 6 nm) and passes
// the lines or colours it lets through (Ha + OIII). Display() is what a publication shows.
struct FilterLine
{
   std::string name, product, passes;
   double subs = 0, exposure = 0;
   double Hours() const { return subs * exposure / 3600; }
   std::string Display() const
   {
      auto low = []( std::string s ) { for ( char& ch : s ) ch = char( std::tolower( (unsigned char)ch ) ); return s; };
      if ( !product.empty() )
         return passes.empty() || low( product ).find( low( passes ) ) != std::string::npos ? product : product + " (" + passes + ")";
      if ( !passes.empty() && low( passes ) != low( name ) )
         return name + " (" + passes + ")";
      return name;
   }
   bool Described() const { return Display() != name; }
};

static const mjson::Value* Decision( const mjson::Value& state, const std::string& key );

// What a filter passes, from a decision written as text ("H = dual-band Ha/OIII, SII = dual-band SII/OIII
// (confirmed by the user)"), for a capture recorded before product and passes were.
static std::string PassesFromText( const std::string& text, const std::string& name )
{
   std::string esc;
   for ( char ch : name )
   {
      if ( std::strchr( "\\^$.|?*+()[]{}", ch ) != nullptr )
         esc += '\\';
      esc += ch;
   }
   std::smatch m;
   if ( !std::regex_search( text, m, std::regex( "(?:^|[,;]\\s*)" + esc + "\\s*=\\s*([^,;(]+)" ) ) )
      return std::string();
   std::string v = m[1].str();
   while ( !v.empty() && std::isspace( (unsigned char)v.back() ) )
      v.pop_back();
   return std::regex_replace( v, std::regex( "\\s*/\\s*" ), " + " );   // Ha/OIII: Ha + OIII
}

static std::vector<FilterLine> Filters( const mjson::Value& state )
{
   const mjson::Value& capture = state["capture"];
   const mjson::Value* said = Decision( state, "filters" );
   std::vector<FilterLine> out;
   for ( const mjson::Value& f : capture["filters"].a )
   {
      FilterLine l;
      l.name = f["filter"].IsString() ? f["filter"].s : f["name"].s;
      l.product = f["product"].s;
      if ( f["passes"].IsString() )
         l.passes = f["passes"].s;
      else
         for ( const mjson::Value& p : f["passes"].a )
            if ( p.IsString() && !p.s.empty() )
               l.passes += (l.passes.empty() ? "" : " + ") + p.s;
      if ( l.passes.empty() && said != nullptr && said->IsString() )
         l.passes = PassesFromText( said->s, l.name );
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

   std::vector<FilterLine> filters = Filters( state );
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
         acq.rows.push_back( { f.Display(), Pad( Fmt( f.subs, 0 ) + " \xC3\x97 " + Fmt( f.exposure, 0 ) + " s", 14 ) +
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
   std::vector<FilterLine> filters = Filters( state );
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
         h << "<tr><td>" << Esc( l.Display() ) << "</td><td class=\"num\">" << Fmt( l.subs, 0 ) << "</td><td class=\"num\">"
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
   std::vector<FilterLine> filters = Filters( state );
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
      out += std::string( i ? "," : "" ) + "\n    {\"name\": " + mjson::Quote( filters[i].Display() ) + "}";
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
      out += std::string( i ? "," : "" ) + "\n    {\"filter\": " + mjson::Quote( f.Display() ) + ", \"number\": " + Fmt( f.subs, 0 ) +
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
   std::vector<FilterLine> filters = Filters( state );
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
         m += "    - " + f.Display() + ": " + Fmt( f.subs, 0 ) + " \xC3\x97 " + Fmt( f.exposure, 0 ) + " s" +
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


// ---- The processing notes (processing_notes, nebulis_publish, nebulis_set_notes): how the published picture was
// processed, one step a line, in English, from the stages' decisions. Only what was applied: candidates, gates,
// measurements, files, folders, views and checkpoints stay out, and so does every clause that speaks of a rejected,
// failed or pending choice. The stages are those of the guide: 3 calibration, 5 stacking, 6 masters, 7 gradient and
// mosaic, 8 linear processing, 9 stars and stretch, 10 composition and finishing, 11 export.

static bool Re( const std::string& text, const char* pattern )
{
   return std::regex_search( text, std::regex( pattern, std::regex::icase ) );
}

// A decision key whose value is no step of the processing: a file, a view, a candidate, a gate, a measurement.
static bool NoteHiddenKey( const std::string& key )
{
   std::string k = Lower( key );
   static const char* exact[] = { "note", "notes", "reason", "status", "pending", "view", "views", "masters", "input",
      "inputs", "id", "file", "files", "checkpoint", "checkpoints", "residual", "rejected", "framing", "orientation",
      "chosen", "integrated", "measured", "solved_on", "copied_to", "center", "centre", "solve", "control_points",
      "rotation_deg", "scale_arcsec_px", "focal_mm", "pixel_um", "camera", "size", "blocker", "next", "known_limits",
      "known_defect", "core_defect", "cleanup", "qe", "filters", "filters_model", "filter_curves", "previews", "source",
      "frames", "reference", "keywords", "autocrop", "optimize_darks", "errors", "warnings", "mask_removed", "format",
      "nights", "mode", "path", "version", "title", "name", "icc_profile_file", "url", "mad", "fwhm", "ringing",
      "elongation", "correlation", "side_effect", "cores_filled", "expression" };
   for ( const char* e : exact )
      if ( k == e )
         return true;
   static const char* prefixes[] = { "gate", "test", "candidate", "working", "plan", "stage", "checkpoint", "median",
      "known", "excluded", "wbpp_excluded", "wbpp_first", "wbpp_note", "wbpp_input", "wbpp_output", "integrated",
      "published", "nebulis", "project", "export_name", "local_export", "history", "rejected", "final_view", "final_name",
      "final_file", "final_folder", "medians", "black_points", "fwhm", "ringing", "radial", "columns", "rows_",
      "background_noise", "noise_drop", "mad_", "snr", "p99", "p5", "max_", "min_" };
   for ( const char* p : prefixes )
      if ( k.compare( 0, strlen( p ), p ) == 0 )
         return true;
   static const char* suffixes[] = { "_candidates", "_candidate", "_file", "_files", "_dir", "_folder", "_path", "_view",
      "_views", "_id", "_note", "_rejected", "_test", "_px", "_percent", "_pct", "_count", "_sigma", "_deg", "_mm", "_um" };
   for ( const char* x : suffixes )
      if ( k.size() > strlen( x ) && k.compare( k.size() - strlen( x ), strlen( x ), x ) == 0 )
         return true;
   return k.size() >= 2 && k[0] == 'g' && std::isdigit( static_cast<unsigned char>( k[1] ) );   // g7, G13, g4_starless
}

static const char* NEGATIVE = "\\b(rejected|dropped|failed|fails|not chosen|not used|not applied|not kept|not run|"
                              "awaiting|candidates?|would|pending|abandoned|discarded|undone|reverted|instead of|tried|"
                              "blocked|blocker|to be checked|to be measured|later)\\b";

static std::string TrimText( const std::string& s )
{
   size_t a = s.find_first_not_of( " \t\r\n" ), b = s.find_last_not_of( " \t\r\n" );
   return a == std::string::npos ? std::string() : s.substr( a, b - a + 1 );
}

// The clauses of a decision's text that say what was applied, joined by " ; ": parentheses and clauses that speak of a
// rejected, failed or pending choice go, and so do clauses that begin with none, no or not.
static std::string AppliedClauses( const std::string& text )
{
   std::string s;
   for ( size_t i = 0; i < text.size(); )   // a parenthesis that speaks of a rejected choice
   {
      if ( text[i] == '(' )
      {
         size_t depth = 0, j = i;
         for ( ; j < text.size(); ++j )
         {
            depth += text[j] == '(';
            if ( text[j] == ')' && --depth == 0 )
               break;
         }
         std::string inner = text.substr( i, j - i + 1 );
         if ( !Re( inner, NEGATIVE ) )
            s += inner;
         i = j + 1;
         continue;
      }
      s += text[i++];
   }
   std::string out, clause;
   bool first = true, dead = false;   // a text whose first clause is negative speaks of a step not applied
   auto flush = [&]() {
      std::string c = TrimText( clause );
      clause.clear();
      if ( c.empty() )
         return;
      bool negative = Re( c, NEGATIVE ) || Re( c, "^(none|no|not|without|skipped|unchanged)\\b" );
      dead = dead || (first && negative);
      first = false;
      if ( !negative )
         out += (out.empty() ? "" : " ; ") + c;
   };
   int depth = 0;
   for ( size_t i = 0; i < s.size(); ++i )
   {
      char ch = s[i];
      depth += ch == '(' ? 1 : ch == ')' ? -1 : 0;
      if ( depth <= 0 && (ch == ';' || ch == ',' || (ch == '.' && i + 1 < s.size() && s[i + 1] == ' ')) )
         flush();
      else
         clause += ch;
   }
   flush();
   return dead ? std::string() : out;
}

static std::string ShortNum( double v )
{
   if ( v == double( (long long)v ) )
      return std::to_string( (long long)v );
   std::string t = Fmt( v, std::fabs( v ) < 0.01 ? 4 : 2 );
   while ( !t.empty() && t.back() == '0' )
      t.pop_back();
   if ( !t.empty() && t.back() == '.' )
      t.pop_back();
   return t;
}

// A decision as segments of text ("label value"), one per applied value, the labels being the keys' path.
static void Flat( const mjson::Value& v, const std::string& label, std::vector<std::string>& out )
{
   std::string l = label;
   std::replace( l.begin(), l.end(), '_', ' ' );
   if ( v.IsString() )
   {
      std::string c = AppliedClauses( v.s );
      if ( c.empty() )
         return;
      size_t from = 0;
      for ( size_t at; (at = c.find( " ; ", from )) != std::string::npos; from = at + 3 )
         out.push_back( TrimText( l + " " + c.substr( from, at - from ) ) );
      out.push_back( TrimText( l + " " + c.substr( from ) ) );
   }
   else if ( v.IsNumber() )
      out.push_back( TrimText( l + " " + ShortNum( v.n ) ) );
   else if ( v.IsBool() )
   {
      if ( v.b )
         out.push_back( TrimText( l ) );
   }
   else if ( v.IsArray() )
   {
      if ( !v.a.empty() && std::all_of( v.a.begin(), v.a.end(), []( const mjson::Value& x ) { return x.IsNumber(); } ) )
      {
         std::string t = l;
         for ( const mjson::Value& x : v.a )
            t += " " + ShortNum( x.n );
         out.push_back( TrimText( t ) );
      }
      else
         for ( const mjson::Value& x : v.a )
            Flat( x, label, out );
   }
   else if ( v.IsObject() )
      for ( const auto& kv : v.o )
         if ( !NoteHiddenKey( kv.first ) )
            Flat( kv.second, label + (label.empty() ? "" : " ") + kv.first, out );
}

static std::string Joined( const std::vector<std::string>& v, const std::string& sep = " ; " )
{
   std::string t;
   for ( const std::string& x : v )
      t += (t.empty() ? "" : sep) + x;
   return t;
}

// The stages' decisions of that key (the latest stage first among those given); the state's own decisions when none
// of these stages was recorded (an older state).
static const mjson::Value& StageDecision( const mjson::Value& state, std::initializer_list<int> stages, const char* key )
{
   static const mjson::Value none;
   const mjson::Value* found = nullptr;
   int best = -1;
   bool any = false;
   for ( const auto& kv : state["stages"].o )
   {
      int n = std::atoi( kv.first.c_str() );
      if ( std::find( stages.begin(), stages.end(), n ) == stages.end() || kv.second["status"].s == "skipped" )
         continue;
      any = true;
      const mjson::Value& d = kv.second["decisions"][key];
      if ( !d.IsNull() && n >= best )
      {
         best = n;
         found = &d;
      }
   }
   if ( found != nullptr )
      return *found;
   return any ? none : state["decisions"][key];
}

static std::vector<std::string> Segments( const mjson::Value& state, std::initializer_list<int> stages,
                                          std::initializer_list<const char*> keys )
{
   std::vector<std::string> out;
   for ( const char* k : keys )
      Flat( StageDecision( state, stages, k ), k, out );
   return out;
}

// The decisions of one stage whose key passes `want`, as segments.
template <class F>
static std::vector<std::string> StageSegments( const mjson::Value& state, int stage, F want )
{
   std::vector<std::string> out;
   for ( const auto& kv : state["stages"].o )
      if ( std::atoi( kv.first.c_str() ) == stage && kv.second["status"].s != "skipped" )
         for ( const auto& d : kv.second["decisions"].o )
            if ( !NoteHiddenKey( d.first ) && want( Lower( d.first ) ) )
               Flat( d.second, d.first, out );
   return out;
}

static std::vector<double> LastNumbers( const std::vector<std::string>& segs, const char* need, const char* avoid = nullptr )
{
   std::vector<double> v;
   static const std::regex number( "(-?[0-9]+(\\.[0-9]+)?)" );
   for ( const std::string& s : segs )
   {
      std::string l = Lower( s );
      std::replace( l.begin(), l.end(), '-', ' ' );
      if ( (need != nullptr && !Re( l, need )) || (avoid != nullptr && Re( l, avoid )) )
         continue;
      std::string last;
      for ( std::sregex_iterator it( l.begin(), l.end(), number ), end; it != end; ++it )
         last = (*it)[1];
      if ( !last.empty() )
         v.push_back( std::atof( last.c_str() ) );
   }
   return v;
}

static std::string Range( std::vector<double> v )
{
   if ( v.empty() )
      return std::string();
   std::sort( v.begin(), v.end() );
   return v.front() == v.back() ? ShortNum( v.front() ) : ShortNum( v.front() ) + " to " + ShortNum( v.back() );
}

static std::string JoinList( const std::vector<std::string>& items, const std::string& sep = ", " )
{
   std::string t;
   for ( const std::string& x : items )
      if ( !x.empty() )
         t += (t.empty() ? "" : sep) + x;
   return t;
}

// A free text fit to stand in a public note: short, one clause, no view name (a word with _), no path or file.
static bool FragmentOK( const std::string& s )
{
   return !s.empty() && Width( s ) <= 80 && s.find( '_' ) == std::string::npos && s.find( '/' ) == std::string::npos &&
          s.find( '\\' ) == std::string::npos && s.find( '{' ) == std::string::npos && s.find( '=' ) == std::string::npos &&
          !Re( s, NEGATIVE );
}

// "SII_s3" -> "SII", "0.7*OIII_s1k + 0.3*G_s1k" -> "0.7*OIII + 0.3*G": the channels without their view names.
static std::string Channel( const mjson::Value& v )
{
   std::string t = std::regex_replace( Text( v, 80 ), std::regex( "([A-Za-z0-9]+)_[A-Za-z0-9_]+" ), "$1" );
   return t.find( '/' ) == std::string::npos ? t : std::string();
}

struct PaletteMap { const char* name; const char* r; const char* g; const char* b; };
static const PaletteMap PALETTES[] = { { "SHO", "SII", "Ha", "OIII" }, { "HOO", "Ha", "OIII", "OIII" },
   { "HSO", "Ha", "SII", "OIII" }, { "HOS", "Ha", "OIII", "SII" }, { "OSH", "OIII", "SII", "Ha" },
   { "OHS", "OIII", "Ha", "SII" } };

static std::string PaletteLine( const mjson::Value& p, const std::string& name )
{
   std::string n = name;
   if ( p.IsObject() && n.empty() )
      n = p["name"].IsString() ? p["name"].s : p["palette"].s;
   std::string r, g, b;
   if ( p.IsObject() )
   {
      r = Channel( p["R"] );
      g = Channel( p["G"] );
      b = Channel( p["B"] );
   }
   if ( r.empty() || g.empty() || b.empty() )
      for ( const PaletteMap& m : PALETTES )
         if ( Lower( n ) == Lower( m.name ) )
         {
            r = m.r;
            g = m.g;
            b = m.b;
         }
   if ( n.empty() && p.IsString() )
   {
      std::string first = AppliedClauses( p.s );
      first = first.substr( 0, first.find( " ; " ) );
      if ( FragmentOK( first ) )
         n = first;
   }
   if ( n.empty() || !FragmentOK( n ) )
      return std::string();
   std::string t = "Palette: " + n;
   if ( !r.empty() && !g.empty() && !b.empty() )
      t += " (R = " + r + ", G = " + g + ", B = " + b + ")";
   return t;
}

// The palette's name in the published view's id (LDN1630_HOO, M20_SHO_final), upper case; empty when none.
static std::string ViewPalette( const std::string& view )
{
   std::string token;
   for ( size_t i = 0; i <= view.size(); ++i )
   {
      char ch = i < view.size() ? view[i] : '_';
      if ( std::isalnum( static_cast<unsigned char>( ch ) ) )
      {
         token += char( std::toupper( static_cast<unsigned char>( ch ) ) );
         continue;
      }
      for ( const PaletteMap& m : PALETTES )
         if ( token == m.name )
            return token;
      if ( token == "FORAXX" )
         return "Foraxx";
      token.clear();
   }
   return std::string();
}

std::vector<std::string> ProcessingNoteLines( const mjson::Value& state, const std::string& viewId )
{
   const mjson::Value& c = state["capture"];
   std::vector<std::string> lines;
   auto add = [&lines]( const std::string& l ) { if ( !l.empty() ) lines.push_back( l ); };

   // Filters: what each filter passes, when its name (the files', the filter wheel's) does not say it. A publication
   // that lists the filters by those names ("Filters: H, SII") then says which filter took which subs.
   {
      std::string f;
      bool described = false;
      for ( const FilterLine& l : Filters( state ) )
      {
         f += (f.empty() ? "" : ", ") + l.name;
         if ( l.Described() )
            f += " = " + (l.product.empty() ? l.passes : l.Display());
         described = described || l.Described();
      }
      if ( described )
         add( "Filters: " + f );
   }

   // Mosaic: panels named <x>_<row>_<col> or PANEL-<row>-<col> among the masters.
   int panels = 0, rows = 0, cols = 0;
   {
      const mjson::Value& m = StageDecision( state, { 5 }, "masters" );
      std::vector<std::string> names;
      for ( const auto& kv : m.o )
         names.push_back( kv.first + " " + kv.second.s );
      for ( const mjson::Value& x : m.a )
         names.push_back( x.s );
      static const std::regex panel( "(?:_|PANEL-)([0-9])[-_]([0-9])(?:\\b|_|\\.)" );
      std::set<std::string> seen;
      for ( const std::string& n : names )
      {
         std::smatch sm;
         if ( std::regex_search( n, sm, panel ) && seen.insert( sm[1].str() + sm[2].str() ).second )
         {
            ++panels;
            rows = std::max( rows, std::atoi( sm[1].str().c_str() ) );
            cols = std::max( cols, std::atoi( sm[2].str().c_str() ) );
         }
      }
   }
   std::vector<std::string> mosaicSegs = StageSegments( state, 7, []( const std::string& k ) { return k.find( "mosaic" ) != std::string::npos; } );
   for ( int st : { 6, 8 } )
   {
      std::vector<std::string> more = StageSegments( state, st, []( const std::string& k ) { return k.find( "mosaic" ) != std::string::npos; } );
      mosaicSegs.insert( mosaicSegs.end(), more.begin(), more.end() );
   }
   bool mosaic = panels > 1 || !mosaicSegs.empty();

   // 1. Calibration and stacking.
   {
      const mjson::Value& cal = StageDecision( state, { 3, 4, 5 }, "calibration" );
      const mjson::Value& pre = StageDecision( state, { 3, 4, 5 }, "precalibrated" );
      std::string calText = Lower( mjson::Dump( cal ) );
      bool precal = (pre.IsBool() && pre.b) || Re( calText, "pre[- ]?calibrated|proc ?= ?true|delivered calibrated|calibrated by the provider" );
      std::vector<std::string> frames;
      if ( !precal )
      {
         std::vector<std::string> kinds;   // the frames' kinds: the calibration's keys, or its text
         for ( const auto& kv : cal.o )
            if ( !NoteHiddenKey( kv.first ) )
               kinds.push_back( Lower( kv.first ) );
         if ( !cal.IsObject() )
            kinds.push_back( calText );
         auto any = [&kinds]( const char* re ) {
            return std::any_of( kinds.begin(), kinds.end(), [re]( const std::string& k ) { return Re( k, re ); } ); };
         bool flatDarks = any( "flat[- _]?darks?|dark[- _]?flats?" );
         bool darks = std::any_of( kinds.begin(), kinds.end(), []( const std::string& k ) {
            return Re( std::regex_replace( k, std::regex( "flat[- _]?darks?|dark[- _]?flats?" ), " " ), "\\bdarks?\\b" ); } );
         if ( darks )
            frames.push_back( "darks" );
         if ( any( "\\bflats?\\b" ) )
            frames.push_back( "flats" );
         if ( flatDarks )
            frames.push_back( "flat darks" );
         if ( any( "\\bbias" ) )
            frames.push_back( "bias" );
      }
      std::vector<std::string> s = Segments( state, { 5 }, { "wbpp_settings", "wbpp", "rejection", "rejection_applied", "drizzle" } );
      std::string t = Lower( Joined( s ) );
      std::vector<std::string> rej, opts;
      if ( Re( t, "\\besd\\b|extreme studentized" ) )
         rej.push_back( "ESD" );
      if ( Re( t, "percentile" ) )
         rej.push_back( "percentile" );
      if ( Re( t, "winsori[sz]ed" ) )
         rej.push_back( "Winsorized sigma" );
      if ( Re( t, "linear fit" ) )
         rej.push_back( "linear fit" );
      if ( rej.empty() && Re( t, "sigma clipping" ) )
         rej.push_back( "sigma clipping" );
      if ( rej.empty() && Re( t, "rejection auto\\b" ) )
         rej.push_back( "automatic" );
      if ( !rej.empty() )
         opts.push_back( JoinList( rej, " and " ) + " rejection" );
      if ( Re( t, "psf ?signal" ) )
         opts.push_back( "PSF Signal Weight" );
      else if ( Re( t, "psf ?snr" ) )
         opts.push_back( "PSF SNR weight" );
      if ( Re( t, "local normali[sz]ation|localnormali[sz]ation" ) )
         opts.push_back( "local normalization" );
      std::vector<double> dz = LastNumbers( s, "drizzle" );
      if ( !dz.empty() && dz.back() >= 1 )
         opts.push_back( "drizzle " + ShortNum( dz.back() ) + "x" );
      else if ( Re( t, "\\bdrizzle\\b" ) && !Re( t, "drizzle (false|none|no)" ) )
         opts.push_back( "drizzle" );
      bool integration = !StageDecision( state, { 5 }, "integration" ).IsNull();
      bool stacked = !opts.empty() || !StageDecision( state, { 5 }, "wbpp_output_dir" ).IsNull() || integration;
      if ( stacked || precal || !frames.empty() )
      {
         std::string tool = std::string( "WBPP" ) + (integration ? ", ImageIntegration per filter" : "");
         std::string what = precal ? "lights precalibrated" + (c["provider"].s.empty() || Lower( c["provider"].s ) == "own" ?
                                     std::string() : " by " + c["provider"].s) : JoinList( frames );
         std::string inside = JoinList( { what, JoinList( opts ) }, "; " );
         if ( mosaic )
            inside = JoinList( { inside, "panels stacked separately" }, "; " );
         add( std::string( precal || frames.empty() ? "Stacking: " : "Calibration and stacking: " ) + tool +
              (inside.empty() ? "" : " (" + inside + ")") );
      }
   }

   // 2. Masters: crop, BlurXTerminator correct only, plate solve.
   {
      std::vector<std::string> parts;
      const mjson::Value& crop = StageDecision( state, { 6 }, "crop" );
      if ( !crop.IsNull() && !(crop.IsBool() && !crop.b) && !(crop.IsString() && AppliedClauses( crop.s ).empty()) )
         parts.push_back( "crop" );
      std::string bxt = Lower( mjson::Dump( StageDecision( state, { 6 }, "bxt" ) ) + mjson::Dump( StageDecision( state, { 6 }, "bxt_correction" ) ) );
      const mjson::Value& bco = StageDecision( state, { 6 }, "bxt_correct_only" );
      if ( (!bco.IsNull() && !(bco.IsBool() && !bco.b)) || Re( bxt, "correct" ) )
         parts.push_back( "BlurXTerminator correct only" );
      std::string solve;
      for ( const char* k : { "astrometry", "plate_solve", "solve", "solution", "wcs" } )
         if ( !StageDecision( state, { 6 }, k ).IsNull() )
            solve += mjson::Dump( StageDecision( state, { 6 }, k ) );
      if ( !solve.empty() )
      {
         std::smatch sm;
         std::string cat;
         if ( std::regex_search( solve, sm, std::regex( "gaia\\s*dr\\s*([0-9])", std::regex::icase ) ) )
            cat = "Gaia DR" + sm[1].str();
         parts.push_back( "plate solve (ImageSolver" + (cat.empty() ? std::string() : ", " + cat) + ")" );
      }
      if ( !parts.empty() )
         add( "Masters: " + JoinList( parts ) + (mosaic ? ", on all panels" : "") );
   }

   // 3. Mosaic: how the panels were joined.
   if ( mosaic )
   {
      std::string t = Lower( Joined( mosaicSegs ) );
      std::vector<std::string> how;
      if ( Re( t, "reproject|canvas" ) )
         how.push_back( "reprojected onto one astrometric canvas" );
      else if ( Re( t, "staralignment|star alignment|register" ) )
         how.push_back( "registered with StarAlignment" );
      if ( Re( t, "level|offset|linear ?fit" ) )
         how.push_back( Re( t, "offset" ) ? "background levelled (per-channel offset)" : "background levelled" );
      if ( Re( t, "feather" ) )
         how.push_back( "feathered blend" );
      else if ( Re( t, "\\bgmm\\b|gaussian mixture" ) )
         how.push_back( "GMM blend" );
      else if ( Re( t, "average" ) )
         how.push_back( "overlaps averaged" );
      std::string count = panels > 1 ? std::to_string( panels ) + " panels" + (rows > 0 && cols > 0 && rows * cols == panels ?
                          " (" + std::to_string( rows ) + "x" + std::to_string( cols ) + ")" : std::string()) : std::string( "panels" );
      add( "Mosaic: " + count + (how.empty() ? " joined" : " " + JoinList( how )) );
   }

   // Tools named in a gradient or background decision.
   auto backgroundTools = []( const std::vector<std::string>& segs, bool withScale ) {
      std::string t = Lower( Joined( segs ) );
      t = std::regex_replace( t, std::regex( "multiscale ?gradient ?correction" ), "mgc" );
      std::vector<std::string> tools;
      bool spfc = Re( t, "\\bspfc\\b|spectrophotometricfluxcalibration" );
      if ( Re( t, "\\bmgc\\b" ) )
      {
         std::vector<double> sc;
         static const std::regex scale( "scale[a-z ]{0,10}?([0-9]{3,4})\\b" );
         for ( std::sregex_iterator it( t.begin(), t.end(), scale ), end; it != end; ++it )
            sc.push_back( std::atof( (*it)[1].str().c_str() ) );
         tools.push_back( "MultiscaleGradientCorrection (MARS" + std::string( spfc ? ", after SPFC" : "" ) +
                          (withScale && !sc.empty() ? ", scale " + ShortNum( sc.back() ) : std::string()) + ")" );
      }
      if ( Re( t, "gradientcorrection|\\bgc\\b" ) && !Re( t, "^mgc$" ) )
         if ( std::regex_search( std::regex_replace( t, std::regex( "\\bmgc\\b" ), "" ), std::regex( "gradientcorrection|\\bgc\\b" ) ) )
            tools.push_back( "GradientCorrection" );
      if ( Re( t, "\\babe\\b|automaticbackgroundextractor" ) )
         tools.push_back( "AutomaticBackgroundExtractor" );
      if ( Re( t, "\\bdbe\\b|dynamicbackgroundextraction" ) )
         tools.push_back( "DynamicBackgroundExtraction" );
      if ( Re( t, "graxpert" ) )
         tools.push_back( "GraXpert" );
      return tools;
   };

   // 4. Gradient removal (stage 7), per channel when the channels differ.
   {
      const mjson::Value& g = StageDecision( state, { 7 }, "gradient" );
      std::vector<std::string> tools;
      bool perChannel = g.IsObject() && !g.o.empty() && std::all_of( g.o.begin(), g.o.end(), []( const mjson::Member& m ) {
         return NoteHiddenKey( m.first ) || m.first.size() <= 4; } );
      if ( perChannel )
      {
         std::vector<std::pair<std::string, std::vector<std::string>>> byTool;   // tool, channels
         for ( const auto& kv : g.o )
         {
            if ( NoteHiddenKey( kv.first ) )
               continue;
            std::vector<std::string> segs;
            Flat( kv.second, "", segs );
            for ( const std::string& tool : backgroundTools( segs, true ) )
            {
               auto it = std::find_if( byTool.begin(), byTool.end(), [&]( const auto& p ) { return p.first == tool; } );
               if ( it == byTool.end() )
                  byTool.push_back( { tool, { kv.first } } );
               else
                  it->second.push_back( kv.first );
            }
         }
         for ( const auto& p : byTool )
         {
            std::string on = p.second.back();
            if ( p.second.size() > 1 )
               on = JoinList( std::vector<std::string>( p.second.begin(), p.second.end() - 1 ) ) + " and " + on;
            tools.push_back( p.first + " on " + on );
         }
      }
      else
         tools = backgroundTools( Segments( state, { 7 }, { "gradient", "gradient_removal", "background", "gradient_scale" } ), true );
      if ( !tools.empty() )
         add( "Gradient removal: " + JoinList( tools, perChannel ? "; " : ", " ) );
   }

   // 5. Colour calibration.
   {
      std::vector<std::string> s = Segments( state, { 7, 8 }, { "spcc", "color_calibration", "colour_calibration", "pcc" } );
      std::string t = Lower( Joined( s ) );
      if ( !t.empty() )
      {
         std::string ref = Re( t, "g2v" ) ? "G2V" : Re( t, "average spiral" ) ? "Average Spiral Galaxy" :
                           Re( t, "elliptical" ) ? "Elliptical Galaxy" : Re( t, "photon flux" ) ? "photon flux" : "";
         bool spcc = !StageDecision( state, { 7, 8 }, "spcc" ).IsNull() || Re( t, "spcc|spectrophotometric" );
         add( std::string( "Color calibration: " ) + (spcc ? "SPCC" : "PhotometricColorCalibration") +
              (ref.empty() ? "" : " (" + ref + " white reference)") );
      }
   }

   // 6. Deconvolution and 7. noise reduction (stage 8).
   {
      std::vector<std::string> s = Segments( state, { 8 }, { "bxt", "deconvolution" } );
      if ( !s.empty() && !Re( Lower( Joined( s ) ), "^\\s*bxt correct only\\s*$" ) )
      {
         std::string st = Range( LastNumbers( s, "stellar", "non ?stellar" ) ), ns = Range( LastNumbers( s, "non ?stellar" ) );
         std::string p = JoinList( { st.empty() ? "" : "stellar " + st, ns.empty() ? "" : "non-stellar " + ns } );
         add( "Deconvolution: BlurXTerminator" + (p.empty() ? std::string() : " (" + p + ")") );
      }
      std::vector<std::string> n = Segments( state, { 8 }, { "nxt", "noise_reduction" } );
      if ( !n.empty() )
      {
         std::string tool = Re( Lower( Joined( n ) ), "nxt|noisexterminator|denoise" ) || !StageDecision( state, { 8 }, "nxt" ).IsNull() ?
                            "NoiseXTerminator" : "";
         std::string dn = Range( LastNumbers( n, nullptr, "detail|iteration|frequency" ) ), dt = Range( LastNumbers( n, "detail" ) );
         std::string p = JoinList( { dn.empty() ? "" : "denoise " + dn, dt.empty() ? "" : "detail " + dt } );
         if ( !tool.empty() )
            add( "Noise reduction: " + tool + (p.empty() ? std::string() : " (" + p + ")") );
      }
   }

   // 8. Stars removed, the starless background, the stretch (stage 9).
   bool starless = false;
   {
      std::vector<std::string> s = Segments( state, { 8, 9 }, { "sxt", "star_separation", "star_removal", "stars_removed", "starnet" } );
      if ( !s.empty() )
      {
         starless = true;
         std::string t = Lower( Joined( s ) );
         add( std::string( "Stars removed: " ) + (Re( t, "starnet" ) ? "StarNet2" : "StarXTerminator") +
              (Re( t, "linear" ) ? " on the linear image" : "") + ", stars stretched separately" );
      }
      std::vector<std::string> bg = backgroundTools( Segments( state, { 9 }, { "residual_background", "starless_background", "background" } ), false );
      if ( !bg.empty() )
         add( "Starless background: " + JoinList( bg ) );

      std::vector<std::string> st = Segments( state, { 9 }, { "stretch" } );
      std::string t = Lower( Joined( st ) );
      if ( !t.empty() )
      {
         bool mas = Re( t, "multiscaleadaptivestretch|multiscale adaptive stretch|\\bmas\\b" );
         bool rms = Re( t, "robust.median.stretch|median stretch|linked median" );
         std::vector<std::string> m;
         if ( mas && rms && Re( t, "luminance" ) )
            m.push_back( "MultiscaleAdaptiveStretch colour with a robust median stretch luminance" );
         else
         {
            if ( mas )
               m.push_back( "MultiscaleAdaptiveStretch" );
            if ( Re( t, "colou?r.preserving" ) )
               m.push_back( "colour-preserving stretch" );
            if ( rms )
               m.push_back( std::string( "robust median stretch" ) + (Re( t, "linked" ) ? ", linked" : "") );
            if ( Re( t, "generalizedhyperbolic|hyperbolic|\\bghs\\b" ) )
               m.push_back( "GeneralizedHyperbolicStretch" );
            if ( Re( t, "arcsinh" ) )
               m.push_back( "ArcsinhStretch" );
            if ( m.empty() && Re( t, "midtones|\\bmtf\\b|histogramtransformation" ) )
               m.push_back( Re( t, "pixelmath" ) ? "midtones curve in PixelMath" : "HistogramTransformation" );
         }
         std::vector<double> targets;
         static const std::regex target( "target[a-z ]{0,12}?(0?\\.[0-9]+)" );
         for ( std::sregex_iterator it( t.begin(), t.end(), target ), end; it != end; ++it )
            targets.push_back( std::atof( (*it)[1].str().c_str() ) );
         if ( !m.empty() )
            add( "Stretch: " + JoinList( m, " and " ) + (targets.empty() ? std::string() : " (target " + Range( targets ) + ")") );
      }
   }

   // 9. Palette, or how a broadband image was put together (stage 10).
   {
      std::string want = ViewPalette( viewId );
      std::string line;
      const mjson::Value& palettes = StageDecision( state, { 9, 10 }, "palettes" );
      if ( !want.empty() )
      {
         for ( const auto& kv : palettes.o )   // {"SHO": {...}, "HOO": {...}}
            if ( Lower( kv.first ) == Lower( want ) )
               line = PaletteLine( kv.second, kv.first );
         for ( const mjson::Value& p : palettes.a )
            if ( line.empty() && p.IsObject() && Lower( p["name"].s ) == Lower( want ) )
               line = PaletteLine( p, "" );
         std::string key = "palette_" + Lower( want );
         if ( line.empty() && !StageDecision( state, { 9, 10 }, key.c_str() ).IsNull() )
            line = PaletteLine( StageDecision( state, { 9, 10 }, key.c_str() ), want );
      }
      const mjson::Value& p = StageDecision( state, { 9, 10 }, "palette" );
      if ( line.empty() && !p.IsNull() )
      {
         std::string name = p.IsObject() ? (p["name"].IsString() ? p["name"].s : "") : p.s;
         if ( want.empty() || Re( name, ("\\b" + want + "\\b").c_str() ) )
            line = PaletteLine( p, "" );
      }
      if ( line.empty() && !want.empty() && want != "Foraxx" )
         line = PaletteLine( mjson::Value(), want );
      add( line );
      if ( line.empty() )
      {
         std::string lrgb = Lower( Joined( Segments( state, { 9, 10 }, { "lrgb", "lrgb_combination", "luminance" } ) ) );
         std::string ha = Lower( Joined( Segments( state, { 9, 10 }, { "ha_blend", "ha_inject", "ha_injection", "ha_red" } ) ) );
         std::vector<std::string> parts;
         if ( !ha.empty() )
            parts.push_back( std::string( "H-alpha blended into red" ) + (Re( lrgb, "\\bha\\b" ) ? " and luminance" : "") );
         if ( !lrgb.empty() )
            parts.push_back( "separate luminance combined with the colour" );
         std::string all = lrgb + " " + ha;
         std::string tool = Re( all, "lrgbcombination" ) ? "LRGBCombination" : Re( all, "pixelmath|=|max\\(" ) ? "PixelMath" : "";
         if ( !parts.empty() )
            add( std::string( !ha.empty() && !lrgb.empty() ? "HaLRGB" : !lrgb.empty() ? "LRGB" : "HaRGB" ) + ": " +
                 JoinList( parts ) + (tool.empty() ? "" : " (" + tool + ")") );
      }
   }

   // 10. Finishing (stage 10): what was applied to the starless or combined image.
   {
      std::vector<std::string> s = StageSegments( state, 10, []( const std::string& k ) {
         return k.compare( 0, 4, "star" ) != 0 && k.compare( 0, 7, "palette" ) != 0 && k.compare( 0, 4, "lrgb" ) != 0 &&
                k != "luminance" && k.compare( 0, 3, "ha_" ) != 0 && k.compare( 0, 5, "final" ) != 0 && k != "look_candidates"; } );
      std::string t = Lower( Joined( s ) );
      std::replace( t.begin(), t.end(), '_', ' ' );
      std::vector<std::string> items;
      if ( Re( t, "highlight.{0,20}(compress|shoulder|protect|knee)|(compress|protect).{0,20}highlight" ) )
         items.push_back( "highlight compression" );
      if ( Re( t, "hdrmultiscaletransform|\\bhdrmt\\b" ) )
         items.push_back( "HDRMultiscaleTransform" );
      if ( Re( t, "localhistogramequalization|\\blhe\\b|local contrast" ) )
      {
         std::set<int> radii;
         static const std::regex r1( "\\br([0-9]{2,3})\\b" ), r2( "radius[a-z ]{0,20}?([0-9]{2,3})\\b" ), r3( "\\blhe ([0-9]{2,3}) " );
         for ( const std::regex* r : { &r1, &r2, &r3 } )
            for ( std::sregex_iterator it( t.begin(), t.end(), *r ), end; it != end; ++it )
               radii.insert( std::atoi( (*it)[1].str().c_str() ) );
         std::vector<std::string> rr;
         for ( int r : radii )
            rr.push_back( "r" + std::to_string( r ) );
         if ( Re( t, "localhistogramequalization|\\blhe\\b" ) || !rr.empty() )
            items.push_back( "LocalHistogramEqualization" + (rr.empty() ? std::string() : " (" + JoinList( rr ) + ")") );
      }
      bool curves = false;
      for ( const std::string& x : s )
         curves = curves || (Re( x, "curve" ) && !Re( x, "saturation|curve s\\b|curve_s" ));
      if ( curves )
         items.push_back( "curves" );
      if ( Re( t, "saturation" ) )
         items.push_back( "saturation" );
      if ( Re( t, "magenta" ) )
         items.push_back( "magenta reduction" );
      if ( Re( t, "\\bscnr\\b" ) )
      {
         std::vector<double> a = LastNumbers( StageSegments( state, 10, []( const std::string& k ) { return k == "scnr"; } ), "amount" );
         std::smatch sm;
         if ( a.empty() && std::regex_search( t, sm, std::regex( "scnr[a-z ]{0,10}?(0?\\.[0-9]+)" ) ) )
            a.push_back( std::atof( sm[1].str().c_str() ) );
         items.push_back( "SCNR" + (a.empty() ? std::string() : " " + ShortNum( a.back() )) );
      }
      std::vector<std::string> look = StageSegments( state, 10, []( const std::string& k ) { return k == "look" || k == "look_applied"; } );
      std::string lt = Lower( Joined( look ) );
      std::smatch sm;
      if ( std::regex_search( lt, sm, std::regex( "\\b(vivid|warm|natural|neutral|punchy|soft|cool|deep)\\b" ) ) )
      {
         std::vector<double> strength = LastNumbers( look, "strength" );
         items.push_back( sm[1].str() + " look" + (strength.empty() ? std::string() : " (strength " + ShortNum( strength.front() ) + ")") );
      }
      if ( !items.empty() )
         add( "Finishing: " + JoinList( items ) );
   }

   // 11. Stars added back.
   {
      std::vector<std::string> all = StageSegments( state, 10, []( const std::string& ) { return true; } ), s;
      for ( const std::string& x : all )
         if ( Re( x, "^stars?\\b|\\bstars?\\b.*\\b(blend|screen|added|back)\\b" ) )
            s.push_back( x );
      std::string t = Lower( Joined( s ) );
      bool back = !s.empty() || (starless && Re( Lower( mjson::Dump( state["stages"]["10"]["note"] ) ), "stars? (added )?back|stars added" ));
      if ( back && (starless || !t.empty()) )
         add( std::string( "Stars added back" ) + (Re( t, "screen" ) ? ": screen blend" : Re( t, "\\badd" ) ? ": added" : "") );
   }

   // 12. Export.
   {
      std::string t = Lower( Joined( Segments( state, { 11 }, { "icc", "icc_profile", "export", "colour_space", "color_space", "profile" } ) ) );
      std::vector<std::string> parts;
      if ( !StageDecision( state, { 10, 11 }, "final_crop" ).IsNull() )
         parts.push_back( "final crop" );
      if ( Re( t, "srgb" ) )
         parts.push_back( "sRGB ICC profile" );
      else if ( Re( t, "adobe" ) )
         parts.push_back( "Adobe RGB ICC profile" );
      if ( !parts.empty() )
         add( "Export: " + JoinList( parts ) );
   }

   // Each line on its own, short, and nothing that a public note may not hold.
   std::vector<std::string> out;
   for ( std::string l : lines )
   {
      for ( char& ch : l )
         if ( ch == '\n' || ch == '\r' || ch == '\t' )
            ch = ' ';
      l = Clip( l, 160 );
      if ( NotesProblems( l ).empty() && out.size() < 14 )
         out.push_back( l );
   }
   return out;
}

std::string ProcessingNotes( const mjson::Value& state, const std::string& viewId )
{
   std::string t;
   for ( const std::string& l : ProcessingNoteLines( state, viewId ) )
      t += (t.empty() ? "" : "\n") + l;
   return t;
}

std::vector<std::string> NotesProblems( const std::string& text, const std::vector<std::string>& names )
{
   std::vector<std::string> p;
   if ( Re( text, "(^|[\\s(\"'=:])(~|[A-Za-z]:)?[\\\\/][A-Za-z0-9._ -]+[\\\\/]" ) || Re( text, "\\b[A-Za-z]:\\\\" ) ||
        Re( text, "(^|\\s)~/" ) )
      p.push_back( "a file path" );
   if ( Re( text, "\\b[\\w.-]+\\.(xisf|fits?|fts|tiff?|jpe?g|png|xpsm|xosm|pxiproject|zip|json|js|xdrz|xnml)\\b" ) )
      p.push_back( "a file name" );
   if ( Re( text, "\\b[0-9]{1,3}(\\.[0-9]{1,3}){3}\\b" ) )
      p.push_back( "an IP address" );
   if ( Re( text, "\\b(ra|dec|lat|latitude|lon|longitude)\\b\\s*[:=]?\\s*[-+]?[0-9]" ) ||
        Re( text, "[0-9]\\s*\xC2\xB0\\s*[0-9]{1,2}\\s*['\xE2\x80\xB2]" ) ||
        Re( text, "\\b[0-9]{1,2}h\\s?[0-9]{1,2}m\\s?[0-9]{1,2}(\\.[0-9]+)?s\\b" ) ||
        Re( text, "[-+]?[0-9]{1,3}\\.[0-9]{3,}\\s*(\xC2\xB0|\\b[NSEW]\\b)" ) )
      p.push_back( "coordinates" );
   if ( Re( text, "\\b(astroagent|agent|agents|ai|panel)\\b" ) )
      p.push_back( "the words astroagent, agent, AI or panel" );
   for ( const std::string& n : names )
      if ( n.size() >= 3 && std::regex_search( text, std::regex( "\\b" + std::regex_replace( n, std::regex( "[.^$|()\\[\\]{}*+?\\\\]" ), "\\$&" ) + "\\b", std::regex::icase ) ) )
      {
         p.push_back( "a user name" );
         break;
      }
   return p;
}

// The notes as Nebulis takes them: one step a line, no blank line, no list marker or Markdown emphasis.
static std::string NormalizeNotes( const std::string& text )
{
   std::string out, line;
   std::stringstream in( text );
   while ( std::getline( in, line ) )
   {
      line = TrimText( line );
      line = std::regex_replace( line, std::regex( "^([-*+\xE2\x80\xA2]|[0-9]{1,2}[.)])\\s+" ), "" );
      line = std::regex_replace( line, std::regex( "\\*\\*|__|`|^#+\\s*" ), "" );
      if ( !line.empty() )
         out += (out.empty() ? "" : "\n") + line;
   }
   return out;
}

static mjson::Value StringValue( const std::string& s )
{
   mjson::Value v;
   v.type = mjson::Value::String;
   v.s = s;
   return v;
}

static void SetMember( mjson::Value& obj, const std::string& key, const mjson::Value& v )
{
   for ( auto& kv : obj.o )
      if ( kv.first == key )
      {
         kv.second = v;
         return;
      }
   obj.o.push_back( { key, v } );
}

static bool ReadState( const std::string& stateRoot, const std::string& object, mjson::Value& state )
{
   if ( !ValidObjectName( object ) )
      return false;
   std::string text = ReadText( stateRoot + "/work/" + object + "/state.json" );
   return !text.empty() && mjson::Parse( text, state ) && state.IsObject();
}

static std::string PublishLanguage( const mjson::Value& state )
{
   const mjson::Value* v = Decision( state, "publish_language" );
   return v != nullptr && v->IsString() ? TrimText( v->s ) : std::string();
}

static bool English( const std::string& lang )
{
   std::string l = Lower( lang );
   return l.empty() || l.compare( 0, 2, "en" ) == 0 || l == "anglais" || l == "ingl\xC3\xA9s" || l == "inglese";
}

std::string PrepareNebulisNotes( const std::string& tool, mjson::Value& args, const std::string& stateRoot,
                                 const std::vector<std::string>& names )
{
   if ( (tool != "nebulis_publish" && tool != "nebulis_set_notes") || !args.IsObject() )
      return std::string();
   std::string given = args["notes"].IsString() ? args["notes"].s : args["history"].IsString() ? args["history"].s : "";
   given = NormalizeNotes( given );
   if ( !given.empty() )
   {
      std::vector<std::string> p = NotesProblems( given, names );
      if ( !p.empty() )
         return tool + " was not sent: its processing notes contain " + JoinList( p, " and " ) +
                ", which never go to Nebulis. Take it out and call again.";
      SetMember( args, "notes", StringValue( given ) );
      return std::string();
   }
   mjson::Value state;
   if ( !ReadState( stateRoot, args["object"].s, state ) )
      return std::string();   // no state: the tool says that no notes were built
   std::string lang = PublishLanguage( state );
   if ( !English( lang ) )
      return tool + " was not sent: the object's publish_language is " + lang + ". Call processing_notes, translate its "
             "lines into that language (keep the process names and the numbers, one step a line) and pass them as " +
             (tool == "nebulis_publish" ? "history." : "notes.");
   std::string notes = ProcessingNotes( state, args["view_id"].s );
   if ( !notes.empty() )
      SetMember( args, "notes", StringValue( notes ) );
   return std::string();
}

std::string ProcessingNotesText( const mjson::Value& args, const std::string& stateRoot, bool& isError )
{
   isError = true;
   mjson::Value state;
   std::string object = args["object"].s;
   if ( !ReadState( stateRoot, object, state ) )
      return "No state for " + (object.empty() ? std::string( "this object" ) : object) + " (update_project_state records it).";
   isError = false;
   std::vector<std::string> lines = ProcessingNoteLines( state, args["view_id"].s );
   std::string lang = PublishLanguage( state );
   std::string t = "Processing notes for " + object + (args["view_id"].s.empty() ? "" : ", view " + args["view_id"].s) +
                   " (" + std::to_string( lines.size() ) + " lines, from the object's state):\n\n";
   for ( const std::string& l : lines )
      t += l + "\n";
   t += "\npublish_language: " + (lang.empty() ? std::string( "not set (English)" ) : lang) + ". ";
   if ( !English( lang ) )
      t += "Translate the lines into it (keep the process names and numbers) and pass them as nebulis_publish's history "
           "(or nebulis_set_notes' notes). ";
   else
      t += "nebulis_publish sends these lines itself when no history is given. ";
   if ( lines.size() < 6 )
      t += "The state records few stages: complete the lines with the steps that were applied, one a line, and pass them "
           "as history. ";
   t += "Show them to the user before publishing; a line may be corrected, never a path, a site, a coordinate or the panel's name added.";
   return t;
}

} // namespace astroagent
