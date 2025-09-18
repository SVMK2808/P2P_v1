# Compiler and flags
CXX = g++
CXXFLAGS = -std=c++17 -Wall -pthread -Iinclude

# Directories
SRC_DIR = src
OBJ_DIR = obj

# Sources and objects
SRCS = $(SRC_DIR)/PeerInfo.cpp \
       $(SRC_DIR)/TrackerDatabase.cpp \
       $(SRC_DIR)/TrackerServer.cpp \
       $(SRC_DIR)/TrackerSync.cpp \
       tracker.cpp

OBJS = $(SRCS:%.cpp=$(OBJ_DIR)/%.o)

# Output binary
TARGET = tracker

# Default target
all: $(TARGET)

# Link
$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

# Compile each .cpp into .o
$(OBJ_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Clean up
clean:
	rm -rf $(OBJ_DIR) $(TARGET)
