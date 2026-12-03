CXX ?= g++
CXXFLAGS ?= -O2 -std=c++14 -fPIC -Wall -Wextra -pthread -I.
QT_CFLAGS := $(shell pkg-config --cflags Qt5Widgets)
QT_LIBS := $(shell pkg-config --libs Qt5Widgets)

SRC = main.cpp \
      core/appstate.cpp \
      core/loadware_service.cpp \
      control/controlserver.cpp \
      ui/pages.cpp \
      ui/hmiwindow.cpp

HEADERS = core/types.h core/appstate.h core/loadware_service.h \
          control/controlserver.h ui/painter.h ui/pages.h ui/hmiwindow.h

all: mr-hmi-qt

mr-hmi-qt: $(SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(QT_CFLAGS) -o $@ $(SRC) $(QT_LIBS) -lpthread

clean:
	rm -f mr-hmi-qt

.PHONY: all clean
