CXX := g++
CXXFLAGS := -std=c++11 -g -Wall -Wextra -pedantic

TARGET := filesystem
SRC_DIR := untitled folder
SOURCES := "main (3).cpp" disk.cpp inode.cpp fileSystem.cpp

.PHONY: all clean run

all: $(TARGET)

$(TARGET):
	cd '$(SRC_DIR)' && $(CXX) $(CXXFLAGS) $(SOURCES) -o ../$(TARGET)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET) disk1.bin
