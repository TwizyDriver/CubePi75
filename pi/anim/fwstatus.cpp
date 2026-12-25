#include "fwstatus.h"

#include <sys/stat.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>

namespace cube {
namespace fw {

namespace {
struct Name { Phase p; const char *n; };
const Name kNames[] = {{Phase::Upload, "upload"}, {Phase::Check, "check"}, {Phase::Build, "build"}, {Phase::Swap, "swap"},
                       {Phase::Restart, "restart"}, {Phase::Done, "done"}, {Phase::Error, "error"}};
}  // namespace

const char *phase_name(Phase p) {
  for (const Name &n : kNames) if (n.p == p) return n.n;
  return "none";
}

bool parse_status(const std::string &line, Status &s) {
  const size_t sp = line.find(' ');
  const std::string word = line.substr(0, sp);
  Phase ph = Phase::None;
  for (const Name &n : kNames) if (word == n.n) ph = n.p;
  if (ph == Phase::None) return false;
  int pct = 0;
  std::string text;
  if (sp != std::string::npos) {
    const char *q = line.c_str() + sp + 1;
    char *end = nullptr;
    long v = strtol(q, &end, 10);
    if (end == q) return false;
    pct = (int)(v < 0 ? 0 : (v > 100 ? 100 : v));
    while (*end == ' ') end++;
    text = end;
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
  }
  s.phase = ph;
  s.pct = pct;
  s.text = text;
  return true;
}

std::string format_status(const Status &s) {
  std::string t = s.text;
  for (char &c : t) if (c == '\n' || c == '\r') c = ' ';
  return std::string(phase_name(s.phase)) + " " + std::to_string(s.pct) + (t.empty() ? "" : " " + t);
}

bool read_status_file(const std::string &path, Status &s, double &age_s) {
  struct stat st;
  if (stat(path.c_str(), &st) != 0) return false;
  FILE *f = fopen(path.c_str(), "r");
  if (!f) return false;
  char buf[256];
  const bool ok = fgets(buf, sizeof buf, f) != nullptr;
  fclose(f);
  if (!ok) return false;
  age_s = difftime(time(nullptr), st.st_mtime);
  if (age_s < 0) age_s = 0;
  return parse_status(buf, s);
}

bool write_status_file(const std::string &path, const Status &s) {
  const std::string tmp = path + ".tmp";
  FILE *f = fopen(tmp.c_str(), "w");
  if (!f) return false;
  const std::string l = format_status(s) + "\n";
  const bool ok = fwrite(l.data(), 1, l.size(), f) == l.size();
  fclose(f);
  if (!ok) return false;
  return rename(tmp.c_str(), path.c_str()) == 0;
}

}  // namespace fw
}  // namespace cube
