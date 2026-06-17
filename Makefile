CC = g++
CXXFLAGS = -std=c++17 -O2 -Iinclude -I.
SRCS = src/main.cpp

all: router_sim

router_sim: $(SRCS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o router_sim

clean:
	rm -f router_sim
