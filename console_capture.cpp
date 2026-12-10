#include "console_capture.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <dlfcn.h>
#include <link.h>
#include <fcntl.h>
#include <functional>
#include <iostream>
#include <mutex>
#include <poll.h>
#include <thread>
#include <unistd.h>

namespace console_capture {
namespace {

constexpr std::size_t max_buffered_bytes = 1024 * 1024;

struct State {
  std::mutex mutex;
  std::string buffer;
  std::size_t dropped = 0;
  int original_stdout = -1;
  int read_end = -1;
  int write_end = -1;
  bool active = false;
  bool stopping = false;
  std::thread reader;
};

// leaked on purpose: the reader may still run while static destructors do
State &state() {
  static State *instance = new State;
  return *instance;
}

void write_all(int fd, const char *data, std::size_t size) {
  while (size > 0) {
    const ssize_t written = write(fd, data, size);
    if (written < 0) {
      if (errno == EINTR) {
        continue;
      }
      // the terminal is gone; the captured copy still matters
      return;
    }
    data += written;
    size -= static_cast<std::size_t>(written);
  }
}

void keep(State &capture, const char *data, std::size_t size) {
  std::lock_guard<std::mutex> lock(capture.mutex);
  capture.buffer.append(data, size);
  if (capture.buffer.size() > max_buffered_bytes) {
    const std::size_t excess = capture.buffer.size() - max_buffered_bytes;
    capture.buffer.erase(0, excess);
    capture.dropped += excess;
  }
}

void read_loop(State &capture) {
  char chunk[16384];
  bool stopping = false;
  while (true) {
    if (!stopping) {
      pollfd descriptor{capture.read_end, POLLIN, 0};
      // the timeout only bounds how late stop() is noticed
      poll(&descriptor, 1, 100);
      std::lock_guard<std::mutex> lock(capture.mutex);
      stopping = capture.stopping;
    }
    const ssize_t count = read(capture.read_end, chunk, sizeof(chunk));
    if (count > 0) {
      write_all(capture.original_stdout, chunk, static_cast<std::size_t>(count));
      keep(capture, chunk, static_cast<std::size_t>(count));
      continue;
    }
    if (count < 0 && errno == EINTR) {
      continue;
    }
    // EOF, or nothing left once stop() made the pipe non-blocking
    if (count == 0 || stopping) {
      return;
    }
  }
}

// the main program comes first in dl_iterate_phdr
int find_main_program(dl_phdr_info *info, std::size_t, void *data) {
  *static_cast<std::uintptr_t *>(data) = info->dlpi_addr;
  return 1;
}

// a Lua reset closes the state and dlcloses this library; the reader thread
// and the atexit handler live in it, so it has to stay mapped
std::string pin_library() {
  Dl_info info{};
  link_map *object = nullptr;
  if (dladdr1(reinterpret_cast<void *>(&write_all), &info, reinterpret_cast<void **>(&object),
              RTLD_DL_LINKMAP) == 0 ||
      info.dli_fname == nullptr || object == nullptr) {
    return "dladdr failed to name this library";
  }
  // linked into the executable (tests): never unloaded, and glibc refuses to dlopen a PIE
  std::uintptr_t main_bias = 0;
  dl_iterate_phdr(find_main_program, &main_bias);
  if (object->l_addr == main_bias) {
    return {};
  }
  if (dlopen(info.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE) == nullptr) {
    const char *error = dlerror();
    return std::string("dlopen failed to pin this library: ") + (error ? error : "unknown error");
  }
  return {};
}

} // namespace

std::string start() {
  State &capture = state();
  std::lock_guard<std::mutex> lock(capture.mutex);
  if (capture.active) {
    return {};
  }
  if (std::string error = pin_library(); !error.empty()) {
    return error;
  }
  std::cout.flush();
  std::fflush(stdout);

  int pipe_fds[2];
  if (pipe(pipe_fds) != 0) {
    return std::string("pipe failed: ") + std::strerror(errno);
  }
  const int original = dup(STDOUT_FILENO);
  if (original < 0) {
    const std::string error = std::string("dup failed: ") + std::strerror(errno);
    close(pipe_fds[0]);
    close(pipe_fds[1]);
    return error;
  }
  // child processes such as RosaServerSatellite must not keep the pipe open
  fcntl(pipe_fds[0], F_SETFD, FD_CLOEXEC);
  fcntl(original, F_SETFD, FD_CLOEXEC);
  if (dup2(pipe_fds[1], STDOUT_FILENO) < 0) {
    const std::string error = std::string("dup2 failed: ") + std::strerror(errno);
    close(pipe_fds[0]);
    close(pipe_fds[1]);
    close(original);
    return error;
  }
  close(pipe_fds[1]);

  capture.original_stdout = original;
  capture.read_end = pipe_fds[0];
  capture.active = true;
  capture.reader = std::thread(read_loop, std::ref(capture));
  std::atexit(stop);
  return {};
}

bool active() {
  State &capture = state();
  std::lock_guard<std::mutex> lock(capture.mutex);
  return capture.active;
}

void drain(std::string &text, std::size_t &dropped) {
  State &capture = state();
  std::lock_guard<std::mutex> lock(capture.mutex);
  text.swap(capture.buffer);
  capture.buffer.clear();
  dropped = capture.dropped;
  capture.dropped = 0;
}

void stop() {
  State &capture = state();
  {
    std::lock_guard<std::mutex> lock(capture.mutex);
    if (!capture.active || capture.stopping) {
      return;
    }
    std::cout.flush();
    std::fflush(stdout);
    // stdout writes go straight to the terminal again; the pipe keeps only
    // what was already written, which the reader forwards before exiting
    dup2(capture.original_stdout, STDOUT_FILENO);
    fcntl(capture.read_end, F_SETFL, fcntl(capture.read_end, F_GETFL) | O_NONBLOCK);
    capture.stopping = true;
  }
  if (capture.reader.joinable()) {
    capture.reader.join();
  }
  std::lock_guard<std::mutex> lock(capture.mutex);
  close(capture.read_end);
  close(capture.original_stdout);
  capture.read_end = capture.original_stdout = -1;
  capture.active = false;
}

} // namespace console_capture
