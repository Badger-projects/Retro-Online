// Small filesystem / time helpers. POSIX + newlib APIs that work on Switch.
#pragma once

#include <cstdarg>
#include <cstdint>
#include <string>
#include <vector>

namespace fsx {

// Directories / paths
bool ensure_dir(const std::string& path);
bool file_exists(const std::string& path);
bool is_dir(const std::string& path);
uint64_t file_mtime(const std::string& path);
uint64_t file_size(const std::string& path);
bool read_file(const std::string& path, std::vector<uint8_t>& out);
bool write_file_atomic(const std::string& path, const void* data, size_t size);
bool copy_file(const std::string& from, const std::string& to);

std::string path_join(const std::string& a, const std::string& b);
std::string path_basename(const std::string& p);
std::string path_dirname(const std::string& p);
std::string path_stem(const std::string& p);
std::string path_ext(const std::string& p);  // without the dot, as-is
std::string to_lower(std::string s);

// Lists regular files in a directory (not recursive), sorted by name.
// Returns entries as full paths.
std::vector<std::string> list_dir(const std::string& dir);

// App directories
const std::string& home_dir();
void set_home_dir(const std::string& dir);

// Logging (appends to <home>/retro-online.log and stdout, flushed per line)
void log_msg(const char* fmt, ...);
void log_close();
void log_clear();                              // truncates the log file and reopens it
uint64_t log_size();
void log_rotate_if_large(uint64_t max_bytes);  // renames the log to .old when it grows too much
void log_memory(const char* tag);              // logs process memory usage (Switch) / a no-op elsewhere
std::string log_path();

// Time
uint64_t unix_now();
uint64_t now_us();
uint64_t monotonic_ms();
std::string format_date(uint64_t unix_secs);          // "20/12/2026 15:04"
std::string format_ago(uint64_t unix_secs);           // "hace 5 min"
std::string human_size(uint64_t bytes);               // "512 KB"

// Hashing
uint64_t fnv1a(const void* data, size_t size, uint64_t seed = 1469598103934665603ULL);

}  // namespace fsx
