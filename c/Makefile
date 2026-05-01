CC = gcc
RM = rm -f
PKG_CONFIG ?= pkg-config

LIBUSB_CFLAGS := $(shell $(PKG_CONFIG) --cflags libusb-1.0)
LIBUSB_LIBS   := $(shell $(PKG_CONFIG) --libs libusb-1.0)

CFLAGS  ?= -O3
CFLAGS  += $(LIBUSB_CFLAGS)
LDLIBS  += $(LIBUSB_LIBS)

TARGETS = demo

all: $(TARGETS)

demo: demo.o niusb6501.o
	$(CC) -o $@ $+ $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -o $@ -c $<

clean:
	$(RM) *.o $(TARGETS)

.PHONY: all clean
