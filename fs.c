#include "fs.h"

/* ── Static state ────────────────────────────────────────────────── */
static u32 fs_initrd_addr = 0;
static u32 fs_start_sector = 0;
static u32 fs_root_sector = 0;
static u32 fs_root_count = 0;
static int fs_ready = 0;

static u8 sector_buf[512];

/* ── Helpers ─────────────────────────────────────────────────────── */

static int str_len(const char *s) {
    int n = 0; while (*s++) n++; return n;
}

/* Read a sector from the initrd image in memory.
 * sector is relative to initrd start (0 = first sector of initrd). */
static int fs_read_initrd_sector(u32 sector, u8 *buf) {
    u8 *src = (u8 *)(fs_initrd_addr + sector * 512);
    for (int i = 0; i < 512; i++)
        buf[i] = src[i];
    return 1;
}

/* ── Public API ──────────────────────────────────────────────────── */

int fs_init_memory(u32 initrd_addr, u32 start_sector) {
    fs_initrd_addr = initrd_addr;
    fs_start_sector = start_sector;
    fs_ready = 0;

    /* Read superblock from initrd (sector 0 within initrd) */
    if (fs_read_initrd_sector(0, sector_buf) != 1)
        return -1;

    u32 magic = *(u32 *)(sector_buf + FS_OFF_MAGIC);
    u32 version = *(u32 *)(sector_buf + FS_OFF_VERSION);
    if (magic != FS_MAGIC || version != FS_VERSION)
        return -2;  /* no valid filesystem */

    fs_root_sector = *(u32 *)(sector_buf + FS_OFF_ROOT_SECTOR);
    fs_root_count = *(u32 *)(sector_buf + FS_OFF_ROOT_COUNT);

    fs_ready = 1;
    return 0;
}

int fs_find_file(const char *name, u32 *out_start_sector, u32 *out_size_bytes) {
    if (!fs_ready) return 0;

    u32 entries_left = fs_root_count;
    u32 sector = fs_root_sector;

    while (entries_left > 0) {
        if (fs_read_initrd_sector(sector, sector_buf) != 1)
            return 0;

        u32 entries_in_sector = (entries_left < FS_ENTRIES_PER_SECTOR) ?
                                 entries_left : FS_ENTRIES_PER_SECTOR;

        for (u32 i = 0; i < entries_in_sector; i++) {
            fs_dirent_t *de = (fs_dirent_t *)(sector_buf + i * FS_ENTRY_SIZE);
            /* Skip unused entries */
            if (de->name[0] == 0) continue;

            /* Compare name */
            int match = 1;
            for (int j = 0; j < 16; j++) {
                char c = de->name[j];
                char n = (j < str_len(name)) ? name[j] : 0;
                if (c != n) { match = 0; break; }
                if (c == 0) break;
            }
            if (match) {
                *out_start_sector = de->start_sector;
                *out_size_bytes = de->size_bytes;
                return 1;
            }
        }

        entries_left -= entries_in_sector;
        sector++;
    }

    return 0;
}

int fs_read_file(u32 start_sector, u32 byte_offset, u32 size_bytes, u8 *buf, u32 max_bytes) {
    if (!fs_ready) return -1;
    u32 to_read = size_bytes;
    if (to_read > max_bytes) to_read = max_bytes;

    u32 bytes_read = 0;
    u32 sector = start_sector + (byte_offset / 512);
    u32 in_sector_offset = byte_offset % 512;
    while (bytes_read < to_read) {
        u32 chunk = to_read - bytes_read;
        if (chunk > 512 - in_sector_offset)
            chunk = 512 - in_sector_offset;
        if (fs_read_initrd_sector(sector, sector_buf) != 1)
            return -1;
        for (u32 i = 0; i < chunk; i++) {
            buf[bytes_read + i] = sector_buf[in_sector_offset + i];
        }
        bytes_read += chunk;
        sector++;
        in_sector_offset = 0;
    }
    return (int)bytes_read;
}

int fs_list_files(fs_list_cb cb, void *arg) {
    if (!fs_ready || !cb) return 0;

    u32 entries_left = fs_root_count;
    u32 sector = fs_root_sector;
    u32 listed = 0;

    while (entries_left > 0) {
        if (fs_read_initrd_sector(sector, sector_buf) != 1)
            return listed;

        u32 entries_in_sector = (entries_left < FS_ENTRIES_PER_SECTOR) ?
                                 entries_left : FS_ENTRIES_PER_SECTOR;

        for (u32 i = 0; i < entries_in_sector; i++) {
            fs_dirent_t *de = (fs_dirent_t *)(sector_buf + i * FS_ENTRY_SIZE);
            if (de->name[0] == 0) continue;
            cb(de->name, de->size_bytes, arg);
            listed++;
        }

        entries_left -= entries_in_sector;
        sector++;
    }

    return listed;
}

u32 fs_get_initrd_addr(void) {
    return fs_initrd_addr;
}

u32 fs_get_start_sector(void) {
    return fs_start_sector;
}