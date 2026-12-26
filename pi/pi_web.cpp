#include "pi_web.h"
#include <dirent.h>

#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <thread>

#include "web_page.h"
#include "pad_page.h"
#include "wifi_page.h"
#include "web_logo.h"
#include "bild.h"
#include "bildweb.h"
#include "alarmweb.h"
#include "liveweb.h"
#include "netweather.h"
#include "fw_page.h"
#include "fwstatus.h"
#include "version.h"

namespace piweb {

bool parse_request_line(const std::string &head, Request &r) {
  const size_t eol = head.find("\r\n");
  const std::string line = head.substr(0, eol == std::string::npos ? head.find('\n') : eol);
  const size_t s1 = line.find(' ');
  if (s1 == std::string::npos || s1 == 0) return false;
  const size_t s2 = line.find(' ', s1 + 1);
  if (s2 == std::string::npos) return false;
  r.method = line.substr(0, s1);
  std::string target = line.substr(s1 + 1, s2 - s1 - 1);
  if (target.empty() || target[0] != '/') return false;
  if (line.compare(s2 + 1, 5, "HTTP/") != 0) return false;
  const size_t q = target.find('?');
  if (q == std::string::npos) {
    r.path = target;
    r.query.clear();
  } else {
    r.path = target.substr(0, q);
    r.query = target.substr(q + 1);
  }
  return true;
}

std::string local_ip() {
  struct ifaddrs *ifa = nullptr;
  if (getifaddrs(&ifa) != 0) return "";
  std::string best;
  for (struct ifaddrs *p = ifa; p; p = p->ifa_next) {
    if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET) continue;
    if (!strcmp(p->ifa_name, "lo")) continue;
    char buf[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &((struct sockaddr_in *)p->ifa_addr)->sin_addr, buf, sizeof buf);
    if (best.empty() || !strncmp(p->ifa_name, "wlan", 4)) best = buf;  // WLAN bevorzugen
  }
  freeifaddrs(ifa);
  return best;
}

namespace {
std::string read_line_file(const std::string &path) {  // erste Zeile einer Datei, ohne Zeilenende; "" wenn es sie nicht gibt
  FILE *f = fopen(path.c_str(), "r");
  if (!f) return "";
  char buf[512] = "";
  const bool ok = fgets(buf, sizeof buf, f) != nullptr;
  fclose(f);
  if (!ok) return "";
  std::string t(buf);
  while (!t.empty() && (t.back() == '\n' || t.back() == '\r')) t.pop_back();
  return t;
}
std::vector<std::string> read_lines_file(const std::string &path, size_t max_lines) {
  std::vector<std::string> v;
  FILE *f = fopen(path.c_str(), "r");
  if (!f) return v;
  char buf[512];
  while (v.size() < max_lines && fgets(buf, sizeof buf, f)) {
    std::string t(buf);
    while (!t.empty() && (t.back() == '\n' || t.back() == '\r')) t.pop_back();
    if (!t.empty()) v.push_back(t);
  }
  fclose(f);
  return v;
}
std::vector<std::string> split_tabs(const std::string &s) {
  std::vector<std::string> v;
  size_t p = 0;
  while (true) {
    const size_t q = s.find('\t', p);
    v.push_back(s.substr(p, q == std::string::npos ? std::string::npos : q - p));
    if (q == std::string::npos) break;
    p = q + 1;
  }
  return v;
}
}  // namespace

std::string url_decode(const std::string &s) {
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '+') o += ' ';
    else if (s[i] == '%' && i + 2 < s.size() + 0 && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
      o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
      i += 2;
    } else o += s[i];
  }
  return o;
}

bool form_get(const std::string &body, const char *key, std::string &out) {
  const std::string k = std::string(key) + "=";
  size_t p = 0;
  while (p <= body.size()) {
    size_t q = body.find('&', p);
    if (q == std::string::npos) q = body.size();
    if (body.compare(p, k.size(), k) == 0) { out = url_decode(body.substr(p + k.size(), q - p - k.size())); return true; }
    p = q + 1;
  }
  return false;
}

std::string Server::wlan_json() const {
  std::string j = "{";
  const std::string st = net_dir_.empty() ? "" : read_line_file(net_dir_ + "/net_status");
  j += std::string("\"available\":") + (st.empty() ? "false" : "true");
  std::string word = st, info;
  const size_t sp = st.find(' ');
  if (sp != std::string::npos) { word = st.substr(0, sp); info = st.substr(sp + 1); }
  j += ",\"status\":\"" + cube::json_escape(word.c_str()) + "\",\"info\":\"" + cube::json_escape(info.c_str()) + "\"";
  j += ",\"result\":\"" + cube::json_escape(net_dir_.empty() ? "" : read_line_file(net_dir_ + "/net_result").c_str()) + "\"";
  j += ",\"busy\":" + std::string(!net_dir_.empty() && access((net_dir_ + "/net_request").c_str(), F_OK) == 0 ? "true" : "false");
  j += ",\"nets\":[";
  bool first = true;
  if (!net_dir_.empty())
    for (const auto &l : read_lines_file(net_dir_ + "/wifi_list", 60)) {
      const auto f = split_tabs(l);
      if (f.size() < 2 || f[0].empty()) continue;
      j += std::string(first ? "" : ",") + "{\"ssid\":\"" + cube::json_escape(f[0].c_str()) + "\",\"sig\":" + std::to_string(atoi(f[1].c_str())) +
           ",\"sec\":\"" + cube::json_escape(f.size() > 2 ? f[2].c_str() : "") + "\"}";
      first = false;
    }
  j += "],\"saved\":[";
  first = true;
  if (!net_dir_.empty())
    for (const auto &l : read_lines_file(net_dir_ + "/wifi_saved", 40)) {
      j += std::string(first ? "" : ",") + "\"" + cube::json_escape(l.c_str()) + "\"";
      first = false;
    }
  j += "]}";
  return j;
}

// Auftrag der WLAN-Seite (Formular: act=connect&ssid=..&password=..&hidden=1 | act=forget&name=.. | act=scan) als Datei fuer cube-net.sh ablegen
std::string Server::wlan_post(const std::string &body) {
  auto fail = [](const char *m) { return std::string("{\"ok\":false,\"error\":\"") + m + "\"}"; };
  if (net_dir_.empty()) return fail("cube-net ist nicht eingerichtet");
  std::string act, ssid, pass, name, hidden;
  form_get(body, "act", act);
  form_get(body, "ssid", ssid);
  form_get(body, "password", pass);
  form_get(body, "name", name);
  form_get(body, "hidden", hidden);
  for (const std::string *s : {&ssid, &pass, &name})
    if (s->find_first_of("\r\n") != std::string::npos || s->find('\0') != std::string::npos) return fail("ungueltige Zeichen");
  std::string text;
  if (act == "connect") {
    if (ssid.empty() || ssid.size() > 32) return fail("Netzname muss 1 bis 32 Zeichen haben");
    if (!pass.empty() && (pass.size() < 8 || pass.size() > 63)) return fail("Passwort muss 8 bis 63 Zeichen haben");
    text = "connect\n" + ssid + "\n" + pass + "\n" + (hidden == "1" ? "hidden" : "") + "\n";
  } else if (act == "forget") {
    if (name.empty() || name.size() > 100) return fail("Name fehlt");
    text = "forget\n" + name + "\n";
  } else if (act == "scan") {
    text = "scan\n";
  } else {
    return fail("unbekannter Auftrag");
  }
  const std::string path = net_dir_ + "/net_request", tmp = path + ".tmp";
  if (access(path.c_str(), F_OK) == 0) return fail("Es laeuft noch ein Auftrag, bitte kurz warten");
  const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);  // enthaelt ein Passwort: nur root
  if (fd < 0) return fail("keine Schreibrechte fuer die Auftragsdatei (laeuft pi_cube als root?)");
  const ssize_t w = write(fd, text.data(), text.size());
  close(fd);
  if (w != (ssize_t)text.size() || rename(tmp.c_str(), path.c_str()) != 0) return fail("Auftrag konnte nicht abgelegt werden");
  return "{\"ok\":true}";
}

// ------------------------------------------------------------------- Controller koppeln (cube-pad.sh)

namespace {
bool valid_mac(const std::string &m) {
  if (m.size() != 17) return false;
  for (size_t i = 0; i < 17; i++) {
    if (i % 3 == 2) { if (m[i] != ':') return false; }
    else if (!isxdigit((unsigned char)m[i])) return false;
  }
  return true;
}
}  // namespace

// Bluetooth-Schalter: 1 an, 0 aus (per rfkill gesperrt), -1 kein Bluetooth-Adapter (z. B. dtoverlay=disable-bt)
static int bt_switch_state() {
  DIR *d = opendir("/sys/class/rfkill");
  if (!d) return -1;
  int res = -1;
  while (const dirent *e = readdir(d)) {
    if (strncmp(e->d_name, "rfkill", 6) != 0) continue;
    const std::string base = std::string("/sys/class/rfkill/") + e->d_name;
    if (read_line_file(base + "/type") != "bluetooth") continue;
    res = read_line_file(base + "/soft") == "1" ? 0 : 1;
    break;
  }
  closedir(d);
  return res;
}

std::string Server::pad_json() {
  const std::string dir = pad_dir_.empty() ? "/run/cube" : pad_dir_;
  bool on;
  std::string name;
  uint32_t held, last;
  {
    std::lock_guard<std::mutex> g(pad_mu_);
    on = pad_on_; name = pad_name_; held = pad_held_; last = pad_last_;
  }
  const std::string res = read_line_file(dir + "/pad_result");
  struct stat sb {};
  const bool fresh = stat((dir + "/pad_result").c_str(), &sb) == 0 && time(nullptr) - sb.st_mtime < 45;
  const bool busy = fresh && res.rfind("bezig", 0) == 0;
  std::string j = std::string("{\"on\":") + (on ? "true" : "false") + ",\"name\":\"" + cube::json_escape(name.c_str()) + "\",\"held\":" + std::to_string(held) + ",\"last\":" + std::to_string(last);
  j += std::string(",\"setup\":") + (pad_script_.empty() ? "false" : "true");
  j += ",\"busy\":" + std::string(busy ? "true" : "false");
  j += ",\"bt\":" + std::to_string(bt_switch_state());
  j += ",\"result\":\"" + cube::json_escape(res.c_str()) + "\",\"devices\":[";
  bool first = true;
  for (const auto &l : read_lines_file(dir + "/pad_list", 60)) {
    std::vector<std::string> f;
    size_t p = 0;
    for (;;) { const size_t q = l.find('\t', p); f.push_back(l.substr(p, q == std::string::npos ? std::string::npos : q - p)); if (q == std::string::npos) break; p = q + 1; }
    if (f.size() < 5 || !valid_mac(f[0])) continue;
    if (!first) j += ",";
    first = false;
    j += "{\"mac\":\"" + f[0] + "\",\"name\":\"" + cube::json_escape(f[1].c_str()) + "\",\"paired\":" + (f[2] == "1" ? "true" : "false") + ",\"connected\":" + (f[3] == "1" ? "true" : "false") + ",\"pad\":" + (f[4] == "1" ? "true" : "false") + "}";
  }
  j += "]}";
  return j;
}

std::string Server::pad_post(const std::string &body) {
  auto fail = [](const char *m) { return std::string("{\"ok\":false,\"error\":\"") + m + "\"}"; };
  if (pad_script_.empty() || access(pad_script_.c_str(), R_OK) != 0) return fail("cube-pad.sh fehlt");
  std::string act, mac;
  form_get(body, "act", act);
  form_get(body, "mac", mac);
  const bool bt_act = act == "bt_on" || act == "bt_off";
  if (!bt_act && act != "scan" && act != "pair" && act != "connect" && act != "forget" && act != "list") return fail("unbekannter Auftrag");
  if (!bt_act && act != "scan" && act != "list" && !valid_mac(mac)) return fail("ungueltige Adresse");
  if (bt_act) act = act == "bt_on" ? "bt-on" : "bt-off";
  const std::string dir = pad_dir_.empty() ? "/run/cube" : pad_dir_;
  mkdir(dir.c_str(), 0755);
  {  // sofort anzeigen, dass es losgeht (das Skript schreibt danach selbst)
    const std::string path = dir + "/pad_result", tmp = path + ".tmp";
    const std::string txt = std::string("bezig ") + (act == "scan" ? "Suche startet ..." : (bt_act ? "Bluetooth wird umgeschaltet ..." : "Auftrag laeuft ...")) + "\n";
    const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) { const ssize_t w = write(fd, txt.data(), txt.size()); close(fd); if (w == (ssize_t)txt.size()) rename(tmp.c_str(), path.c_str()); }
  }
  const pid_t pid = fork();
  if (pid < 0) return fail("Prozess konnte nicht gestartet werden");
  if (pid == 0) {
    const int dn = open("/dev/null", O_RDWR);
    if (dn >= 0) { dup2(dn, 0); dup2(dn, 1); dup2(dn, 2); }
    const std::string env = "--setenv=CUBE_PAD_DIR=" + dir;
    if (act == "scan" || act == "list" || bt_act)
      execlp("systemd-run", "systemd-run", "--unit=cube-pad", "--collect", "--no-block", "--quiet", env.c_str(), "/bin/bash", pad_script_.c_str(), act.c_str(), (char *)nullptr);
    else
      execlp("systemd-run", "systemd-run", "--unit=cube-pad", "--collect", "--no-block", "--quiet", env.c_str(), "/bin/bash", pad_script_.c_str(), act.c_str(), mac.c_str(), (char *)nullptr);
    _exit(127);
  }
  int wst = 0;
  waitpid(pid, &wst, 0);
  if (!WIFEXITED(wst) || WEXITSTATUS(wst) != 0) return fail("Es laeuft noch ein Auftrag, bitte kurz warten");
  return "{\"ok\":true}";
}

// ------------------------------------------------------------------- Firmware-Update

namespace {
constexpr size_t kMaxFwZip = 24u * 1024u * 1024u;   // die Software ist gut 1 MB gross
constexpr size_t kMinFwZip = 1024;
}  // namespace

std::string Server::power_post(const std::string &body) {
  if (power_prog_.empty() || access(power_prog_.c_str(), X_OK) != 0) return "{\"ok\":false,\"error\":\"Nicht eingerichtet\"}";
  std::string act;
  for (char ch : body) if (ch > ' ') act += ch;
  std::string arg;
  if (act == "shutdown") arg = power_off_;
  else if (act == "reboot") arg = power_reboot_;
  else return "{\"ok\":false,\"error\":\"Unbekannter Befehl\"}";
  // waehrend eines Firmware-Updates nicht abschalten: halb eingespielte Dateien waeren die Folge
  cube::fw::Status st;
  double age = 0;
  if (!fw_status_.empty() && cube::fw::read_status_file(fw_status_, st, age) && cube::fw::active_now(st, age))
    return "{\"ok\":false,\"error\":\"Firmware-Update l\xC3\xA4uft gerade\"}";
  const std::string prog = power_prog_;
  std::thread([prog, arg]() {
    std::this_thread::sleep_for(std::chrono::seconds(2));
    const pid_t p = fork();
    if (p == 0) {
      execl(prog.c_str(), prog.c_str(), arg.c_str(), (char *)nullptr);
      _exit(127);
    }
    if (p > 0) { int s; waitpid(p, &s, 0); }
  }).detach();
  printf("Web: %s angefordert\n", act.c_str()); fflush(stdout);
  return "{\"ok\":true}";
}

std::string Server::fw_json() const {
  std::string j = "{\"ver\":\"" + cube::json_escape(cube::kVersion) + "\"";
  const bool avail = !fw_script_.empty() && access(fw_script_.c_str(), R_OK) == 0;
  j += std::string(",\"available\":") + (avail ? "true" : "false");
  j += std::string(",\"power\":") + ((!power_prog_.empty() && access(power_prog_.c_str(), X_OK) == 0) ? "true" : "false");
  cube::fw::Status st;
  double age = 0;
  if (!fw_status_.empty() && cube::fw::read_status_file(fw_status_, st, age)) {
    const bool run = cube::fw::active_now(st, age);
    // ein gemeldeter, aber lange nicht aktualisierter Lauf ist abgebrochen (z. B. Stromausfall)
    const char *ph = (cube::fw::running(st.phase) && !run) ? "error" : cube::fw::phase_name(st.phase);
    const std::string text = (cube::fw::running(st.phase) && !run) ? "Update abgebrochen" : st.text;
    j += std::string(",\"phase\":\"") + ph + "\",\"pct\":" + std::to_string(st.pct) + ",\"text\":\"" + cube::json_escape(text.c_str()) + "\"";
    j += std::string(",\"running\":") + (run ? "true" : "false") + ",\"age\":" + std::to_string((int)age);
  } else {
    j += ",\"phase\":\"none\",\"pct\":0,\"text\":\"\",\"running\":false,\"age\":0";
  }
  j += "}";
  return j;
}

// Zip-Datei aus dem Body der Anfrage in work/upload.zip speichern (Fortschritt 0..10 % in der Statusdatei) und cube-update.sh starten.
std::string Server::fw_upload(int cfd, std::string &have, size_t need) {
  auto fail = [](const char *m) { return std::string("{\"ok\":false,\"error\":\"") + m + "\"}"; };
  if (fw_script_.empty() || access(fw_script_.c_str(), R_OK) != 0) return fail("Update-Skript cube-update.sh fehlt");
  if (geteuid() != 0) return fail("pi_cube laeuft nicht als root, das Update braucht root (systemd-Dienst?)");
  if (need < kMinFwZip) return fail("Die Datei ist zu klein oder die Laenge fehlt");
  if (need > kMaxFwZip) return fail("Die Datei ist zu gross");
  {
    cube::fw::Status st;
    double age = 0;
    if (cube::fw::read_status_file(fw_status_, st, age) && cube::fw::active_now(st, age)) return fail("Es laeuft schon ein Update");
  }
  mkdir(fw_work_.c_str(), 0755);
  const std::string part = fw_work_ + "/upload.zip.part", zip = fw_work_ + "/upload.zip";
  const int fd = open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) return fail("Zwischenspeicher nicht beschreibbar");
  {  // sofort melden, damit die Seite keinen alten "fertig"-Stand vom letzten Update mehr sieht
    cube::fw::Status s0;
    s0.phase = cube::fw::Phase::Upload; s0.pct = 0; s0.text = "Hochladen 0 %";
    cube::fw::write_status_file(fw_status_, s0);
  }
  struct timeval tv {15, 0};
  setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  size_t got = 0;
  int last_pct = -1;
  bool ok = true;
  char magic[4] = {0, 0, 0, 0};
  auto put = [&](const char *d, size_t n) {
    if (got < 4) memcpy(magic + got, d, std::min<size_t>(n, 4 - got));
    size_t off = 0;
    while (off < n) {
      const ssize_t w = write(fd, d + off, n - off);
      if (w <= 0) { ok = false; return; }
      off += (size_t)w;
    }
    got += n;
  };
  auto report = [&]() {
    const int pct = (int)(10 * got / need);
    if (pct != last_pct) {
      last_pct = pct;
      cube::fw::Status s;
      s.phase = cube::fw::Phase::Upload; s.pct = pct;
      s.text = "Hochladen " + std::to_string(100 * got / need) + " %";
      cube::fw::write_status_file(fw_status_, s);
    }
  };
  report();
  if (!have.empty()) { put(have.data(), std::min(have.size(), need)); report(); }
  std::vector<char> chunk(65536);
  while (ok && got < need) {
    const ssize_t n = recv(cfd, chunk.data(), std::min(chunk.size(), need - got), 0);
    if (n <= 0) { ok = false; break; }
    put(chunk.data(), (size_t)n);
    report();
  }
  close(fd);
  auto fail_status = [&](const char *m) {
    cube::fw::Status s;
    s.phase = cube::fw::Phase::Error; s.pct = 100; s.text = m;
    cube::fw::write_status_file(fw_status_, s);
    unlink(part.c_str());
    return fail(m);
  };
  if (!ok || got != need) return fail_status("Upload unterbrochen");
  if (memcmp(magic, "PK\x03\x04", 4) != 0) return fail_status("Das ist keine Zip-Datei");
  if (rename(part.c_str(), zip.c_str()) != 0) return fail_status("Zwischenspeicher nicht umbenennbar");
  {
    cube::fw::Status s;
    s.phase = cube::fw::Phase::Check; s.pct = 10; s.text = "Datei pruefen";
    cube::fw::write_status_file(fw_status_, s);
  }
  // cube-update.sh als eigenen Dienst starten: systemd-run kehrt sofort zurueck (--no-block)
  const pid_t pid = fork();
  if (pid < 0) return fail_status("Prozess konnte nicht gestartet werden");
  if (pid == 0) {
    const int dn = open("/dev/null", O_RDWR);
    if (dn >= 0) { dup2(dn, 0); dup2(dn, 1); dup2(dn, 2); }
    execlp("systemd-run", "systemd-run", "--unit=cube-update", "--collect", "--no-block", "--quiet", "/bin/bash", fw_script_.c_str(), zip.c_str(), (char *)nullptr);
    _exit(127);
  }
  int wst = 0;
  waitpid(pid, &wst, 0);
  if (!WIFEXITED(wst) || WEXITSTATUS(wst) != 0) return fail_status("Update-Dienst startet nicht (laeuft schon einer? systemd-run vorhanden?)");
  printf("Firmware-Update gestartet (%zu Bytes).\n", got);
  fflush(stdout);
  return "{\"ok\":true}";
}

bool Server::start(int port, const std::vector<std::string> &names, std::string &err) {
  stop();
  std::vector<const char *> n;
  for (const auto &s : names) n.push_back(s.c_str());
  count_ = (int)n.size();
  bild_idx_ = -1;
  for (size_t i = 0; i < names.size(); i++) if (names[i] == "bild") bild_idx_ = (int)i;
  list_json_ = cube::list_json(n.data(), count_);
  list_id_ = 2166136261u;  // FNV-1a ueber die Liste
  for (unsigned char c : list_json_) list_id_ = (list_id_ ^ c) * 16777619u;

  fd_ = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);  // CLOEXEC: das Update-Skript (systemd-run) erbt den Port nicht
  if (fd_ < 0) { err = "socket: " + std::string(strerror(errno)); return false; }
  int one = 1;
  setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  struct sockaddr_in a {};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  a.sin_port = htons((uint16_t)port);
  if (bind(fd_, (struct sockaddr *)&a, sizeof a) != 0) {
    err = "Port " + std::to_string(port) + " belegt oder nicht erlaubt (root?): " + strerror(errno);
    close(fd_);
    fd_ = -1;
    return false;
  }
  if (listen(fd_, 8) != 0) { err = std::string("listen: ") + strerror(errno); close(fd_); fd_ = -1; return false; }
  stop_ = false;
  th_ = std::thread([this] { accept_loop(); });
  return true;
}

void Server::stop() {
  if (fd_ < 0) return;
  stop_ = true;
  if (th_.joinable()) th_.join();
  close(fd_);
  fd_ = -1;
}

bool Server::poll(cube::WebCmd &out) {
  std::lock_guard<std::mutex> g(mu_);
  if (!pending_.any()) return false;
  out = pending_;
  pending_ = cube::WebCmd();
  return true;
}

void Server::publish(int anim, int bright, int auto_s, float fps, const char *status) {
  std::lock_guard<std::mutex> g(mu_);
  anim_ = anim;
  bright_ = bright;
  auto_s_ = auto_s;
  fps_ = fps;
  status_ = status ? status : "";
}

std::string Server::state_body() {
  int a, b, au;
  float f;
  std::string st;
  {
    std::lock_guard<std::mutex> g(mu_);
    a = anim_; b = bright_; au = auto_s_; f = fps_; st = status_;
    const auto now = std::chrono::steady_clock::now();
    if (ip_.empty() || now - ip_time_ > std::chrono::seconds(30)) {  // nicht bei jeder Abfrage die Schnittstellen lesen
      ip_ = local_ip();
      ip_time_ = now;
    }
  }
  std::string js = cube::state_json(a, count_, b, au, f, st.c_str(), false, ip_.c_str());
  if (!js.empty() && js.back() == '}') {
    js.pop_back();
    js += ",\"lid\":" + std::to_string(list_id_) + ",\"imu\":" + std::to_string(imu_.load()) + ",\"au\":" + std::to_string(audio_.load()) + ",\"img\":\"" + cube::bild::store().current_id() + "\",\"ver\":\"" + cube::json_escape(cube::kVersion) + "\"}";
  }
  return js;
}

void Server::accept_loop() {
  while (!stop_) {
    struct pollfd p {fd_, POLLIN, 0};
    if (::poll(&p, 1, 200) <= 0) continue;
    const int cfd = accept4(fd_, nullptr, nullptr, SOCK_CLOEXEC);
    if (cfd < 0) continue;
    if (active_ >= 8) { close(cfd); continue; }  // Browser halten gern Verbindungen leer offen
    active_++;
    std::thread([this, cfd] {
      handle(cfd);
      close(cfd);
      active_--;
    }).detach();
  }
  while (active_ > 0) std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

static void send_all(int fd, const std::string &s) {
  size_t off = 0;
  while (off < s.size()) {
    const ssize_t n = send(fd, s.data() + off, s.size() - off, MSG_NOSIGNAL);
    if (n <= 0) return;
    off += (size_t)n;
  }
}

static std::string reply(const char *status, const char *type, const std::string &body) {
  char h[192];
  snprintf(h, sizeof h, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", status, type, body.size());
  return std::string(h) + body;
}

void Server::handle(int cfd) {
  struct timeval tv {3, 0};
  setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  std::string head;
  char buf[512];
  while (head.find("\r\n\r\n") == std::string::npos && head.size() < 4096) {
    const ssize_t n = recv(cfd, buf, sizeof buf, 0);
    if (n <= 0) return;  // leere Verbindung oder Zeitueberschreitung
    head.append(buf, (size_t)n);
  }
  Request r;
  if (!parse_request_line(head, r)) { send_all(cfd, reply("400 Bad Request", "text/plain", "bad request")); return; }
  // Body (nur fuer die WLAN-Seite): Content-Length auswerten, bis 2 KB lesen
  std::string body;
  {
    const size_t he = head.find("\r\n\r\n") + 4;
    body = head.substr(he);
    std::string lower = head.substr(0, he);
    for (auto &ch : lower) ch = (char)tolower((unsigned char)ch);
    const size_t cl = lower.find("content-length:");
    size_t need = cl == std::string::npos ? 0 : (size_t)std::max(0L, atol(lower.c_str() + cl + 15));
    if (r.method == "POST" && r.path == "/api/fw/up") {   // Firmware-Zip: wird direkt in eine Datei geschrieben, nicht im Speicher gehalten
      send_all(cfd, reply("200 OK", "application/json; charset=utf-8", fw_upload(cfd, body, need)));
      return;
    }
    const bool big_ok = r.method == "POST" && r.path == "/api/img/up";   // nur das Hochladen eines Bildes darf gross sein
    const size_t limit = big_ok ? cube::bild::Store::kMaxUpload : 2048;
    if (need > limit) { send_all(cfd, reply("413 Payload Too Large", "text/plain", "too large")); return; }
    if (need > body.size()) body.reserve(need);
    std::vector<char> chunk(big_ok ? 65536 : 512);
    while (body.size() < need) {
      const ssize_t n = recv(cfd, chunk.data(), chunk.size(), 0);
      if (n <= 0) break;
      body.append(chunk.data(), (size_t)n);
    }
    if (body.size() > need) body.resize(need);
  }
  static const char kJson[] = "application/json; charset=utf-8";
  if (r.path == "/" && r.method == "GET") {
    send_all(cfd, reply("200 OK", "text/html; charset=utf-8", kWebPage));
  } else if (r.path == "/api/list" && r.method == "GET") {
    send_all(cfd, reply("200 OK", kJson, list_json_));
  } else if (r.path == "/api/state" && r.method == "GET") {
    send_all(cfd, reply("200 OK", kJson, state_body()));
  } else if (r.path == "/api/set" && (r.method == "POST" || r.method == "GET")) {
    cube::WebCmd c;
    if (cube::parse_cmd(r.query.c_str(), count_, c)) {
      std::lock_guard<std::mutex> g(mu_);
      pending_.merge(c);
    }
    // IMU-Schalter: Antwort sofort mit dem neuen Zustand (die Hauptschleife bestaetigt ihn im naechsten Bild), sonst zeigt die Seite 2 s lang noch den alten
    {
      const int cur = imu_.load();
      if (c.imu >= 0 && (cur == 0 || cur == 1 || cur == 3)) imu_.store(c.imu);
      const int au = audio_.load();
      if (c.audio >= 0 && au >= 0) audio_.store(c.audio == 0 ? 0 : (au == 2 ? 2 : 1));
      if (c.imu >= 0 || r.query.find("imu") != std::string::npos) { printf("Web: Befehl '%s' -> imu=%d, Zustand vorher %d\n", r.query.c_str(), c.imu, cur); fflush(stdout); }
    }
    send_all(cfd, reply("200 OK", kJson, state_body()));
  } else if (r.path == "/wlan" && r.method == "GET") {
    send_all(cfd, reply("200 OK", "text/html; charset=utf-8", kWifiPage));
  } else if (r.path == "/controller" && r.method == "GET") {
    send_all(cfd, reply("200 OK", "text/html; charset=utf-8", kPadPage));
  } else if (r.path == "/api/pad" && r.method == "GET") {
    send_all(cfd, reply("200 OK", kJson, pad_json()));
  } else if (r.path == "/api/pad" && r.method == "POST") {
    send_all(cfd, reply("200 OK", kJson, pad_post(body.empty() ? r.query : body)));   // auch per ?act=... (App)
  } else if (r.path == "/firmware" && r.method == "GET") {
    send_all(cfd, reply("200 OK", "text/html; charset=utf-8", kFwPage));
  } else if (r.path == "/api/fw" && r.method == "GET") {
    send_all(cfd, reply("200 OK", kJson, fw_json()));
  } else if (r.path == "/api/power" && r.method == "POST") {
    send_all(cfd, reply("200 OK", kJson, power_post(body)));
  } else if (r.path == "/api/wlan" && r.method == "GET") {
    send_all(cfd, reply("200 OK", kJson, wlan_json()));
  } else if (r.path == "/api/wlan" && r.method == "POST") {
    send_all(cfd, reply("200 OK", kJson, wlan_post(body)));
  } else if (r.path == "/api/alarm" || r.path.rfind("/api/alarm/", 0) == 0 || r.path.rfind("/api/timer/", 0) == 0 || r.path.rfind("/api/sand/", 0) == 0 || r.path.rfind("/api/plan/", 0) == 0) {
    cube::LiveReply lr;
    cube::alarm_handle_api(cube::alarm_hub(), r.method, r.path, r.query, lr);
    const char *status = lr.status == 200 ? "200 OK" : (lr.status == 404 ? "404 Not Found" : "400 Bad Request");
    send_all(cfd, reply(status, lr.ctype.c_str(), lr.body));
  } else if (r.path == "/api/live" || r.path.rfind("/api/live/", 0) == 0) {
    cube::LiveReply lr;
    cube::live_handle_api(cube::weather_feed(), r.method, r.path, r.query, lr);
    const char *status = lr.status == 200 ? "200 OK" : (lr.status == 404 ? "404 Not Found" : "400 Bad Request");
    send_all(cfd, reply(status, lr.ctype.c_str(), lr.body));
  } else if (r.path.rfind("/api/img/", 0) == 0) {
    cube::bild::ApiReply ar;
    cube::bild::handle_api(r.method, r.path, r.query, body, ar);
    if (ar.show && bild_idx_ >= 0) {
      std::lock_guard<std::mutex> g(mu_);
      cube::WebCmd c;
      c.anim = bild_idx_;
      pending_.merge(c);
    }
    const char *status = ar.status == 200 ? "200 OK" : (ar.status == 404 ? "404 Not Found" : "400 Bad Request");
    send_all(cfd, reply(status, ar.ctype.c_str(), ar.body));
  } else if (r.path == "/logo.svg" && r.method == "GET") {
    send_all(cfd, reply("200 OK", "image/svg+xml", kLogoSvg));
  } else if (r.path == "/favicon.svg" && r.method == "GET") {
    send_all(cfd, reply("200 OK", "image/svg+xml", kFaviconSvg));
  } else if (r.path == "/favicon.ico") {
    send_all(cfd, "HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n");
  } else {
    send_all(cfd, reply("404 Not Found", "text/plain", "not found"));
  }
}

}  // namespace piweb
