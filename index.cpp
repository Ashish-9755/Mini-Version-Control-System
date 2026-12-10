#include "index.h"

#include <filesystem>
#include <set>
#include <system_error>
#include <vector>

#include "repo.h"
#include "utils.h"

namespace fs = std::filesystem;

static std::string index_file() { return REPO_DIR + "/index"; }

bool load_index(Index &idx, std::string &err) {
    idx.clear();
    std::string data;
    if (!util::read_file(index_file(), data)) return true;  // missing index == empty
    size_t pos = 0;
    while (pos < data.size()) {
        size_t nl = data.find('\n', pos);
        std::string line = data.substr(pos, nl == std::string::npos ? nl : nl - pos);
        pos = nl == std::string::npos ? data.size() : nl + 1;
        if (line.empty()) continue;
        size_t s1 = line.find(' ');
        size_t s2 = s1 == std::string::npos ? s1 : line.find(' ', s1 + 1);
        if (s2 == std::string::npos) { err = "corrupt index file"; return false; }
        std::string sha = line.substr(s1 + 1, s2 - s1 - 1);
        if (sha.size() != 40 || !util::is_hex(sha)) { err = "corrupt index file"; return false; }
        idx[line.substr(s2 + 1)] = {line.substr(0, s1), sha};
    }
    return true;
}

bool save_index(const Index &idx, std::string &err) {
    std::string out;
    for (const auto &kv : idx) out += kv.second.mode + " " + kv.second.sha + " " + kv.first + "\n";
    if (!util::write_file(index_file(), out)) { err = "cannot write index"; return false; }
    return true;
}

// Recursively lists regular files below dirRel (relative paths, '/' separated).
static void collect_files(const fs::path &dirRel, std::vector<std::string> &out) {
    fs::path real = dirRel.empty() ? fs::path(".") : dirRel;
    std::error_code ec;
    for (fs::directory_iterator it(real, ec), end; !ec && it != end; it.increment(ec)) {
        std::string name = it->path().filename().string();
        if (dirRel.empty() && name == REPO_DIR) continue;
        std::error_code ec2;
        if (it->is_symlink(ec2)) continue;
        if (util::is_self_exe(it->path())) continue;
        fs::path rel = dirRel / name;
        if (it->is_directory(ec2)) collect_files(rel, out);
        else if (it->is_regular_file(ec2)) out.push_back(rel.generic_string());
    }
}

static bool stage_file(const std::string &rel, Index &idx, std::string &err) {
    std::string data;
    if (!util::read_file(rel, data)) { err = "cannot read '" + rel + "'"; return false; }
    std::string sha = hash_object("blob", data, true, err);
    if (sha.empty()) return false;
    idx[rel] = {file_mode(rel), sha};
    return true;
}

// Removes rel itself and everything below it from the index; returns number removed.
static size_t unstage_prefix(const std::string &rel, Index &idx, const std::set<std::string> &keep) {
    size_t removed = 0;
    std::string dirp = rel.empty() ? "" : rel + "/";
    for (auto it = idx.begin(); it != idx.end();) {
        bool match = rel.empty() || it->first == rel || it->first.rfind(dirp, 0) == 0;
        if (match && !keep.count(it->first)) {
            it = idx.erase(it);
            removed++;
        } else {
            ++it;
        }
    }
    return removed;
}

bool stage_path(const std::string &rel, Index &idx, std::string &err) {
    if (rel == REPO_DIR || rel.rfind(REPO_DIR + "/", 0) == 0) {
        err = "cannot add files inside " + REPO_DIR;
        return false;
    }
    fs::path p = rel.empty() ? fs::path(".") : fs::path(rel);
    std::error_code ec;
    fs::file_status st = fs::symlink_status(p, ec);
    if (!fs::exists(st)) {
        if (unstage_prefix(rel, idx, {}) == 0) {
            err = "pathspec '" + rel + "' did not match any files";
            return false;
        }
        return true;  // deletion staged
    }
    if (fs::is_symlink(st)) { err = "'" + rel + "' is a symbolic link (not supported)"; return false; }
    if (fs::is_regular_file(st)) return stage_file(rel, idx, err);
    if (fs::is_directory(st)) {
        std::vector<std::string> files;
        collect_files(rel, files);
        std::set<std::string> seen(files.begin(), files.end());
        for (const auto &f : files)
            if (!stage_file(f, idx, err)) return false;
        unstage_prefix(rel, idx, seen);  // files deleted from disk disappear from the index
        return true;
    }
    err = "'" + rel + "' is not a regular file or directory";
    return false;
}
