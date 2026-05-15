# Makefile for FileMonitor Kernel Module

# Module name
obj-m += fmonitor.o

# Source files
fmonitor-objs := fmonitor.o

# Kernel headers location
KERNEL_DIR ?= /lib/modules/$(shell uname -r)/build
KERNEL_SOURCE ?= /lib/modules/$(shell uname -r)/source

# Compiler flags
EXTRA_CFLAGS := -Wall -Wextra -O2

# Current directory
PWD := $(shell pwd)

.PHONY: all clean test_compile

all: build

build:
	@echo "Building FileMonitor kernel module..."
	$(MAKE) -C $(KERNEL_DIR) M=$(PWD) modules
	@mkdir -p bin
	@mv *.ko bin/ 2>/dev/null || true
	@echo "Build complete. Module in bin/"

clean:
	@echo "Cleaning build artifacts..."
	$(MAKE) -C $(KERNEL_DIR) M=$(PWD) clean
	@rm -rf bin/
	@echo "Clean complete"

install: build
	@echo "Installing module..."
	@sudo insmod bin/fmonitor.ko
	@echo "Module installed. Check with: lsmod | grep fmonitor"

uninstall:
	@echo "Uninstalling module..."
	@sudo rmmod fmonitor
	@echo "Module uninstalled"

test_compile:
	@echo "Testing compilation without full build..."
	gcc -Wall -Wextra -std=gnu99 -D__KERNEL__ -D__MODULE__ \
		-I$(KERNEL_SOURCE)/include \
		-I$(KERNEL_SOURCE)/arch/x86/include \
		-c fmonitor.c -o test.o 2>&1 | head -20 || true
	@rm -f test.o

help:
	@echo "FileMonitor Kernel Module Build System"
	@echo ""
	@echo "Targets:"
	@echo "  make build       - Compile the kernel module"
	@echo "  make clean       - Remove build artifacts"
	@echo "  make install     - Install module (requires sudo)"
	@echo "  make uninstall   - Uninstall module (requires sudo)"
	@echo "  make help        - Show this help message"
	@echo ""
	@echo "Example usage:"
	@echo "  make build"
	@echo "  sudo make install"
	@echo "  sudo chmod 644 /dev/fmonitor"
	@echo "  cat /dev/fmonitor"

.DEFAULT_GOAL := help
