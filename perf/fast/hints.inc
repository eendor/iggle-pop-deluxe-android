// Register the thread actually executing the guest update/draw callbacks.
// A guest window can run on a different thread than the PE loader. Never
// pin cores or make dynamic power/thermal policy changes. API <=30 has no
// performance hint sessions; API >=31 may decline to provide one.
#include "android_perfhint.h"
#include <android/api-level.h>
#include <android/log.h>
#include <time.h>
static _Thread_local int ig_adpf;
static _Thread_local int64_t ig_work0;
static inline int64_t ig_cpu_ns(void) {
    struct timespec t;
    if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t))return 0;
    return (int64_t)t.tv_sec*INT64_C(1000000000)+t.tv_nsec;
}
static void ig_work_begin(void) {
    if (!ig_adpf) {
        ig_adpf=android_get_device_api_level()>=31 ? 1 : -1;
        if(ig_adpf>0) {
            recomp_perfhint_register_thread();
#ifdef IGGLE_TARGET_60
            recomp_perfhint_set_target_ns(16666667);
#else
            recomp_perfhint_set_target_ns(33333333);
#endif
        }
    }
    if(ig_adpf>0)ig_work0=ig_cpu_ns();
}
static void ig_work_end(void) {
    if(ig_adpf>0 && ig_work0>0) {
        int64_t end=ig_cpu_ns();
        if(end>ig_work0)recomp_perfhint_frame_done(end-ig_work0);
        ig_work0=0;
    }
}
static uint32_t ig_checked_deadline(uint32_t lo,uint32_t hi,uint32_t requested) {
    uint32_t adjusted=iggle_deadline(lo,hi,requested);
#ifdef IGGLE_QUEUE_TIMING
    static _Thread_local int logged;
    if(!logged) {
        __android_log_print(ANDROID_LOG_INFO,"iggle_dt",
            "deadline requested_hz=%u old_hi=%u old_lo=%u return_lo=%u", requested,hi,lo,adjusted);
        logged=1;
    }
#endif
    return adjusted;
}
