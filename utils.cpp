#include "utils.h"

#include <zlib.h>

#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <system_error>

namespace fs = std::filesystem;

namespace util {

bool read_file(const std::string &path, std::string &out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return !in.bad();
}

bool write_file(const std::string &path, const std::string &data) {
    std::error_code ec;
    fs::path p(path);
    if (p.has_parent_path()) {
        fs::create_directories(p.parent_path(), ec);
        if (ec) return false;
    }
    std::string tmp = path + ".mygit_tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(data.data(), (std::streamsize)data.size());
        out.flush();
        if (!out) {
            out.close();
            fs::remove(tmp, ec);
            return false;
        }
    }
    fs::rename(tmp, path, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

std::string to_hex(const unsigned char *p, size_t n) {
    static const char *digits = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++) {
        s.push_back(digits[p[i] >> 4]);
        s.push_back(digits[p[i] & 15]);
    }
    return s;
}

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool is_hex(const std::string &s) {
    if (s.empty()) return false;
    for (char c : s)
        if (hexval(c) < 0) return false;
    return true;
}

std::string hex_to_raw(const std::string &hex) {
    std::string raw;
    for (size_t i = 0; i + 1 < hex.size(); i += 2)
        raw.push_back((char)(hexval(hex[i]) * 16 + hexval(hex[i + 1])));
    return raw;
}

bool compress(const std::string &in, std::string &out) {
    uLongf bound = compressBound((uLong)in.size());
    out.resize(bound);
    if (compress2(reinterpret_cast<Bytef *>(&out[0]), &bound,
                  reinterpret_cast<const Bytef *>(in.data()), (uLong)in.size(),
                  Z_DEFAULT_COMPRESSION) != Z_OK)
        return false;
    out.resize(bound);
    return true;
}

bool decompress(const std::string &in, std::string &out) {
    z_stream zs{};
    if (inflateInit(&zs) != Z_OK) return false;
    zs.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(in.data()));
    zs.avail_in = (uInt)in.size();
    out.clear();
    char buf[65536];
    int ret;
    do {
        zs.next_out = reinterpret_cast<Bytef *>(buf);
        zs.avail_out = sizeof(buf);
        ret = inflate(&zs, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            inflateEnd(&zs);
            return false;
        }
        out.append(buf, sizeof(buf) - zs.avail_out);
    } while (ret != Z_STREAM_END);
    inflateEnd(&zs);
    return true;
}

static std::string g_argv0;

void set_self_path(const char *argv0) { g_argv0 = argv0 ? argv0 : ""; }

// Locates the running executable: /proc/self/exe on Linux, otherwise argv[0]
// (as a path, or looked up in $PATH when invoked by bare name).
static fs::path find_self() {
    std::error_code ec;
#ifndef MYGIT_NO_PROC
    fs::path p = fs::read_symlink("/proc/self/exe", ec);
    if (!ec && !p.empty()) return p;
#endif
    if (g_argv0.empty()) return fs::path();
    if (g_argv0.find('/') != std::string::npos) return fs::absolute(g_argv0, ec);
    const char *env = std::getenv("PATH");
    if (!env) return fs::path();
    std::string s = env;
    size_t start = 0;
    while (start <= s.size()) {
        size_t colon = s.find(':', start);
        std::string dir = s.substr(start, colon == std::string::npos ? colon : colon - start);
        if (dir.empty()) dir = ".";
        fs::path cand = fs::path(dir) / g_argv0;
        if (fs::is_regular_file(cand, ec)) return cand;
        if (colon == std::string::npos) break;
        start = colon + 1;
    }
    return fs::path();
}

bool is_self_exe(const fs::path &p) {
    static bool init = false;
    static fs::path exe;
    if (!init) {
        init = true;
        exe = find_self();
    }
    if (exe.empty()) return false;
    std::error_code ec;
    return fs::equivalent(p, exe, ec) && !ec;
}

bool normalize_path(const std::string &in, std::string &out, std::string &err) {
    if (in.empty()) {
        err = "empty path";
        return false;
    }
    std::error_code ec;
    fs::path abs = fs::absolute(fs::path(in), ec).lexically_normal();
    fs::path rel = abs.lexically_relative(fs::current_path(ec));
    std::string s = rel.generic_string();
    while (s.size() > 1 && s.back() == '/') s.pop_back();
    if (s.empty() || s == ".") {
        out = "";
        return true;
    }
    if (s == ".." || s.rfind("../", 0) == 0) {
        err = "'" + in + "' is outside the repository";
        return false;
    }
    out = s;
    return true;
}

std::string current_tz() {
    std::time_t now = std::time(nullptr);
    std::tm lt = *std::localtime(&now);
    char z[16];
    std::strftime(z, sizeof(z), "%z", &lt);
    return z;
}

std::string format_date(long long ts, const std::string &tz) {
    long off = 0;
    if (tz.size() == 5 && (tz[0] == '+' || tz[0] == '-')) {
        long hh = std::atol(tz.substr(1, 2).c_str());
        long mm = std::atol(tz.substr(3, 2).c_str());
        off = (hh * 3600 + mm * 60) * (tz[0] == '-' ? -1 : 1);
    }
    std::time_t t = (std::time_t)(ts + off);
    std::tm g = *std::gmtime(&t);
    char buf[64];
    std::strftime(buf, sizeof(buf), "%a %b %d %H:%M:%S %Y", &g);
    return std::string(buf) + " " + tz;
}

}  // namespace util
