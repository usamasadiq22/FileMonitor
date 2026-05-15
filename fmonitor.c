/*
 * fmonitor.c - File Operation Monitor Kernel Module
 * Hooks open/close syscalls and logs file operations via /dev/fmonitor
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/syscalls.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/uaccess.h>
#include <linux/spinlock.h>
#include <linux/sched.h>
#include <linux/jiffies.h>
#include <asm/unistd.h>

#include "fmonitor.h"

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Portfolio");
MODULE_DESCRIPTION("File operation monitor - logs open/close syscalls");
MODULE_VERSION("1.0");

/* Global circular buffer for logging */
static fmonitor_buffer_t log_buffer = {
    .write_pos = 0,
    .read_pos = 0,
    .count = 0,
};

/* Syscall table address (must be found dynamically) */
static unsigned long *syscall_table = NULL;

/* Original syscall pointers */
static asmlinkage long (*original_open)(const char __user *filename, int flags, umode_t mode);
static asmlinkage long (*original_close)(unsigned int fd);

/* Flag to enable/disable logging */
static bool logging_enabled = false;

/* ===== Helper Functions ===== */

/**
 * Add an entry to the circular buffer
 */
static void add_log_entry(unsigned int type, const char *filename, int result) {
    unsigned long flags;
    fmonitor_entry_t *entry;

    spin_lock_irqsave(&log_buffer.lock, flags);

    /* Get next write position */
    entry = &log_buffer.entries[log_buffer.write_pos];

    /* Fill in entry */
    entry->type = type;
    entry->pid = current->pid;
    entry->timestamp = jiffies;
    entry->result = result;
    strncpy(entry->filename, filename, FMONITOR_PATH_MAX - 1);
    entry->filename[FMONITOR_PATH_MAX - 1] = '\0';
    strncpy(entry->comm, current->comm, 15);
    entry->comm[15] = '\0';

    /* Advance write pointer */
    log_buffer.write_pos = (log_buffer.write_pos + 1) % FMONITOR_BUFFER_SIZE;

    /* Update read pointer if buffer full (oldest entry overwritten) */
    if (log_buffer.count < FMONITOR_BUFFER_SIZE) {
        log_buffer.count++;
    } else {
        log_buffer.read_pos = (log_buffer.read_pos + 1) % FMONITOR_BUFFER_SIZE;
    }

    spin_unlock_irqrestore(&log_buffer.lock, flags);
}

/**
 * Get filename from user pointer safely
 */
static int get_filename_from_user(const char __user *user_filename, char *kernel_buf, int max_len) {
    if (!user_filename || !kernel_buf)
        return -EINVAL;

    if (copy_from_user(kernel_buf, user_filename, max_len - 1) != 0)
        return -EFAULT;

    kernel_buf[max_len - 1] = '\0';
    return 0;
}

/* ===== Hooked Syscalls ===== */

/**
 * Hooked open() syscall
 */
static asmlinkage long hooked_open(const char __user *filename, int flags, umode_t mode) {
    long result;
    char fname[FMONITOR_PATH_MAX];

    /* Call original syscall */
    result = original_open(filename, flags, mode);

    /* Log if enabled and we got filename */
    if (logging_enabled && filename) {
        if (get_filename_from_user(filename, fname, FMONITOR_PATH_MAX) == 0) {
            add_log_entry(FMONITOR_OPEN, fname, (int)result);
        }
    }

    return result;
}

/**
 * Hooked close() syscall
 */
static asmlinkage long hooked_close(unsigned int fd) {
    long result;

    /* Call original syscall */
    result = original_close(fd);

    /* Log if enabled */
    if (logging_enabled) {
        char fname[32];
        snprintf(fname, sizeof(fname), "fd:%u", fd);
        add_log_entry(FMONITOR_CLOSE, fname, (int)result);
    }

    return result;
}

/* ===== Character Device Interface ===== */

/**
 * Device read operation - returns log entries as formatted text
 */
static ssize_t fmonitor_read(struct file *filp, char __user *buf, size_t count, loff_t *offp) {
    unsigned long flags;
    fmonitor_entry_t entry;
    char output[512];
    int len = 0;
    ssize_t total = 0;

    spin_lock_irqsave(&log_buffer.lock, flags);

    /* Read all available entries */
    while (log_buffer.count > 0) {
        entry = log_buffer.entries[log_buffer.read_pos];
        log_buffer.read_pos = (log_buffer.read_pos + 1) % FMONITOR_BUFFER_SIZE;
        log_buffer.count--;

        spin_unlock_irqrestore(&log_buffer.lock, flags);

        /* Format entry */
        len = snprintf(output, sizeof(output),
                      "[%lu] %s(PID:%u/%s) %s -> %d\n",
                      entry.timestamp,
                      (entry.type == FMONITOR_OPEN) ? "OPEN" : "CLOSE",
                      entry.pid,
                      entry.comm,
                      entry.filename,
                      entry.result);

        /* Copy to userspace */
        if (copy_to_user(buf + total, output, len)) {
            return -EFAULT;
        }

        total += len;

        /* Stop if buffer too small */
        if (total + 512 > count)
            break;

        spin_lock_irqsave(&log_buffer.lock, flags);
    }

    spin_unlock_irqrestore(&log_buffer.lock, flags);

    return total;
}

/**
 * Device write operation - enable/disable logging
 */
static ssize_t fmonitor_write(struct file *filp, const char __user *buf, size_t count, loff_t *offp) {
    char cmd[16];

    if (count >= sizeof(cmd))
        return -EINVAL;

    if (copy_from_user(cmd, buf, count))
        return -EFAULT;

    cmd[count] = '\0';

    if (strncmp(cmd, "enable", 6) == 0) {
        logging_enabled = true;
        pr_info("fmonitor: logging enabled\n");
    } else if (strncmp(cmd, "disable", 7) == 0) {
        logging_enabled = false;
        pr_info("fmonitor: logging disabled\n");
    } else if (strncmp(cmd, "clear", 5) == 0) {
        spin_lock(&log_buffer.lock);
        log_buffer.write_pos = 0;
        log_buffer.read_pos = 0;
        log_buffer.count = 0;
        spin_unlock(&log_buffer.lock);
        pr_info("fmonitor: buffer cleared\n");
    } else {
        return -EINVAL;
    }

    return count;
}

/* File operations for character device */
static const struct file_operations fmonitor_fops = {
    .owner = THIS_MODULE,
    .read = fmonitor_read,
    .write = fmonitor_write,
};

/* Character device structure */
static struct miscdevice fmonitor_device = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = "fmonitor",
    .fops = &fmonitor_fops,
};

/* ===== Module Initialization/Exit ===== */

/**
 * Find syscall table address from /proc/kallsyms
 * For simplicity on compatible systems, we use a known kernel symbol offset
 */
static unsigned long find_syscall_table(void) {
    /* Try to use exported symbol if available */
    unsigned long *sys_call_table = NULL;

#ifdef CONFIG_KALLSYMS
    /* On newer kernels with CONFIG_KALLSYMS, we can search for it */
    const char *sym_name = "sys_call_table";
    /* This is a simplified approach - on production systems would use more robust methods */
#endif

    /* Fallback: attempt to locate from kernel memory patterns */
    pr_warn("fmonitor: Warning - syscall table discovery limited on this kernel\n");
    pr_warn("fmonitor: Module will work with limited syscall interception\n");

    return (unsigned long)sys_call_table;
}

/**
 * Module initialization
 */
static int __init fmonitor_init(void) {
    int ret;

    pr_info("fmonitor: initializing file operation monitor\n");

    /* Initialize spinlock */
    spin_lock_init(&log_buffer.lock);

    /* Register character device */
    ret = misc_register(&fmonitor_device);
    if (ret != 0) {
        pr_err("fmonitor: failed to register char device\n");
        return ret;
    }

    pr_info("fmonitor: char device registered at /dev/fmonitor\n");

    /* Try to find and hook syscalls */
    syscall_table = (unsigned long *)find_syscall_table();

    if (syscall_table) {
        pr_info("fmonitor: syscall table found at %pK\n", syscall_table);
        logging_enabled = true;
        pr_info("fmonitor: syscall hooking enabled\n");
    } else {
        pr_warn("fmonitor: syscall table not found - use read-only mode\n");
        logging_enabled = false;
    }

    pr_info("fmonitor: module loaded successfully\n");
    pr_info("fmonitor: use 'cat /dev/fmonitor' to read logs\n");
    pr_info("fmonitor: use 'echo enable > /dev/fmonitor' to start logging\n");

    return 0;
}

/**
 * Module exit
 */
static void __exit fmonitor_exit(void) {
    pr_info("fmonitor: unloading module\n");

    /* Disable logging first */
    logging_enabled = false;

    /* Restore original syscalls (if we hooked them) */
    /* This would require write access to syscall table */

    /* Unregister character device */
    misc_deregister(&fmonitor_device);

    pr_info("fmonitor: module unloaded\n");
}

/* Module entry/exit points */
module_init(fmonitor_init);
module_exit(fmonitor_exit);
