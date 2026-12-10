#include "repo.h"

#include <filesystem>
#include <system_error>

#include "utils.h"

namespace fs = std::filesystem;

const std::string REPO_DIR = ".mygit";
const std::string DEFAULT_BRANCH = "main";

static std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return s;
}

bool repo_exists() {
    std::error_code ec;
    return fs::is_directory(REPO_DIR + "/objects", ec);
}

bool init_repo(std::string &err) {
    std::error_code ec;
    fs::create_directories(REPO_DIR + "/objects", ec);
    if (ec) { err = "cannot create " + REPO_DIR + ": " + ec.message(); return false; }
    fs::create_directories(REPO_DIR + "/refs/heads", ec);
    if (ec) { err = "cannot create refs: " + ec.message(); return false; }
    if (!fs::exists(REPO_DIR + "/HEAD") &&
        !util::write_file(REPO_DIR + "/HEAD", "ref: refs/heads/" + DEFAULT_BRANCH + "\n")) {
        err = "cannot write HEAD";
        return false;
    }
    if (!fs::exists(REPO_DIR + "/index") && !util::write_file(REPO_DIR + "/index", "")) {
        err = "cannot write index";
        return false;
    }
    return true;
}

// Returns "refs/heads/..." if HEAD is symbolic, otherwise "".
static std::string head_ref() {
    std::string h;
    if (!util::read_file(REPO_DIR + "/HEAD", h)) return "";
    h = trim(h);
    if (h.rfind("ref: ", 0) == 0) return h.substr(5);
    return "";
}

std::string head_commit() {
    std::string h;
    if (!util::read_file(REPO_DIR + "/HEAD", h)) return "";
    h = trim(h);
    if (h.rfind("ref: ", 0) == 0) {
        std::string r;
        if (!util::read_file(REPO_DIR + "/" + h.substr(5), r)) return "";
        return trim(r);
    }
    return h;
}

bool update_head(const std::string &sha, std::string &err) {
    std::string ref = head_ref();
    std::string path = ref.empty() ? REPO_DIR + "/HEAD" : REPO_DIR + "/" + ref;
    if (!util::write_file(path, sha + "\n")) { err = "cannot update HEAD"; return false; }
    return true;
}

bool detach_head(const std::string &sha, std::string &err) {
    if (!util::write_file(REPO_DIR + "/HEAD", sha + "\n")) { err = "cannot update HEAD"; return false; }
    return true;
}

bool attach_head(const std::string &branch, std::string &err) {
    if (!util::write_file(REPO_DIR + "/HEAD", "ref: refs/heads/" + branch + "\n")) {
        err = "cannot update HEAD";
        return false;
    }
    return true;
}

std::string branch_commit(const std::string &branch) {
    if (branch.empty() || branch.find("..") != std::string::npos || branch[0] == '/') return "";
    std::string r;
    std::error_code ec;
    std::string path = REPO_DIR + "/refs/heads/" + branch;
    if (!fs::is_regular_file(path, ec)) return "";
    if (!util::read_file(path, r)) return "";
    return trim(r);
}
