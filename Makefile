CXXFLAGS ?= -O2
CFLAGS ?= -O2
VTERM ?= $(wildcard build/libvterm-0.3.3)
DBCLIENT ?= ./bin/dbclient
PKGS = sdl2 SDL2_ttf
FLAGS = -std=c++17 -Wall -Wextra -DDBCLIENT='"$(DBCLIENT)"' $(shell pkg-config --cflags $(PKGS))
LIBS = $(shell pkg-config --libs $(PKGS)) -lutil
HEADERS = src/session.h src/recent.h src/skyline.h
ifneq ($(strip $(VTERM)),)
FLAGS += -I$(VTERM)/include
OBJS = $(patsubst $(VTERM)/src/%.c,build/vt-%.o,$(wildcard $(VTERM)/src/*.c))
else
PKGS += vterm
endif

.PHONY: all check
all: build/rgdsssh build/ssh-test

build:
	mkdir -p $@

build/vt-%.o: $(VTERM)/src/%.c | build
	$(CC) $(CFLAGS) -I$(VTERM)/include -c $< -o $@

build/rgdsssh: src/main.cpp $(HEADERS) $(OBJS) | build
	$(CXX) $(CXXFLAGS) $(FLAGS) $(LDFLAGS) $< $(OBJS) $(LIBS) -o $@

build/ssh-test: src/test.cpp src/main.cpp $(HEADERS) $(OBJS) | build
	$(CXX) $(CXXFLAGS) $(FLAGS) $(LDFLAGS) $< $(OBJS) $(LIBS) -o $@

UI_FONT ?= /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
check: all
	cd build && ./ssh-test "$(abspath $(UI_FONT))" ../fonts/JetBrainsMono-Medium.ttf
