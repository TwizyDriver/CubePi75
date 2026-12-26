#include "haapi.h"

#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "alarm.h"
#include "version.h"

namespace cube {
namespace ha {

// ---------------------------------------------------------------- Protokoll-Bausteine
void put_varint(std::string &o, uint64_t v) {
  while (v >= 0x80) {
    o.push_back((char)((v & 0x7F) | 0x80));
    v >>= 7;
  }
  o.push_back((char)v);
}

bool get_varint(const std::string &s, size_t &pos, uint64_t &v) {
  v = 0;
  for (int shift = 0; shift < 64; shift += 7) {
    if (pos >= s.size()) return false;
    const uint8_t b = (uint8_t)s[pos++];
    v |= (uint64_t)(b & 0x7F) << shift;
    if (!(b & 0x80)) return true;
  }
  return false;
}

std::string frame(uint32_t type, const std::string &payload) {
  std::string o;
  o.push_back('\0');
  put_varint(o, payload.size());
  put_varint(o, type);
  o += payload;
  return o;
}

static void put_tag(std::string &o, int field, int wire) { put_varint(o, ((uint64_t)field << 3) | (uint64_t)wire); }

void put_str(std::string &o, int field, const std::string &v) {
  put_tag(o, field, 2);
  put_varint(o, v.size());
  o += v;
}
void put_u32(std::string &o, int field, uint32_t v) {
  put_tag(o, field, 0);
  put_varint(o, v);
}
void put_bool(std::string &o, int field, bool v) {
  if (!v) return;   // proto3: false ist der Standardwert
  put_u32(o, field, 1);
}
void put_fixed32(std::string &o, int field, uint32_t v) {
  put_tag(o, field, 5);
  for (int i = 0; i < 4; i++) o.push_back((char)((v >> (8 * i)) & 0xFF));
}
void put_float(std::string &o, int field, float v) {
  uint32_t u;
  memcpy(&u, &v, 4);
  put_fixed32(o, field, u);
}

bool parse_fields(const std::string &p, std::vector<Field> &out) {
  size_t pos = 0;
  out.clear();
  while (pos < p.size()) {
    uint64_t tag;
    if (!get_varint(p, pos, tag)) return false;
    Field f;
    f.num = (int)(tag >> 3);
    f.wire = (int)(tag & 7);
    if (f.wire == 0) {
      if (!get_varint(p, pos, f.v)) return false;
    } else if (f.wire == 5) {
      if (pos + 4 > p.size()) return false;
      f.v = 0;
      for (int i = 0; i < 4; i++) f.v |= (uint64_t)(uint8_t)p[pos + i] << (8 * i);
      pos += 4;
    } else if (f.wire == 1) {
      if (pos + 8 > p.size()) return false;
      f.v = 0;
      for (int i = 0; i < 8; i++) f.v |= (uint64_t)(uint8_t)p[pos + i] << (8 * i);
      pos += 8;
    } else if (f.wire == 2) {
      uint64_t n;
      if (!get_varint(p, pos, n) || n > p.size() - pos) return false;
      f.bytes = p.substr(pos, (size_t)n);
      pos += (size_t)n;
    } else {
      return false;
    }
    out.push_back(std::move(f));
  }
  return true;
}

static float as_float(const Field &f) {
  const uint32_t u = (uint32_t)f.v;
  float v;
  memcpy(&v, &u, 4);
  return v;
}

// ---------------------------------------------------------------- Nachrichten
namespace {

enum Msg : uint32_t {
  HelloReq = 1, HelloResp = 2, DisconnectReq = 5, DisconnectResp = 6, PingReq = 7, PingResp = 8, DeviceInfoReq = 9, DeviceInfoResp = 10,
  ListEntitiesReq = 11, ListBinarySensor = 12, ListLight = 15, ListSwitch = 17, ListEntitiesDone = 19, SubscribeStatesReq = 20,
  BinarySensorState = 21, LightState = 24, SwitchState = 26, LightCommand = 32, SwitchCommand = 33,
  ListNumber = 49, NumberState = 50, NumberCommand = 51, ListSelect = 52, SelectState = 53, SelectCommand = 54, ListButton = 61, ButtonCommand = 62,
};

enum Key : uint32_t { kLight = 1, kSelect = 2, kNight = 3, kNext = 4, kPrev = 5, kDismiss = 6, kTimer = 7, kRing = 8 };

constexpr int kColorBrightness = 3;   // COLOR_MODE_BRIGHTNESS

std::string read_first_line(const char *path) {
  FILE *f = fopen(path, "r");
  if (!f) return "";
  char b[64] = {0};
  if (!fgets(b, sizeof b, f)) b[0] = 0;
  fclose(f);
  std::string s = b;
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return s;
}

std::string find_mac() {
  for (const char *p : {"/sys/class/net/wlan0/address", "/sys/class/net/eth0/address"}) {
    std::string m = read_first_line(p);
    if (m.size() == 17) {
      for (char &c : m) c = (char)toupper((unsigned char)c);
      return m;
    }
  }
  return "00:00:00:00:00:00";
}

std::string entity_head(const std::string &object_id, uint32_t key, const std::string &name) {
  std::string o;
  put_str(o, 1, object_id);
  put_fixed32(o, 2, key);
  put_str(o, 3, name);
  return o;
}

void send_all(int fd, const std::string &s) {
  size_t off = 0;
  while (off < s.size()) {
    const ssize_t n = send(fd, s.data() + off, s.size() - off, MSG_NOSIGNAL);
    if (n < 0) {
      if (errno == EINTR) continue;
      if (errno == EAGAIN || errno == EWOULDBLOCK) {
        struct pollfd p {fd, POLLOUT, 0};
        if (poll(&p, 1, 2000) <= 0) throw 0;
        continue;
      }
      throw 0;
    }
    off += (size_t)n;
  }
}

// Nachtruhe = Zeitplan-Regeln 6 (aus) und 7 (an); gleiche Belegung wie in Webseite und App
bool night_state() {
  AlarmHub &h = alarm_hub();
  return h.plan(6).on && h.plan(7).on;
}

void night_set(bool on) {
  AlarmHub &h = alarm_hub();
  PlanEntry a = h.plan(6), b = h.plan(7);
  const bool used = a.on || b.on || a.off || a.h != 22 || a.m != 0 || b.h != 22 || b.m != 0 || b.bright != 0 || !b.anim.empty();
  if (!used) {
    a = PlanEntry(); b = PlanEntry();
    a.h = 22; a.m = 0; a.off = true;
    b.h = 6; b.m = 30; b.off = false;
  }
  a.on = b.on = on;
  h.set_plan(6, a);
  h.set_plan(7, b);
}

}  // namespace

// ---------------------------------------------------------------- Server
bool Server::start(int port, const std::vector<std::string> &names, const Bridge &b, std::string &err) {
  names_ = names;
  br_ = b;
  mac_ = find_mac();
  fd_ = socket(AF_INET, SOCK_STREAM, 0);
  if (fd_ < 0) { err = std::string("socket: ") + strerror(errno); return false; }
  int one = 1;
  setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  struct sockaddr_in a {};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  a.sin_port = htons((uint16_t)port);
  if (bind(fd_, (struct sockaddr *)&a, sizeof a) != 0 || listen(fd_, 4) != 0) {
    err = std::string("Port ") + std::to_string(port) + ": " + strerror(errno);
    close(fd_);
    fd_ = -1;
    return false;
  }
  if (port == 0) {
    socklen_t l = sizeof a;
    getsockname(fd_, (struct sockaddr *)&a, &l);
    port = ntohs(a.sin_port);
  }
  port_ = port;
  stop_ = false;
  th_ = std::thread([this] { accept_loop(); });
  return true;
}

bool Server::write_avahi_service(const std::string &dir) const {
  std::string mac = mac_;
  mac.erase(std::remove(mac.begin(), mac.end(), ':'), mac.end());
  for (char &c : mac) c = (char)tolower((unsigned char)c);
  std::string x;
  x += "<?xml version=\"1.0\" standalone='no'?>\n<!DOCTYPE service-group SYSTEM \"avahi-service.dtd\">\n<service-group>\n";
  x += "  <name replace-wildcards=\"no\">" + name_ + "</name>\n  <service>\n    <type>_esphomelib._tcp</type>\n";
  x += "    <port>" + std::to_string(port_) + "</port>\n";
  x += "    <txt-record>mac=" + mac + "</txt-record>\n    <txt-record>version=2025.5.0</txt-record>\n";
  x += "    <txt-record>friendly_name=CubePi75</txt-record>\n    <txt-record>platform=Linux</txt-record>\n";
  x += "    <txt-record>board=raspberrypi</txt-record>\n    <txt-record>network=wifi</txt-record>\n  </service>\n</service-group>\n";
  const std::string path = dir + "/cube75-esphome.service";
  FILE *f = fopen(path.c_str(), "r");
  if (f) {   // schon aktuell?
    std::string have;
    char b[512];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) have.append(b, n);
    fclose(f);
    if (have == x) return true;
  }
  f = fopen(path.c_str(), "w");
  if (!f) return false;
  const bool ok = fwrite(x.data(), 1, x.size(), f) == x.size();
  fclose(f);
  return ok;
}

void Server::stop() {
  if (fd_ < 0) return;
  stop_ = true;
  if (th_.joinable()) th_.join();
  close(fd_);
  fd_ = -1;
  for (int i = 0; i < 50 && active_.load() > 0; i++) usleep(100000);
}

void Server::accept_loop() {
  while (!stop_) {
    struct pollfd p {fd_, POLLIN, 0};
    if (poll(&p, 1, 200) <= 0) continue;
    const int c = accept(fd_, nullptr, nullptr);
    if (c < 0) continue;
    if (active_.load() >= 4) { close(c); continue; }
    active_++;
    std::thread([this, c] {
      try { serve(c); } catch (...) {}
      close(c);
      active_--;
    }).detach();
  }
}

void Server::serve(int cfd) {
  int one = 1;
  setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
  std::string buf;
  bool subscribed = false;
  bool have_last = false;
  State last;
  auto send_msg = [&](uint32_t type, const std::string &payload) { send_all(cfd, frame(type, payload)); };

  auto light_payload = [&](const State &s) {
    std::string o;
    put_fixed32(o, 1, kLight);
    put_bool(o, 2, s.on);
    put_float(o, 3, s.bright / 255.0f);
    put_u32(o, 11, kColorBrightness);
    return o;
  };
  auto number_payload = [&](const State &s) {
    std::string o;
    put_fixed32(o, 1, kTimer);
    put_float(o, 2, (float)s.timer_min);
    return o;
  };
  auto select_payload = [&](const State &s) {
    std::string o;
    put_fixed32(o, 1, kSelect);
    if (s.anim >= 0 && s.anim < (int)names_.size()) put_str(o, 2, names_[(size_t)s.anim]);
    else put_bool(o, 3, true);
    return o;
  };
  auto bool_payload = [&](uint32_t key, bool v) {
    std::string o;
    put_fixed32(o, 1, key);
    put_bool(o, 2, v);
    return o;
  };
  // Zustaende senden: alle (all=true) oder nur geaenderte
  auto send_states = [&](bool all) {
    const State s = br_.state();
    if (all || !have_last || s.on != last.on || s.bright != last.bright) send_msg(LightState, light_payload(s));
    if (all || !have_last || s.anim != last.anim) send_msg(SelectState, select_payload(s));
    if (all || !have_last || s.night != last.night) send_msg(SwitchState, bool_payload(kNight, s.night));
    if (all || !have_last || s.timer_min != last.timer_min) send_msg(NumberState, number_payload(s));
    if (all || !have_last || s.ring != last.ring) send_msg(BinarySensorState, bool_payload(kRing, s.ring));
    last = s;
    have_last = true;
  };

  auto handle = [&](uint32_t type, const std::string &payload) -> bool {   // false = Verbindung beenden
    std::vector<Field> f;
    switch (type) {
      case HelloReq: {
        std::string o;
        put_u32(o, 1, 1);
        put_u32(o, 2, 13);
        put_str(o, 3, std::string("CubePi75 ") + kVersion);
        put_str(o, 4, name_);
        send_msg(HelloResp, o);
        break;
      }
      case DisconnectReq:
        send_msg(DisconnectResp, "");
        return false;
      case PingReq:
        send_msg(PingResp, "");
        break;
      case DeviceInfoReq: {
        std::string o;
        put_str(o, 2, name_);
        put_str(o, 3, mac_);
        put_str(o, 4, "2025.5.0");   // ESPHome-Version, mit der Home Assistant die Eigenschaften der API einschaetzt
        put_str(o, 5, std::string("CubePi75 ") + kVersion);
        put_str(o, 6, "CubePi75 (Raspberry Pi 3B+)");
        put_str(o, 8, "cubepi75.firmware");
        put_str(o, 9, kVersion);
        put_str(o, 12, "CubePi75");
        put_str(o, 13, "CubePi75");
        send_msg(DeviceInfoResp, o);
        break;
      }
      case ListEntitiesReq: {
        {
          std::string o = entity_head("licht", kLight, "Licht");
          put_u32(o, 12, kColorBrightness);
          put_str(o, 14, "mdi:cube-outline");
          send_msg(ListLight, o);
        }
        {
          std::string o = entity_head("animation", kSelect, "Animation");
          put_str(o, 5, "mdi:animation-play");
          for (const std::string &n : names_) put_str(o, 6, n);
          send_msg(ListSelect, o);
        }
        {
          std::string o = entity_head("nachtruhe", kNight, "Nachtruhe");
          put_str(o, 5, "mdi:weather-night");
          send_msg(ListSwitch, o);
        }
        {
          std::string o = entity_head("timer_minuten", kTimer, "Timer");
          put_str(o, 5, "mdi:timer-sand");
          put_float(o, 6, 0.0f);
          put_float(o, 7, 180.0f);
          put_float(o, 8, 1.0f);
          put_str(o, 11, "min");
          put_u32(o, 12, 1);   // Eingabefeld
          send_msg(ListNumber, o);
        }
        {
          std::string o = entity_head("alarm", kRing, "Alarm");
          put_str(o, 8, "mdi:alarm-bell");
          send_msg(ListBinarySensor, o);
        }
        {
          std::string o = entity_head("weiter", kNext, "Weiter");
          put_str(o, 5, "mdi:skip-next");
          send_msg(ListButton, o);
        }
        {
          std::string o = entity_head("zurueck", kPrev, "Zurück");
          put_str(o, 5, "mdi:skip-previous");
          send_msg(ListButton, o);
        }
        {
          std::string o = entity_head("alarm_quittieren", kDismiss, "Alarm quittieren");
          put_str(o, 5, "mdi:alarm-off");
          send_msg(ListButton, o);
        }
        send_msg(ListEntitiesDone, "");
        break;
      }
      case SubscribeStatesReq:
        subscribed = true;
        send_states(true);
        break;
      case LightCommand: {
        if (!parse_fields(payload, f)) break;
        bool has_state = false, state = false, has_br = false;
        float br = 0;
        for (const Field &x : f) {
          if (x.num == 2) has_state = x.v != 0;
          else if (x.num == 3) state = x.v != 0;
          else if (x.num == 4) has_br = x.v != 0;
          else if (x.num == 5) br = as_float(x);
        }
        WebCmd c;
        if (has_br) {
          int v = (int)std::lround(br * 255.0f);
          if (v < 1 && br > 0) v = 1;
          if (v > 255) v = 255;
          if (v < 0) v = 0;
          if (v > 0) { c.bright = v; c.power = 1; }
          else c.power = 0;
        }
        if (has_state) {
          if (!state) c.power = 0;
          else if (c.power < 0) c.power = 1;
        }
        if (c.any()) br_.inject(c);
        break;
      }
      case SelectCommand: {
        if (!parse_fields(payload, f)) break;
        for (const Field &x : f) {
          if (x.num != 2) continue;
          for (size_t i = 0; i < names_.size(); i++) {
            if (names_[i] == x.bytes) {
              WebCmd c;
              c.anim = (int)i;
              c.power = 1;
              br_.inject(c);
              break;
            }
          }
        }
        break;
      }
      case SwitchCommand: {
        if (!parse_fields(payload, f)) break;
        uint32_t key = 0;
        bool st = false;
        for (const Field &x : f) {
          if (x.num == 1) key = (uint32_t)x.v;
          else if (x.num == 2) st = x.v != 0;
        }
        if (key == kNight) night_set(st);
        break;
      }
      case NumberCommand: {
        if (!parse_fields(payload, f)) break;
        uint32_t key = 0;
        float v = 0;
        for (const Field &x : f) {
          if (x.num == 1) key = (uint32_t)x.v;
          else if (x.num == 2) v = as_float(x);
        }
        if (key == kTimer) {
          const int min = (int)std::lround(v);
          if (min >= 1 && min <= 180) alarm_hub().timer_start(min * 60.0, 0);
          else alarm_hub().timer_stop();
        }
        break;
      }
      case ButtonCommand: {
        if (!parse_fields(payload, f)) break;
        uint32_t key = 0;
        for (const Field &x : f) if (x.num == 1) key = (uint32_t)x.v;
        WebCmd c;
        if (key == kNext) { c.next = 1; c.power = 1; br_.inject(c); }
        else if (key == kPrev) { c.prev = 1; c.power = 1; br_.inject(c); }
        else if (key == kDismiss) alarm_hub().dismiss();
        break;
      }
      default:
        break;   // z. B. Logs, Zeit, Dienste: nicht benoetigt
    }
    return true;
  };

  while (!stop_) {
    struct pollfd p {cfd, POLLIN, 0};
    const int r = poll(&p, 1, 250);
    if (r > 0) {
      char tmp[4096];
      const ssize_t n = recv(cfd, tmp, sizeof tmp, 0);
      if (n <= 0) return;
      buf.append(tmp, (size_t)n);
      if (buf.size() > (1u << 20)) return;
      for (;;) {
        if (buf.empty()) break;
        if ((uint8_t)buf[0] != 0) return;   // 0x01 = verschluesselte Verbindung (Noise): nicht unterstuetzt
        size_t pos = 1;
        uint64_t len, type;
        if (!get_varint(buf, pos, len) || !get_varint(buf, pos, type)) break;   // Rahmenkopf noch nicht komplett
        if (len > (1u << 16)) return;
        if (buf.size() - pos < len) break;
        const std::string payload = buf.substr(pos, (size_t)len);
        buf.erase(0, pos + (size_t)len);
        if (!handle((uint32_t)type, payload)) return;
      }
    }
    if (subscribed) send_states(false);
  }
}

}  // namespace ha
}  // namespace cube
