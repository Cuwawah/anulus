#ifndef FS_H
#define FS_H

#include "idt.h"

/* ── On-disk format (initrd image in memory) ─────────────────────── */
#define BYTES_PER_SECTOR 512

/* Superblock magic */
#define FS_MAGIC   0x4C554E41   /* "ANUL" little-endian */
#define FS_VERSION 1

/* Superblock layout (offset 0 within initrd) */
#define FS_OFF_MAGIC          0   /* u32  magic */
#define FS_OFF_VERSION        4   /* u32  version */
#define FS_OFF_ROOT_SECTOR    8   /* u32  sector of root directory (relative to initrd start) */
#define FS_OFF_ROOT_COUNT     12  /* u32  number of root dir entries */
#define FS_OFF_FIRST_DATA     16  /* u32  first data sector (relative to initrd start) */
#define FS_SUPER_SIZE         512 /* one sector */

/* Directory entry (32 bytes, packed) */
#define FS_ENTRY_NAME_OFF     0   /* char[16] null-padded name */
#define FS_ENTRY_START_OFF    16  /* u32  start sector (relative to initrd start) */
#define FS_ENTRY_SIZE_OFF     20  /* u32  size in bytes */
#define FS_ENTRY_SECTORS_OFF  24  /* u32  size in sectors */
#define FS_ENTRY_RESERVED_OFF 28  /* u32  reserved */
#define FS_ENTRY_SIZE         32  /* bytes per entry */
#define FS_ENTRIES_PER_SECTOR (512 / FS_ENTRY_SIZE)  /* 16 */

#define FS_MAX_NAME_LEN 15

typedef struct {
    char  name[16];     /* null-padded */
    u32   start_sector; /* start sector (relative to initrd start) */
    u32   size_bytes;   /* file size in bytes */
    u32   size_sectors; /* file size in sectors (ceil) */
    u32   reserved;
} __attribute__((packed)) fs_dirent_t;

/* ── API ───────────────────────────────────────────────────────────── */

/* Initialize filesystem from initrd image in memory.
 * initrd_addr is the memory address of the initrd image.
 * fs_start_sector is the floppy sector where the initrd begins.
 * Returns 0 on success. */
int fs_init_memory(u32 initrd_addr, u32 fs_start_sector);

/* Find a file by name in the root directory.
 * Returns 0 if not found; fills out parameters on success.
 * out_start_sector, out_size_bytes are set (relative to initrd start).
 * Returns 1 on success. */
int fs_find_file(const char *name, u32 *out_start_sector, u32 *out_size_bytes);

/* Read a file's contents into buf (max_bytes cap), starting at byte_offset.
 * Returns number of bytes read, or -1 on error. */
int fs_read_file(u32 start_sector, u32 byte_offset, u32 size_bytes, u8 *buf, u32 max_bytes);

/* List all files in the root directory, calling cb for each entry. */
typedef void (*fs_list_cb)(const char *name, u32 size_bytes, void *arg);
int fs_list_files(fs_list_cb cb, void *arg);

/* Get the initrd base address in memory. */
u32 fs_get_initrd_addr(void);

/* Get the floppy sector where the initrd begins. */
u32 fs_get_start_sector(void);

#endif