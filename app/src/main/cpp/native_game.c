#include <jni.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <android/log.h>

/* Platform integration for this specific Music World image.
 * The binary supplies game logic and graphics; this module maps its memory,
 * relocates pointers and handles firmware service calls through Android.
 * Requires 32-bit ARM and serialized calls from the UI thread.
 * See docs/CODE.md for memory layout and JNI contracts. */
typedef uint32_t u32;
static uint8_t *ro, *rw;
/* One root table and 128 tables of 128 slots, each with an ARM stub. */
static u32 *root_api, *tables, *stubs;
/* The game reserves 400 rows; the first 378 are visible. */
static uint16_t framebuffer[240 * 400];
static u32 clock_ms;
static int64_t clock_anchor_ms;
static int clock_paused;
static u32 wise_tick_count, frame_19576_count;
static u32 prev_scene = 0xffffffffu, prev_substate = 0xffffffffu;
static u32 state_enter_ms, state_enter_ticks, state_enter_frames;
static u32 heartbeat_ms, heartbeat_ticks, heartbeat_frames;
static u32 tracked_song_start;
static int note_spawn_logged[65];
static u32 note_spawn_ms[65];
static int note_hit_logs;
static char save_root[1024];
static FILE *files[32];
static int file_used[32];
static u32 seen[128 * 128];
static int audio_commands[1024], audio_count;
static int audio_playing, audio_position, exit_requested;
static int vibration_enabled, vibration_strength = 100;
static u32 desc = 0x9f4;
extern void pxe_trampoline(void);
typedef u32 (*game_fn)(u32, u32, u32, u32);

static int64_t monotonic_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
}

static void write_clock_struct(u32 destination, u32 ms) {
    u32 *out = (u32 *)destination;
    out[0] = ms / 3600000u;
    out[1] = (ms / 60000u) % 60u;
    out[2] = (ms / 1000u) % 60u;
    out[3] = ms % 1000u;
}

/* Monotonic time avoids wall-clock changes. Resume adjusts the anchor;
 * the shared structure contains [hour, minute, second, millisecond]. */
static void sync_clock(void) {
    if (!clock_paused) {
        int64_t elapsed = monotonic_ms() - clock_anchor_ms;
        if (elapsed < 0) elapsed = 0;
        clock_ms = (u32)elapsed;
    }
    if (rw) write_clock_struct(0x0173fdac, clock_ms);
}

static u32 game_clock(u32 destination) {
    sync_clock();
    write_clock_struct(destination, clock_ms);
    return 0;
}

/* Timing and note metrics. ran_19576 estimates activity from counters
 * and state transitions; it is not an ARM instruction trace. */
static void track_timing_metrics(int ran_19576) {
    if (!rw) return;
    wise_tick_count++;
    if (ran_19576) frame_19576_count++;
    u32 scene = *(u32 *)(rw + 0x70be4c);
    u32 substate = *(u32 *)(rw + 0x70be50);
    int timer0_period = *(int *)(rw + 0x1038);
    int frame_delay = *(int *)(rw + 0x70bbd0);

    if (scene != prev_scene || substate != prev_substate) {
        if (prev_scene != 0xffffffffu) {
            u32 dt = clock_ms >= state_enter_ms ? (clock_ms - state_enter_ms) : 0;
            u32 dticks = wise_tick_count - state_enter_ticks;
            u32 dframes = frame_19576_count - state_enter_frames;
            double hz_tick = dt > 0 ? (dticks * 1000.0 / dt) : 0.0;
            double hz_frame = dt > 0 ? (dframes * 1000.0 / dt) : 0.0;
            __android_log_print(ANDROID_LOG_INFO, "MusicWorldTiming",
                "STATE %u/%u -> %u/%u at clock=%ums (prev_dur=%ums ticks=%u[%.1fHz] frames=%u[%.1fHz] t0=%d delay=%d)",
                prev_scene, prev_substate, scene, substate, clock_ms, dt, dticks, hz_tick, dframes, hz_frame, timer0_period, frame_delay);
        } else {
            __android_log_print(ANDROID_LOG_INFO, "MusicWorldTiming",
                "STATE init -> %u/%u at clock=%ums (t0=%d delay=%d)",
                scene, substate, clock_ms, timer0_period, frame_delay);
        }
        prev_scene = scene;
        prev_substate = substate;
        state_enter_ms = clock_ms;
        state_enter_ticks = wise_tick_count;
        state_enter_frames = frame_19576_count;
        heartbeat_ms = clock_ms;
        heartbeat_ticks = wise_tick_count;
        heartbeat_frames = frame_19576_count;
        if (scene == 10 && substate == 1) {
            memset(note_spawn_logged, 0, sizeof(note_spawn_logged));
            note_hit_logs = 0;
            tracked_song_start = *(u32 *)(rw + 0x73d9d0);
        }
    } else if (clock_ms >= heartbeat_ms + 2000u) {
        u32 dt = clock_ms - heartbeat_ms;
        u32 dticks = wise_tick_count - heartbeat_ticks;
        u32 dframes = frame_19576_count - heartbeat_frames;
        __android_log_print(ANDROID_LOG_INFO, "MusicWorldTiming",
            "PACE scene=%u/%u clock=%ums window=%ums 15e6=%.1fHz 19576=%.1fHz t0=%d",
            scene, substate, clock_ms, dt, dticks * 1000.0 / dt, dframes * 1000.0 / dt, timer0_period);
        heartbeat_ms = clock_ms;
        heartbeat_ticks = wise_tick_count;
        heartbeat_frames = frame_19576_count;
    }

    if (scene == 10 && substate == 1 && note_hit_logs < 8) {
        u32 song_start = *(u32 *)(rw + 0x73d9d0);
        if (song_start != tracked_song_start) {
            tracked_song_start = song_start;
            memset(note_spawn_logged, 0, sizeof(note_spawn_logged));
            note_hit_logs = 0;
        }
        for (int slot = 0; slot < 65; slot++) {
            u32 *note = (u32 *)(rw + 0x73c7ac + slot * 0x44);
            u32 ntype = note[1];
            if (ntype >= 1 && ntype <= 4) {
                u32 cf = note[6];
                u32 tf = note[7];
                if (!note_spawn_logged[slot] && cf <= 1) {
                    note_spawn_logged[slot] = 1;
                    note_spawn_ms[slot] = clock_ms;
                } else if (note_spawn_logged[slot] == 1 && cf >= tf) {
                    note_spawn_logged[slot] = 2;
                    note_hit_logs++;
                    __android_log_print(ANDROID_LOG_INFO, "MusicWorldTiming",
                        "NOTE slot=%d type=%u spawn_el=%ums perfect_el=%ums travel=%ums cf=%u/%u",
                        slot, ntype, note_spawn_ms[slot] - song_start, clock_ms - song_start,
                        clock_ms - note_spawn_ms[slot], cf, tf);
                }
            } else {
                note_spawn_logged[slot] = 0;
            }
        }
    }
}

/* file is an expanded-file offset, not a virtual RW address.
 * The low function-pointer bit selects Thumb mode. */
static void invoke(u32 file, u32 a, u32 b) {
    ((game_fn)((uintptr_t)ro + file - desc + 1))(a, b, 0, 0);
}
/* Java drains commands between engine calls. Never enqueue a partial
 * record when the 1,024-integer buffer is full. */
static void queue_audio(int op, u32 a, u32 b, u32 c, u32 d) {
    if (audio_count + 5 > 1024) return;
    audio_commands[audio_count++] = op;
    audio_commands[audio_count++] = (int)a;
    audio_commands[audio_count++] = (int)b;
    audio_commands[audio_count++] = (int)c;
    audio_commands[audio_count++] = (int)d;
}
/* Firmware paths are UTF-16. Keep only the sanitized final filename
 * under files/native-saves, without external /LGAPP paths. */
static void filename(char *out, size_t length, const char *path) {
    char ascii[256]; size_t k = 0;
    const uint16_t *wide = (const uint16_t *)path;
    for (; wide[k] && k + 1 < sizeof(ascii); k++) ascii[k] = wide[k] < 128 ? (char)wide[k] : '_';
    ascii[k] = 0;
    const char *base = ascii;
    for (const char *p = ascii; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
    char name[160]; size_t n = 0;
    for (; *base && n + 1 < sizeof(name); base++) {
        char c = *base;
        name[n++] = ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_') ? c : '_';
    }
    name[n] = 0;
    if (!n || !strcmp(name, ".") || !strcmp(name, "..")) strcpy(name, "save.dat");
    snprintf(out, length, "%s/%s", save_root, name);
}
static u32 open_file(u32 path, int create) {
    char full[1200]; filename(full, sizeof(full), (const char *)path);
    for (int i = 1; i < 32; i++) if (!file_used[i]) {
        files[i] = fopen(full, create ? "w+b" : "r+b");
        if (!files[i] && !create) files[i] = fopen(full, "rb");
        if (!files[i]) return 0;
        file_used[i] = 1; return (u32)i;
    }
    return 0;
}

__attribute__((visibility("hidden")))
/* Entry ABI from abi_trampoline.S: four original arguments,
 * caller stack and return information for diagnostics. */
u32 pxe_service(u32 index, u32 a, u32 b, u32 c, u32 d, u32 *stack, u32 caller) {
    u32 group = index / 128 * 4, slot = index % 128 * 4;
    if (++seen[index] <= 2)
        __android_log_print(ANDROID_LOG_INFO, "PXE", "%03x/%03x %08x %08x %08x %08x at %x", group, slot, a, b, c, d, caller - (u32)ro + desc);
    if (group == 0x1c) {
        if (slot == 0x18) return (u32)framebuffer;
        if (slot == 0x20) return 240;
        return 0; // display flush and lock: framebuffer is directly shared
    }
    if (group == 0xa8) return slot == 4 ? 1 : 0; // no LG status bar
    if (group == 0x1c8) return 0; // display transaction lock
    if (group == 0x14) return slot == 0xc ? 1 : 0; // Android delivers one WISE tick every 50 ms.
    if (group == 0x50 && slot == 0xc) {
        sync_clock();
        u32 *time = (u32 *)a;
        // Firmware date layout: year, month, day, weekday, hour, minute, second.
        // The date is fixed; game time comes from the monotonic clock.
        time[0] = 2026; time[1] = 12; time[2] = 7; time[3] = 1;
        time[4] = clock_ms / 3600000;
        time[5] = clock_ms / 60000 % 60;
        time[6] = clock_ms / 1000 % 60;
        return 1;
    }
    if (group == 0x44 && slot == 0) {
        // Property struct: the game's language mapper selects English from 1.
        ((u32 *)b)[1] = 1;
        return 0;
    }
    if (group == 0x68 && slot == 0x30) {
        // UString copy: firmware paths are UTF-16, not printf format strings.
        uint16_t *out = (uint16_t *)a, *in = (uint16_t *)b;
        size_t i = 0;
        for (; i < 127 && in[i]; i++) out[i] = in[i];
        out[i] = 0; return a;
    }
    if (group == 0x38) {
        char full[1200];
        switch (slot) {
            case 4: filename(full, sizeof(full), (const char *)a); return access(full, F_OK) == 0;
            case 0xc: return open_file(a, 1);
            case 0x10: return open_file(a, 0);
            case 0x14:
                if (a < 32 && file_used[a]) { fclose(files[a]); files[a] = NULL; file_used[a] = 0; }
                return 0;
            case 0x1c:
                return a < 32 && file_used[a] ? fread((void *)b, 1, c, files[a]) : 0;
            case 0x20:
                if (a < 32 && file_used[a]) { size_t n = fwrite((void *)b, 1, c, files[a]); fflush(files[a]); return n; }
                return 0;
            case 0x48: filename(full, sizeof(full), (const char *)a); return (u32)remove(full);
            case 0x6c: case 0x80: return 0; // firmware directory setup; saves use app-private storage
        }
    }
    if (group == 0x5c) {
        if (slot == 0xc) { sync_clock(); return clock_ms; }
        if (slot == 0x18) return a;
    }
    if (group == 0x158) {
        if (slot == 0x38) { queue_audio(1, a, b, c, d); audio_playing = 1; }
        else if (slot == 0x3c) { queue_audio(2, a, b, c, d); audio_playing = 0; }
        else if (slot == 0x40) queue_audio(3, a, b, c, d);
        else if (slot == 0x44) queue_audio(4, a, b, c, d);
        return 0;
    }
    if (group == 0x15c && slot == 0x14) { queue_audio(5, a, b, c, d); return 0; }
    if (group == 0x6c && slot == 0x38) {
        // Sound profile query: PXO callers (0x7e58, 0x7efe, 0x7fca, 0x8058) pass an
        // uninitialized stack struct and check profile mode at offset +0x84 (0 = Normal).
        if (c) memset((void *)c, 0, 0x100);
        return 0;
    }
    if (group == 0x164) {
        if (slot == 4) { vibration_enabled = a != 0; if (!a) queue_audio(7, 0, 0, 0, 0); }
        else if (slot == 8) vibration_strength = (int)a;
        else if (slot == 0x10 && vibration_enabled) queue_audio(6, a, (u32)vibration_strength, 0, 0);
        return 0;
    }
    if (group == 0x30 && slot == 8) return root_api[0x48 / 4];
    if (group == 0x30 && slot == 0xc) return a;
    if (group == 0x48 && slot == 8) { exit_requested = 1; return 1; }
    __android_log_print(ANDROID_LOG_WARN, "PXE", "Unimplemented service %03x/%03x", group, slot);
    return 0;
}

static void error(JNIEnv *env, const char *message) {
    jclass cls = (*env)->FindClass(env, "java/lang/IllegalStateException");
    (*env)->ThrowNew(env, cls, message);
}
/* Release one session, including partially initialized sessions. Saved files
 * remain on disk; their open handles are flushed and closed before unmapping. */
static void release_session(void) {
    for (int i = 1; i < 32; i++) {
        if (files[i]) fclose(files[i]);
        files[i] = NULL;
        file_used[i] = 0;
    }
    if (stubs && stubs != MAP_FAILED) munmap(stubs, 128 * 128 * 16);
    stubs = NULL;
    free(tables); tables = NULL;
    free(root_api); root_api = NULL;
    if (ro && ro != MAP_FAILED) munmap(ro, 0x106000);
    ro = NULL;
    if (rw && rw != MAP_FAILED) munmap(rw, 0x800000);
    rw = NULL;

    memset(framebuffer, 0, sizeof(framebuffer));
    memset(seen, 0, sizeof(seen));
    memset(audio_commands, 0, sizeof(audio_commands));
    memset(note_spawn_logged, 0, sizeof(note_spawn_logged));
    memset(note_spawn_ms, 0, sizeof(note_spawn_ms));
    clock_ms = 0; clock_anchor_ms = 0; clock_paused = 0;
    wise_tick_count = 0; frame_19576_count = 0;
    prev_scene = 0xffffffffu; prev_substate = 0xffffffffu;
    state_enter_ms = 0; state_enter_ticks = 0; state_enter_frames = 0;
    heartbeat_ms = 0; heartbeat_ticks = 0; heartbeat_frames = 0;
    tracked_song_start = 0; note_hit_logs = 0;
    audio_count = 0; audio_playing = 0; audio_position = 0; exit_requested = 0;
    vibration_enabled = 0; vibration_strength = 100;
    save_root[0] = '\0';
}
JNIEXPORT void JNICALL Java_world_music_recreation_NativeBridge_shutdown(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    release_session();
}
/* Load one live session. Java checks SHA-256; native code checks size
 * and signature before creating memory maps and applying relocations. */
JNIEXPORT void JNICALL Java_world_music_recreation_NativeBridge_boot(JNIEnv *env, jclass cls, jbyteArray image, jstring folder) {
    (void)cls;
    if (ro) return;
    if (sizeof(void *) != 4) { error(env, "The original requires 32-bit ARM."); return; }
    jsize len = (*env)->GetArrayLength(env, image);
    if (len != 8456605) { error(env, "Invalid original image size"); return; }
    uint8_t *blob = (uint8_t *)(*env)->GetByteArrayElements(env, image, NULL);
    if (memcmp(blob, "PXO4", 4)) { (*env)->ReleaseByteArrayElements(env, image, (jbyte *)blob, JNI_ABORT); error(env, "Invalid PXO signature"); return; }
    // Request an address hint without MAP_FIXED. If it is occupied, reject
    // loading rather than replacing memory owned by another mapping.
    uint8_t *data_map = mmap((void *)0x01000000, 0x800000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (data_map != (void *)0x01000000) {
        if (data_map != MAP_FAILED) munmap(data_map, 0x800000);
        (*env)->ReleaseByteArrayElements(env, image, (jbyte *)blob, JNI_ABORT);
        error(env, "Original data address unavailable"); return;
    }
    rw = data_map;
    ro = mmap(NULL, 0x106000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (ro == MAP_FAILED) { ro = NULL; error(env, "Cannot map original code"); goto done; }
    memcpy(ro, blob + desc, 0x105060);
    memcpy(rw + 0x1010, blob + 0x105a54, 0x70af04);
    // Deltas locate pointer words. RO pointers receive the loaded base;
    // RW pointers already use the original fixed addresses.
    u32 relative = 0, pos = 48, count = ((u32 *)blob)[4];
    for (u32 n = 0; n < count; n++) {
        u32 token = blob[pos++], v = token & 63, extra;
        if (v < 0x20) extra = 0;
        else if (v < 0x30) { extra = 1; v &= 15; }
        else if (v < 0x38) { extra = 2; v &= 7; }
        else if (v < 0x3c) { extra = 3; v &= 3; }
        else { error(env, "Invalid relocation"); goto done; }
        while (extra--) v = (v << 8) | blob[pos++];
        relative += v;
        u32 *location = relative < 0x105060 ? (u32 *)(ro + relative) : (u32 *)(rw + 0x1010 + relative - 0x105060);
        if (!(token >> 6)) *location += (u32)ro;
    }
    // Replace the firmware clock adapter in memory with the Android
    // monotonic clock. The on-disk asset remains unchanged.
    uint8_t *clock_adapter = ro + 0x1562 - desc;
    uint16_t *clock_thumb = (uint16_t *)clock_adapter;
    clock_thumb[0] = 0x4b01; // ldr r3, [pc, #4], literal is word-aligned
    clock_thumb[1] = 0x4718; // bx r3
    clock_thumb[2] = 0xbf00; // alignment
    memcpy(clock_adapter + 6, &(u32){(u32)game_clock}, 4);
    __builtin___clear_cache((char *)ro, (char *)ro + 0x105060);
    if (mprotect(ro, 0x106000, PROT_READ | PROT_EXEC)) { error(env, "Cannot execute original ARM code"); goto done; }
    root_api = calloc(128, 4);
    tables = calloc(128 * 128, 4);
    stubs = mmap(NULL, 128 * 128 * 16, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (!root_api || !tables || stubs == MAP_FAILED) { error(env, "Cannot create compatibility tables"); goto done; }
    for (u32 group = 0; group < 128; group++) {
        root_api[group] = (u32)(tables + group * 128);
        for (u32 slot = 0; slot < 128; slot++) {
            u32 index = group * 128 + slot;
            u32 *stub = stubs + index * 4;
            stub[0] = 0xe59fc000; // ldr ip, [pc]
            stub[1] = 0xe59ff000; // ldr pc, [pc]
            stub[2] = index;
            stub[3] = (u32)pxe_trampoline;
            tables[index] = (u32)stub;
        }
    }
    __builtin___clear_cache((char *)stubs, (char *)stubs + 128 * 128 * 16);
    if (mprotect(stubs, 128 * 128 * 16, PROT_READ | PROT_EXEC)) { error(env, "Cannot initialize platform services"); goto done; }
    const char *path = (*env)->GetStringUTFChars(env, folder, NULL);
    snprintf(save_root, sizeof(save_root), "%s/native-saves", path);
    (*env)->ReleaseStringUTFChars(env, folder, path);
    mkdir(save_root, 0700);
    clock_anchor_ms = monotonic_ms();
    clock_ms = 0;
    clock_paused = 0;
    wise_tick_count = 0;
    frame_19576_count = 0;
    prev_scene = 0xffffffffu;
    prev_substate = 0xffffffffu;
    u32 info[3] = {(u32)root_api, 0, 0};
    invoke(0x1a9e8, (u32)info, 0);
    invoke(0x1582, 0, 0);
done:
    (*env)->ReleaseByteArrayElements(env, image, (jbyte *)blob, JNI_ABORT);
    if ((*env)->ExceptionCheck(env)) release_session();
}
static void run_one_wise_tick(void) {
    // The original routine decides which timers expire during this tick.
    // Fields observed afterward are used only for diagnostic logging.
    u32 before_frame = *(u32 *)(rw + 0x70bec8);
    u32 before_scene = *(u32 *)(rw + 0x70be4c);
    u32 before_sub = *(u32 *)(rw + 0x70be50);
    invoke(0x15e6, 0, 0);
    u32 after_frame = *(u32 *)(rw + 0x70bec8);
    u32 after_scene = *(u32 *)(rw + 0x70be4c);
    u32 after_sub = *(u32 *)(rw + 0x70be50);
    int ran_19576 = (after_frame != before_frame) || (after_scene != before_scene) || (after_sub != before_sub);
    track_timing_metrics(ran_19576);
}
JNIEXPORT void JNICALL Java_world_music_recreation_NativeBridge_stepWiseTick(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    if (!ro) return;
    sync_clock();
    run_one_wise_tick();
}
JNIEXPORT void JNICALL Java_world_music_recreation_NativeBridge_setPaused(JNIEnv *env, jclass cls, jboolean paused) {
    (void)env; (void)cls;
    if (!ro) return;
    if (paused) {
        if (!clock_paused) {
            sync_clock();
            clock_paused = 1;
        }
    } else if (clock_paused) {
        clock_anchor_ms = monotonic_ms() - (int64_t)clock_ms;
        clock_paused = 0;
        sync_clock();
    }
}
JNIEXPORT void JNICALL Java_world_music_recreation_NativeBridge_step(JNIEnv *env, jclass cls, jint ticks) {
    (void)env; (void)cls;
    // Synthetic diagnostic time; the view uses stepWiseTick() and real time.
    for (int i = 0; ro && i < ticks && i < 100; i++) {
        clock_ms += 50;
        clock_anchor_ms = monotonic_ms() - (int64_t)clock_ms;
        write_clock_struct(0x0173fdac, clock_ms);
        run_one_wise_tick();
    }
}
JNIEXPORT void JNICALL Java_world_music_recreation_NativeBridge_touch(JNIEnv *env, jclass cls, jint type, jint x, jint y) {
    (void)env; (void)cls;
    if (!ro) return;
    sync_clock();
    invoke(type == 0 ? 0x165a : type == 1 ? 0x1664 : 0x166e, (u32)x, (u32)y);
}
JNIEXPORT void JNICALL Java_world_music_recreation_NativeBridge_pixels(JNIEnv *env, jclass cls, jintArray output) {
    (void)cls;
    // JNI requires 240 x 378 output integers. Convert RGB565 to ARGB
    // for display through an Android Bitmap.
    jint *pixels = (*env)->GetIntArrayElements(env, output, NULL);
    for (int i = 0; i < 240 * 378; i++) {
        u32 v = framebuffer[i];
        pixels[i] = (jint)(0xff000000 | (((v >> 11) * 255 / 31) << 16) | ((((v >> 5) & 63) * 255 / 63) << 8) | ((v & 31) * 255 / 31));
    }
    (*env)->ReleaseIntArrayElements(env, output, pixels, 0);
}
JNIEXPORT jintArray JNICALL Java_world_music_recreation_NativeBridge_audioCommands(JNIEnv *env, jclass cls) {
    (void)cls;
    jintArray a = (*env)->NewIntArray(env, audio_count);
    (*env)->SetIntArrayRegion(env, a, 0, audio_count, audio_commands);
    audio_count = 0; return a;
}
JNIEXPORT jbyteArray JNICALL Java_world_music_recreation_NativeBridge_audioData(JNIEnv *env, jclass cls, jint pointer, jint length) {
    (void)cls;
    uintptr_t p = (u32)pointer;
    if (length < 0 || length > 200000 || p < (uintptr_t)ro || p + length > (uintptr_t)ro + 0x105060) { error(env, "Audio outside original resources"); return NULL; }
    jbyteArray out = (*env)->NewByteArray(env, length);
    (*env)->SetByteArrayRegion(env, out, 0, length, (jbyte *)p); return out;
}
JNIEXPORT jintArray JNICALL Java_world_music_recreation_NativeBridge_state(JNIEnv *env, jclass cls) {
    (void)cls;
    int out[] = {0, 0, (int)clock_ms, audio_playing, audio_position, exit_requested};
    if (rw) {
        out[0] = *(int *)(rw + 0x70be4c);
        out[1] = *(int *)(rw + 0x70be50);
    }
    jintArray result = (*env)->NewIntArray(env, 6); (*env)->SetIntArrayRegion(env, result, 0, 6, out); return result;
}
