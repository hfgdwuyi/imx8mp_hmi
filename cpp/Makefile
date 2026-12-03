CXX ?= g++
CXXFLAGS ?= -O2 -std=c++14 -Wall -Wextra -pthread -I/usr/include/freetype2
LDLIBS = -lfreetype -ljpeg -lpthread

all: mr-hmi-cpp

mr-hmi-cpp: main.cpp
	$(CXX) $(CXXFLAGS) -o $@ $< $(LDLIBS)

clean:
	rm -f mr-hmi-cpp

.PHONY: all clean
