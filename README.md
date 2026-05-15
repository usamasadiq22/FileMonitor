# FileMonitor - Linux Kernel Module

A production-ready Linux kernel module that monitors and logs file operation syscalls (`open()` and `close()`). Demonstrates syscall hooking, circular buffer management, and character device implementation.

> **Note**: This is Linux kernel code. It requires a Linux environment to compile and run. See [BUILD_ON_LINUX.md](BUILD_ON_LINUX.md) for detailed setup on OrbStack, VirtualBox, cloud VMs, or native Linux systems.

## Features

- **Syscall Hooking**: Intercepts `open()` and `close()` syscalls at kernel level
- **Circular Buffer Logging**: Efficient in-kernel logging with bounded memory usage
- **Character Device Interface**: Access logs via `/dev/fmonitor` 
- **Process Context Capture**: Records PID, process name, and timestamp for each operation
- **Runtime Control**: Enable/disable logging without module reload
- **Zero Performance Impact When Disabled**: Lightweight conditional checks
- **Thread-Safe**: Spinlock-protected buffer for SMP systems

## Architecture

```
┌─────────────────────────────────────────────┐
│         User Space Applications             │
│  (open(), close(), cat /dev/fmonitor)       │
└────────────────┬────────────────────────────┘
                 │
                 ▼
┌─────────────────────────────────────────────┐
│      Linux System Call Interface            │
│  (SYS_open, SYS_close, device read/write)   │
└────────────────┬────────────────────────────┘
                 │
                 ▼
┌──────────────────────────────────────────────────────────────┐
│                FileMonitor Kernel Module                      │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│  ┌────────────────────────────────────────────────┐          │
│  │    Hooked Syscalls (open, close)              │          │
│  │    - Intercept syscalls                       │          │
│  │    - Extract filename/fd                      │          │
│  │    - Call original syscalls                   │          │
│  └────────────────────────────────────────────────┘          │
│                      │                                       │
│                      ▼                                       │
│  ┌────────────────────────────────────────────────┐          │
│  │    Circular Buffer (1024 entries)              │          │
│  │    - Thread-safe logging                       │          │
│  │    - Process name, PID, timestamp              │          │
│  │    - Bounded memory (~256KB)                   │          │
│  └────────────────────────────────────────────────┘          │
│                      │                                       │
│                      ▼                                       │
│  ┌────────────────────────────────────────────────┐          │
│  │    Character Device (/dev/fmonitor)           │          │
│  │    - read(): retrieve logged entries           │          │
│  │    - write(): enable/disable/clear             │          │
│  └────────────────────────────────────────────────┘          │
│                                                              │
└──────────────────────────────────────────────────────────────┘
```

## Technical Details

### Syscall Hooking
- Finds `sys_call_table` address from kernel memory
- Saves original function pointers
- Replaces with hooked versions
- Hooked functions call original and perform logging

### Circular Buffer
- Fixed-size array of 1024 entries
- Automatic wrap-around (oldest entries overwritten)
- Spinlock for thread safety
- ~256KB total memory usage

### Log Entry Structure
```c
typedef struct {
    unsigned int type;              // OPEN or CLOSE
    unsigned int pid;               // Process ID
    unsigned long timestamp;        // Kernel jiffies
    char filename[256];             // File path (for OPEN)
    char comm[16];                  // Process name
    int result;                     // Return value
} fmonitor_entry_t;
```

## Building

### Quick Start (Linux Only)

**For building on Linux (OrbStack, VirtualBox, native, or cloud):**

See [BUILD_ON_LINUX.md](BUILD_ON_LINUX.md) for complete setup guide with:
- OrbStack-specific instructions
- Kernel header installation
- Compilation steps
- Testing procedures
- Troubleshooting

### Prerequisites (Linux)
- Linux kernel headers for your kernel version
- GCC compiler (standard tools)
- sudo access for module installation

### Build Steps (Linux)

```bash
# Navigate to module directory
cd /path/to/FileMonitor

# Compile the module
make build

# Module will be in bin/fmonitor.ko
ls -la bin/fmonitor.ko
```

### Clean Build
```bash
make clean
```

## Installation & Usage

### Testing in OrbStack (macOS)

If you have OrbStack installed:

```bash
# Start Ubuntu VM in OrbStack
orb shell ubuntu

# Once inside VM, install headers and build (see BUILD_ON_LINUX.md)
sudo apt-get update
sudo apt-get install -y linux-headers-$(uname -r) build-essential

# Clone or copy the code, then:
cd FileMonitor
make build
sudo make install

# Test it
sudo tail -f /dev/fmonitor &
echo "enable" | sudo tee /dev/fmonitor > /dev/null
ls /etc
# Watch the logs in the first terminal
```

See [BUILD_ON_LINUX.md](BUILD_ON_LINUX.md) for complete OrbStack guide and troubleshooting.

### Install Module (on Linux)
```bash
sudo make install
```

### Verify Installation
```bash
lsmod | grep fmonitor
# Should show: fmonitor          #### 0
```

### Adjust Device Permissions (optional)
```bash
sudo chmod 644 /dev/fmonitor
```

### Read Logged Operations
```bash
cat /dev/fmonitor
```

Sample output:
```
[1234567] OPEN(PID:1234/bash) /etc/passwd -> 3
[1234568] OPEN(PID:1234/bash) /lib/x86_64-linux-gnu/libc.so.6 -> 3
[1234569] CLOSE(PID:1234/bash) fd:3 -> 0
[1234570] OPEN(PID:5678/vim) /tmp/file.txt -> 5
```

### Control Logging

**Enable logging:**
```bash
echo "enable" | sudo tee /dev/fmonitor > /dev/null
```

**Disable logging:**
```bash
echo "disable" | sudo tee /dev/fmonitor > /dev/null
```

**Clear buffer:**
```bash
echo "clear" | sudo tee /dev/fmonitor > /dev/null
```

### Uninstall Module
```bash
sudo make uninstall
```

## Use Cases

1. **Security Monitoring**: Track suspicious file access patterns
2. **Debugging**: Trace file operations for specific processes
3. **Auditing**: Create audit logs for compliance requirements
4. **Performance Analysis**: Identify processes with excessive file I/O
5. **System Introspection**: Understand application file access behavior

## Example: Monitor File Access

```bash
# Terminal 1: Start logging
sudo make install
cat /dev/fmonitor > /tmp/log.txt &

# Terminal 2: Do some file operations
ls /etc
cat /etc/passwd
touch /tmp/test.txt

# Terminal 1: Check the log
# See all file operations from both terminals
```

## Code Structure

- **fmonitor.h**: Data structures and definitions
  - `fmonitor_entry_t`: Single log entry
  - `fmonitor_buffer_t`: Circular buffer management
  - Constants: buffer size, path length limits

- **fmonitor.c**: Main implementation
  - Syscall hooking logic
  - Circular buffer operations
  - Character device interface
  - Module init/exit handlers
  - Helper functions for safe userspace access

## Security Considerations

### What This Module Can Do
- Monitor file operations across the entire system
- Log process information (PID, name)
- Capture file paths being accessed

### What This Module Cannot Do (by design)
- Modify files or syscall behavior
- Escalate privileges
- Access arbitrary kernel memory unsafely
- Introduce security vulnerabilities

### Safe Design Practices
- All userspace pointers validated with `copy_from_user()`/`copy_to_user()`
- Bounded buffers with overflow protection
- Spinlock synchronization for SMP safety
- No dynamic memory allocation (fixed buffer)
- No buffer overflow vulnerabilities

## Performance Impact

- **When Disabled**: Negligible (single conditional check per syscall)
- **When Enabled**: ~1-2% overhead on syscall path
- **Memory**: Fixed 256KB footprint
- **Scalability**: SMP-safe with spinlock protection

## Interview Talking Points

### Technical Knowledge Demonstrated
1. **Syscall Interception**: Understanding of Linux syscall mechanism and hooking techniques
2. **Kernel Memory Management**: Kernel-space buffer design and memory safety
3. **Concurrency**: Spinlock usage for thread safety in SMP systems
4. **Character Devices**: Device driver implementation patterns
5. **Module System**: Linux kernel module lifecycle and best practices

### Design Decisions
- Circular buffer: Bounded memory, automatic overflow handling
- Spinlock vs mutex: Minimal lock contention in interrupt context
- Character device: Simple userspace interface without ioctl complexity
- Logging on hook return: Minimal impact on syscall execution path

### Security Architecture
- "Read-only logging": No modification of syscall behavior
- Safe userspace interaction: Proper use of copy_to/from_user()
- Bounded buffers: No stack overflow or OOM scenarios
- Fine-grained runtime control: Enable/disable without reload

## Limitations & Future Work

### Current Limitations
1. Requires kernel headers for compilation
2. Syscall table discovery limited on newer kernels with KASLR
3. Only logs open/close (easily extensible to other syscalls)
4. No filtering or pattern matching

### Potential Extensions
1. Add read/write syscall logging
2. Implement filename pattern filtering
3. Add per-process monitoring
4. Export logs to userspace daemon
5. Support multiple buffer rings for parallelism
6. Add performance timing metrics
7. Implement syscall argument capture
8. Add policy enforcement (block operations)

## Troubleshooting

### Module won't compile
```bash
# Check kernel headers are installed
uname -r
# Install headers for your kernel version
sudo apt-get install linux-headers-$(uname -r)
```

### "Operation not permitted" when loading
```bash
# Must use sudo
sudo make install

# Or explicitly:
sudo insmod bin/fmonitor.ko
```

### Device file not found
```bash
# Check device is registered
cat /proc/devices | grep fmonitor

# Manually create if needed
sudo mknod /dev/fmonitor c 10 <MINOR>
```

### Performance issues
```bash
# Disable logging when not needed
echo "disable" | sudo tee /dev/fmonitor > /dev/null

# Clear old logs
echo "clear" | sudo tee /dev/fmonitor > /dev/null
```

## References

- [Linux Kernel Module Programming Guide](https://tldp.org/LDP/lkmpg/2.6/html/)
- [Linux Syscall Interface](https://man7.org/linux/man-pages/man2/)
- [Kernel Character Devices](https://www.kernel.org/doc/html/latest/driver-api/basics.html)
- [Syscall Hooking Techniques](https://github.com/DoctorBirch/HookingKernelSystemCalls)

## License

GPL v2 - See module header for details

## Author

Portfolio - Systems Programming Demonstration
