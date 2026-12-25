/* jukebox_player.cpp -- see jukebox_player.h. */

#include <pvz2native/audio/jukebox_player.h>
#include <pvz2native/config.h>
#include <pvz2native/log.h>

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

namespace pvz2native {
namespace jukebox {
namespace {

constexpr int kRate = 48000;
constexpr std::size_t kRingFrames = kRate * 2;
constexpr int kBlock = 1024;
constexpr float kFadeStep = 1.0f / (kRate * 0.25f); /* play, pause and stop */

using Ogg = std::shared_ptr<std::vector<std::uint8_t>>;

/* One clip being decoded, resampled to the device's rate. */
class Voice {
public:
    Voice(Ogg ogg, const Clip *clip) : clip(clip), ogg_(std::move(ogg)) {
        int err = 0;
        v_ = ogg_ && !ogg_->empty() ? stb_vorbis_open_memory(ogg_->data(), (int)ogg_->size(), &err, nullptr) : nullptr;
        if (v_) {
            const stb_vorbis_info i = stb_vorbis_get_info(v_);
            step_ = (double)i.sample_rate / kRate;
            channels_ = i.channels;
        }
        if (!v_ || channels_ < 1 || step_ <= 0.0) end_ = true;
    }
    ~Voice() {
        if (v_) stb_vorbis_close(v_);
    }
    Voice(const Voice &) = delete;
    Voice &operator=(const Voice &) = delete;

    bool ok() const { return v_ != nullptr; }

    /* Starts `seconds` into the file. */
    void seek(double seconds) {
        if (end_ || seconds <= 0.0) return;
        const double at = seconds * step_ * kRate;
        const auto frame = (unsigned)at;
        pos_ = 1.0 + (at - frame);
        if (stb_vorbis_seek(v_, frame)) return;
        /* No usable positions in the file: decode up to there. */
        stb_vorbis_seek_start(v_);
        for (unsigned left = frame; left > 0 && !end_;) {
            const unsigned got = decode((int)std::min(left, 4096u));
            left -= std::min(left, got);
            buf_.assign(2, 0.0f);
        }
    }

    /* The next output frame. */
    void next(float &l, float &r) {
        while (!end_ && (std::size_t)pos_ + 2 >= buf_.size() / 2) {
            const std::size_t drop = std::min((std::size_t)pos_ - 1, buf_.size() / 2);
            buf_.erase(buf_.begin(), buf_.begin() + (std::ptrdiff_t)(drop * 2));
            pos_ -= (double)drop;
            decode(4096);
        }
        const std::size_t i = (std::size_t)pos_, n = buf_.size() / 2;
        const float f = (float)(pos_ - (double)i);
        pos_ += step_;
        float out[2];
        for (int c = 0; c < 2; ++c) {
            auto s = [&](std::size_t k) { return k < n ? buf_[k * 2 + (std::size_t)c] : 0.0f; };
            const float a = s(i - 1), b = s(i), d = s(i + 1), e = s(i + 2);
            /* Catmull-Rom */
            out[c] = b + 0.5f * f * (d - a + f * (2.0f * a - 5.0f * b + 4.0f * d - e + f * (3.0f * (b - d) + e - a)));
        }
        l = out[0];
        r = out[1];
    }

    const Clip *clip;

private:
    unsigned decode(int frames) {
        tmp_.resize((std::size_t)frames * (std::size_t)channels_);
        const int got = stb_vorbis_get_samples_float_interleaved(v_, channels_, tmp_.data(), (int)tmp_.size());
        if (got <= 0) {
            end_ = true;
            return 0;
        }
        for (int i = 0; i < got; ++i) {
            const float *s = &tmp_[(std::size_t)i * (std::size_t)channels_];
            buf_.push_back(s[0]);
            buf_.push_back(channels_ > 1 ? s[1] : s[0]);
        }
        return (unsigned)got;
    }

    Ogg ogg_;
    stb_vorbis *v_ = nullptr;
    int channels_ = 0;
    double step_ = 1.0;
    std::vector<float> buf_ = {0.0f, 0.0f}; /* stereo; one frame of history before pos_ */
    std::vector<float> tmp_;
    double pos_ = 1.0;
    bool end_ = false;
};

float points_at(const std::vector<Clip::Point> &p, double t, float none) {
    if (p.empty()) return none;
    if (t <= p.front().t) return p.front().v;
    for (std::size_t i = 1; i < p.size(); ++i) {
        if (t >= p[i].t) continue;
        if (p[i - 1].hold) return p[i - 1].v;
        const double span = p[i].t - p[i - 1].t;
        return span <= 0.0 ? p[i].v : (float)(p[i - 1].v + (p[i].v - p[i - 1].v) * (t - p[i - 1].t) / span);
    }
    return p.back().v;
}

float clip_gain(const Clip &c, double t) {
    return c.gain * points_at(c.fade_in, t, 1.0f) * points_at(c.fade_out, t, 1.0f) *
           std::max(0.0f, 1.0f + points_at(c.volume, t, 0.0f));
}

/* Loud songs go a little over full scale: bend the last part instead of cutting it. */
float soft(float x) {
    constexpr float kKnee = 0.85f;
    const float a = std::fabs(x);
    if (a <= kKnee) return x;
    return std::copysign(kKnee + (1.0f - kKnee) * std::tanh((a - kKnee) / (1.0f - kKnee)), x);
}

/* Never destroyed: SDL's audio thread and the worker may outlive the static destructors at a hard exit. */
struct Shared {
    std::mutex lock; /* everything down to `ring_n` */
    std::condition_variable wake;
    bool quit = false;
    std::string obb;
    PlayerState::Library library = PlayerState::Library::Loading;
    std::vector<SongInfo> songs;
    unsigned want = 0; /* counts orders; the worker drops what it was doing when it changes */
    int song = -1;
    double from = 0;
    bool failed = false, finished = false;
    double total = 0;
    std::int64_t base = 0; /* frame of the song the ring's next frame is */
    std::vector<std::int16_t> ring;
    std::size_t ring_at = 0, ring_n = 0; /* in frames */

    std::atomic<bool> playing{false}, stopping{false};
    std::atomic<float> volume{1.0f};
    float gain = 0, vol = 0; /* audio thread */
    std::atomic<bool> silent{true};

    std::thread worker;
    SDL_AudioDeviceID dev = 0;
};
Shared &g = *new Shared;

void SDLCALL callback(void *, Uint8 *stream, int len) {
    auto *out = reinterpret_cast<std::int16_t *>(stream);
    const int frames = len / 4;
    std::memset(stream, 0, (std::size_t)len);
    const bool on = g.playing.load();
    const float vol = pvz2_audio_is_bg_muted() ? 0.0f : g.volume.load();
    std::unique_lock<std::mutex> lk(g.lock);
    int i = 0;
    for (; i < frames && g.ring_n > 0; ++i) {
        g.gain = on ? std::min(1.0f, g.gain + kFadeStep) : std::max(0.0f, g.gain - kFadeStep);
        if (!on && g.gain <= 0.0f) break;
        g.vol += std::max(-kFadeStep * 4, std::min(kFadeStep * 4, vol - g.vol));
        const float k = g.gain * g.vol;
        out[i * 2] = (std::int16_t)std::lrintf(g.ring[g.ring_at * 2] * k);
        out[i * 2 + 1] = (std::int16_t)std::lrintf(g.ring[g.ring_at * 2 + 1] * k);
        g.ring_at = (g.ring_at + 1) % kRingFrames;
        --g.ring_n;
        ++g.base;
    }
    if (g.ring_n == 0 && !on) g.gain = 0.0f;
    g.silent.store(!on && g.gain <= 0.0f);
}

/* The song being mixed (worker thread). */
struct Mix {
    Library &lib;
    Timeline line;
    std::map<std::uint32_t, Ogg> files;
    std::vector<std::unique_ptr<Voice>> voices;
    std::int64_t frame = 0;
    bool broken = false;

    Ogg file(std::uint32_t wem) {
        Ogg &o = files[wem];
        if (!o) {
            o = std::make_shared<std::vector<std::uint8_t>>();
            if (!lib.read_ogg(wem, *o)) {
                pvz2_log("[jukebox] music file %u could not be read", wem);
                o->clear();
                broken = true;
            }
        }
        return o;
    }

    void seek(double seconds) {
        voices.clear();
        frame = (std::int64_t)(seconds * kRate);
    }

    bool block(std::int16_t *out) {
        const double t0 = (double)frame / kRate;
        if (t0 >= line.total) return false;
        const double t1 = t0 + (double)kBlock / kRate;
        voices.erase(std::remove_if(voices.begin(), voices.end(),
                                    [&](const auto &v) { return v->clip->at + v->clip->len <= t0; }),
                     voices.end());
        for (const Clip &c : line.clips) {
            if (c.at >= t1 || c.at + c.len <= t0) continue;
            if (std::any_of(voices.begin(), voices.end(), [&](const auto &v) { return v->clip == &c; })) continue;
            auto v = std::make_unique<Voice>(file(c.wem), &c);
            v->seek(c.skip + std::max(0.0, t0 - c.at));
            voices.push_back(std::move(v));
        }
        float mix[kBlock * 2] = {};
        for (const auto &v : voices) {
            const Clip &c = *v->clip;
            const int first = std::max(0, (int)std::lrint((c.at - t0) * kRate));
            const int last = std::min(kBlock, (int)std::lrint((c.at + c.len - t0) * kRate));
            float g0 = clip_gain(c, t0 + (double)first / kRate - c.at);
            for (int i = first; i < last;) {
                const int to = std::min(last, i + 64);
                const float g1 = clip_gain(c, t0 + (double)to / kRate - c.at);
                for (const int from = i; i < to; ++i) {
                    float l, r;
                    v->next(l, r);
                    const float k = g0 + (g1 - g0) * (float)(i - from) / (float)(to - from);
                    mix[i * 2] += l * k;
                    mix[i * 2 + 1] += r * k;
                }
                g0 = g1;
            }
        }
        for (int i = 0; i < kBlock; ++i) {
            float k = 1.0f;
            const double t = t0 + (double)i / kRate;
            if (line.fade_from >= 0.0 && t > line.fade_from) {
                const auto left = (float)std::max(0.0, (line.total - t) / (line.total - line.fade_from));
                k *= left * left;
            }
            for (int c = 0; c < 2; ++c)
                out[i * 2 + c] = (std::int16_t)std::lrintf(32767.0f * soft(mix[i * 2 + c] * k));
        }
        frame += kBlock;
        return true;
    }
};

void worker_main() {
    Library lib;
    std::string obb;
    {
        std::lock_guard<std::mutex> lk(g.lock);
        obb = g.obb;
    }
    const bool ok = lib.open(obb);
    {
        std::lock_guard<std::mutex> lk(g.lock);
        g.library = ok ? PlayerState::Library::Ready : PlayerState::Library::Failed;
        g.songs = lib.songs();
    }
    if (!ok) {
        pvz2_log("[jukebox] no songs could be read from %s", obb.c_str());
        return;
    }
    Mix mix{lib, {}, {}, {}, 0, false};
    unsigned doing = 0;
    int song = -1;
    bool more = false;
    std::int16_t pcm[kBlock * 2];
    for (;;) {
        double from = 0;
        bool order = false;
        {
            std::unique_lock<std::mutex> lk(g.lock);
            g.wake.wait_for(lk, std::chrono::milliseconds(more ? 40 : 500), [&] {
                return g.quit || g.want != doing || (more && g.ring_n + kBlock <= kRingFrames);
            });
            if (g.quit) return;
            if (g.want != doing) {
                doing = g.want;
                order = true;
                from = g.from;
                if (song != g.song) {
                    song = g.song;
                    mix.voices.clear();
                    mix.files.clear();
                    mix.line = Timeline{};
                    mix.broken = false;
                    if (song >= 0) lib.timeline(song, mix.line);
                }
                g.total = mix.line.total;
                from = std::max(0.0, std::min(from, mix.line.total - 0.05));
                g.base = (std::int64_t)(from * kRate);
                g.ring_at = g.ring_n = 0;
            }
        }
        if (order) {
            mix.seek(from);
            more = song >= 0;
        }
        if (!more) continue;
        {
            std::lock_guard<std::mutex> lk(g.lock);
            if (g.ring_n + kBlock > kRingFrames) continue;
        }
        const Uint32 t0 = SDL_GetTicks();
        const bool got = mix.block(pcm);
        if (order && pvz2_config()->verbose)
            pvz2_log("[jukebox] song %d from %.1f s: first sound mixed in %u ms", song, from, SDL_GetTicks() - t0);
        std::lock_guard<std::mutex> lk(g.lock);
        if (g.want != doing) continue;
        if (mix.broken) {
            g.failed = true;
            more = false;
        } else if (!got) {
            g.finished = true;
            more = false;
        } else {
            for (int i = 0; i < kBlock; ++i) {
                const std::size_t at = (g.ring_at + g.ring_n) % kRingFrames;
                g.ring[at * 2] = pcm[i * 2];
                g.ring[at * 2 + 1] = pcm[i * 2 + 1];
                ++g.ring_n;
            }
        }
    }
}

bool open_device() {
    if (g.dev) return true;
    if (SDL_WasInit(SDL_INIT_AUDIO) == 0 && SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) return false;
    SDL_AudioSpec want{}, have{};
    want.freq = kRate;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = callback;
    g.gain = 0.0f;
    g.vol = g.volume.load();
    g.dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (!g.dev) {
        pvz2_log("[jukebox] SDL_OpenAudioDevice failed: %s", SDL_GetError());
        return false;
    }
    SDL_PauseAudioDevice(g.dev, 0);
    return true;
}

void order(int song, double from) {
    std::lock_guard<std::mutex> lk(g.lock);
    g.song = song;
    g.from = from;
    g.failed = g.finished = false;
    g.ring_at = g.ring_n = 0;
    g.base = (std::int64_t)(from * kRate);
    ++g.want;
    g.wake.notify_one();
}

}  // namespace

void player_start(const std::string &obb_path) {
    if (g.worker.joinable()) return;
    g.ring.assign(kRingFrames * 2, 0);
    g.obb = obb_path;
    g.worker = std::thread(worker_main);
}

std::vector<SongInfo> player_songs() {
    std::lock_guard<std::mutex> lk(g.lock);
    return g.songs;
}

PlayerState player_state() {
    std::lock_guard<std::mutex> lk(g.lock);
    PlayerState s;
    s.library = g.library;
    s.song = g.song;
    s.playing = g.playing.load();
    s.failed = g.failed;
    s.loading = g.song >= 0 && !g.failed && !g.finished && g.ring_n == 0;
    s.total = g.total;
    s.position = std::min(g.total, (double)g.base / kRate);
    return s;
}

void player_play(int song, double from) {
    g.stopping.store(false);
    if (!open_device()) {
        std::lock_guard<std::mutex> lk(g.lock);
        g.song = song;
        g.failed = true;
        return;
    }
    order(song, from);
    g.playing.store(true);
}

void player_pause(bool paused) {
    if (!g.dev || g.stopping.load()) return;
    g.playing.store(!paused);
}

void player_seek(double seconds) {
    int song;
    {
        std::lock_guard<std::mutex> lk(g.lock);
        song = g.song;
    }
    if (song >= 0) order(song, std::max(0.0, seconds));
}

void player_stop() {
    g.playing.store(false);
    g.stopping.store(g.dev != 0);
    if (!g.dev) order(-1, 0.0); /* the device never opened */
}

void player_set_volume(float v) { g.volume.store(std::max(0.0f, std::min(1.0f, v))); }

bool player_tick() {
    bool ended = false, failed;
    {
        std::lock_guard<std::mutex> lk(g.lock);
        failed = g.failed;
        if (g.finished && g.ring_n == 0) {
            g.finished = false;
            ended = g.playing.load();
        }
    }
    if (failed || ended) g.playing.store(false);
    pvz2_audio_silence_game(g.playing.load() || ended ? 1 : 0);
    /* Closed and faded out: let go of the device and the song. */
    if (g.stopping.load() && g.dev && g.silent.load()) {
        SDL_CloseAudioDevice(g.dev);
        g.dev = 0;
        g.stopping.store(false);
        order(-1, 0.0);
    }
    return ended;
}

void player_shutdown() {
    pvz2_audio_silence_game(0);
    g.playing.store(false);
    if (g.dev) SDL_CloseAudioDevice(g.dev);
    g.dev = 0;
    if (!g.worker.joinable()) return;
    {
        std::lock_guard<std::mutex> lk(g.lock);
        g.quit = true;
        g.wake.notify_one();
    }
    g.worker.join();
}

}  // namespace jukebox
}  // namespace pvz2native
