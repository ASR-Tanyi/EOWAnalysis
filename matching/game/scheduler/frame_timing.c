#include "../abi.h"

struct FrameService {
    unsigned char unknown[0x1d0];
    unsigned char scheduler[];
};

struct FrameTimingTask {
    const void *table;
    struct FrameService *service;
};

extern int64_t read_steady_clock(void)
    __asm__("_ZNSt3__16chrono12steady_clock3nowEv");
extern void f_7000357070(void *scheduler);

extern GAME_LOCAL int64_t previous_frame_time;
extern GAME_LOCAL int64_t frame_start_time;
extern GAME_LOCAL uint32_t frame_count;
extern GAME_LOCAL float frame_delta_max;
extern GAME_LOCAL float frame_delta;
extern GAME_LOCAL float elapsed_frame_time;
extern GAME_LOCAL float frame_rate;
extern GAME_LOCAL _Atomic float frame_scale_0;
extern GAME_LOCAL _Atomic float frame_scale_1;
extern GAME_LOCAL _Atomic float frame_scale_2;
extern GAME_LOCAL _Atomic float frame_scale_3;

static inline float seconds_between(int64_t begin, int64_t end) {
    return (float)((end - begin) / 1000) / 1000000.0f;
}

void f_7000356f58(const struct FrameTimingTask *task) {
    struct FrameService *service = task->service;
    int64_t now = read_steady_clock();
    int64_t previous = previous_frame_time;
    previous_frame_time = now;

    float seconds = __builtin_fmaxf(seconds_between(previous, now), 0.0f);
    float delta = seconds > frame_delta_max ? frame_delta_max : seconds;
    float elapsed = seconds_between(frame_start_time, now);
    ++frame_count;
    frame_delta = delta;
    elapsed_frame_time = elapsed;
    frame_rate = 1.0f / delta;

    float frame_scale = delta * 60.0f;
    __c11_atomic_store(&frame_scale_0, frame_scale, __ATOMIC_RELEASE);
    __c11_atomic_store(&frame_scale_1, frame_scale, __ATOMIC_RELEASE);
    __c11_atomic_store(&frame_scale_2, frame_scale, __ATOMIC_RELEASE);
    __c11_atomic_store(&frame_scale_3, frame_scale, __ATOMIC_RELEASE);
    f_7000357070(service->scheduler);
}
