CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O2 -Wall -I. -I$(CUDA_HOME)/include
LDLIBS   ?= -ldl -L$(CUDA_HOME)/lib64 -lcudart

RT_SRCS := \
	main.cpp \
	client/client.cpp \
	node/node.cpp \
	node/dag.cpp \
	node/registry.cpp \
	node/memory_coherence.cpp \
	runtime/executor.cpp \
  runtime/gpu_executor.cpp \
	runtime/supervisor.cpp \
	env_source.cpp \
	demo/vec/program.cpp \
	demo/reduce/program.cpp \
	demo/cholesky/program.cpp \
	demo/simple/program.cpp

OBJS := $(RT_SRCS:.cpp=.o)
DEPS := $(OBJS:.o=.d)

all: rt demo/vec/vec.so demo/cholesky/chol.so demo/reduce/red.so demo/simple/simple.so

rt: $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJS) $(LDLIBS)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

demo/vec/vec.so: demo/vec/env.cpp env_abi.h
	$(CXX) $(CXXFLAGS) -shared -fPIC -o $@ $<

demo/reduce/red.so: demo/reduce/env.cpp env_abi.h
	$(CXX) $(CXXFLAGS) -shared -fPIC -o $@ $<

demo/cholesky/chol.so: demo/cholesky/env.cpp env_abi.h
	$(CXX) $(CXXFLAGS) -shared -fPIC -o $@ $<

demo/simple/simple.so: demo/simple/env.cpp env_abi.h
	$(CXX) $(CXXFLAGS) -shared -fPIC -o $@ $<

-include $(DEPS)

clean:
	rm -f rt $(OBJS) $(DEPS)

.PHONY: all clean
