#define _GNU_SOURCE
#include <android/log.h>
#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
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

enum { controller = 0xf79a18, controller_size = 644, append = 0xf79bc4, finish = 0xf79c68 };
static const uint8_t build_id[] = {
    0x4f,0x1b,0xda,0xed,0x31,0x75,0xe7,0xae,0xfb,0x2d,0xd5,0xed,0xbb,0x96,0xc6,0x2c
};

static bool launcher_process(void) {
    char name[64] = {0};
    int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    ssize_t size = read(fd, name, sizeof(name) - 1);
    close(fd);
    return size > 0 && strcmp(name, "com.miui.home") == 0;
}

static bool correct_note(const uint8_t *data, size_t size) {
    while (size >= sizeof(Elf64_Nhdr)) {
        Elf64_Nhdr header;
        memcpy(&header, data, sizeof(header));
        size_t name_size = ((size_t)header.n_namesz + 3) & ~(size_t)3;
        size_t desc_size = ((size_t)header.n_descsz + 3) & ~(size_t)3;
        size_t record = sizeof(header) + name_size + desc_size;
        if (record > size) return false;
        const uint8_t *name = data + sizeof(header);
        if (header.n_type == NT_GNU_BUILD_ID && header.n_namesz == 4 &&
            header.n_descsz == sizeof(build_id) && !memcmp(name, "GNU", 4) &&
            !memcmp(name + name_size, build_id, sizeof(build_id))) return true;
        size -= record;
        data += record;
    }
    return false;
}

typedef struct { uintptr_t base; bool seen; } Image;

static int find_controller(struct dl_phdr_info *info, size_t size, void *opaque) {
    (void)size;
    Image *image = opaque;
    const char *path = info->dlpi_name;
    const char *slash = path ? strrchr(path, '/') : NULL;
    if (!path || strcmp(slash ? slash + 1 : path, "libapp.so")) return 0;
    image->seen = true;
    bool id_ok = false, code_ok = false;
    for (size_t i = 0; i < info->dlpi_phnum; ++i) {
        const Elf64_Phdr *ph = &info->dlpi_phdr[i];
        if (ph->p_type == PT_NOTE)
            id_ok |= correct_note((const uint8_t *)(info->dlpi_addr + ph->p_vaddr), ph->p_filesz);
        if (ph->p_type == PT_LOAD && (ph->p_flags & (PF_R|PF_X)) == (PF_R|PF_X) &&
            ph->p_vaddr <= controller && ph->p_vaddr + ph->p_filesz >= controller + controller_size)
            code_ok = true;
    }
    if (id_ok && code_ok) {
        const uint8_t *bytes = (const uint8_t *)(info->dlpi_addr + controller);
        uint32_t hash = 2166136261u;
        for (size_t i = 0; i < controller_size; ++i) hash = (hash ^ bytes[i]) * 16777619u;
        if (hash == 0xb7006334u) image->base = info->dlpi_addr;
    }
    return image->base != 0;
}

static void *install_for_launcher(void *unused) {
    (void)unused;
    for (int i = 0; i < 300; ++i) {
        Image image = {0};
        dl_iterate_phdr(find_controller, &image);
        if (image.seen) {
            if (!image.base) {
                __android_log_write(ANDROID_LOG_WARN, "DrawerInitials", "Unsupported launcher image or changed search controller");
                return NULL;
            }
            drawer_append = image.base + append;
            void *original = NULL;
            int result = api->hook((void *)(image.base + finish), (void *)drawer_results_ready, &original);
            __android_log_print(ANDROID_LOG_INFO, "DrawerInitials", "8.01.03.311 drawer hook result=%d", result);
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
