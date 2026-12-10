// Runs console capture against a file standing in for the terminal.
#include "console_capture.hpp"

#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <unistd.h>

namespace {

void check(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "console_capture_test: %s\n", message);
    std::exit(1);
  }
}

std::string drain_until(std::size_t size) {
  std::string all;
  for (int attempt = 0; attempt < 200 && all.size() < size; ++attempt) {
    std::string text;
    std::size_t dropped = 0;
    console_capture::drain(text, dropped);
    check(dropped == 0, "nothing is dropped while draining");
    all += text;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return all;
}

} // namespace

int main() {
  char path[] = "/tmp/console_capture_testXXXXXX";
  const int terminal = mkstemp(path);
  check(terminal >= 0, "temporary terminal file");
  const int saved = dup(STDOUT_FILENO);
  dup2(terminal, STDOUT_FILENO);

  const std::string start_error = console_capture::start();
  if (!start_error.empty()) {
    dup2(saved, STDOUT_FILENO);
    std::fprintf(stderr, "console_capture_test: capture starts: %s\n", start_error.c_str());
    return 1;
  }
  check(console_capture::start().empty(), "starting twice is harmless");
  check(console_capture::active(), "capture is active");

  std::cout << "\33[2K\rfrom cout\n" << std::flush;
  std::printf("from printf %d\n", 7);
  std::fflush(stdout);
  const std::string expected = "\33[2K\rfrom cout\nfrom printf 7\n";
  check(drain_until(expected.size()) == expected, "both stdout paths are captured in order");

  std::cout << "left in the pipe\n" << std::flush;
  console_capture::stop();
  check(!console_capture::active(), "capture stops");
  std::cout << "after stop\n" << std::flush;

  dup2(saved, STDOUT_FILENO);
  std::ifstream file(path);
  std::stringstream contents;
  contents << file.rdbuf();
  unlink(path);
  check(contents.str() == expected + "left in the pipe\nafter stop\n",
        "the real stdout received everything, including what was pending at stop");
  std::puts("console_capture_test: ok");
  return 0;
}
