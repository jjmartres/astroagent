// A ZIP writer for the project archive: files stored as they are (no recompression: XISF data is large and the
// archive is for transfer), ZIP64 for archives and files over 4 GiB, UTF-8 names. Portable C++ (no PCL), so the
// portable tests build it.
#ifndef __ZipWriter_h
#define __ZipWriter_h

#include <cstdint>
#include <string>
#include <vector>

namespace astroagent
{

struct ZipSource
{
   std::string path;   // the file on disk (UTF-8)
   std::string name;   // its name in the archive, with '/' between folders
};

struct ZipResult
{
   bool ok = false;
   std::string error;
   uint64_t bytes = 0;   // the archive's size
   int files = 0;
};

// Every regular file under dir (recursively, symbolic links skipped), named prefix + its path relative to dir.
// A dir that is a file adds that file as prefix + its name. Nothing when dir does not exist.
void AddZipTree( std::vector<ZipSource>& out, const std::string& dir, const std::string& prefix );

// Writes the archive to zipPath + ".part", then renames it to zipPath: a stopped write never leaves a zip that
// looks finished.
ZipResult WriteStoredZip( const std::string& zipPath, const std::vector<ZipSource>& files );

// CRC-32 (the ZIP polynomial), continued from crc (0 to start).
uint32_t Crc32( const void* data, size_t size, uint32_t crc = 0 );

} // namespace astroagent

#endif // __ZipWriter_h
