CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -pedantic
PREFIX   ?= /usr/local

ifeq ($(OS),Windows_NT)
  EXE := .exe
endif

TARGET := build/ftree$(EXE)

all: $(TARGET)

$(TARGET): src/ftree.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -o $@ $<

install: $(TARGET)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/ftree$(EXE)

clean:
	rm -rf build

.PHONY: all install uninstall clean
