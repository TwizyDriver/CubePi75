# Aufbau auf dem Raspberry Pi:
#   git clone https://github.com/hzeller/rpi-rgb-led-matrix ~/rpi-rgb-led-matrix && make -C ~/rpi-rgb-led-matrix/lib -j4
#   make -j4        (dauert auf dem Pi 3B einige Minuten, es sind ca. 25 Quelldateien)
#   sudo ./pi_cube
RGB_LIB ?= $(HOME)/rpi-rgb-led-matrix
CXX ?= g++
# OpenGL-Weg (--gl): GL=0 baut ohne. Auf dem Pi: sudo apt install libegl-dev libgles-dev
GL ?= 1
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter
ANIM = anim/anim.cpp anim/geom.cpp anim/sand.cpp anim/effects.cpp anim/patterns.cpp anim/life.cpp anim/skin.cpp anim/toys.cpp anim/motion_sim.cpp \
       anim/audio.cpp anim/energy.cpp anim/viz.cpp anim/musicfx.cpp anim/bildmotion.cpp anim/walk.cpp anim/nature.cpp anim/games.cpp anim/xmas.cpp anim/clockviz.cpp anim/world.cpp \
       anim/art.cpp anim/scenes.cpp anim/scenes2.cpp anim/arcade.cpp anim/cells.cpp anim/draw.cpp anim/rubik.cpp anim/circuit.cpp anim/shuffle.cpp anim/sport.cpp anim/pacman.cpp anim/holo.cpp anim/eyecatch.cpp anim/cosmos.cpp anim/gen.cpp anim/dust.cpp anim/startlogo.cpp anim/version.cpp anim/fwprogress.cpp anim/fwstatus.cpp anim/gifdec.cpp anim/bild.cpp anim/bildweb.cpp anim/netweather.cpp anim/livecfg.cpp anim/liveweb.cpp anim/alarm.cpp anim/timerviz.cpp anim/alarmweb.cpp anim/haapi.cpp anim/registry.cpp anim/webctl.cpp anim/pad.cpp anim/hexagon.cpp
OBJ = $(ANIM:anim/%.cpp=obj/%.o)
# Aendert sich ein Header, werden alle Objektdateien neu gebaut (sonst bleiben Objekte mit altem Klassenaufbau stehen und stuerzen ab)
HDRS = $(wildcard anim/*.h)
ifeq ($(GL),1)
GLFLAGS = -DPI_GL
GLOBJ = obj/gl_cube.o obj/gl_geo.o
GLLIBS = -lEGL -lGLESv2
all: gl_test
endif

all: pi_cube test_map

obj/%.o: anim/%.cpp $(HDRS) | obj
	$(CXX) $(CXXFLAGS) -Ianim -c -o $@ $<
obj/pi_audio.o: pi_audio.cpp pi_audio.h $(HDRS) | obj
	$(CXX) $(CXXFLAGS) -Ianim -c -o $@ pi_audio.cpp
obj/pi_test.o: pi_test.cpp pi_test.h $(HDRS) | obj
	$(CXX) $(CXXFLAGS) -Ianim -c -o $@ pi_test.cpp
obj/pi_web.o: pi_web.cpp pi_web.h web_page.h wifi_page.h fw_page.h web_logo.h $(HDRS) | obj
	$(CXX) $(CXXFLAGS) -Ianim -c -o $@ pi_web.cpp
obj/pi_cube.o: pi_cube.cpp pi_audio.h copy_pool.h imu.h pi_pad.h pi_map.h pi_layout.h gl_cube.h pi_web.h $(HDRS) | obj
	$(CXX) $(CXXFLAGS) $(GLFLAGS) -Ianim -I$(RGB_LIB)/include -c -o $@ pi_cube.cpp
obj:
	mkdir -p obj
obj/gl_cube.o: gl_cube.cpp gl_cube.h gl_geo.h glyph_data.h $(HDRS) | obj
	$(CXX) $(CXXFLAGS) -Ianim -c -o $@ gl_cube.cpp
obj/gl_geo.o: gl_geo.cpp gl_geo.h $(HDRS) | obj
	$(CXX) $(CXXFLAGS) -Ianim -c -o $@ gl_geo.cpp
pi_cube: obj/pi_cube.o obj/pi_web.o obj/pi_audio.o obj/pi_test.o $(OBJ) $(GLOBJ)
	$(CXX) -o $@ $^ -L$(RGB_LIB)/lib -lrgbmatrix $(GLLIBS) -lrt -lm -lpthread
gl_test: gl_test.cpp $(GLOBJ) $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ gl_test.cpp $(GLOBJ) $(OBJ) $(GLLIBS) -lm -lpthread
test_web: test_web.cpp pi_web.cpp pi_web.h web_page.h wifi_page.h fw_page.h web_logo.h $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_web.cpp pi_web.cpp $(OBJ) -lm -lpthread
test_pattern: test_pattern.cpp pi_test.cpp pi_test.h $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_pattern.cpp pi_test.cpp $(OBJ) -lm -lpthread
test_geo: test_geo.cpp gl_geo.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_geo.cpp gl_geo.cpp $(OBJ) -lm -lpthread
test_fw: test_fw.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_fw.cpp $(OBJ) -lm -lpthread
test_map: test_map.cpp pi_map.h
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_map.cpp
test_copy: test_copy.cpp copy_pool.h pi_map.h $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_copy.cpp $(OBJ) -lm -lpthread
test_sand: test_sand.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_sand.cpp $(OBJ) -lm -lpthread
test_pacman: test_pacman.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_pacman.cpp $(OBJ) -lm -lpthread
test_holo: test_holo.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_holo.cpp $(OBJ) -lm -lpthread
test_eye: test_eye.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_eye.cpp $(OBJ) -lm -lpthread
test_cosmos: test_cosmos.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_cosmos.cpp $(OBJ) -lm -lpthread
test_gen: test_gen.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_gen.cpp $(OBJ) -lm -lpthread
test_audio: test_audio.cpp pi_audio.cpp pi_audio.h $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_audio.cpp pi_audio.cpp $(OBJ) -lm -lpthread
test_dust: test_dust.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_dust.cpp $(OBJ) -lm -lpthread
test_ring: test_ring.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_ring.cpp $(OBJ) -lm -lpthread
test_musicfx: test_musicfx.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_musicfx.cpp $(OBJ) -lm -lpthread

test_ha: test_ha.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_ha.cpp $(OBJ) -lm -lpthread

test_alarm: test_alarm.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_alarm.cpp $(OBJ) -lm -lpthread
test_clockviz: test_clockviz.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_clockviz.cpp $(OBJ) -lm -lpthread
test_scenes: test_scenes.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -I. -o $@ test_scenes.cpp $(OBJ) -lm -lpthread
test_netweather: test_netweather.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_netweather.cpp $(OBJ) -lm -lpthread
test_bildmotion: test_bildmotion.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_bildmotion.cpp $(OBJ) -lm -lpthread

test_startlogo: test_startlogo.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_startlogo.cpp $(OBJ) -lm -lpthread
test_bild: test_bild.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_bild.cpp $(OBJ) -lm -lpthread
test_imu: test_imu.cpp imu.h
	$(CXX) $(CXXFLAGS) -o $@ test_imu.cpp -lpthread
test_pad: test_pad.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Ianim -o $@ test_pad.cpp $(OBJ) -lm -lpthread
test: test_fw test_map test_geo test_web test_pattern test_copy test_imu test_sand test_pacman test_holo test_eye test_cosmos test_gen test_dust test_ring test_musicfx test_bildmotion test_netweather test_clockviz test_scenes test_alarm test_ha test_startlogo test_bild test_audio test_pad
	./test_fw
	bash -n cube-update.sh
	bash -n make_firmware.sh
	bash ./test_update.sh
	./test_map
	./test_imu
	./test_sand
	./test_pacman
	./test_holo
	./test_eye
	./test_cosmos
	./test_gen
	./test_dust
	./test_ring
	./test_musicfx
	./test_bildmotion
	./test_netweather
	./test_clockviz
	./test_scenes
	./test_alarm
	./test_ha
	./test_startlogo
	./test_bild
	./test_audio
	./test_pad
	./test_copy
	./test_geo
	./test_web
	./test_pattern
clean:
	rm -rf obj pi_cube test_alarm test_map test_geo test_web test_pattern test_copy test_imu test_sand test_pacman test_holo test_eye test_cosmos test_gen test_dust test_ring test_musicfx test_bildmotion test_netweather test_clockviz test_ha test_startlogo test_bild test_audio test_pad test_scenes gl_test
