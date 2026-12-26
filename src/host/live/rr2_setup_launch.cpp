#include "host/live/rr2_setup_launch.h"

#include <cstdlib>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "host/live/launch_dialogs.h"
#include "host/live/relaunch.h"
#include "host/path_text.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace kamata::host::live {

namespace fs = std::filesystem;

namespace {

fs::path setupProgram(const fs::path& root) { return root / "rr2_setup" / "rr2_setup.exe"; }

// The number in a file's "version = N" line, or its first number; 0 without one.
int versionIn(const fs::path& path) {
  std::ifstream file(path);
  for (std::string line; std::getline(file, line);) {
    if (line.empty() || line[0] == ';') continue;
    if (const std::size_t at = line.find_first_of("0123456789"); at != std::string::npos) return std::atoi(line.c_str() + at);
  }
  return 0;
}

// Runs `program` until it ends; false when it could not start.
bool runAndWait(const fs::path& program, const std::vector<std::string>& args) {
#ifdef _WIN32
  std::wstring line = pathFromUtf8(relaunchCommandLine(utf8Of(program), args)).wstring();
  STARTUPINFOW startup{};
  startup.cb = sizeof startup;
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, program.parent_path().c_str(), &startup, &process)) return false;
  CloseHandle(process.hThread);
  WaitForSingleObject(process.hProcess, INFINITE);
  CloseHandle(process.hProcess);
  return true;
#else
  (void)program, (void)args;
  return false;
#endif
}

}  // namespace

bool wantsRr2Setup(const fs::path& root) {
  std::error_code ec;
  if (!fs::is_regular_file(setupProgram(root), ec)) return false;
  const fs::path ready = root / "mods" / "rr2_ready.txt";
  return !fs::exists(ready, ec) || versionIn(ready) < versionIn(root / "rr2_setup" / "version.txt");
}

std::string offerRr2Setup(const fs::path& root, const fs::path& disc) {
  if (!wantsRr2Setup(root)) return {};
  std::error_code ec;
  if (!fs::is_regular_file(disc / "R5.ALL", ec)) {   // a CHD that kamata.ini names is read as it is, and the setup reads files
    showLaunchMessage("Kamata: Ridge Racer 2", "The Ridge Racer 2 setup needs the unpacked Ridge Racer V disc. Take the disc = line out of kamata.ini and start Kamata again.", false);
    return "the Ridge Racer 2 setup was not run: the disc is not an unpacked one";
  }
  if (!runAndWait(setupProgram(root), {utf8Of(fs::absolute(root, ec)), utf8Of(fs::absolute(disc, ec))})) return "the Ridge Racer 2 setup could not be started";   // (it starts in its own folder)
  return wantsRr2Setup(root) ? "the Ridge Racer 2 setup was closed before its end: this run goes without what it had left to make" : "Ridge Racer 2 is set up";
}

}  // namespace kamata::host::live
