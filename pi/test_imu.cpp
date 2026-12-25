// Test der IMU-Rechnung ohne Hardware: Kalibrierung (zwei Lagen), Filter (Schwerkraft, Schuetteln), Textformat, Registerumrechnung.
#include <cstdio>
#include <cstdlib>

#include "imu.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); fails++; } } while (0)

// Drehung (Sensor -> Wuerfel) aus Winkeln, zum Erzeugen von "Einbaulagen"
static void rot(float ax, float ay, float az, float R[9]) {
  const float cx = std::cos(ax), sx = std::sin(ax), cy = std::cos(ay), sy = std::sin(ay), cz = std::cos(az), sz = std::sin(az);
  const float Rx[9] = {1, 0, 0, 0, cx, -sx, 0, sx, cx}, Ry[9] = {cy, 0, sy, 0, 1, 0, -sy, 0, cy}, Rz[9] = {cz, -sz, 0, sz, cz, 0, 0, 0, 1};
  float T[9];
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { float s = 0; for (int k = 0; k < 3; k++) s += Rz[3 * i + k] * Ry[3 * k + j]; T[3 * i + j] = s; }
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { float s = 0; for (int k = 0; k < 3; k++) s += T[3 * i + k] * Rx[3 * k + j]; R[3 * i + j] = s; }
}
static void mul_t(const float R[9], const float v[3], float o[3]) {  // R^T * v (Wuerfel -> Sensor)
  for (int i = 0; i < 3; i++) o[i] = R[i] * v[0] + R[3 + i] * v[1] + R[6 + i] * v[2];
}

int main() {
  srand(5);
  // 1) Kalibrierung: viele zufaellige Einbaulagen, mit Rauschen 0,01 g
  float worst = 0;
  for (int n = 0; n < 200; n++) {
    float R[9];
    rot((rand() % 628) / 100.0f, (rand() % 628) / 100.0f, (rand() % 628) / 100.0f, R);
    float u1[3], u2[3], a1[3], a2[3];
    imu::pose_up_corner(u1);
    imu::pose_up_face_x(u2);
    mul_t(R, u1, a1);
    mul_t(R, u2, a2);
    for (int i = 0; i < 3; i++) { a1[i] += ((rand() % 201) - 100) * 1e-4f; a2[i] += ((rand() % 201) - 100) * 1e-4f; }
    imu::Calibration cal;
    std::string err;
    CHECK(imu::solve_calibration(a1, a2, cal, err));
    // alle Achsenvektoren pruefen: R_gefunden * (R^T e) == e
    for (int k = 0; k < 3; k++) {
      float e[3] = {0, 0, 0}, s[3], c[3];
      e[k] = 1;
      mul_t(R, e, s);
      cal.apply(s, c);
      for (int i = 0; i < 3; i++) worst = std::max(worst, std::fabs(c[i] - e[i]));
    }
  }
  printf("Kalibrierung: groesste Achsabweichung %.4f\n", worst);
  CHECK(worst < 0.03f);

  // 2) falsche Lagen werden abgelehnt (gleiche Lage zweimal, zu grosser Winkel)
  {
    float a1[3] = {0.577f, 0.577f, 0.577f}, a2[3] = {0.577f, 0.577f, 0.577f}, a3[3] = {-0.577f, -0.577f, -0.577f};
    imu::Calibration cal;
    std::string err;
    CHECK(!imu::solve_calibration(a1, a2, cal, err));
    CHECK(!imu::solve_calibration(a1, a3, cal, err));
    float z[3] = {0, 0, 0};
    CHECK(!imu::solve_calibration(z, a1, cal, err));
  }

  // 3) Textformat: Rundlauf und Ablehnung kaputter Dateien
  {
    float R[9];
    rot(0.3f, 1.1f, -2.0f, R);
    imu::Calibration c, d;
    std::memcpy(c.R, R, sizeof R);
    const std::string t = imu::calibration_to_text(c);
    CHECK(imu::calibration_from_text(t, d));
    for (int i = 0; i < 9; i++) CHECK(std::fabs(c.R[i] - d.R[i]) < 1e-5f);
    imu::Calibration e;
    CHECK(!imu::calibration_from_text("1 2 3\n4 5 6\n7 8 9\n", e));   // keine Drehmatrix
    CHECK(!imu::calibration_from_text("# nur Kommentar\n", e));
    CHECK(!imu::calibration_from_text("1 0 0\n0 1 0\n", e));          // unvollstaendig
  }

  // 4) Filter: Ruhe auf der Ecke -> down = (-1,-1,-1)/sqrt3, shake ~ 0; Kippen folgt; Schuetteln -> shake hoch, danach wieder ruhig
  {
    float R[9];
    rot(0.7f, -0.4f, 2.2f, R);
    imu::Calibration cal;
    std::memcpy(cal.R, R, sizeof R);  // Kalibrierung = exakte Einbaudrehung
    cal.loaded = true;
    imu::Filter f(cal);
    float up[3], a[3];
    imu::pose_up_corner(up);
    mul_t(R, up, a);
    for (int i = 0; i < 300; i++) f.step(a, 0.01f);
    CHECK(std::fabs(f.down()[0] + 0.57735f) < 0.01f && std::fabs(f.down()[1] + 0.57735f) < 0.01f && std::fabs(f.down()[2] + 0.57735f) < 0.01f);
    CHECK(f.shake() < 0.05f);
    // Wuerfel auf die Flaeche mit +x oben legen: down = (-1,0,0)
    float ux[3];
    imu::pose_up_face_x(ux);
    mul_t(R, ux, a);
    for (int i = 0; i < 100; i++) f.step(a, 0.01f);
    CHECK(std::fabs(f.down()[0] + 1.0f) < 0.02f && std::fabs(f.down()[1]) < 0.02f && std::fabs(f.down()[2]) < 0.02f);
    CHECK(f.shake() < 0.1f);
    // acc: Richtung "nach unten" mit echtem Betrag; Ruhe -> Betrag 1 und gleiche Richtung wie down, kurzer Stoss bleibt sichtbar
    {
      const float *ac = f.acc();
      CHECK(std::fabs(std::sqrt(ac[0] * ac[0] + ac[1] * ac[1] + ac[2] * ac[2]) - 1.0f) < 0.02f && std::fabs(ac[0] + 1.0f) < 0.02f);
      float st[3] = {a[0] * 3.0f, a[1] * 3.0f, a[2] * 3.0f};
      for (int i = 0; i < 5; i++) f.step(st, 0.01f);   // 50 ms Stoss mit 3 g
      const float *a2 = f.acc();
      CHECK(std::sqrt(a2[0] * a2[0] + a2[1] * a2[1] + a2[2] * a2[2]) > 2.0f);
      for (int i = 0; i < 700; i++) f.step(a, 0.01f);   // 7 s Ruhe: shake klingt wieder ab
    }
    // Sensor mit Skalenfehler (zeigt in Ruhe nur 0,92 g): down hat trotzdem Laenge 1; Betrag 0,2 g (freier Fall) behaelt die Richtung
    {
      float c[3];
      for (int k = 0; k < 3; k++) c[k] = a[k] * 0.92f;
      for (int i = 0; i < 100; i++) f.step(c, 0.01f);
      const float *d = f.down();
      CHECK(std::fabs(std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) - 1.0f) < 0.001f && std::fabs(d[0] + 1.0f) < 0.02f);
      CHECK(f.shake() < 0.05f);
      float fall[3] = {a[0] * 0.05f, a[1] * 0.05f, a[2] * 0.05f};
      for (int i = 0; i < 100; i++) f.step(fall, 0.01f);
      CHECK(std::fabs(f.down()[0] + 1.0f) < 0.05f);
      for (int i = 0; i < 100; i++) f.step(a, 0.01f);
    }
    // Schuetteln: +-2 g im Wechsel mit 8 Hz
    float peak = 0;
    for (int i = 0; i < 200; i++) {
      float b[3];
      const float s = std::sin(i * 0.01f * 6.2832f * 8.0f);
      mul_t(R, ux, b);
      for (int k = 0; k < 3; k++) b[k] += 2.0f * s * (k == 0 ? 1 : 0.3f);
      f.step(b, 0.01f);
      peak = std::max(peak, f.shake());
    }
    printf("Filter: Spitze Schuettelstaerke %.2f\n", peak);
    CHECK(peak > 0.8f);
    for (int i = 0; i < 600; i++) f.step(a, 0.01f);   // 6 s Ruhe
    CHECK(f.shake() < 0.05f);
  }

  // 5) Registerumrechnung (High-Byte zuerst, +-4 g = 8192 LSB/g, Vorzeichen)
  {
    const uint8_t b[6] = {0x20, 0x00, 0xE0, 0x00, 0x00, 0x00};  // +8192, -8192, 0
    float o[3];
    imu::decode_accel(b, o);
    CHECK(std::fabs(o[0] - 1.0f) < 1e-6f && std::fabs(o[1] + 1.0f) < 1e-6f && o[2] == 0.0f);
  }

  if (fails) { printf("%d Fehler\n", fails); return 1; }
  {  // smooth_dir: bleibt Einheitsvektor, naehert sich dem Ziel, kein NaN (frueherer Fehler: negierter uint32 als dt)
    float sm[3] = {-0.57735f, -0.57735f, -0.57735f}, tg[3] = {-1.0f, 0.0f, 0.0f};
    for (int i = 0; i < 100; i++) {
      imu::smooth_dir(sm, tg, (float)(uint32_t)16 * 0.001f, 0.4f);
      CHECK(std::isfinite(sm[0]) && std::isfinite(sm[1]) && std::isfinite(sm[2]));
      CHECK(std::fabs(imu::len3(sm) - 1.0f) < 1e-3f);
    }
    CHECK(sm[0] < -0.99f);                    // nach 1,6 s (4 Zeitkonstanten) am Ziel
    float s2[3] = {-0.57735f, -0.57735f, -0.57735f};
    imu::smooth_dir(s2, tg, 0.0f, 0.4f);      // dt = 0: keine Aenderung
    CHECK(std::fabs(s2[0] + 0.57735f) < 1e-5f);
    float s3[3] = {-0.57735f, -0.57735f, -0.57735f};
    for (int i = 0; i < 12; i++) imu::smooth_dir(s3, tg, 0.016f, 0.4f);  // 0,2 s: erst ein Teil des Wegs
    CHECK(s3[0] < -0.62f && s3[0] > -0.95f);
  }
  CHECK(imu::median3(1, 5, 2) == 2 && imu::median3(3, 3, 9) == 3 && imu::median3(-1, -7, -2) == -2 && imu::median3(4, 4, 4) == 4);
  CHECK(imu::median5(1, 9, 9, 2, 3) == 3 && imu::median5(5, 5, 5, 5, 5) == 5 && imu::median5(-3, 7, 1, -9, 0) == 0);
  {  // Messfehler: zwei Ausreisser hintereinander (z. B. verdoppelter Wert, fast Null) duerfen weder die Lage noch shake bewegen
    imu::Calibration cal;
    cal.loaded = true;  // Einheitsdrehung
    imu::Filter f(cal);
    float base[3] = {0.0f, 0.0f, 0.9f};
    float hist[5][3] = {};
    int n = 0;
    float peak = 0;
    for (int i = 0; i < 600; i++) {
      float a[3] = {base[0], base[1], base[2]};
      if (i % 40 == 20 || i % 40 == 21) { a[0] = 0.0f; a[1] = 0.0f; a[2] = 1.8f; }  // zwei Fehlwerte hintereinander
      if (i % 40 == 30) { a[0] = 0.0f; a[1] = 0.0f; a[2] = 0.04f; }                 // einzelner Fehlwert
      for (int j = 4; j > 0; j--) for (int k = 0; k < 3; k++) hist[j][k] = hist[j - 1][k];
      for (int k = 0; k < 3; k++) hist[0][k] = a[k];
      n++;
      float am[3] = {a[0], a[1], a[2]};
      if (n >= 5) for (int k = 0; k < 3; k++) am[k] = imu::median5(hist[0][k], hist[1][k], hist[2][k], hist[3][k], hist[4][k]);
      f.step(am, 0.01f);
      peak = std::max(peak, f.shake());
    }
    CHECK(peak < 0.01f);
  }
  {  // Filter allein: eine einzelne stark abweichende Messung loest kein Schuetteln aus, ein Stoss von 100 ms schon
    imu::Calibration cal;
    cal.loaded = true;
    imu::Filter f(cal);
    float rest[3] = {0, 0, 1.0f}, bad[3] = {0, 0, 2.5f};
    for (int i = 0; i < 50; i++) f.step(rest, 0.01f);
    f.step(bad, 0.01f); f.step(bad, 0.01f);
    CHECK(f.shake() < 0.01f);
    for (int i = 0; i < 50; i++) f.step(rest, 0.01f);
    for (int i = 0; i < 10; i++) f.step(bad, 0.01f);
    CHECK(f.shake() > 0.5f);
  }
  printf("IMU-Rechnung in Ordnung\n");
  return 0;
}
