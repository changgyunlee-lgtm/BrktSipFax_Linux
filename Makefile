# Brooktrout SR140 SIP Fax Makefile for Rocky Linux 9.x
# Usage:
#   make              (32-bit hardened build, default - matches 32-bit Bostsrv)
#   make BITS=64      (64-bit hardened build)
#   make clean

CXX       ?= g++
TARGET     = tfax
SRCS       = tfax.cpp BrktFaxApi.cpp FaxSocketIf.cpp
OBJS       = $(SRCS:.cpp=.o)

# Brooktrout Boston SDK paths
BRKT_ROOT ?= /usr/sys/brooktrout/boston
GCC_VER   ?= 11.2
BITS      ?= 32

INCLUDES   = -I. \
             -I$(BRKT_ROOT)/bfv.api/inc \
             -I$(BRKT_ROOT)/driver/inc \
             -I$(BRKT_ROOT)/bsmi.api/inc

ifeq ($(BITS),32)
    ARCH_FLAGS = -m32
    LIB_DIR    = $(BRKT_ROOT)/bfv.api/linux/lib/$(GCC_VER)
    SYS_LIBDIR = /usr/lib
else
    ARCH_FLAGS = -m64
    LIB_DIR    = $(BRKT_ROOT)/bfv.api/linux/lib/$(GCC_VER)/64
    SYS_LIBDIR = /usr/lib64
endif

CXXFLAGS   = $(ARCH_FLAGS) -g -O2 \
             -DLINUX -DBFAX_THREADS -D_REENTRANT -D_FORTIFY_SOURCE=2 \
             -fstack-protector-strong \
             -Wall -Wformat -Wformat-security -Wno-write-strings -Wno-unused-variable -Wno-unused-but-set-variable \
             $(INCLUDES)

LDFLAGS    = $(ARCH_FLAGS) \
             -Wl,-z,relro,-z,now \
             -L$(LIB_DIR) -L$(SYS_LIBDIR) \
             -Wl,-rpath,$(LIB_DIR)

LIBS       = $(LIB_DIR)/bostlib_mt.so -lpthread -ldl -lm

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) -o $@ $(OBJS) $(LDFLAGS) $(LIBS)
	@echo "========================================="
	@echo " Build complete: ./$(TARGET) ($(BITS)-bit)"
	@echo "========================================="

%.o: %.cpp BrktFaxApi.h FaxSocketIf.h global_param.h linux_compat.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)
