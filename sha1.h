#ifndef SHA1_H
#define SHA1_H

#include <string>

// Own implementation of the SHA-1 algorithm (FIPS 180-1).
std::string sha1_raw(const std::string &data);  // 20 raw bytes
std::string sha1_hex(const std::string &data);  // 40 hex characters

#endif
