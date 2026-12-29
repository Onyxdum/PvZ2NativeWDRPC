/* SDL audio sink for the emulated OpenSL buffer-queue player -- see
 * include/pvz2native/audio/audio_output.h for the threading contract.
 *
 * Deliberately dumb: a FIFO of host-owned PCM blocks, an SDL callback that
 * drains it, and a counter of finished blocks for the main thread to pick up.
 * All the OpenSL semantics live in opensles.cpp; this file knows only about
 * bytes and the device.
 */

#include <pvz2native/audio/audio_output.h>
#include <pvz2native/config.h>
#include <pvz2native/log.h>

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace pvz2native {
namespace audio {
namespace {

std::mutex g_lock;                        /* guards everything below */
SDL_AudioDeviceID g_device = 0;
std::deque<std::vector<std::uint8_t>> g_queue;
std::size_t g_head_offset = 0;            /* bytes of g_queue.front() already played */
std::uint32_t g_completed = 0;            /* finished buffers not yet reported to the guest */
bool g_playing = false;

/* Wakes the guest thread parked in wait_for_completion(). Signalled from
 * whichever thread produced the completion -- SDL's audio thread when a buffer
 * finished playing, or the caller of clear()/shutdown(). */
std::condition_variable g_completion_cv;
bool g_shutdown = false;

/* Current format, so configure() can skip a reopen when nothing changed. */
int g_channels = 0, g_rate = 0, g_bits = 0;

/* Health counters -- see audio::diag(). Atomic so the callback thread and the
 * main-thread reader need no shared lock. */
std::atomic<std::uint64_t> g_underruns{0};
std::atomic<std::uint64_t> g_enqueue_fails{0};
std::atomic<bool> g_window_focused{true};
std::atomic<bool> g_silenced{false}; /* pvz2_audio_silence_game */
float g_silence_gain = 1.0f;         /* audio thread */

/* A runaway producer must not grow this without bound. The game keeps only a
 * handful of buffers in flight; far more than that means something is wrong. */
constexpr std::size_t kMaxQueued = 64;

/* Fades the game out while the Jukebox plays and back in afterwards. The engine keeps running, so its music
 * goes on from wherever it is. */
void apply_silence(Uint8 *stream, int len, int channels, int rate, int bits) {
    const float target = g_silenced.load(std::memory_order_relaxed) ? 0.0f : 1.0f;
    if (g_silence_gain == 1.0f && target == 1.0f) return;
    if (bits == 8 || channels <= 0 || rate <= 0 || (g_silence_gain == 0.0f && target == 0.0f)) {
        g_silence_gain = target;
        if (target == 0.0f) std::memset(stream, bits == 8 ? 0x80 : 0, (std::size_t)len);
        return;
    }
    const float step = 1.0f / ((float)rate * 0.4f);
    auto *s = reinterpret_cast<std::int16_t *>(stream);
    for (int n = len / (2 * channels); n > 0; --n) {
        g_silence_gain = target > g_silence_gain ? std::min(target, g_silence_gain + step)
                                                 : std::max(target, g_silence_gain - step);
        for (int c = 0; c < channels; ++c, ++s) *s = (std::int16_t)((float)*s * g_silence_gain);
    }
}

/* Pulls `len` bytes out of the FIFO. Runs on SDL's audio thread and touches
 * host memory only. Silence-fills whatever it cannot satisfy, which is what an
 * underrun should sound like rather than repeating the last block. */
void SDLCALL audio_callback(void * /*user*/, Uint8 *stream, int len) {
    std::unique_lock<std::mutex> lk(g_lock);
    const std::uint32_t completed_before = g_completed;
    int written = 0;
    while (written < len && g_playing && !g_queue.empty()) {
        std::vector<std::uint8_t> &front = g_queue.front();
        const std::size_t avail = front.size() - g_head_offset;
        const std::size_t want = (std::size_t)(len - written);
        const std::size_t n = avail < want ? avail : want;
        std::memcpy(stream + written, front.data() + g_head_offset, n);
        written += (int)n;
        g_head_offset += n;
        if (g_head_offset >= front.size()) { /* this buffer has fully played */
            g_queue.pop_front();
            g_head_offset = 0;
            ++g_completed;
        }
    }
    if (written < len) {
        std::memset(stream + written, 0, (std::size_t)(len - written));
        /* Only a real starvation counts: silence while stopped/paused is expected
         * and not a fault. */
        if (g_playing) {
            g_underruns.fetch_add(1, std::memory_order_relaxed);
            /* Keep the completion loop alive across the underrun. bq_pump_thread
             * runs ONLY when a completion is produced, and it is the sole place
             * Wwise re-submits audio (CAkSinkOpenSL enqueues from inside that
             * callback). If a starved callback produced no completion, the pump
             * would never wake again: no buffer plays, so nothing completes, so
             * nothing refills -- a permanent stall. Wwise then backs its command
             * queue up until a caller blocks on it ("audio command queue is
             * full", the hang heard as the last DMA buffer looping). Synthesising
             * one completion per starved callback keeps Wwise prompted at the
             * buffer rate -- exactly what a real OpenSL callback does as each
             * queue slot frees -- so it re-primes and recovers instead of dying.
             * Only when this callback produced no real completion, so a busy
             * stream is never double-counted. */
            if (g_completed == completed_before) ++g_completed;
        }
    }
    /* Notified with the lock dropped: the waiter is a guest thread that will
     * immediately want g_lock back, and this is SDL's audio thread, which must
     * return in time for the next block. */
    const bool produced = g_completed != completed_before;
    const int channels = g_channels, rate = g_rate, bits = g_bits;
    lk.unlock();
    if (pvz2_audio_is_bg_muted()) {
        std::memset(stream, 0, (std::size_t)len);
    }
    apply_silence(stream, len, channels, rate, bits);
    if (produced) g_completion_cv.notify_one();
}

constexpr Uint16 kDeviceSamples = 1024;

/* The silent sink: with no sound output to open (no speakers or headphones, or the driver refuses), this
 * thread takes the game's buffers at the pace a device would. The game's audio engine only moves when its
 * buffers are played, and entering a level waits for it: without a sink the game hung there. A pointer,
 * so that exit() with the thread still running does not run into std::thread's destructor. */
std::thread *g_null_thread = nullptr;
std::atomic<bool> g_null_stop{false};
constexpr auto kReopenEvery = std::chrono::seconds(5);

SDL_AudioDeviceID open_device(int channels, int rate, int bits) {
    SDL_AudioSpec want{};
    want.freq = rate;
    want.format = (bits == 8) ? AUDIO_U8 : AUDIO_S16SYS;
    want.channels = (Uint8)channels;
    /* Small enough to keep latency low, large enough that the per-callback cost
     * stays negligible at the rates the game uses. */
    want.samples = kDeviceSamples;
    want.callback = audio_callback;

    SDL_AudioSpec have{};
    /* No format changes allowed: the game hands us PCM in exactly one layout,
     * and letting SDL silently convert channels or width would misinterpret it. */
    return SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
}

void null_sink(int channels, int rate, int bits) {
    using clock = std::chrono::steady_clock;
    std::vector<Uint8> block((std::size_t)kDeviceSamples * channels * (bits / 8));
    const auto period = std::chrono::microseconds(1000000LL * kDeviceSamples / rate);
    auto next = clock::now() + period;
    auto reopen = clock::now() + kReopenEvery;
    while (!g_null_stop.load()) {
        std::this_thread::sleep_until(next);
        next += period;
        const auto now = clock::now();
        if (now > next + period * 8) next = now + period; /* the PC slept: do not race to catch up */
        bool playing;
        {
            std::lock_guard<std::mutex> lk(g_lock);
            playing = g_playing;
        }
        if (playing) audio_callback(nullptr, block.data(), (int)block.size());
        if (now < reopen || SDL_WasInit(SDL_INIT_AUDIO) == 0) continue;

        /* An output may have been plugged in since. */
        const SDL_AudioDeviceID dev = open_device(channels, rate, bits);
        reopen = clock::now() + kReopenEvery;
        if (dev == 0) continue;
        {
            std::lock_guard<std::mutex> lk(g_lock);
            g_device = dev;
            playing = g_playing;
        }
        SDL_PauseAudioDevice(dev, playing ? 0 : 1);
        pvz2_log("[audio] a sound output is available now -- device open");
        return;
    }
}

/* Call with g_lock NOT held: the thread takes it. */
void stop_null_sink() {
    if (g_null_thread == nullptr) return;
    g_null_stop.store(true);
    g_null_thread->join();
    delete g_null_thread;
    g_null_thread = nullptr;
    g_null_stop.store(false);
}

/* Closes the device with the lock NOT held -- SDL_CloseAudioDevice waits for
 * the callback to finish, and the callback takes g_lock. */
void close_device_locked(SDL_AudioDeviceID dev) {
    if (dev != 0) SDL_CloseAudioDevice(dev);
}

}  // namespace

bool configure(int channels, int sample_rate_hz, int bits_per_sample) {
    SDL_AudioDeviceID old = 0;
    {
        std::lock_guard<std::mutex> lk(g_lock);
        if ((g_device != 0 || g_null_thread != nullptr) && channels == g_channels && sample_rate_hz == g_rate &&
            bits_per_sample == g_bits) {
            return true; /* already open in exactly this format */
        }
    }
    stop_null_sink();
    {
        std::lock_guard<std::mutex> lk(g_lock);
        old = g_device;
        g_device = 0;
        g_queue.clear();
        g_head_offset = 0;
        g_completed = 0;
    }
    close_device_locked(old);

    SDL_AudioDeviceID dev = 0;
    if (SDL_WasInit(SDL_INIT_AUDIO) == 0 && SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
        pvz2_log("[audio] SDL_InitSubSystem(AUDIO) failed: %s", SDL_GetError());
    } else {
        dev = open_device(channels, sample_rate_hz, bits_per_sample);
        if (dev == 0)
            pvz2_log("[audio] SDL_OpenAudioDevice(%d Hz, %d ch, %d bit) failed: %s",
                     sample_rate_hz, channels, bits_per_sample, SDL_GetError());
    }

    {
        std::lock_guard<std::mutex> lk(g_lock);
        g_device = dev;
        g_channels = channels;
        g_rate = sample_rate_hz;
        g_bits = bits_per_sample;
    }
    if (dev == 0) {
        g_null_thread = new std::thread(null_sink, channels, sample_rate_hz, bits_per_sample);
        pvz2_log("[audio] no sound output -- the game goes on in silence");
        return true;
    }
    SDL_PauseAudioDevice(dev, g_playing ? 0 : 1);
    pvz2_log("[audio] device open -- %d Hz, %d ch, %d bit", sample_rate_hz, channels,
             bits_per_sample);
    return true;
}

void set_playing(bool playing) {
    SDL_AudioDeviceID dev;
    {
        std::lock_guard<std::mutex> lk(g_lock);
        g_playing = playing;
        dev = g_device;
    }
    if (dev != 0) SDL_PauseAudioDevice(dev, playing ? 0 : 1);
}

bool enqueue(const void *pcm, std::size_t bytes) {
    if (pcm == nullptr || bytes == 0) return false;
    std::lock_guard<std::mutex> lk(g_lock);
    if ((g_device == 0 && g_null_thread == nullptr) || g_queue.size() >= kMaxQueued) {
        g_enqueue_fails.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    const std::uint8_t *p = static_cast<const std::uint8_t *>(pcm);
    g_queue.emplace_back(p, p + bytes);
    return true;
}

void diag(std::uint64_t &underruns, std::uint64_t &enqueue_fails) {
    underruns = g_underruns.load(std::memory_order_relaxed);
    enqueue_fails = g_enqueue_fails.load(std::memory_order_relaxed);
}

void clear() {
    {
        std::lock_guard<std::mutex> lk(g_lock);
        /* Everything dropped still owes the guest a completion, or it will wait
         * forever for buffers it will never hear about again. */
        g_completed += (std::uint32_t)g_queue.size();
        g_queue.clear();
        g_head_offset = 0;
    }
    g_completion_cv.notify_all();
}

std::uint32_t queued_count() {
    std::lock_guard<std::mutex> lk(g_lock);
    return (std::uint32_t)g_queue.size();
}

bool take_completion() {
    std::lock_guard<std::mutex> lk(g_lock);
    if (g_completed == 0) return false;
    --g_completed;
    return true;
}

bool wait_for_completion() {
    std::unique_lock<std::mutex> lk(g_lock);
    /* Wait for a completion, but only up to a short timeout -- NOT forever.
     *
     * On a real completion, consume it and return true (the caller refills the
     * queue). On TIMEOUT with no completion, still return true, so the caller
     * ticks Wwise anyway. This is the fix for the intermittent "tid=7 stuck in
     * sem_wait" hang: Wwise's audio thread is woken only from inside its
     * buffer-queue callback, which the pump runs once per completion -- so ANY
     * gap in the SDL callback delivering completions (the device paused,
     * reconfigured, or momentarily CPU-starved) leaves that thread asleep, its
     * command queue backing up until it fills and the game hangs. A periodic
     * tick guarantees the callback runs regularly regardless. Wwise's own
     * "is data needed" check makes a tick a no-op when the buffer queue is
     * already full, so ticking on a timeout cannot overfill the queue. */
    g_completion_cv.wait_for(lk, std::chrono::milliseconds(15),
                             [] { return g_completed != 0 || g_shutdown; });
    if (g_shutdown) return false;
    if (g_completed != 0) --g_completed;
    return true; /* completion consumed, or timed out -- either way, tick Wwise */
}

void shutdown() {
    stop_null_sink();
    SDL_AudioDeviceID dev;
    {
        std::lock_guard<std::mutex> lk(g_lock);
        dev = g_device;
        g_device = 0;
        g_queue.clear();
        g_head_offset = 0;
        g_completed = 0;
        g_playing = false;
        /* Released before the device closes: the callback thread is a guest
         * thread and must be allowed to unwind out of the JIT. */
        g_shutdown = true;
    }
    g_completion_cv.notify_all();
    close_device_locked(dev);
}

}  // namespace audio
}  // namespace pvz2native

extern "C" void pvz2_audio_set_window_focused(int focused) {
    pvz2native::audio::g_window_focused.store(focused != 0, std::memory_order_relaxed);
}

extern "C" void pvz2_audio_silence_game(int silent) {
    pvz2native::audio::g_silenced.store(silent != 0, std::memory_order_relaxed);
}

extern "C" int pvz2_audio_is_game_silenced(void) {
    return pvz2native::audio::g_silenced.load(std::memory_order_relaxed) ? 1 : 0;
}

extern "C" int pvz2_audio_is_bg_muted(void) {
    const pvz2_config_t *cfg = pvz2_config();
    if (!cfg || !cfg->mute_in_background) return 0;
    return pvz2native::audio::g_window_focused.load(std::memory_order_relaxed) ? 0 : 1;
}
