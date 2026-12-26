// MarkdownLite.h: the Markdown the agent writes, as HTML for the panel's WebView. UTF-8 in and out.
// Handles paragraphs, headings, bullet and numbered lists, tables, fenced code, `code`, **bold**, *italic*, and drops
// the ```astroagent action blocks (the panel shows a status line for each action instead).

#ifndef __MarkdownLite_h
#define __MarkdownLite_h

#include <string>
#include <vector>
#include <sstream>

namespace mdlite
{

inline std::string Escape( const std::string& s )
{
   std::string o;
   o.reserve( s.size() );
   for ( char c : s )
      switch ( c )
      {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      default: o += c;
      }
   return o;
}

// `code`, **bold**, *italic* / _italic_, on text already escaped (bold recurses on it: escaping once only).
inline std::string InlineEscaped( const std::string& s )
{
   std::string o;
   size_t i = 0;
   auto closes = [&]( const std::string& tok, size_t from ) { return s.find( tok, from ); };
   while ( i < s.size() )
   {
      // A backslash escape (\*, \_, \`...): the character itself, never markup.
      if ( s[i] == '\\' && i + 1 < s.size() && std::string( "\\`*_{}[]()#+-.!|>~" ).find( s[i + 1] ) != std::string::npos )
      {
         o += s[i + 1];
         i += 2;
         continue;
      }
      if ( s[i] == '`' )
      {
         size_t j = closes( "`", i + 1 );
         if ( j != std::string::npos ) { o += "<code>" + s.substr( i + 1, j - i - 1 ) + "</code>"; i = j + 1; continue; }
      }
      if ( s.compare( i, 2, "**" ) == 0 )
      {
         size_t j = closes( "**", i + 2 );
         if ( j != std::string::npos && j > i + 2 ) { o += "<b>" + InlineEscaped( s.substr( i + 2, j - i - 2 ) ) + "</b>"; i = j + 2; continue; }
      }
      if ( (s[i] == '*' || s[i] == '_') && i + 1 < s.size() && s[i + 1] != ' ' && (i == 0 || s[i - 1] == ' ' || s[i - 1] == '(') )
      {
         size_t j = closes( std::string( 1, s[i] ), i + 1 );
         if ( j != std::string::npos && j > i + 1 && s[j - 1] != ' ' ) { o += "<i>" + s.substr( i + 1, j - i - 1 ) + "</i>"; i = j + 1; continue; }
      }
      o += s[i++];
   }
   return o;
}

inline std::string Inline( const std::string& raw )
{
   return InlineEscaped( Escape( raw ) );
}

inline std::string Trim( const std::string& s )
{
   size_t a = s.find_first_not_of( " \t\r" ), b = s.find_last_not_of( " \t\r" );
   return a == std::string::npos ? std::string() : s.substr( a, b - a + 1 );
}

inline std::vector<std::string> Cells( const std::string& line )
{
   std::string t = Trim( line );
   if ( !t.empty() && t.front() == '|' ) t.erase( 0, 1 );
   if ( !t.empty() && t.back() == '|' ) t.pop_back();
   std::vector<std::string> cells;
   std::string cur;
   for ( size_t i = 0; i < t.size(); ++i )
   {
      if ( t[i] == '\\' && i + 1 < t.size() && t[i + 1] == '|' ) { cur += '|'; ++i; continue; }
      if ( t[i] == '|' ) { cells.push_back( Trim( cur ) ); cur.clear(); continue; }
      cur += t[i];
   }
   cells.push_back( Trim( cur ) );
   return cells;
}

inline bool IsTableSeparator( const std::string& line )
{
   std::string t = Trim( line );
   if ( t.empty() || t.find( '-' ) == std::string::npos ) return false;
   for ( char c : t ) if ( c != '|' && c != '-' && c != ':' && c != ' ' ) return false;
   return true;
}

inline bool IsBullet( const std::string& t ) { return t.size() > 2 && (t[0] == '-' || t[0] == '*' || t[0] == '+') && t[1] == ' '; }

inline bool IsNumbered( const std::string& t, size_t& textStart )
{
   size_t k = 0;
   while ( k < t.size() && isdigit( (unsigned char)t[k] ) ) ++k;
   if ( k == 0 || k + 1 >= t.size() || (t[k] != '.' && t[k] != ')') || t[k + 1] != ' ' ) return false;
   textStart = k + 2;
   return true;
}

inline std::string ToHTML( const std::string& md )
{
   std::vector<std::string> L;
   {
      std::stringstream ss( md );
      std::string l;
      while ( std::getline( ss, l ) ) L.push_back( l );
   }
   std::string o, para;
   auto flush = [&]() { if ( !para.empty() ) { o += "<p>" + para + "</p>"; para.clear(); } };
   for ( size_t i = 0; i < L.size(); )
   {
      std::string t = Trim( L[i] );
      if ( t.compare( 0, 3, "```" ) == 0 )
      {
         flush();
         std::string lang = Trim( t.substr( 3 ) ), code;
         size_t j = i + 1;
         for ( ; j < L.size() && Trim( L[j] ).compare( 0, 3, "```" ) != 0; ++j ) code += L[j] + "\n";
         if ( lang != "astroagent" )
            o += "<pre><code>" + Escape( code ) + "</code></pre>";
         i = j + 1;
         continue;
      }
      if ( t.empty() ) { flush(); ++i; continue; }
      if ( t[0] == '#' )
      {
         flush();
         size_t h = 0;
         while ( h < t.size() && t[h] == '#' ) ++h;
         int level = h > 3 ? 4 : int( h ) + 1;   // # -> h2: the panel has no room for h1
         o += "<h" + std::to_string( level ) + ">" + Inline( Trim( t.substr( h ) ) ) + "</h" + std::to_string( level ) + ">";
         ++i;
         continue;
      }
      if ( t[0] == '|' && i + 1 < L.size() && IsTableSeparator( L[i + 1] ) )
      {
         flush();
         o += "<table><thead><tr>";
         for ( const auto& c : Cells( t ) ) o += "<th>" + Inline( c ) + "</th>";
         o += "</tr></thead><tbody>";
         size_t j = i + 2;
         for ( ; j < L.size() && Trim( L[j] ).size() > 0 && Trim( L[j] )[0] == '|'; ++j )
         {
            o += "<tr>";
            for ( const auto& c : Cells( L[j] ) ) o += "<td>" + Inline( c ) + "</td>";
            o += "</tr>";
         }
         o += "</tbody></table>";
         i = j;
         continue;
      }
      size_t ns = 0;
      if ( IsBullet( t ) || IsNumbered( t, ns ) )
      {
         flush();
         bool numbered = !IsBullet( t );
         o += numbered ? "<ol>" : "<ul>";
         size_t j = i;
         for ( ; j < L.size(); ++j )
         {
            std::string u = Trim( L[j] );
            size_t s0 = 0;
            if ( numbered ? IsNumbered( u, s0 ) : IsBullet( u ) )
               o += "<li>" + Inline( numbered ? u.substr( s0 ) : u.substr( 2 ) ) + "</li>";
            else if ( !u.empty() && (L[j][0] == ' ' || L[j][0] == '\t') && !o.empty() )
               o.insert( o.size() - 5, " " + Inline( u ) );   // continuation line, inside the last </li>
            else
               break;
         }
         o += numbered ? "</ol>" : "</ul>";
         i = j;
         continue;
      }
      para += (para.empty() ? "" : "<br>") + Inline( t );
      ++i;
   }
   flush();
   return o;
}

} // namespace mdlite

#endif // __MarkdownLite_h
