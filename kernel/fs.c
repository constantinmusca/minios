#include <stddef.h>
#include "fs.h"
#include "process.h"
#include "syscall.h"

// Fixed directories under / and a shared pool of regular files. Files live
// until reboot. No operation yields inside the single-hart syscall handler.
enum { FILE_LIMIT = 16, FILE_SIZE = 4096, NAME_SIZE = NAME_CAP, PATH_SIZE = PATH_CAP };
struct directory {
    const char *name;
    const struct directory *parent;
};
static const struct directory root = { "", NULL };
static const struct directory dirs[] = {
    { "home", &root }, { "tmp", &root }, { "bin", &root }
};

struct file {
    const struct directory *parent;
    char name[NAME_SIZE];
    unsigned size;
    const uint8_t *image;
    uint8_t bytes[FILE_SIZE];
};
static struct file files[FILE_LIMIT];

static bool equal(const char *a, const char *b)
{
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

static struct file *lookup(char *path, bool create)
{
    if (*path++ != '/')
        return NULL;
    const struct directory *dir = &root;
    for (;;) {
        char *name = path;
        while (*path && *path != '/')
            ++path;
        if (path == name || path - name >= NAME_SIZE)
            return NULL;
        bool last = !*path;
        *path = 0;
        if (equal(name, ".") || equal(name, ".."))
            return NULL;

        const struct directory *child = NULL;
        for (unsigned i = 0; i < sizeof dirs / sizeof dirs[0]; ++i)
            if (dirs[i].parent == dir && equal(dirs[i].name, name))
                child = &dirs[i];
        if (!last) {
            if (!child)
                return NULL;
            dir = child;
            ++path;
            continue;
        }
        if (child)
            return NULL; // Cannot open a directory as a regular file.

        struct file *available = NULL;
        for (unsigned i = 0; i < FILE_LIMIT; ++i) {
            if (files[i].parent == dir && equal(files[i].name, name))
                return &files[i];
            if (!files[i].parent)
                available = &files[i];
        }
        if (!create || !available)
            return NULL;
        available->parent = dir;
        for (unsigned i = 0; name[i]; ++i)
            available->name[i] = name[i];
        available->name[path - name] = 0;
        return available;
    }
}

// Trusted records assembled in ramfs.S. Executables stay in read-only
// kernel storage and share the regular descriptor and path lookup machinery.
void fs_init(void)
{
    extern const uint8_t ramfs[], ramfs_end[];
    struct record {
        char name[NAME_SIZE];
        uint64_t size;
        uint8_t data[];
    };
    for (const uint8_t *pos = ramfs; pos < ramfs_end;) {
        const struct record *r = (const struct record *)pos;
        char path[PATH_SIZE];
        for (unsigned i = 0; i < 5; ++i)
            path[i] = "/bin/"[i];
        for (unsigned i = 0; i < NAME_SIZE; ++i)
            path[5 + i] = r->name[i];
        struct file *file = lookup(path, true);
        if (!file)
            return;
        file->image = r->data;
        file->size = r->size;
        pos = r->data + ((r->size + 7) & ~7UL);
    }
}

const uint8_t *fs_image(const char *path, size_t *size)
{
    char local[PATH_SIZE];
    for (unsigned i = 0; i < PATH_SIZE; ++i) {
        local[i] = path[i];
        if (!local[i]) {
            struct file *file = lookup(local, false);
            if (!file || !file->image)
                return NULL;
            *size = file->size;
            return file->image;
        }
    }
    return NULL;
}

long fs_open(struct process *p, uintptr_t path, unsigned long flags)
{
    if (flags != 0 && flags != O_CREATE)
        return -1;
    char local[PATH_SIZE];
    if (!vm_copy_path(&p->space, local, path, sizeof local))
        return -1;

    for (unsigned fd = 0; fd < FD_LIMIT; ++fd) {
        if (p->fds[fd].file)
            continue;
        struct file *file = lookup(local, flags & O_CREATE);
        if (!file)
            return -1;
        p->fds[fd] = (struct descriptor){ file, 0 };
        return fd;
    }
    return -1;
}

long fs_read(struct process *p, unsigned long fd, uintptr_t dst, unsigned long count)
{
    if (fd >= FD_LIMIT || !p->fds[fd].file || count > FILE_SIZE)
        return -1;
    struct descriptor *d = &p->fds[fd];
    unsigned remaining = d->file->size - d->offset;
    unsigned n = count < remaining ? count : remaining;
    const uint8_t *src = d->file->image ? d->file->image : d->file->bytes;
    if (!vm_copy(&p->space, dst, (uint8_t *)src + d->offset, n, true))
        return -1;
    d->offset += n;
    return n;
}

long fs_write(struct process *p, unsigned long fd, uintptr_t src, unsigned long count)
{
    if (fd >= FD_LIMIT || !p->fds[fd].file)
        return -1;
    struct descriptor *d = &p->fds[fd];
    if (d->file->image || count > FILE_SIZE - d->offset ||
        !vm_copy(&p->space, src, d->file->bytes + d->offset, count, false))
        return -1;
    d->offset += count;
    if (d->offset > d->file->size)
        d->file->size = d->offset;
    return count;
}

long fs_close(struct process *p, unsigned long fd)
{
    if (fd >= FD_LIMIT || !p->fds[fd].file)
        return -1;
    p->fds[fd].file = NULL;
    p->fds[fd].offset = 0;
    return 0;
}

void fs_close_all(struct process *p)
{
    for (unsigned fd = 0; fd < FD_LIMIT; ++fd)
        fs_close(p, fd);
}

// Return one basename, zero at end of directory, or -1 on error.
long fs_list(struct process *p, uintptr_t src, unsigned long index, uintptr_t dst)
{
    char path[PATH_SIZE];
    if (!vm_copy_path(&p->space, path, src, sizeof path) || path[0] != '/')
        return -1;
    const struct directory *dir = path[1] ? NULL : &root;
    const char *name = NULL;
    for (unsigned i = 0; i < sizeof dirs / sizeof dirs[0]; ++i) {
        if (equal(path + 1, dirs[i].name))
            dir = &dirs[i];
        if (dir == &root && index-- == 0) {
            name = dirs[i].name;
            break;
        }
    }
    if (!dir)
        return -1;
    // lookup allocates from the end of the array, in creation order.
    for (unsigned i = FILE_LIMIT; !name && i; --i)
        if (files[i - 1].parent == dir && index-- == 0)
            name = files[i - 1].name;
    if (!name)
        return 0;
    unsigned n = 1;
    while (name[n - 1])
        ++n;
    return vm_copy(&p->space, dst, (uint8_t *)name, n, true) ? 1 : -1;
}
