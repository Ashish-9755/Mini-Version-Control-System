#ifndef UTILS_H
#define UTILS_H

#include <cstddef>
#include <filesystem>
#include <string>

namespace util {

// File helpers (binary safe).
bool read_file(const std::string &path, std::string &out);
// Writes via a temporary file + rename; creates missing parent directories.
bool write_file(const std::string &path, const std::string &data);

// Hex helpers.
std::string to_hex(const unsigned char *p, size_t n);
std::string hex_to_raw(const std::string &hex);
bool is_hex(const std::string &s);

// zlib compression helpers.
bool compress(const std::string &in, std::string &out);
bool decompress(const std::string &in, std::string &out);

// True if p refers to the currently running executable (so we never track ./mygit itself).
bool is_self_exe(const std::filesystem::path &p);
// Must be called once from main() with argv[0]; used where /proc/self/exe is unavailable (macOS).
void set_self_path(const char *argv0);

// Converts a user supplied path into a path relative to the current directory
// ("" means the repository root). Returns false if it points outside the repo.
bool normalize_path(const std::string &in, std::string &out, std::string &err);

// Current time helpers.
std::string current_tz();
std::string format_date(long long ts, const std::string &tz);

}  // namespace util

#endif
