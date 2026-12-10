#pragma once

#include <cstddef>
#include <string>

namespace console_capture {

// Redirects file descriptor 1 through a pipe once per process. A native thread
// copies every byte to the original stdout straight away and keeps a bounded
// copy for drain(), so the real console never waits on Lua. Uses only POSIX
// calls, so it does not depend on the RosaServer build or its symbols.
// Returns an empty string on success, otherwise why capture is unavailable.
std::string start();

bool active();

// Moves captured output into text. dropped is the number of bytes discarded
// because nobody drained them before the buffer filled.
void drain(std::string &text, std::size_t &dropped);

// Restores the original stdout and forwards whatever is still in the pipe.
void stop();

} // namespace console_capture
