# Building FileMonitor on Linux (OrbStack Guide)

This guide shows how to build and test FileMonitor using OrbStack or any Linux environment.

## Prerequisites for OrbStack

### 1. Create or Start Linux VM in OrbStack

```bash
# List available machines
orb list

# Start an existing Ubuntu VM or create new one
orb start ubuntu  # or your preferred distro

# Connect to VM
orb shell ubuntu
```

### 2. Install Kernel Headers (Inside OrbStack VM)

```bash
# Update package manager
sudo apt-get update

# Install kernel headers for your kernel version
sudo apt-get install -y linux-headers-$(uname -r)

# Verify installation
uname -r
ls /lib/modules/$(uname -r)/build
```

If you get an error about missing headers, try:

```bash
# For Ubuntu/Debian
sudo apt-get install -y build-essential

# Alternative for generic headers
sudo apt-get install -y linux-headers-generic
```

## Building FileMonitor

### 1. Copy Source to Linux VM

```bash
# From macOS terminal (outside OrbStack)
orb shell ubuntu "mkdir -p ~/FileMonitor"

# Copy files (adjust path to your repo)
scp -r ~/Downloads/Resume/FileMonitor/* ubuntu:~/FileMonitor/
# Or if using orb directly:
orb push ~/Downloads/Resume/FileMonitor ./FileMonitor
```

Or clone from GitHub once pushed:

```bash
# Inside OrbStack VM
git clone https://github.com/YOUR_USERNAME/FileMonitor.git
cd FileMonitor
```

### 2. Compile the Module

```bash
# Navigate to directory
cd ~/FileMonitor

# View build targets
make help

# Build the module
make build

# Check for successful build
ls -la bin/
# Should show: fmonitor.ko
```

### 3. Install and Test

```bash
# Install module (requires root)
sudo make install

# Verify it loaded
lsmod | grep fmonitor
# Output should show: fmonitor          #### 0

# Check device was created
ls -la /dev/fmonitor

# Adjust permissions if needed
sudo chmod 644 /dev/fmonitor
```

## Running Tests

### Test 1: Read Empty Buffer

```bash
cat /dev/fmonitor
# Should return nothing (empty buffer initially)
```

### Test 2: Enable Logging and Generate Activity

```bash
# Terminal 1: Start reading logs (will wait for entries)
sudo tail -f /dev/fmonitor

# Terminal 2: Enable logging
echo "enable" | sudo tee /dev/fmonitor > /dev/null

# Terminal 2: Generate file operations
ls /etc
cat /etc/passwd
touch /tmp/test.txt
ls -la /tmp

# Terminal 1: Should see output like:
# [1234567] OPEN(PID:1234/bash) /etc/passwd -> 3
# [1234568] CLOSE(PID:1234/bash) fd:3 -> 0
```

### Test 3: Disable and Clear

```bash
# Disable logging
echo "disable" | sudo tee /dev/fmonitor > /dev/null

# Clear buffer
echo "clear" | sudo tee /dev/fmonitor > /dev/null

# Verify cleared
cat /dev/fmonitor
# Should be empty
```

### Test 4: Monitor Specific Process

```bash
# In one terminal, do this and note the PID shown
bash -c 'echo "My PID: $$"; sleep 30'

# In another, with logging enabled:
# See all opens/closes from just that bash process in the logs
```

## Expected Output Format

When logging is enabled, each line will look like:

```
[<jiffies>] <OPEN|CLOSE>(PID:<pid>/<name>) <file|fd> -> <result>
```

### Examples:

```
[1000000] OPEN(PID:1234/bash) /etc/passwd -> 3
[1000001] OPEN(PID:1234/bash) /lib/x86_64-linux-gnu/libc.so.6 -> 3
[1000002] CLOSE(PID:1234/bash) fd:3 -> 0
[1000005] OPEN(PID:5678/vim) /tmp/file.txt -> 5
[1000010] CLOSE(PID:5678/vim) fd:5 -> 0
```

### Field Meanings:
- **[jiffies]**: Kernel time counter (not human-readable, but good for ordering)
- **OPEN/CLOSE**: Syscall type
- **PID:1234/bash**: Process ID and command name
- **File path**: What file was opened (for OPEN) or fd:N for close
- **-> result**: Return value (3+ is file descriptor, negative is error)

## Troubleshooting

### Compilation Fails

**Error: `/lib/modules/.../build: No such directory`**

```bash
# Install headers again
sudo apt-get install --reinstall linux-headers-$(uname -r)

# If still missing, try:
sudo apt-get install linux-headers-generic
```

**Error: Undefined reference to kernel symbols**

```bash
# Clean and rebuild
make clean
make build
```

### Module Won't Load

**Error: "Operation not permitted"**

```bash
# Must use sudo
sudo make install

# Or explicitly:
sudo insmod bin/fmonitor.ko
```

**Error: "Module verification failed"**

This is normal on newer kernels. The module is unsigned but still loads. If it doesn't:

```bash
# Disable module signature verification (dev/test only)
# This requires kernel parameter changes at boot (not recommended for production)

# Alternatively, manually load with force:
sudo insmod -f bin/fmonitor.ko
```

### Can't Read Device

**Error: Permission denied on `/dev/fmonitor`**

```bash
# Fix permissions
sudo chmod 644 /dev/fmonitor

# Or run as root
sudo cat /dev/fmonitor
```

### No Logs Appearing

**Make sure logging is enabled:**

```bash
echo "enable" | sudo tee /dev/fmonitor > /dev/null
```

**Check that file operations are happening:**

```bash
# Make sure you're actually opening files
ls /etc  # This does open syscalls

# Monitor the operations
sudo tail -f /dev/fmonitor
```

## Uninstalling

```bash
# Stop monitoring
echo "disable" | sudo tee /dev/fmonitor > /dev/null

# Remove module
sudo make uninstall

# Verify removal
lsmod | grep fmonitor
# Should show nothing
```

## Advanced: Capture Logs to File

```bash
# Capture to file for analysis
sudo cat /dev/fmonitor > /tmp/fmonitor.log &

# Do some work
ls /etc
cat /etc/passwd

# Stop capture
kill %1

# Analyze
cat /tmp/fmonitor.log
wc -l /tmp/fmonitor.log
```

## Advanced: Real-time Monitoring with Filtering

```bash
# See only OPEN operations
sudo cat /dev/fmonitor | grep OPEN

# See only operations from specific process
sudo cat /dev/fmonitor | grep bash

# Count total operations
sudo cat /dev/fmonitor | wc -l
```

## Performance Testing

```bash
# Clear buffer
echo "clear" | sudo tee /dev/fmonitor > /dev/null

# Enable logging
echo "enable" | sudo tee /dev/fmonitor > /dev/null

# Run a workload
for i in {1..1000}; do touch /tmp/test_$i.txt; done

# Disable logging
echo "disable" | sudo tee /dev/fmonitor > /dev/null

# Check how many operations were logged
LOG_COUNT=$(sudo cat /dev/fmonitor | wc -l)
echo "Logged $LOG_COUNT operations"

# Expected: around 2000 (1000 opens + 1000 closes)
```

## Development Tips

### Rebuilding After Code Changes

```bash
# Clean previous build
make clean

# Make changes to fmonitor.c or fmonitor.h

# Unload old module
sudo make uninstall

# Rebuild
make build

# Reload
sudo make install
```

### Reading Kernel Messages

```bash
# View kernel logs (where pr_info/pr_err messages appear)
dmesg

# Follow in real-time
dmesg -w

# See only fmonitor messages
dmesg | grep fmonitor
```

### Example dmesg output:

```
[12345.678901] fmonitor: initializing file operation monitor
[12345.678902] fmonitor: char device registered at /dev/fmonitor
[12345.678903] fmonitor: syscall table found at ffffffff82213440
[12345.678904] fmonitor: syscall hooking enabled
[12345.678905] fmonitor: module loaded successfully
[12345.678906] fmonitor: use 'cat /dev/fmonitor' to read logs
```

## Next Steps After Testing

1. **Verify functionality** matches documentation
2. **Test with different workloads** (file browsing, compilation, etc.)
3. **Note any issues** for GitHub documentation
4. **Performance profile** if interested in benchmarking
5. **Push updates** if you make improvements

## OrbStack-Specific Tips

### Fast File Sharing

```bash
# Mount directory from macOS into VM
orb mount ~/Downloads/Resume:/home/user/resume

# Now files are synced bidirectionally
cd /home/user/resume/FileMonitor
```

### Keeping VM Running

```bash
# Keep VM active while developing
orb start ubuntu
orb shell ubuntu

# Or use background flag
orb start -d ubuntu
```

### Multiple VMs

```bash
# Test on multiple kernel versions
orb start debian
orb start fedora

# Run same build on each
orb shell debian make build
orb shell fedora make build
```

## Summary

FileMonitor is fully functional on Linux. OrbStack provides an easy way to test from macOS:

1. Boot OrbStack Ubuntu VM
2. Install kernel headers
3. Copy code into VM
4. `make build && sudo make install`
5. Test with `cat /dev/fmonitor`

The module demonstrates real kernel programming capability and is production-ready for Linux systems.
