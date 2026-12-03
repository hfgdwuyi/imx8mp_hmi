CXX ?= g++
CXXFLAGS ?= -O2 -std=c++14 -fPIC -Wall -Wextra -pthread
QT_CFLAGS := $(shell pkg-config --cflags Qt5Widgets)
QT_LIBS := $(shell pkg-config --libs Qt5Widgets)

all: mr-hmi-qt

mr-hmi-qt: main.cpp
	$(CXX) $(CXXFLAGS) $(QT_CFLAGS) -o $@ $< $(QT_LIBS) -lpthread

clean:
	rm -f mr-hmi-qt

.PHONY: all clean
