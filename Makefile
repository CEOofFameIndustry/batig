CXXFLAGS ?= -O3 -Wall -Wextra -Wpedantic
PACKAGES = gtk+-3.0 gtk-layer-shell-0 libpulse-simple
batig: main.cpp physics.hpp draw.hpp audio.hpp
	$(CXX) -std=c++20 $(CXXFLAGS) main.cpp -o $@ -pthread $(shell pkg-config --cflags --libs $(PACKAGES))

test-batig: tests.cpp physics.hpp draw.hpp audio.hpp
	$(CXX) -std=c++20 $(CXXFLAGS) tests.cpp -o $@ $(shell pkg-config --cflags --libs cairo)

.PHONY: test install
test: test-batig
	./test-batig

install: batig
	install -Dm755 batig "$(HOME)/.local/bin/batig"
