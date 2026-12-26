#include "registry.h"

#include <cstring>

#include "nature.h"
#include "sand.h"
#include "pacman.h"
#include "holo.h"
#include "eyecatch.h"
#include "cosmos.h"
#include "gen.h"
#include "dust.h"
#include "startlogo.h"
#include "bild.h"
#include "viz.h"
#include "musicfx.h"
#include "effects.h"
#include "life.h"
#include "patterns.h"
#include "toys.h"
#if __has_include("games.h")
#include "games.h"
#define HAVE_GAMES 1
#endif
#if __has_include("xmas.h")
#include "xmas.h"
#define HAVE_XMAS 1
#endif
#if __has_include("clockviz.h")
#include "clockviz.h"
#define HAVE_CLOCKVIZ 1
#endif

#if __has_include("timerviz.h")
#include "timerviz.h"
#define HAVE_TIMERVIZ 1
#endif

#if __has_include("rubik.h")
#include "rubik.h"
#define HAVE_RUBIK 1
#endif
#if __has_include("circuit.h")
#include "circuit.h"
#define HAVE_CIRCUIT 1
#endif

#if __has_include("shuffle.h")
#include "shuffle.h"
#include <vector>
#define HAVE_SHUFFLE 1
#endif
#if __has_include("art.h")
#include "art.h"
#define HAVE_ART 1
#endif
#if __has_include("arcade.h")
#include "arcade.h"
#define HAVE_ARCADE 1
#endif
#if __has_include("scenes.h")
#include "scenes.h"
#include "scenes2.h"
#define HAVE_SCENES 1
#endif
#if __has_include("cells.h")
#include "cells.h"
#define HAVE_CELLS 1
#endif
#if __has_include("draw.h")
#include "draw.h"
#define HAVE_DRAW 1
#endif
#if __has_include("sport.h")
#include "sport.h"
#define HAVE_SPORT 1
#endif

namespace cube {

#ifdef HAVE_SHUFFLE
// Zufallsmodus fuer den PC: besitzt seine Animationen selbst
class ShuffleAll : public Shuffle {
 public:
  explicit ShuffleAll(const CubeLayout &l) : Shuffle(11) {
    static const char *names[] = {"seifenblase", "marmor", "kaleidoskop", "moire", "chladni", "zyklisch", "gehirn", "hodgepodge", "sandhaufen", "buntglas",
                                  "spirograph", "attraktor", "rauch", "tesserakt", "zauberwuerfel", "schaltkreis", "stroemung", "galaxie", "wellen"};
    for (const char *n : names) {
      auto a = make_by_name(n, l);
      if (a) { add(a.get()); own_.push_back(std::move(a)); }
    }
  }

 private:
  std::vector<std::unique_ptr<Animation>> own_;
};
#endif

std::unique_ptr<Animation> make_by_name(const char *n, const CubeLayout &l) {
  auto is = [&](const char *s) { return std::strcmp(n, s) == 0; };
  if (is("zufallsfarben")) return std::make_unique<RandomColors>(7);
  if (is("sand")) return std::make_unique<Sand>(l, 7);
  if (is("hologramm")) return std::make_unique<HoloEarth>(l, 7);
  if (is("holoformen")) return std::make_unique<HoloShapes>(l, 7);
  if (is("holoraster")) return std::make_unique<HoloGrid>(l, 7);
  if (is("plasmakugel")) return std::make_unique<PlasmaBall>(l, 7);
  if (is("schwarzesloch")) return std::make_unique<BlackHole>(l, 7);
  if (is("supernova")) return std::make_unique<Supernova>(l, 7);
  if (is("planet")) return std::make_unique<Planet>(l, 7);
  if (is("sternschnuppen")) return std::make_unique<Meteors>(l, 7);
  if (is("reaktion")) return std::make_unique<Reaction>(l, 7);
  if (is("lorenz")) return std::make_unique<Lorenz>(l, 7);
  if (is("voronoi")) return std::make_unique<Voronoi>(l, 7);
  if (is("glasfaser")) return std::make_unique<FiberNet>(l, 7);
  if (is("reaktorkern")) return std::make_unique<ReactorCore>(l, 7);
  if (is("musik")) return std::make_unique<MusicViz>(l);
  if (is("musikkreis")) return std::make_unique<MusicRing>(l);
  if (is("musikschock")) return std::make_unique<MusicShock>(l);
  if (is("musikfall")) return std::make_unique<MusicFall>(l);
  if (is("musikfluessig")) return std::make_unique<MusicLiquid>(l);
  if (is("musikwarp")) return std::make_unique<MusicWarp>(l);
  if (is("musikmandala")) return std::make_unique<MusicMandala>(l);
  if (is("musikfeuerwerk")) return std::make_unique<MusicBurst>(l);
  if (is("musikbass")) return std::make_unique<MusicBass>(l);
  if (is("musikplasma")) return std::make_unique<MusicPlasma>(l);
  if (is("musikleben")) return std::make_unique<MusicLife>(l);
  if (is("musikwelle")) return std::make_unique<MusicScope>(l);
  if (is("sternenstaub")) return std::make_unique<StarDust>(l, 7);
  if (is("startlogo")) return std::make_unique<StartLogo>(l);
  if (is("bild")) return std::make_unique<bild::BildAnim>(l);
  if (is("aurora")) return std::make_unique<Aurora>(l, 7);
  if (is("auge")) return std::make_unique<Eye>(l, 7);
  if (is("pacman")) return std::make_unique<Pacman>(l, 7, 7);          // drei obere Flaechen
  if (is("pacmanunten")) return std::make_unique<Pacman>(l, 7, 56);    // drei untere Flaechen
  if (is("pacman6")) return std::make_unique<Pacman>(l, 7, 63);        // alle sechs Flaechen
  if (is("sandflach")) return std::make_unique<Sand>(l, 7, 600, false);  // ohne Emblem: flache Fuellung wie Wasser
  if (is("regen")) return std::make_unique<MatrixRain>(l, 7);
  if (is("feuer")) return std::make_unique<Fire>(l, 7);
  if (is("feuerwerk")) return std::make_unique<Fireworks>(l, 7);
  if (is("muster")) return std::make_unique<Patterns>(l, 7);
  if (is("physarum")) return std::make_unique<Physarum>(l, 7);
  if (is("lenia")) return std::make_unique<Lenia>(l, 7);
  if (is("kuramoto")) return std::make_unique<Kuramoto>(l, 7);
  if (is("korallen")) return std::make_unique<Coral>(l, 7);
  if (is("blitze")) return std::make_unique<Lightning>(l, 7);
  if (is("wasser")) return std::make_unique<Water>(l, 7);
  if (is("murmeln")) return std::make_unique<Marbles>(l, 7);
  if (is("schlange")) return std::make_unique<Snake>(l, 7);
  if (is("schwarm")) return std::make_unique<Boids>(l, 7);
  if (is("stroemung")) return std::make_unique<Flow>(l, 7);
  if (is("gluehwuermchen")) return std::make_unique<Fireflies>(l, 7);
  if (is("galaxie")) return std::make_unique<Galaxy>(l, 7);
  if (is("wellen")) return std::make_unique<Ripples>(l, 7);
#ifdef HAVE_GAMES
  if (is("tron")) return std::make_unique<Tron>(l, 7);
  if (is("ameise")) return std::make_unique<Ants>(l, 7);
  if (is("flummis")) return std::make_unique<Bouncers>(l, 7);
  if (is("leben")) return std::make_unique<ConwayLife>(l, 7);
#endif
#ifdef HAVE_XMAS
  if (is("schnee")) return std::make_unique<Snowfall>(l, 7);
  if (is("lichterkette")) return std::make_unique<FairyLights>(l, 7);
  if (is("sterne")) return std::make_unique<Starfield>(l, 7);
  if (is("zuckerstange")) return std::make_unique<CandyCane>(l, 7);
#endif
#ifdef HAVE_CLOCKVIZ
  if (is("digitaluhr")) return std::make_unique<DigitalClock>(l);
  if (is("ringuhr")) return std::make_unique<RingClock>(l);
  if (is("wetter")) return std::make_unique<WeatherViz>(l, 7);
  if (is("messwerte")) return std::make_unique<Gauges>(l);
#endif
#ifdef HAVE_TIMERVIZ
  if (is("sanduhr")) return std::make_unique<SandGlass>(l, 7);
  if (is("timer")) return std::make_unique<TimerViz>(l);
#endif
#ifdef HAVE_ART
  if (is("seifenblase")) return std::make_unique<Soap>(l, 7);
  if (is("marmor")) return std::make_unique<Marble>(l, 7);
  if (is("kaleidoskop")) return std::make_unique<Kaleido>(l, 7);
  if (is("moire")) return std::make_unique<Moire>(l, 7);
  if (is("chladni")) return std::make_unique<Chladni>(l, 7);
#endif
#ifdef HAVE_ARCADE
  if (is("tetris")) return std::make_unique<Tetris>(l, 7);
  if (is("pong")) return std::make_unique<Pong>(l, 7);
#endif
#ifdef HAVE_SCENES
  if (is("kantenlauf")) return std::make_unique<EdgeRun>(l, 7);
  if (is("wuerfeln")) return std::make_unique<DiceRoll>(l, 7);
  if (is("tageshimmel")) return std::make_unique<SkyScene>(l, 7, false);
  if (is("wetterszene")) return std::make_unique<SkyScene>(l, 7, true);
  if (is("kamin")) return std::make_unique<Hearth>(l, 7);
  if (is("unterwasser")) return std::make_unique<Aquarium>(l, 7);
  if (is("fraktal")) return std::make_unique<JuliaSphere>(l, 7);
#endif
#ifdef HAVE_CELLS
  if (is("zyklisch")) return std::make_unique<CyclicCA>(l, 7);
  if (is("gehirn")) return std::make_unique<BriansBrain>(l, 7);
  if (is("hodgepodge")) return std::make_unique<Hodgepodge>(l, 7);
  if (is("sandhaufen")) return std::make_unique<Sandpile>(l, 7);
  if (is("buntglas")) return std::make_unique<StainedGlass>(l, 7);
#endif
#ifdef HAVE_RUBIK
  if (is("zauberwuerfel")) return std::make_unique<Rubik>(l, 7);
#endif
#ifdef HAVE_CIRCUIT
  if (is("schaltkreis")) return std::make_unique<Circuit>(l, 7);
#endif
#ifdef HAVE_SHUFFLE
  if (is("zufall")) return std::make_unique<ShuffleAll>(l);
#endif
#ifdef HAVE_SPORT
  if (is("stadion")) return std::make_unique<SportShow>(l, 7);
#endif
#ifdef HAVE_DRAW
  if (is("spirograph")) return std::make_unique<Spirograph>(l, 7);
  if (is("attraktor")) return std::make_unique<Attractor>(l, 7);
  if (is("rauch")) return std::make_unique<Smoke>(l, 7);
  if (is("tesserakt")) return std::make_unique<Tesseract>(l, 7);
#endif
  return nullptr;
}

bool is_game_name(const std::string &name) {
  static const char *const kGames[] = {"pacman", "pacmanunten", "pacman6", "schlange", "tron", "zauberwuerfel", "wuerfeln", "tetris", "pong"};
  for (const char *g : kGames)
    if (name == g) return true;
  return false;
}

}  // namespace cube
