#include <iostream>
#include <string>
#include <vector>

#include "commands.h"
#include "utils.h"

static void usage() {
    std::cerr << "usage: ./mygit <command> [<args>]\n\n"
                 "commands:\n"
                 "  init                                   create an empty repository\n"
                 "  hash-object [-w] <file>                print (and optionally store) a blob's SHA-1\n"
                 "  cat-file (-p|-s|-t) <sha>              show content, size or type of an object\n"
                 "  write-tree                             write the current directory as a tree object\n"
                 "  ls-tree [--name-only] <tree_sha>       list the contents of a tree object\n"
                 "  add <file|dir|.> ...                   stage files\n"
                 "  commit [-m <message>]                  record the staged snapshot\n"
                 "  log                                    show commit history\n"
                 "  checkout <commit_sha>                  restore the project at a commit\n";
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        usage();
        return 1;
    }
    util::set_self_path(argv[0]);
    std::string cmd = argv[1];
    Args args(argv + 2, argv + argc);

    try {
        if (cmd == "init") return cmd_init(args);
        if (cmd == "hash-object") return cmd_hash_object(args);
        if (cmd == "cat-file") return cmd_cat_file(args);
        if (cmd == "write-tree") return cmd_write_tree(args);
        if (cmd == "ls-tree") return cmd_ls_tree(args);
        if (cmd == "add") return cmd_add(args);
        if (cmd == "commit") return cmd_commit(args);
        if (cmd == "log") return cmd_log(args);
        if (cmd == "checkout") return cmd_checkout(args);
    } catch (const std::exception &e) {  // filesystem errors etc. must never crash the program
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }
    std::cerr << "error: unknown command '" << cmd << "'\n\n";
    usage();
    return 1;
}
