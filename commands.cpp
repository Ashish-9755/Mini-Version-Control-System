#include "commands.h"

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <set>
#include <system_error>

#include "index.h"
#include "objects.h"
#include "repo.h"
#include "utils.h"

namespace fs = std::filesystem;

// ---- small helpers -------------------------------------------------------

static int fail(const std::string &msg) {
    std::cerr << "error: " << msg << "\n";
    return 1;
}

static bool require_repo() {
    if (!repo_exists()) {
        std::cerr << "error: not a mygit repository (run './mygit init' first)\n";
        return false;
    }
    return true;
}

static std::string first_line(const std::string &s) { return s.substr(0, s.find('\n')); }

static std::string identity() {
    const char *name = std::getenv("MYGIT_AUTHOR_NAME");
    if (!name || !*name) name = std::getenv("USER");
    if (!name || !*name) name = std::getenv("LOGNAME");
    std::string n = (name && *name) ? name : "unknown";
    const char *mail = std::getenv("MYGIT_AUTHOR_EMAIL");
    std::string e = (mail && *mail) ? mail : n + "@localhost";
    return n + " <" + e + ">";
}

static void print_tree_entries(const std::vector<TreeEntry> &entries, bool name_only) {
    for (const auto &e : entries) {
        if (name_only) {
            std::cout << e.name << (e.is_tree() ? "/" : "") << "\n";
        } else {
            std::cout << e.mode << " " << (e.is_tree() ? "tree" : "blob") << " " << e.sha << " "
                      << e.name << "\n";
        }
    }
}

// ---- init ----------------------------------------------------------------

int cmd_init(const Args &args) {
    if (!args.empty()) return fail("usage: ./mygit init");
    bool existed = repo_exists();
    std::string err;
    if (!init_repo(err)) return fail(err);
    std::error_code ec;
    std::string where = (fs::current_path(ec) / REPO_DIR).string();
    std::cout << (existed ? "Reinitialized existing mygit repository in "
                          : "Initialized empty mygit repository in ")
              << where << "\n";
    return 0;
}

// ---- hash-object ---------------------------------------------------------

int cmd_hash_object(const Args &args) {
    bool write = false;
    std::string file;
    for (const auto &a : args) {
        if (a == "-w") write = true;
        else if (!a.empty() && a[0] == '-' && a.size() > 1) return fail("unknown option '" + a + "'");
        else if (file.empty()) file = a;
        else return fail("usage: ./mygit hash-object [-w] <file>");
    }
    if (file.empty()) return fail("usage: ./mygit hash-object [-w] <file>");
    if (write && !require_repo()) return 1;
    std::error_code ec;
    if (!fs::exists(file, ec)) return fail("cannot open '" + file + "': no such file");
    if (!fs::is_regular_file(file, ec)) return fail("'" + file + "' is not a regular file");
    std::string data, err;
    if (!util::read_file(file, data)) return fail("cannot read '" + file + "'");
    std::string sha = hash_object("blob", data, write, err);
    if (sha.empty()) return fail(err);
    std::cout << sha << "\n";
    return 0;
}

// ---- cat-file ------------------------------------------------------------

int cmd_cat_file(const Args &args) {
    if (args.size() != 2 || (args[0] != "-p" && args[0] != "-s" && args[0] != "-t"))
        return fail("usage: ./mygit cat-file (-p | -s | -t) <object_sha>");
    if (!require_repo()) return 1;
    std::string sha, type, content, err;
    if (!resolve_sha(args[1], sha, err)) return fail(err);
    if (!read_object(sha, type, content, err)) return fail(err);

    if (args[0] == "-t") {
        std::cout << type << "\n";
    } else if (args[0] == "-s") {
        std::cout << content.size() << "\n";
    } else if (type == "tree") {
        std::vector<TreeEntry> entries;
        if (!parse_tree(content, entries, err)) return fail(err);
        print_tree_entries(entries, false);
    } else {
        std::fwrite(content.data(), 1, content.size(), stdout);  // blob / commit: raw content
    }
    return 0;
}

// ---- write-tree ----------------------------------------------------------

int cmd_write_tree(const Args &args) {
    if (!args.empty()) return fail("usage: ./mygit write-tree");
    if (!require_repo()) return 1;
    std::string sha, err;
    bool empty = false;
    if (!write_tree_from_dir(".", true, sha, empty, err)) return fail(err);
    std::cout << sha << "\n";
    return 0;
}

// ---- ls-tree -------------------------------------------------------------

int cmd_ls_tree(const Args &args) {
    bool name_only = false;
    std::string arg;
    for (const auto &a : args) {
        if (a == "--name-only") name_only = true;
        else if (!a.empty() && a[0] == '-') return fail("unknown option '" + a + "'");
        else if (arg.empty()) arg = a;
        else return fail("usage: ./mygit ls-tree [--name-only] <tree_sha>");
    }
    if (arg.empty()) return fail("usage: ./mygit ls-tree [--name-only] <tree_sha>");
    if (!require_repo()) return 1;

    std::string sha, type, content, err;
    if (!resolve_sha(arg, sha, err)) return fail(err);
    if (!read_object(sha, type, content, err)) return fail(err);
    if (type == "commit") {  // convenience: accept a commit and list its tree
        CommitInfo ci;
        if (!parse_commit(content, ci)) return fail("commit " + sha + " is malformed");
        if (!read_object(ci.tree, type, content, err)) return fail(err);
    }
    if (type != "tree") return fail("object " + sha + " is a " + type + ", not a tree");
    std::vector<TreeEntry> entries;
    if (!parse_tree(content, entries, err)) return fail(err);
    print_tree_entries(entries, name_only);
    return 0;
}

// ---- add -----------------------------------------------------------------

int cmd_add(const Args &args) {
    if (args.empty()) return fail("usage: ./mygit add <file|dir|.> ...");
    if (!require_repo()) return 1;
    Index idx;
    std::string err;
    if (!load_index(idx, err)) return fail(err);

    // Work on a copy so that a failing path leaves the index untouched (all or nothing).
    Index work = idx;
    bool ok = true;
    for (const auto &a : args) {
        std::string rel, perr;
        if (!util::normalize_path(a, rel, perr) || !stage_path(rel, work, perr)) {
            std::cerr << "error: " << perr << "\n";
            ok = false;
        }
    }
    if (!ok) {
        std::cerr << "nothing was added\n";
        return 1;
    }
    if (!save_index(work, err)) return fail(err);
    return 0;
}

// ---- commit --------------------------------------------------------------

int cmd_commit(const Args &args) {
    std::string message = "No commit message";
    for (size_t i = 0; i < args.size(); i++) {
        if (args[i] == "-m") {
            if (i + 1 >= args.size()) return fail("option '-m' requires a message");
            if (!args[i + 1].empty()) message = args[i + 1];
            i++;
        } else {
            return fail("usage: ./mygit commit [-m <message>]");
        }
    }
    if (!require_repo()) return 1;

    Index idx;
    std::string err;
    if (!load_index(idx, err)) return fail(err);

    std::string parent = head_commit();
    std::string parent_tree;
    if (!parent.empty()) {
        CommitInfo pc;
        if (!read_commit(parent, pc, err)) return fail("HEAD is broken: " + err);
        parent_tree = pc.tree;
    }
    if (idx.empty() && parent.empty()) {
        std::cout << "nothing to commit (use './mygit add' to stage files)\n";
        return 1;
    }

    std::string tree;
    if (!write_tree_from_files(idx, tree, err)) return fail(err);
    if (tree == parent_tree) {
        std::cout << "nothing to commit, staged files match the last commit\n";
        return 1;
    }

    std::string content = build_commit(tree, parent, identity(), (long long)std::time(nullptr),
                                       util::current_tz(), message);
    std::string sha = hash_object("commit", content, true, err);
    if (sha.empty()) return fail(err);
    if (!update_head(sha, err)) return fail(err);
    std::cout << sha << "\n";
    return 0;
}

// ---- log -----------------------------------------------------------------

int cmd_log(const Args &args) {
    if (!args.empty()) return fail("usage: ./mygit log");
    if (!require_repo()) return 1;
    std::string sha = head_commit();
    if (sha.empty()) {
        std::cout << "no commits yet\n";
        return 0;
    }
    std::set<std::string> seen;  // protects against cycles in a corrupt history
    bool first = true;
    while (!sha.empty() && !seen.count(sha)) {
        seen.insert(sha);
        CommitInfo ci;
        std::string err;
        if (!read_commit(sha, ci, err)) return fail(err);
        if (!first) std::cout << "\n";
        first = false;
        std::cout << "commit " << sha << "\n";
        if (!ci.parent.empty()) std::cout << "Parent: " << ci.parent << "\n";
        std::cout << "Committer: " << ci.committer << "\n";
        std::cout << "Date: " << util::format_date(ci.ts, ci.tz) << "\n\n";
        std::cout << "    " << ci.message << "\n";
        sha = ci.parent;
    }
    return 0;
}

// ---- checkout ------------------------------------------------------------

// Removes now-empty parent directories of a deleted file (never the repo root).
static void prune_empty_dirs(const fs::path &file) {
    std::error_code ec;
    fs::path dir = file.parent_path();
    while (!dir.empty() && dir != "." && fs::is_directory(dir, ec) && fs::is_empty(dir, ec)) {
        fs::remove(dir, ec);
        if (ec) break;
        dir = dir.parent_path();
    }
}

int cmd_checkout(const Args &args) {
    if (args.size() != 1) return fail("usage: ./mygit checkout <commit_sha>");
    if (!require_repo()) return 1;

    // Accept a branch name (e.g. "main") to get back to the latest commit after a checkout.
    std::string branch, sha, err;
    std::string bc = branch_commit(args[0]);
    if (!bc.empty()) {
        branch = args[0];
        sha = bc;
    } else if (!resolve_sha(args[0], sha, err)) {
        return fail("invalid or nonexistent commit '" + args[0] + "' (" + err + ")");
    }

    CommitInfo ci;
    if (!read_commit(sha, ci, err)) return fail(err);

    // Read everything we need BEFORE touching the working directory.
    std::map<std::string, FileEntry> target;
    if (!flatten_tree(ci.tree, "", target, err)) return fail(err);
    for (const auto &kv : target)
        if (!object_exists(kv.second.sha))
            return fail("missing blob " + kv.second.sha + " for '" + kv.first + "'");

    // Files currently tracked (index + HEAD snapshot) that must go if the target lacks them.
    Index idx;
    if (!load_index(idx, err)) return fail(err);
    std::set<std::string> old_tracked;
    for (const auto &kv : idx) old_tracked.insert(kv.first);
    std::string head = head_commit();
    if (!head.empty()) {
        CommitInfo hc;
        std::map<std::string, FileEntry> cur;
        if (read_commit(head, hc, err) && flatten_tree(hc.tree, "", cur, err))
            for (const auto &kv : cur) old_tracked.insert(kv.first);
    }

    std::error_code ec;
    for (const auto &path : old_tracked) {
        if (target.count(path)) continue;
        fs::remove(path, ec);
        prune_empty_dirs(path);
    }

    for (const auto &kv : target) {
        std::string type, content;
        if (!read_object(kv.second.sha, type, content, err) || type != "blob")
            return fail("cannot restore '" + kv.first + "': " + (err.empty() ? "not a blob" : err));
        // A tracked file may replace a directory of the same name (or vice versa).
        if (fs::is_directory(fs::symlink_status(kv.first, ec)) && !fs::is_empty(kv.first, ec)) {
            std::error_code ec3;
            fs::remove(kv.first, ec3);
        }
        if (!util::write_file(kv.first, content))
            return fail("cannot write '" + kv.first + "' (a conflicting untracked path may exist)");
        if (kv.second.mode == "100755")
            fs::permissions(kv.first,
                            fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                            fs::perm_options::add, ec);
    }

    Index new_idx(target.begin(), target.end());
    if (!save_index(new_idx, err)) return fail(err);
    bool ok = branch.empty() ? detach_head(sha, err) : attach_head(branch, err);
    if (!ok) return fail(err);

    if (branch.empty())
        std::cout << "HEAD is now at " << sha.substr(0, 7) << " " << first_line(ci.message) << "\n";
    else
        std::cout << "Switched to branch '" << branch << "' at " << sha.substr(0, 7) << " "
                  << first_line(ci.message) << "\n";
    return 0;
}
