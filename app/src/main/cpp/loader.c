#define _GNU_SOURCE
#include "drawer_layout.h"
#include <android/log.h>
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <link.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

// Public native_init ABI used by HYOS-capable LSPosed builds.
typedef struct {
    uint32_t version;
    int (*hook)(void *, void *, void **);
    int (*unhook)(void *);
} NativeAPI;
typedef void (*LibraryLoaded)(const char *, void *);

static const NativeAPI *api;
static atomic_int worker_pid;
extern void drawer_results_ready(void);
uintptr_t drawer_append;

static bool launcher_process(void) {
    char name[64] = {0};
    int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    ssize_t size = read(fd, name, sizeof(name) - 1);
    close(fd);
    return size > 0 && strcmp(name, "com.miui.home") == 0;
}

typedef struct { DrawerLayout drawer; bool seen; } Image;

static int find_controller(struct dl_phdr_info *info, size_t size, void *opaque) {
    (void)size;
    Image *image = opaque;
    const char *path = info->dlpi_name;
    const char *slash = path ? strrchr(path, '/') : NULL;
    if (!path || strcmp(slash ? slash + 1 : path, "libapp.so")) return 0;
    image->seen = true;
    for (size_t i = 0; i < info->dlpi_phnum; ++i) {
        const Elf64_Phdr *ph = &info->dlpi_phdr[i];
        if (ph->p_type == PT_LOAD && (ph->p_flags & (PF_R | PF_X)) == (PF_R | PF_X)) {
            const uint32_t *code = (const uint32_t *)(info->dlpi_addr + ph->p_vaddr);
            locate_drawer(code, ph->p_filesz, &image->drawer);
        }
    }
    return 0;
}

static void *install_for_launcher(void *unused) {
    (void)unused;
    for (int i = 0; i < 300; ++i) {
        Image image = {0};
        dl_iterate_phdr(find_controller, &image);
        if (image.seen) {
            if (image.drawer.matches != 1) {
                __android_log_write(ANDROID_LOG_WARN, "DrawerInitials", "Drawer search layout missing or ambiguous");
                return NULL;
            }
            drawer_append = image.drawer.append;
            // HYOS may discard private changes to file-backed pages when the
            // launcher goes into the background. Pin only the return block.
            void *entry = (void *)image.drawer.finish;
            const size_t return_block_size = 5 * sizeof(uint32_t);
            bool pinned = mlock(entry, return_block_size) == 0;
            if (!pinned)
                __android_log_print(ANDROID_LOG_WARN, "DrawerInitials", "Cannot pin drawer return block: %s", strerror(errno));
            void *original = NULL;
            int result = api->hook(entry, (void *)drawer_results_ready, &original);
            if (result != 0 && pinned) munlock(entry, return_block_size);
            __android_log_print(ANDROID_LOG_INFO, "DrawerInitials", "Verified drawer layout, hook result=%d, pinned=%d", result, pinned && result == 0);
            return NULL;
        }
        usleep(100000);
    }
    atomic_store(&worker_pid, 0);
    return NULL;
}

static void on_load(const char *name, void *handle) {
    (void)name;
    (void)handle;
    int pid = getpid();
    int prev = atomic_load(&worker_pid);
    if (prev == pid || !launcher_process()) return;
    if (!atomic_compare_exchange_strong(&worker_pid, &prev, pid)) return;
    pthread_t thread;
    if (pthread_create(&thread, NULL, install_for_launcher, NULL) == 0) pthread_detach(thread);
    else atomic_store(&worker_pid, 0);
}

__attribute__((visibility("default"))) LibraryLoaded native_init(const NativeAPI *entries) {
    if (!entries || !entries->hook) return NULL;
    api = entries;
    on_load(NULL, NULL);
    return on_load;
}
