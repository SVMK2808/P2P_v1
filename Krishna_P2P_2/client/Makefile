# Compiler and flags
CXX = g++
CXXFLAGS = -Wall -g -Iinclude -std=c++17 -pthread

# Directories
SRC_DIR = src
OBJ_DIR = obj
BIN_DIR = .

# Executable name
TARGET = $(BIN_DIR)/client

# All .cpp files in SRC_DIR
SRCS = $(wildcard $(SRC_DIR)/*.cpp)

# Convert src/*.cpp to obj/*.o
OBJS = $(patsubst $(SRC_DIR)/%.cpp, $(OBJ_DIR)/%.o, $(SRCS))

# Main file
MAIN = client.cpp
MAIN_OBJ = $(OBJ_DIR)/clientMain.o

# Default rule
all: $(TARGET)

# Link object files into executable
$(TARGET): $(OBJS) $(MAIN_OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^

# Compile .cpp files into .o files in obj/
$(OBJ_DIR)/%.o: $(SRC_DIR)/%.cpp | $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Compile client.cpp into obj/
$(OBJ_DIR)/clientMain.o: $(MAIN) | $(OBJ_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Create obj/ directory if it doesn't exist
$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

# Clean up build files
clean:
	rm -rf $(OBJ_DIR)/*.o $(TARGET)

.PHONY: all clean
