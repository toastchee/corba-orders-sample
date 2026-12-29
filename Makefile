# Builds the sample against the TAO in ../tao. Override with: make TAO_HOME=/path
TAO_HOME ?= $(abspath ../tao)
export ACE_ROOT := $(TAO_HOME)
export TAO_ROOT := $(TAO_HOME)/TAO

CXX      := clang++
CXXFLAGS := -std=c++17 -O1 -g -Wall -D__ACE_INLINE__ -DACE_HAS_CUSTOM_EXPORT_MACROS=0 \
            -Ibuild -Isrc -isystem $(ACE_ROOT) -isystem $(TAO_ROOT) -isystem $(TAO_ROOT)/orbsvcs
LDFLAGS  := -L$(ACE_ROOT)/lib -Wl,-rpath,$(ACE_ROOT)/lib
LDLIBS   := -lTAO_CosNaming -lTAO_PortableServer -lTAO_AnyTypeCode -lTAO -lACE

PROGRAMS := bin/inventory_server bin/order_server bin/client
IDL_OBJS := build/OrdersC.o build/OrdersS.o

all: $(PROGRAMS)

bin/%: build/%.o $(IDL_OBJS)
	@mkdir -p bin
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

# The IDL compiler writes OrdersC.* (caller side) and OrdersS.* (server side).
build/idl.stamp: idl/Orders.idl
	@mkdir -p build
	$(ACE_ROOT)/bin/tao_idl -g $(ACE_ROOT)/bin/ace_gperf -o build $<
	@touch $@

build/OrdersC.o build/OrdersS.o: build/%.o: build/idl.stamp
	$(CXX) $(CXXFLAGS) -c build/$*.cpp -o $@

build/%.o: src/%.cpp src/common.h build/idl.stamp
	$(CXX) $(CXXFLAGS) -c $< -o $@

test: all
	./test.sh

clean:
	rm -rf build bin

.PHONY: all test clean
.SECONDARY:
