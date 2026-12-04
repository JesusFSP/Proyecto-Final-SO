CXX = g++
CXXFLAGS = -std=c++20 -O2 -Wall -Wextra -pthread
TARGET = sim_banco_so
SRCS = main.cpp CuentaBancaria.cpp AuditorArchivo.cpp GestorTransacciones.cpp
OBJS = $(SRCS:.cpp=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(OBJS)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

run: all
	./$(TARGET)

clean:
	rm -f $(OBJS) $(TARGET) auditoria_transacciones.csv resultados_saldos.csv

.PHONY: all run clean
