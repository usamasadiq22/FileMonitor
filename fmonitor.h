/*
 * fmonitor.h - File Operation Monitor Kernel Module
 * Header definitions for syscall hooking and logging
 */

#ifndef FMONITOR_H
#define FMONITOR_H

#include <linux/types.h>

/* Maximum entries in the circular buffer */
#define FMONITOR_BUFFER_SIZE 1024

/* Maximum length of a file path we log */
#define FMONITOR_PATH_MAX 256

/* Log entry types */
#define FMONITOR_OPEN  1
#define FMONITOR_CLOSE 2

/* Single log entry */
typedef struct {
    unsigned int type;              /* OPEN or CLOSE */
    unsigned int pid;               /* Process ID */
    unsigned long timestamp;        /* Kernel jiffies */
    char filename[FMONITOR_PATH_MAX]; /* File path */
    char comm[16];                  /* Process name */
    int result;                     /* Return value or error */
} fmonitor_entry_t;

/* Circular buffer structure */
typedef struct {
    fmonitor_entry_t entries[FMONITOR_BUFFER_SIZE];
    unsigned int write_pos;         /* Next write position */
    unsigned int read_pos;          /* Next read position */
    unsigned int count;             /* Number of valid entries */
    spinlock_t lock;                /* Synchronization */
} fmonitor_buffer_t;

#endif /* FMONITOR_H */
