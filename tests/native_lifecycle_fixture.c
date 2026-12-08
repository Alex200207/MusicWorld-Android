#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAP_FAILED ((void *)-1)
/* SESSION_GLOBALS */

static int mapping_releases;
static int munmap(void *address, size_t length) {
    assert(address != NULL && address != MAP_FAILED);
    assert(length == 0x106000 || length == 0x800000 || length == 128 * 128 * 16);
    mapping_releases++;
    free(address);
    return 0;
}

/* RELEASE_SESSION */

static void open_session(const char *save_path) {
    /* The destructor only unmaps these regions; it does not read their payload. */
    assert(!ro && !rw && !stubs && !tables && !root_api);
    ro = malloc(16); rw = malloc(16);
    stubs = malloc(16); tables = malloc(16); root_api = malloc(16);
    assert(ro && rw && stubs && tables && root_api);
    files[1] = fopen(save_path, "ab");
    assert(files[1]); file_used[1] = 1;
    fputs("progress", files[1]);
    exit_requested = 1;
    audio_count = 5;
    clock_ms = 1234;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *save_path = argv[1];
    for (int cycle = 0; cycle < 3; cycle++) {
        open_session(save_path);
        release_session();
        assert(!exit_requested && !audio_count && !clock_ms);
        assert(!ro && !rw && !stubs && !tables && !root_api);
        assert(!files[1] && !file_used[1]);
        int released = mapping_releases;
        release_session();
        assert(mapping_releases == released);
        FILE *saved = fopen(save_path, "rb");
        assert(saved);
        char content[32] = {0};
        size_t length = fread(content, 1, sizeof(content), saved);
        fclose(saved);
        assert(length == (size_t)(cycle + 1) * strlen("progress"));
        assert(!memcmp(content, "progress", strlen("progress")));
    }
    assert(mapping_releases == 9);

    /* Failed initialization must also leave the loader ready for another boot. */
    ro = malloc(16);
    stubs = MAP_FAILED;
    exit_requested = 1;
    release_session();
    assert(!ro && !stubs && !exit_requested);
    assert(mapping_releases == 10);
    puts("PASS: repeated teardown/reallocation, idempotent cleanup, saved files and partial initialization");
    return 0;
}
