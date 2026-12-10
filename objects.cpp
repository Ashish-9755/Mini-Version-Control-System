#include "objects.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <system_error>

#include "repo.h"
#include "sha1.h"
#include "utils.h"

namespace fs = std::filesystem;

static std::string object_path(const std::string &sha) {
    return REPO_DIR + "/objects/" + sha.substr(0, 2) + "/" + sha.substr(2);
}

std::string hash_object(const std::string &type, const std::string &content, bool write,
                        std::string &err) {
    std::string full = type + " " + std::to_string(content.size()) + '\0' + content;
    std::string sha = sha1_hex(full);
    if (!write) return sha;
    std::string path = object_path(sha);
    std::error_code ec;
    if (fs::exists(path, ec)) return sha;  // identical content is stored only once
    std::string comp;
    if (!util::compress(full, comp)) { err = "compression failed"; return ""; }
    if (!util::write_file(path, comp)) { err = "cannot write object " + sha; return ""; }
    return sha;
}

bool object_exists(const std::string &sha) {
    if (sha.size() != 40) return false;
    std::error_code ec;
    return fs::is_regular_file(object_path(sha), ec);
}

bool read_object(const std::string &sha, std::string &type, std::string &content,
                 std::string &err) {
    if (sha.size() != 40 || !util::is_hex(sha)) { err = "invalid object name '" + sha + "'"; return false; }
    std::string comp, full;
    if (!util::read_file(object_path(sha), comp)) { err = "object " + sha + " not found"; return false; }
    if (!util::decompress(comp, full)) { err = "object " + sha + " is corrupt (bad zlib data)"; return false; }
    if (sha1_hex(full) != sha) { err = "object " + sha + " is corrupt (hash mismatch)"; return false; }
    size_t nul = full.find('\0');
    size_t sp = full.find(' ');
    if (nul == std::string::npos || sp == std::string::npos || sp > nul) {
        err = "object " + sha + " has a malformed header";
        return false;
    }
    type = full.substr(0, sp);
    content = full.substr(nul + 1);
    if (std::to_string(content.size()) != full.substr(sp + 1, nul - sp - 1)) {
        err = "object " + sha + " has a wrong size in its header";
        return false;
    }
    return true;
}

bool resolve_sha(const std::string &prefix, std::string &full, std::string &err) {
    std::string p = prefix;
    std::transform(p.begin(), p.end(), p.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (p.size() < 4 || p.size() > 40 || !util::is_hex(p)) {
        err = "not a valid object name: '" + prefix + "'";
        return false;
    }
    if (p.size() == 40) {
        if (!object_exists(p)) { err = "object " + p + " does not exist"; return false; }
        full = p;
        return true;
    }
    std::string dir = REPO_DIR + "/objects/" + p.substr(0, 2);
    std::string rest = p.substr(2);
    std::vector<std::string> matches;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::string name = it->path().filename().string();
        if (name.rfind(rest, 0) == 0 && name.size() == 38) matches.push_back(p.substr(0, 2) + name);
    }
    if (matches.empty()) { err = "no object matches '" + prefix + "'"; return false; }
    if (matches.size() > 1) { err = "'" + prefix + "' is ambiguous"; return false; }
    full = matches[0];
    return true;
}

// ---- Trees ---------------------------------------------------------------

bool parse_tree(const std::string &c, std::vector<TreeEntry> &out, std::string &err) {
    out.clear();
    size_t i = 0;
    while (i < c.size()) {
        size_t sp = c.find(' ', i);
        if (sp == std::string::npos) { err = "malformed tree object"; return false; }
        size_t nul = c.find('\0', sp);
        if (nul == std::string::npos || nul + 21 > c.size()) { err = "malformed tree object"; return false; }
        TreeEntry e;
        e.mode = c.substr(i, sp - i);
        while (e.mode.size() < 6) e.mode.insert(e.mode.begin(), '0');
        e.name = c.substr(sp + 1, nul - sp - 1);
        e.sha = util::to_hex(reinterpret_cast<const unsigned char *>(c.data()) + nul + 1, 20);
        // Defend against corrupt/hostile trees that would escape the working directory.
        if (e.name.empty() || e.name == "." || e.name == ".." || e.name == REPO_DIR ||
            e.name.find('/') != std::string::npos) {
            err = "tree contains an invalid entry name";
            return false;
        }
        out.push_back(e);
        i = nul + 21;
    }
    return true;
}

bool write_tree_entries(std::vector<TreeEntry> entries, std::string &sha, std::string &err) {
    // Git ordering: byte-wise by name, directories compare as if they ended in '/'.
    auto key = [](const TreeEntry &e) { return e.is_tree() ? e.name + "/" : e.name; };
    std::sort(entries.begin(), entries.end(),
              [&](const TreeEntry &a, const TreeEntry &b) { return key(a) < key(b); });
    std::string content;
    for (const auto &e : entries) {
        std::string mode = e.mode;
        if (mode == "040000") mode = "40000";
        content += mode + " " + e.name + '\0' + util::hex_to_raw(e.sha);
    }
    sha = hash_object("tree", content, true, err);
    return !sha.empty();
}

std::string file_mode(const std::string &path) {
    std::error_code ec;
    auto perms = fs::status(path, ec).permissions();
    if (!ec && (perms & fs::perms::owner_exec) != fs::perms::none) return "100755";
    return "100644";
}

bool write_tree_from_dir(const std::string &dir, bool is_root, std::string &sha, bool &empty,
                         std::string &err) {
    std::vector<TreeEntry> entries;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::string name = it->path().filename().string();
        if (is_root && name == REPO_DIR) continue;
        std::error_code ec2;
        if (it->is_symlink(ec2)) continue;  // symlinks are not tracked
        if (util::is_self_exe(it->path())) continue;
        std::string child = it->path().string();
        if (it->is_directory(ec2)) {
            std::string sub;
            bool sub_empty = false;
            if (!write_tree_from_dir(child, false, sub, sub_empty, err)) return false;
            if (!sub_empty) entries.push_back({"040000", name, sub});
        } else if (it->is_regular_file(ec2)) {
            std::string data;
            if (!util::read_file(child, data)) { err = "cannot read '" + child + "'"; return false; }
            std::string blob = hash_object("blob", data, true, err);
            if (blob.empty()) return false;
            entries.push_back({file_mode(child), name, blob});
        }
    }
    if (ec) { err = "cannot read directory '" + dir + "': " + ec.message(); return false; }
    empty = entries.empty();
    if (empty && !is_root) return true;  // empty sub directories are not tracked (like Git)
    return write_tree_entries(entries, sha, err);
}

bool flatten_tree(const std::string &tree_sha, const std::string &prefix,
                  std::map<std::string, FileEntry> &out, std::string &err) {
    std::string type, content;
    if (!read_object(tree_sha, type, content, err)) return false;
    if (type != "tree") { err = "object " + tree_sha + " is a " + type + ", not a tree"; return false; }
    std::vector<TreeEntry> entries;
    if (!parse_tree(content, entries, err)) return false;
    for (const auto &e : entries) {
        std::string path = prefix.empty() ? e.name : prefix + "/" + e.name;
        if (e.is_tree()) {
            if (!flatten_tree(e.sha, path, out, err)) return false;
        } else {
            out[path] = {e.mode, e.sha};
        }
    }
    return true;
}

namespace {
struct Node {
    bool is_file = false;
    FileEntry file;
    std::map<std::string, Node> kids;
};

bool write_node(const Node &n, std::string &sha, std::string &err) {
    std::vector<TreeEntry> entries;
    for (const auto &kv : n.kids) {
        if (kv.second.is_file) {
            entries.push_back({kv.second.file.mode, kv.first, kv.second.file.sha});
        } else {
            std::string sub;
            if (!write_node(kv.second, sub, err)) return false;
            entries.push_back({"040000", kv.first, sub});
        }
    }
    return write_tree_entries(entries, sha, err);
}
}  // namespace

bool write_tree_from_files(const std::map<std::string, FileEntry> &files, std::string &sha,
                           std::string &err) {
    Node root;
    for (const auto &kv : files) {
        Node *cur = &root;
        size_t start = 0;
        while (true) {
            size_t slash = kv.first.find('/', start);
            std::string part = kv.first.substr(start, slash == std::string::npos ? slash : slash - start);
            cur = &cur->kids[part];
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
        cur->is_file = true;
        cur->file = kv.second;
    }
    return write_node(root, sha, err);
}

// ---- Commits -------------------------------------------------------------

std::string build_commit(const std::string &tree, const std::string &parent,
                         const std::string &ident, long long ts, const std::string &tz,
                         const std::string &message) {
    std::string stamp = " " + std::to_string(ts) + " " + tz;
    std::string c = "tree " + tree + "\n";
    if (!parent.empty()) c += "parent " + parent + "\n";
    c += "author " + ident + stamp + "\n";
    c += "committer " + ident + stamp + "\n\n";
    c += message + "\n";
    return c;
}

bool parse_commit(const std::string &content, CommitInfo &out) {
    size_t blank = content.find("\n\n");
    std::string header = content.substr(0, blank);
    out.message = blank == std::string::npos ? "" : content.substr(blank + 2);
    while (!out.message.empty() && out.message.back() == '\n') out.message.pop_back();

    size_t pos = 0;
    bool have_tree = false;
    while (pos <= header.size()) {
        size_t nl = header.find('\n', pos);
        std::string line = header.substr(pos, nl == std::string::npos ? nl : nl - pos);
        if (line.rfind("tree ", 0) == 0) {
            out.tree = line.substr(5);
            have_tree = true;
        } else if (line.rfind("parent ", 0) == 0) {
            out.parent = line.substr(7);
        } else if (line.rfind("author ", 0) == 0 || line.rfind("committer ", 0) == 0) {
            bool is_author = line[0] == 'a';
            std::string rest = line.substr(line.find(' ') + 1);
            size_t s2 = rest.rfind(' ');
            size_t s1 = s2 == std::string::npos ? s2 : rest.rfind(' ', s2 - 1);
            if (s1 != std::string::npos && s2 != std::string::npos && s2 > s1) {
                std::string who = rest.substr(0, s1);
                if (is_author) out.author = who;
                else {
                    out.committer = who;
                    out.ts = std::atoll(rest.substr(s1 + 1, s2 - s1 - 1).c_str());
                    out.tz = rest.substr(s2 + 1);
                }
            }
        }
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return have_tree;
}

bool read_commit(const std::string &sha, CommitInfo &out, std::string &err) {
    std::string type, content;
    if (!read_object(sha, type, content, err)) return false;
    if (type != "commit") { err = "object " + sha + " is a " + type + ", not a commit"; return false; }
    if (!parse_commit(content, out)) { err = "commit " + sha + " is malformed"; return false; }
    return true;
}
