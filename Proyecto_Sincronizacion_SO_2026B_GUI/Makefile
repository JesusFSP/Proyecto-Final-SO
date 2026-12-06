CXX := g++
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wpedantic -pthread -Iinclude
BUILD_DIR := build

SRCS := src/CuentaBancaria.cpp \
        src/AuditorArchivo.cpp \
        src/GestorTransacciones.cpp \
        src/PanelSimulacion.cpp \
        src/ServidorWeb.cpp

OBJS := $(SRCS:src/%.cpp=$(BUILD_DIR)/%.o)

TARGET_SIM := $(BUILD_DIR)/sim_banco_so
TARGET_TEST := $(BUILD_DIR)/test_sincronizacion

.PHONY: all clean run test

all: $(TARGET_SIM) $(TARGET_TEST)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: src/%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/main.o: src/main.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/test_sincronizacion.o: tests/test_sincronizacion.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET_SIM): $(OBJS) $(BUILD_DIR)/main.o
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TARGET_TEST): $(OBJS) $(BUILD_DIR)/test_sincronizacion.o
	$(CXX) $(CXXFLAGS) $^ -o $@

run: $(TARGET_SIM)
	./$(TARGET_SIM)

test: $(TARGET_TEST)
	./$(TARGET_TEST)

clean:
	rm -rf $(BUILD_DIR)
