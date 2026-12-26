#include "ZipWriter.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>

namespace astroagent
{

namespace fs = std::filesystem;

static fs::path U8( const std::string& s )
{
   return fs::path( std::u8string( s.begin(), s.end() ) );   // UTF-8 on every platform
}

static std::string FromU8( const fs::path& p )
{
   std::u8string u = p.generic_u8string();
   return std::string( u.begin(), u.end() );
}

// Slice-by-8 tables of the reflected polynomial 0xEDB88320.
static const uint32_t ( &CrcTables() )[8][256]
{
   static uint32_t t[8][256];
   static bool ready = false;
   if ( !ready )
   {
      for ( uint32_t i = 0; i < 256; ++i )
      {
         uint32_t c = i;
         for ( int k = 0; k < 8; ++k )
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
         t[0][i] = c;
      }
      for ( uint32_t i = 0; i < 256; ++i )
         for ( int s = 1; s < 8; ++s )
            t[s][i] = (t[s - 1][i] >> 8) ^ t[0][t[s - 1][i] & 0xFF];
      ready = true;
   }
   return t;
}

uint32_t Crc32( const void* data, size_t size, uint32_t crc )
{
   const uint32_t ( &t )[8][256] = CrcTables();
   const unsigned char* p = static_cast<const unsigned char*>( data );
   crc = ~crc;
   while ( size >= 8 )
   {
      uint32_t a = crc ^ (uint32_t( p[0] ) | uint32_t( p[1] ) << 8 | uint32_t( p[2] ) << 16 | uint32_t( p[3] ) << 24);
      crc = t[7][a & 0xFF] ^ t[6][(a >> 8) & 0xFF] ^ t[5][(a >> 16) & 0xFF] ^ t[4][a >> 24] ^
            t[3][p[4]] ^ t[2][p[5]] ^ t[1][p[6]] ^ t[0][p[7]];
      p += 8;
      size -= 8;
   }
   while ( size-- > 0 )
      crc = t[0][(crc ^ *p++) & 0xFF] ^ (crc >> 8);
   return ~crc;
}

void AddZipTree( std::vector<ZipSource>& out, const std::string& dir, const std::string& prefix )
{
   std::error_code ec;
   const fs::path root = U8( dir );
   if ( fs::is_regular_file( root, ec ) )
   {
      out.push_back( { dir, prefix + FromU8( root.filename() ) } );
      return;
   }
   if ( !fs::is_directory( root, ec ) )
      return;
   std::vector<ZipSource> found;
   for ( fs::recursive_directory_iterator it( root, fs::directory_options::skip_permission_denied, ec ), end;
         !ec && it != end; it.increment( ec ) )
   {
      if ( it->is_symlink( ec ) || !it->is_regular_file( ec ) )
         continue;
      found.push_back( { FromU8( it->path() ), prefix + FromU8( it->path().lexically_relative( root ) ) } );
   }
   std::sort( found.begin(), found.end(), []( const ZipSource& a, const ZipSource& b ) { return a.name < b.name; } );
   out.insert( out.end(), found.begin(), found.end() );
}

namespace
{

struct Bytes
{
   std::string b;
   void u16( uint32_t v ) { b += char( v & 0xFF ); b += char( (v >> 8) & 0xFF ); }
   void u32( uint32_t v ) { u16( v & 0xFFFF ); u16( v >> 16 ); }
   void u64( uint64_t v ) { u32( uint32_t( v & 0xFFFFFFFFu ) ); u32( uint32_t( v >> 32 ) ); }
};

struct Entry
{
   std::string name;
   uint32_t crc = 0;
   uint64_t size = 0;
   uint64_t offset = 0;
};

const uint32_t MAX32 = 0xFFFFFFFFu;

} // namespace

ZipResult WriteStoredZip( const std::string& zipPath, const std::vector<ZipSource>& files )
{
   ZipResult r;
   const fs::path target = U8( zipPath ), part = U8( zipPath + ".part" );
   std::error_code ec;
   fs::create_directories( target.parent_path(), ec );
   std::ofstream out( part, std::ios::binary | std::ios::trunc );
   if ( !out )
   {
      r.error = "cannot write " + zipPath + ".part";
      return r;
   }
   // One date for every entry: the archive's.
   std::time_t now = std::time( nullptr );
   std::tm tm{};
#ifdef _WIN32
   localtime_s( &tm, &now );
#else
   localtime_r( &now, &tm );
#endif
   const uint32_t dosTime = uint32_t( (tm.tm_hour << 11) | (tm.tm_min << 5) | (tm.tm_sec / 2) );
   const uint32_t dosDate = uint32_t( (std::max( tm.tm_year - 80, 0 ) << 9) | ((tm.tm_mon + 1) << 5) | tm.tm_mday );
   const size_t BUF = 4 << 20;
   std::unique_ptr<char[]> buf( new char[BUF] );
   std::vector<Entry> entries;
   uint64_t pos = 0;
   for ( const ZipSource& f : files )
   {
      std::ifstream in( U8( f.path ), std::ios::binary );
      if ( !in )
      {
         r.error = "cannot read " + f.path;
         out.close();
         fs::remove( part, ec );
         return r;
      }
      Entry e;
      e.name = f.name;
      e.offset = pos;
      // The local header always carries the ZIP64 sizes (patched once the file is read).
      Bytes h;
      h.u32( 0x04034b50 );
      h.u16( 45 );       // version needed: ZIP64
      h.u16( 0x0800 );   // UTF-8 names
      h.u16( 0 );        // stored
      h.u16( dosTime );
      h.u16( dosDate );
      h.u32( 0 );        // CRC, patched
      h.u32( MAX32 );
      h.u32( MAX32 );
      h.u16( uint32_t( e.name.size() ) );
      h.u16( 20 );
      h.b += e.name;
      const uint64_t crcAt = pos + 14, extraAt = pos + 30 + e.name.size() + 4;
      h.u16( 0x0001 );
      h.u16( 16 );
      h.u64( 0 );
      h.u64( 0 );
      out.write( h.b.data(), std::streamsize( h.b.size() ) );
      pos += h.b.size();
      uint32_t crc = 0;
      while ( in )
      {
         in.read( buf.get(), std::streamsize( BUF ) );
         std::streamsize n = in.gcount();
         if ( n <= 0 )
            break;
         crc = Crc32( buf.get(), size_t( n ), crc );
         out.write( buf.get(), n );
         e.size += uint64_t( n );
      }
      pos += e.size;
      e.crc = crc;
      Bytes c, x;
      c.u32( crc );
      x.u64( e.size );
      x.u64( e.size );
      out.seekp( std::streamoff( crcAt ) );
      out.write( c.b.data(), 4 );
      out.seekp( std::streamoff( extraAt ) );
      out.write( x.b.data(), 16 );
      out.seekp( std::streamoff( pos ) );
      if ( !out )
      {
         r.error = "writing the archive failed (disk full?)";
         out.close();
         fs::remove( part, ec );
         return r;
      }
      entries.push_back( e );
   }
   // The central directory: ZIP64 fields only for the values that do not fit in 32 bits.
   const uint64_t cdStart = pos;
   Bytes cd;
   for ( const Entry& e : entries )
   {
      const bool big = e.size >= MAX32, far = e.offset >= MAX32;
      Bytes x;
      if ( big )
      {
         x.u64( e.size );
         x.u64( e.size );
      }
      if ( far )
         x.u64( e.offset );
      cd.u32( 0x02014b50 );
      cd.u16( 45 | (3 << 8) );   // made by: Unix, ZIP64
      cd.u16( 45 );
      cd.u16( 0x0800 );
      cd.u16( 0 );
      cd.u16( dosTime );
      cd.u16( dosDate );
      cd.u32( e.crc );
      cd.u32( big ? MAX32 : uint32_t( e.size ) );
      cd.u32( big ? MAX32 : uint32_t( e.size ) );
      cd.u16( uint32_t( e.name.size() ) );
      cd.u16( x.b.empty() ? 0 : uint32_t( 4 + x.b.size() ) );
      cd.u16( 0 );               // comment
      cd.u16( 0 );               // disk
      cd.u16( 0 );               // internal attributes
      cd.u32( 0100644u << 16 );  // external: a regular file, rw-r--r--
      cd.u32( far ? MAX32 : uint32_t( e.offset ) );
      cd.b += e.name;
      if ( !x.b.empty() )
      {
         cd.u16( 0x0001 );
         cd.u16( uint32_t( x.b.size() ) );
         cd.b += x.b;
      }
   }
   out.write( cd.b.data(), std::streamsize( cd.b.size() ) );
   pos += cd.b.size();
   const uint64_t cdSize = cd.b.size(), count = entries.size();
   Bytes end;
   const bool zip64 = count >= 0xFFFF || cdStart >= MAX32 || cdSize >= MAX32;
   if ( zip64 )
   {
      const uint64_t eocd64 = pos;
      end.u32( 0x06064b50 );
      end.u64( 44 );
      end.u16( 45 | (3 << 8) );
      end.u16( 45 );
      end.u32( 0 );
      end.u32( 0 );
      end.u64( count );
      end.u64( count );
      end.u64( cdSize );
      end.u64( cdStart );
      end.u32( 0x07064b50 );   // locator
      end.u32( 0 );
      end.u64( eocd64 );
      end.u32( 1 );
   }
   end.u32( 0x06054b50 );
   end.u16( 0 );
   end.u16( 0 );
   end.u16( zip64 ? 0xFFFF : uint32_t( count ) );
   end.u16( zip64 ? 0xFFFF : uint32_t( count ) );
   end.u32( zip64 ? MAX32 : uint32_t( cdSize ) );
   end.u32( zip64 ? MAX32 : uint32_t( cdStart ) );
   end.u16( 0 );
   out.write( end.b.data(), std::streamsize( end.b.size() ) );
   pos += end.b.size();
   out.close();
   if ( !out )
   {
      r.error = "writing the archive failed (disk full?)";
      fs::remove( part, ec );
      return r;
   }
   fs::remove( target, ec );
   fs::rename( part, target, ec );
   if ( ec )
   {
      r.error = "cannot rename " + zipPath + ".part: " + ec.message();
      return r;
   }
   r.ok = true;
   r.bytes = pos;
   r.files = int( entries.size() );
   return r;
}

} // namespace astroagent
