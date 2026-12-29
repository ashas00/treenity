// A directory of its own for every test, so tests running in parallel never share a file or a FIFO.
module;

#include <errno.h>
// mkdtemp() is in stdlib.h on Linux and in unistd.h on macOS.
#include <stdlib.h>
#include <unistd.h>

export module temporary_directory;

import std;

// Created with the object and removed with everything in it when the object is destroyed. In a
// fixture, declare it before the members that own files in it: they are then destroyed first.
export class TemporaryDirectory {
public:
    TemporaryDirectory() {
        std::string pattern = (std::filesystem::temp_directory_path() / "treenity_test.XXXXXX").string();
        if (::mkdtemp(pattern.data()) == nullptr) {
            throw std::system_error{errno, std::system_category(), "mkdtemp"};
        }
        path_ = pattern;
    }

    ~TemporaryDirectory() {
        // A destructor must not throw, and a directory left in /tmp does not fail a test.
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }

    // A copy would remove the directory a second time, while the other one still uses it.
    TemporaryDirectory(const TemporaryDirectory&) = delete;
    TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;

    [[nodiscard]] std::string path_of(std::string_view name) const { return (path_ / name).string(); }

private:
    std::filesystem::path path_;
};
