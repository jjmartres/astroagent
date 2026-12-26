// MiniJSON.h: just enough JSON for the ACP (agent) and MCP (tools) JSON-RPC messages.
// UTF-8 in, UTF-8 out (std::string); \uXXXX escapes are decoded to UTF-8, surrogate pairs included.

#ifndef __MiniJSON_h
#define __MiniJSON_h

#include <string>
#include <vector>
#include <utility>
#include <cstdlib>
#include <cstdio>

namespace mjson
{

// A member of an object. Declared before Value and defined after it: std::pair<std::string, Value> would need Value
// complete inside its own definition, which libc++ tolerates and libstdc++ (Linux) refuses.
struct Member;

struct Value
{
   enum Type { Null, Bool, Number, String, Array, Object } type = Null;
   bool b = false;
   double n = 0;
   std::string s;
   std::vector<Value> a;
   std::vector<Member> o;

   const Value& operator []( const char* key ) const;
   bool IsString() const { return type == String; }
   bool IsArray() const { return type == Array; }
   bool IsObject() const { return type == Object; }
   bool IsNull() const { return type == Null; }
   bool IsBool() const { return type == Bool; }
   bool IsNumber() const { return type == Number; }
};

struct Member
{
   std::string first;
   Value       second;

   Member() = default;
   Member( std::string k, Value v ) : first( std::move( k ) ), second( std::move( v ) ) {}
};

inline const Value& Value::operator []( const char* key ) const
{
   static const Value none;
   if ( type == Object )
      for ( const auto& kv : o )
         if ( kv.first == key )
            return kv.second;
   return none;
}

class Parser
{
public:
   explicit Parser( const std::string& text ) : t( text ) {}

   bool Parse( Value& v )
   {
      i = 0;
      if ( !value( v ) )
         return false;
      ws();
      return i == t.size();
   }

private:
   const std::string& t;
   size_t i = 0;

   void ws() { while ( i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r') ) ++i; }

   bool lit( const char* w )
   {
      size_t k = 0;
      while ( w[k] ) { if ( i + k >= t.size() || t[i + k] != w[k] ) return false; ++k; }
      i += k;
      return true;
   }

   static void utf8( std::string& out, unsigned cp )
   {
      if ( cp < 0x80 ) out += char( cp );
      else if ( cp < 0x800 ) { out += char( 0xC0 | (cp >> 6) ); out += char( 0x80 | (cp & 0x3F) ); }
      else if ( cp < 0x10000 ) { out += char( 0xE0 | (cp >> 12) ); out += char( 0x80 | ((cp >> 6) & 0x3F) ); out += char( 0x80 | (cp & 0x3F) ); }
      else { out += char( 0xF0 | (cp >> 18) ); out += char( 0x80 | ((cp >> 12) & 0x3F) ); out += char( 0x80 | ((cp >> 6) & 0x3F) ); out += char( 0x80 | (cp & 0x3F) ); }
   }

   bool hex4( unsigned& cp )
   {
      if ( i + 4 > t.size() ) return false;
      cp = 0;
      for ( int k = 0; k < 4; ++k )
      {
         char c = t[i++];
         cp <<= 4;
         if ( c >= '0' && c <= '9' ) cp |= c - '0';
         else if ( c >= 'a' && c <= 'f' ) cp |= c - 'a' + 10;
         else if ( c >= 'A' && c <= 'F' ) cp |= c - 'A' + 10;
         else return false;
      }
      return true;
   }

   bool str( std::string& out )
   {
      if ( t[i] != '"' ) return false;
      ++i;
      while ( i < t.size() )
      {
         char c = t[i++];
         if ( c == '"' ) return true;
         if ( c != '\\' ) { out += c; continue; }
         if ( i >= t.size() ) return false;
         char e = t[i++];
         switch ( e )
         {
         case '"': out += '"'; break;
         case '\\': out += '\\'; break;
         case '/': out += '/'; break;
         case 'b': out += '\b'; break;
         case 'f': out += '\f'; break;
         case 'n': out += '\n'; break;
         case 'r': out += '\r'; break;
         case 't': out += '\t'; break;
         case 'u':
            {
               unsigned cp;
               if ( !hex4( cp ) ) return false;
               if ( cp >= 0xD800 && cp < 0xDC00 && i + 6 <= t.size() && t[i] == '\\' && t[i + 1] == 'u' )
               {
                  i += 2;
                  unsigned lo;
                  if ( !hex4( lo ) ) return false;
                  cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
               }
               utf8( out, cp );
            }
            break;
         default: return false;
         }
      }
      return false;
   }

   bool value( Value& v )
   {
      ws();
      if ( i >= t.size() ) return false;
      char c = t[i];
      if ( c == '{' )
      {
         v.type = Value::Object; ++i; ws();
         if ( i < t.size() && t[i] == '}' ) { ++i; return true; }
         for ( ;; )
         {
            ws();
            std::string k;
            if ( i >= t.size() || !str( k ) ) return false;
            ws();
            if ( i >= t.size() || t[i] != ':' ) return false;
            ++i;
            Value x;
            if ( !value( x ) ) return false;
            v.o.emplace_back( std::move( k ), std::move( x ) );
            ws();
            if ( i < t.size() && t[i] == ',' ) { ++i; continue; }
            if ( i < t.size() && t[i] == '}' ) { ++i; return true; }
            return false;
         }
      }
      if ( c == '[' )
      {
         v.type = Value::Array; ++i; ws();
         if ( i < t.size() && t[i] == ']' ) { ++i; return true; }
         for ( ;; )
         {
            Value x;
            if ( !value( x ) ) return false;
            v.a.push_back( std::move( x ) );
            ws();
            if ( i < t.size() && t[i] == ',' ) { ++i; continue; }
            if ( i < t.size() && t[i] == ']' ) { ++i; return true; }
            return false;
         }
      }
      if ( c == '"' ) { v.type = Value::String; return str( v.s ); }
      if ( lit( "true" ) ) { v.type = Value::Bool; v.b = true; return true; }
      if ( lit( "false" ) ) { v.type = Value::Bool; v.b = false; return true; }
      if ( lit( "null" ) ) { v.type = Value::Null; return true; }
      {
         const char* p = t.c_str() + i;
         char* end = nullptr;
         v.n = std::strtod( p, &end );
         if ( end == p ) return false;
         v.type = Value::Number;
         i += end - p;
         return true;
      }
   }
};

// A JSON string literal (quotes included) holding s, for code handed to JavaScript.
inline std::string Quote( const std::string& s )
{
   std::string q = "\"";
   for ( unsigned char c : s )
   {
      switch ( c )
      {
      case '"': q += "\\\""; break;
      case '\\': q += "\\\\"; break;
      case '\n': q += "\\n"; break;
      case '\r': q += "\\r"; break;
      case '\t': q += "\\t"; break;
      default:
         if ( c < 0x20 ) { char b[8]; snprintf( b, sizeof b, "\\u%04x", c ); q += b; }
         else q += char( c );
      }
   }
   // U+2028 and U+2029 end lines in older JavaScript parsers.
   for ( size_t p; (p = q.find( "\xE2\x80\xA8" )) != std::string::npos; ) q.replace( p, 3, "\\u2028" );
   for ( size_t p; (p = q.find( "\xE2\x80\xA9" )) != std::string::npos; ) q.replace( p, 3, "\\u2029" );
   return q + "\"";
}

// Serializes v back to compact JSON (numbers that are whole print without a fraction, as JSON-RPC ids need).
inline std::string Dump( const Value& v )
{
   switch ( v.type )
   {
   case Value::Null: return "null";
   case Value::Bool: return v.b ? "true" : "false";
   case Value::Number:
   {
      char b[32];
      if ( v.n == double( (long long)v.n ) && v.n < 9e15 && v.n > -9e15 )
         snprintf( b, sizeof b, "%lld", (long long)v.n );
      else
         snprintf( b, sizeof b, "%.17g", v.n );
      return b;
   }
   case Value::String: return Quote( v.s );
   case Value::Array:
   {
      std::string r = "[";
      for ( size_t i = 0; i < v.a.size(); ++i )
         r += (i ? "," : "") + Dump( v.a[i] );
      return r + "]";
   }
   case Value::Object:
   {
      std::string r = "{";
      for ( size_t i = 0; i < v.o.size(); ++i )
         r += (i ? "," : "") + Quote( v.o[i].first ) + ":" + Dump( v.o[i].second );
      return r + "}";
   }
   }
   return "null";
}

inline bool Parse( const std::string& text, Value& v )
{
   return Parser( text ).Parse( v );
}

} // namespace mjson

#endif // __MiniJSON_h
