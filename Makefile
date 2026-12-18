CXXFLAGS ?= -std=c++17 -Wall -Wextra -Wpedantic

client: client.cpp protocol.cpp protocol.hpp socket.cpp socket.hpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -pthread $(LDFLAGS) -o $@ client.cpp protocol.cpp socket.cpp $(LDLIBS)