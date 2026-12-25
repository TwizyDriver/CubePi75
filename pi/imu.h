// Lagesensor MPU6050 (Platine GY-521) am I2C-Bus des Pi: Schwerkraftrichtung und Schuettelstaerke fuer die Animationen.
// Aufgeteilt in Teile, die ohne Hardware testbar sind (Umrechnung, Kalibrierung, Filter: test_imu.cpp) und den Zugriff ueber /dev/i2c-N.
// Einbau im Wuerfel egal, wie der Sensor verdreht ist: die Kalibrierung (zwei Lagen) berechnet die Drehung Sensor -> Wuerfelsystem.
#pragma once
#include <pthread.h>
#include <sched.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

namespace imu {

// ---------------------------------------------------------------- kleine Vektorrechnung
inline float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline float len3(const float a[3]) { return std::sqrt(dot3(a, a)); }
inline void cross3(const float a[3], const float b[3], float o[3]) {
  o[0] = a[1] * b[2] - a[2] * b[1];
  o[1] = a[2] * b[0] - a[0] * b[2];
  o[2] = a[0] * b[1] - a[1] * b[0];
}
inline bool unit3(const float a[3], float o[3]) {  // false bei (fast) Nullvektor
  const float l = len3(a);
  if (l < 1e-6f) return false;
  for (int i = 0; i < 3; i++) o[i] = a[i] / l;
  return true;
}

// ---------------------------------------------------------------- Kalibrierung: Drehung R mit  Wuerfel = R * Sensor
struct Calibration {
  float R[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // zeilenweise
  bool loaded = false;                       // false: Einheitsmatrix (nicht kalibriert)
  void apply(const float s[3], float c[3]) const {
    for (int i = 0; i < 3; i++) c[i] = R[3 * i] * s[0] + R[3 * i + 1] * s[1] + R[3 * i + 2] * s[2];
  }
};

// Lage 1: Wuerfel steht auf der Ecke, (1,1,1) oben. Lage 2: Flaeche mit der Normalen +x (Panel upper[0]) zeigt nach oben.
// Der Beschleunigungsmesser misst in Ruhe die Reaktion auf die Schwerkraft, also einen Vektor nach OBEN.
inline void pose_up_corner(float u[3]) { u[0] = u[1] = u[2] = 0.57735027f; }
inline void pose_up_face_x(float u[3]) { u[0] = 1; u[1] = u[2] = 0; }

// Messungen a1, a2 (Sensorsystem, Einheit g) der beiden Lagen -> Drehung nach dem TRIAD-Verfahren.
// Der Winkel zwischen den Lagen muss nahe 54,7 Grad liegen (sonst wurde eine Lage falsch eingenommen).
inline bool solve_calibration(const float a1[3], const float a2[3], Calibration &cal, std::string &err, float *angle_err_deg = nullptr) {
  float s1[3], s2[3], u1[3], u2[3];
  if (!unit3(a1, s1) || !unit3(a2, s2)) { err = "Messwert ist null (Sensor liefert keine Beschleunigung)"; return false; }
  pose_up_corner(u1);
  pose_up_face_x(u2);
  const float meas = std::acos(std::max(-1.0f, std::min(1.0f, dot3(s1, s2)))) * 57.29578f;
  const float ref = std::acos(std::max(-1.0f, std::min(1.0f, dot3(u1, u2)))) * 57.29578f;
  if (angle_err_deg) *angle_err_deg = meas - ref;
  if (std::fabs(meas - ref) > 12.0f) {
    char b[160];
    snprintf(b, sizeof b, "Der Winkel zwischen den beiden Lagen ist %.1f Grad, erwartet %.1f. Lage 1 oder 2 nicht richtig eingenommen?", meas, ref);
    err = b;
    return false;
  }
  // Basis (t1,t2,t3) aus den Messwerten, (v1,v2,v3) aus den Soll-Richtungen; R = V * T^T
  float t1[3], t2[3], t3[3], v1[3], v2[3], v3[3], tmp[3];
  for (int i = 0; i < 3; i++) { t1[i] = s1[i]; v1[i] = u1[i]; }
  cross3(s1, s2, tmp); unit3(tmp, t2);
  cross3(u1, u2, tmp); unit3(tmp, v2);
  cross3(t1, t2, t3);
  cross3(v1, v2, v3);
  const float *t[3] = {t1, t2, t3}, *v[3] = {v1, v2, v3};
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) {
      float s = 0;
      for (int k = 0; k < 3; k++) s += v[k][i] * t[k][j];
      cal.R[3 * i + j] = s;
    }
  cal.loaded = true;
  return true;
}

inline std::string calibration_to_text(const Calibration &c) {
  char b[400];
  snprintf(b, sizeof b, "# IMU-Kalibrierung: Wuerfel = R * Sensor (zeilenweise). Erzeugt von pi_cube --imu-calibrate\n%.6f %.6f %.6f\n%.6f %.6f %.6f\n%.6f %.6f %.6f\n",
           c.R[0], c.R[1], c.R[2], c.R[3], c.R[4], c.R[5], c.R[6], c.R[7], c.R[8]);
  return b;
}
inline bool calibration_from_text(const std::string &text, Calibration &c) {
  float r[9];
  int n = 0;
  size_t pos = 0;
  while (pos < text.size() && n < 9) {
    const size_t eol = text.find('\n', pos);
    const std::string line = text.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos);
    pos = eol == std::string::npos ? text.size() : eol + 1;
    if (line.empty() || line[0] == '#') continue;
    float a, b, d;
    int used = 0;
    if (sscanf(line.c_str(), "%f %f %f%n", &a, &b, &d, &used) != 3) return false;
    if (n + 3 > 9) return false;
    r[n++] = a; r[n++] = b; r[n++] = d;
  }
  if (n != 9) return false;
  // Sicherheitspruefung: Drehmatrix? (Zeilen Laenge 1, senkrecht)
  const float *x = r, *y = r + 3, *z = r + 6;
  if (std::fabs(len3(x) - 1) > 0.02f || std::fabs(len3(y) - 1) > 0.02f || std::fabs(len3(z) - 1) > 0.02f) return false;
  if (std::fabs(dot3(x, y)) > 0.02f || std::fabs(dot3(x, z)) > 0.02f || std::fabs(dot3(y, z)) > 0.02f) return false;
  std::memcpy(c.R, r, sizeof r);
  c.loaded = true;
  return true;
}

// ---------------------------------------------------------------- Filter: Rohwerte -> Schwerkraft (Wuerfelsystem) und Schuettelstaerke
// down: Richtung "nach unten", Laenge 1 in Ruhe (wie MotionSim::down()). shake 0..1.
class Filter {
 public:
  explicit Filter(const Calibration &cal) : cal_(cal) {}
  // a_sensor: Beschleunigung in g im Sensorsystem (Reaktion auf die Schwerkraft zeigt in Ruhe nach oben)
  void step(const float a_sensor[3], float dt) {
    dt = std::max(1e-4f, std::min(dt, 0.2f));
    float a[3];
    cal_.apply(a_sensor, a);
    if (!init_) {
      for (int i = 0; i < 3; i++) fast_[i] = a[i];
      init_ = true;
    }
    const float kf = 1.0f - std::exp(-dt / 0.10f);   // Lage: ruhig, folgt aber dem Kippen in ca. 0,1 s
    for (int i = 0; i < 3; i++) fast_[i] += (a[i] - fast_[i]) * kf;
    // Beschleunigung mit echtem Betrag und nur leichter Glaettung (ca. 30 ms): Stoesse beim Schuetteln bleiben erhalten (Richtung "nach unten")
    const float ka = 1.0f - std::exp(-dt / 0.03f);
    if (!acc_init_) { for (int i = 0; i < 3; i++) acc_[i] = -a[i]; acc_init_ = true; }
    for (int i = 0; i < 3; i++) acc_[i] += (-a[i] - acc_[i]) * ka;
    // Richtung auf Laenge 1 normieren (wie MotionSim::down()): Nullpunktfehler des Sensors (Betrag in Ruhe z. B. 0,92) und Handbewegungen
    // sollen die Staerke der Schwerkraft in den Animationen nicht veraendern. Im freien Fall (Betrag < 0,3 g) bleibt die letzte Richtung.
    const float fl = len3(fast_);
    if (fl > 0.3f)
      for (int i = 0; i < 3; i++) down_[i] = -fast_[i] / fl;
    // Schuetteln: Betrag der Beschleunigung weicht von 1 g ab (ruhiges Kippen aendert den Betrag nicht, Schuetteln schon).
    // 0,25 g ist Rauschen/Handzittern, ab 1,2 g voll.
    float s = std::max(0.0f, std::min(1.0f, (std::fabs(len3(a) - 1.0f) - 0.25f) / 0.95f));
    // Erst nach 3 aufeinanderfolgenden Messungen (30 ms) mit Abweichung zaehlt es als Schuetteln: einzelne Messfehler loesen nichts aus
    if (s > 0.0f) over_n_++; else over_n_ = 0;
    if (over_n_ < 3) s = 0.0f;
    shake_ = s > shake_ ? s : shake_ * std::exp(-dt / 1.2f);  // schnell hoch, langsam runter
  }
  const float *down() const { return down_; }
  const float *acc() const { return acc_; }  // Richtung "nach unten" mit Betrag in g (Ruhe: Laenge ca. 1)
  float shake() const { return shake_; }

 private:
  Calibration cal_;
  bool init_ = false;
  bool acc_init_ = false;
  int over_n_ = 0;
  float acc_[3] = {-0.57735027f, -0.57735027f, -0.57735027f};
  float fast_[3] = {0, 0, 0}, down_[3] = {-0.57735027f, -0.57735027f, -0.57735027f};
  float shake_ = 0;
};

// ---------------------------------------------------------------- MPU6050 (und Verwandte) ueber I2C
constexpr float kLsbPerG = 8192.0f;  // Bereich +-4 g
inline void decode_accel(const uint8_t b[6], float out[3]) {  // Register 0x3B..0x40, High-Byte zuerst
  for (int i = 0; i < 3; i++) out[i] = (float)(int16_t)((b[2 * i] << 8) | b[2 * i + 1]) / kLsbPerG;
}

class Mpu6050 {
 public:
  ~Mpu6050() { if (fd_ >= 0) close(fd_); }
  // bus < 0: Testmodus ohne Hardware, die Messwerte stehen als "x y z" (g) in /tmp/imu_fake.txt (fehlt die Datei: Wuerfel auf der Ecke)
  bool open(int bus, int addr, std::string &err) {
    if (bus < 0) { fake_ = true; who_ = 0x68; return true; }
    char path[32];
    snprintf(path, sizeof path, "/dev/i2c-%d", bus);
    fd_ = ::open(path, O_RDWR);
    if (fd_ < 0) { err = std::string(path) + " laesst sich nicht oeffnen (I2C aktiviert? dtparam=i2c_vc=on fuer Bus 0; Rechte?)"; return false; }
    addr_ = addr;
    constexpr unsigned long kI2cSlave = 0x0703;
    if (ioctl(fd_, kI2cSlave, addr) < 0) { err = "I2C-Adresse laesst sich nicht setzen"; return false; }
    uint8_t who = 0;
    if (!read_reg(0x75, &who, 1)) { err = "Keine Antwort vom Sensor (Verkabelung SDA/SCL, 3,3 V, Adresse 0x68 oder 0x69?)"; return false; }
    who_ = who;
    // 0x68 MPU6050, 0x70 MPU6500, 0x71 MPU9250, 0x73 MPU9255: gleiche Beschleunigungs-Register. Andere Kennungen: trotzdem versuchen.
    if (!write_reg(0x6B, 0x01)) { err = "Schreiben fehlgeschlagen"; return false; }  // aufwecken, Takt vom Gyro-PLL
    usleep(20000);
    return write_reg(0x1C, 0x08) &&  // Beschleunigung +-4 g
           write_reg(0x1A, 0x03) &&  // Tiefpass ca. 44 Hz
           write_reg(0x19, 0x09) ? true : (err = "Konfiguration fehlgeschlagen", false);  // 100 Hz
  }
  bool read_accel(float a[3]) {
    if (fake_) {
      a[0] = a[1] = a[2] = 0.57735027f;
      if (FILE *f = fopen("/tmp/imu_fake.txt", "r")) {
        if (fscanf(f, "%f %f %f", &a[0], &a[1], &a[2]) != 3) a[0] = a[1] = a[2] = 0.57735027f;
        fclose(f);
      }
      return true;
    }
    uint8_t b[6];
    if (!read_reg(0x3B, b, 6)) return false;
    bool all0 = true, allf = true;  // alles 0x00 oder 0xFF: Bus hat nichts Gueltiges geliefert
    for (int i = 0; i < 6; i++) { all0 = all0 && b[i] == 0x00; allf = allf && b[i] == 0xFF; }
    if (all0 || allf) return false;
    decode_accel(b, a);
    return true;
  }
  int who_am_i() const { return who_; }
  bool known_id() const { return who_ == 0x68 || who_ == 0x70 || who_ == 0x71 || who_ == 0x73; }

 private:
  bool write_reg(uint8_t reg, uint8_t v) {
    const uint8_t buf[2] = {reg, v};
    return ::write(fd_, buf, 2) == 2;
  }
  // Register lesen als EINE Transaktion (Adresse schreiben, wiederholter Start, lesen) statt zweier getrennter Zugriffe; bei Fehler bis zu 3 Versuche.
  // Getrennte Zugriffe liessen bei laufenden Panels (Stoerungen auf der Leitung) oft Fehler und verrutschte Werte durch.
  bool read_reg(uint8_t reg, uint8_t *out, int n) {
    for (int attempt = 0; attempt < 3; attempt++) {
      struct i2c_msg msgs[2];
      msgs[0].addr = (uint16_t)addr_; msgs[0].flags = 0; msgs[0].len = 1; msgs[0].buf = &reg;
      msgs[1].addr = (uint16_t)addr_; msgs[1].flags = I2C_M_RD; msgs[1].len = (uint16_t)n; msgs[1].buf = out;
      struct i2c_rdwr_ioctl_data data;
      data.msgs = msgs;
      data.nmsgs = 2;
      if (ioctl(fd_, I2C_RDWR, &data) == 2) return true;
    }
    return false;
  }
  int fd_ = -1, who_ = 0, addr_ = 0x68;
  bool fake_ = false;
};

// Median aus drei Werten
inline float median3(float a, float b, float c) { return std::max(std::min(a, b), std::min(std::max(a, b), c)); }
// Median aus fuenf Werten (bis zu zwei Ausreisser hintereinander kommen nicht durch)
inline float median5(float a, float b, float c, float d, float e) {
  float v[5] = {a, b, c, d, e};
  std::sort(v, v + 5);
  return v[2];
}

// Richtung sm langsam (Zeitkonstante tau, Sekunden) auf target zubewegen und auf Laenge 1 halten. dt in Sekunden (nicht negativ, sonst 0).
inline void smooth_dir(float sm[3], const float target[3], float dt, float tau) {
  if (!(dt > 0.0f) || !(tau > 0.0f)) return;
  const float k = 1.0f - std::exp(-dt / tau);
  float l2 = 0;
  for (int i = 0; i < 3; i++) { sm[i] += (target[i] - sm[i]) * k; l2 += sm[i] * sm[i]; }
  if (l2 > 1e-6f) { const float il = 1.0f / std::sqrt(l2); for (int i = 0; i < 3; i++) sm[i] *= il; }
}

// ---------------------------------------------------------------- Lesethread: 100 Mal pro Sekunde messen, filtern, Ergebnis bereithalten
// Messstatistik seit dem letzten Abholen (Diagnose, --imu-debug)
struct Stats {
  long n = 0, fails = 0, spikes = 0;
  float mag_min = 9.0f, mag_max = 0.0f, shake_max = 0.0f, dt_min = 9.0f, dt_max = 0.0f;
};

struct Reading {
  float down[3] = {-0.57735027f, -0.57735027f, -0.57735027f};
  float shake = 0;
  float raw[3] = {0, 0, 0};  // Sensorsystem (g)
  float acc[3] = {-0.57735027f, -0.57735027f, -0.57735027f};  // Wuerfelsystem, leicht geglaettet, mit Betrag (Schuetteln = Stoesse)
};

class Reader {
 public:
  Reader(const Calibration &cal) : filter_(cal) {}
  ~Reader() { stop(); }
  bool start(int bus, int addr, bool pin_away_from_core3, std::string &err) {
    if (!dev_.open(bus, addr, err)) return false;
    run_ = true;
    th_ = std::thread([this, pin_away_from_core3] {
      if (pin_away_from_core3) {  // Kern 3 gehoert dem Refresh-Thread der Matrix-Bibliothek
        cpu_set_t set;
        CPU_ZERO(&set);
        for (int c = 0; c < 3; c++) CPU_SET(c, &set);
        pthread_setaffinity_np(pthread_self(), sizeof(set), &set);
      }
      using Clock = std::chrono::steady_clock;
      auto next = Clock::now(), last = next;
      while (run_) {
        next += std::chrono::milliseconds(10);
        float a[3];
        if (dev_.read_accel(a)) {
          const auto now = Clock::now();
          const float dt = std::chrono::duration<float>(now - last).count();
          last = now;
          // Median ueber die letzten drei Messwerte je Achse: einzelne Ausreisser (Stoerungen, Lesefehler) kommen nicht durch
          for (int j = 4; j > 0; j--) for (int i = 0; i < 3; i++) hist_[j][i] = hist_[j - 1][i];
          for (int i = 0; i < 3; i++) hist_[0][i] = a[i];
          hist_n_++;
          float am[3] = {a[0], a[1], a[2]};
          bool spike = false;
          if (hist_n_ >= 5) {
            for (int i = 0; i < 3; i++) { am[i] = median5(hist_[0][i], hist_[1][i], hist_[2][i], hist_[3][i], hist_[4][i]); if (std::fabs(hist_[2][i] - am[i]) > 0.4f) spike = true; }
          }
          filter_.step(am, dt);
          std::lock_guard<std::mutex> lk(m_);
          for (int i = 0; i < 3; i++) { cur_.down[i] = filter_.down()[i]; cur_.raw[i] = a[i]; cur_.acc[i] = filter_.acc()[i]; }
          cur_.shake = filter_.shake();
          fails_ = 0;
          good_++;
          st_.n++;
          if (spike) st_.spikes++;
          const float mg = len3(a);
          st_.mag_min = std::min(st_.mag_min, mg); st_.mag_max = std::max(st_.mag_max, mg);
          st_.shake_max = std::max(st_.shake_max, cur_.shake);
          st_.dt_min = std::min(st_.dt_min, dt); st_.dt_max = std::max(st_.dt_max, dt);
        } else {
          std::lock_guard<std::mutex> lk(m_);
          fails_++;
          st_.fails++;
        }
        std::this_thread::sleep_until(next);
      }
    });
    return true;
  }
  void stop() {
    run_ = false;
    if (th_.joinable()) th_.join();
  }
  Stats take_stats() {
    std::lock_guard<std::mutex> lk(m_);
    Stats s = st_;
    st_ = Stats();
    return s;
  }
  Reading get() const {
    std::lock_guard<std::mutex> lk(m_);
    return cur_;
  }
  // Sensor liefert: mindestens ein gueltiger Wert und keine lange Fehlerserie
  bool healthy() const {
    std::lock_guard<std::mutex> lk(m_);
    return good_ > 0 && fails_ < 50;
  }
  const Mpu6050 &device() const { return dev_; }

 private:
  Mpu6050 dev_;
  Filter filter_;
  mutable std::mutex m_;
  Reading cur_;
  long good_ = 0, fails_ = 0;
  float hist_[5][3] = {};
  int hist_n_ = 0;
  Stats st_;
  std::atomic<bool> run_{false};
  std::thread th_;
};

}  // namespace imu
