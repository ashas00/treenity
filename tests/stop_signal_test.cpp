#include <gtest/gtest.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

import std;
import stop_signal;

namespace {

// Runs install, signal and check in a child process, so the flag starts false for every signal.
// Returns the child's exit code: 0 if the signal set the flag and the child survived it.
int exit_code_after(int signal) {
    const pid_t child = ::fork();
    if (child == 0) {
        if (!install_stop_handlers()) {
            ::_exit(2);
        }
        if (stop_requested()) {
            ::_exit(3);
        }
        // raise() returns only after the handler has run.
        ::raise(signal);
        ::_exit(stop_requested() ? 0 : 1);
    }
    int status = 0;
    if (child == -1 || ::waitpid(child, &status, 0) != child || !WIFEXITED(status)) {
        return -1;
    }
    return WEXITSTATUS(status);
}

}  // namespace

TEST(StopSignalTest, SigintSetsTheFlag) {
    EXPECT_EQ(exit_code_after(SIGINT), 0);
}

TEST(StopSignalTest, SigtermSetsTheFlag) {
    EXPECT_EQ(exit_code_after(SIGTERM), 0);
}
