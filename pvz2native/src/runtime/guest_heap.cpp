#include <pvz2native/runtime/guest_heap.h>
#include <pvz2native/log.h>

#include <pvz2native/config.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace pvz2native {

/* --- address tables --------------------------------------------------------- */

GuestHeap::AddrTable::AddrTable() : slots_(1u << 12), shift_(64 - 12) {}

uint32_t *GuestHeap::AddrTable::find(uint32_t key) {
    const size_t mask = slots_.size() - 1;
    for (size_t i = home(key);; i = (i + 1) & mask) {
        if (slots_[i].key == key) return key != 0 ? &slots_[i].value : nullptr;
        if (slots_[i].key == 0) return nullptr;
    }
}

void GuestHeap::AddrTable::place(uint32_t key, uint32_t value) {
    const size_t mask = slots_.size() - 1;
    size_t i = home(key);
    while (slots_[i].key != 0) i = (i + 1) & mask;
    slots_[i] = {key, value};
}

void GuestHeap::AddrTable::insert(uint32_t key, uint32_t value) {
    if ((count_ + 1) * 2 > slots_.size()) { /* never more than half full */
        std::vector<Slot> old(slots_.size() * 2);
        old.swap(slots_);
        --shift_;
        for (const Slot &s : old)
            if (s.key != 0) place(s.key, s.value);
    }
    place(key, value);
    ++count_;
}

void GuestHeap::AddrTable::erase(uint32_t *value) {
    const size_t mask = slots_.size() - 1;
    size_t gap = (size_t)(reinterpret_cast<Slot *>(reinterpret_cast<char *>(value) - offsetof(Slot, value)) - slots_.data());
    /* Close the gap: every later slot of the run that may live there moves back. */
    for (size_t i = (gap + 1) & mask; slots_[i].key != 0; i = (i + 1) & mask) {
        if (((i - home(slots_[i].key)) & mask) >= ((i - gap) & mask)) {
            slots_[gap] = slots_[i];
            gap = i;
        }
    }
    slots_[gap] = {};
    --count_;
}

/* --- holes ------------------------------------------------------------------ */

void GuestHeap::add_hole(uint32_t addr, uint32_t size) {
    uint32_t n = unused_nodes_;
    if (n != kNone) {
        unused_nodes_ = nodes_[n].next;
    } else {
        n = (uint32_t)nodes_.size();
        nodes_.emplace_back();
    }
    FreeNode &h = nodes_[n];
    h.addr = addr;
    h.size = size;
    h.prev = h.next = kNone;
    const uint32_t bin = size >> 3;
    if (bin < kSmallBins) {
        h.prev = bin_tail_[bin];
        if (h.prev != kNone) nodes_[h.prev].next = n;
        else bin_head_[bin] = n;
        bin_tail_[bin] = n;
        bin_bits_[bin / 64] |= 1ull << (bin % 64);
        bin_words_[bin / 4096] |= 1ull << (bin / 64 % 64);
    } else {
        h.large_it = large_.emplace(size, n);
    }
    hole_at_.insert(addr, n);
    hole_ending_.insert(addr + size, n);
    ++holes_;
}

void GuestHeap::remove_hole(uint32_t n) {
    FreeNode &h = nodes_[n];
    const uint32_t bin = h.size >> 3;
    if (bin < kSmallBins) {
        (h.prev != kNone ? nodes_[h.prev].next : bin_head_[bin]) = h.next;
        (h.next != kNone ? nodes_[h.next].prev : bin_tail_[bin]) = h.prev;
        if (bin_head_[bin] == kNone && (bin_bits_[bin / 64] &= ~(1ull << (bin % 64))) == 0)
            bin_words_[bin / 4096] &= ~(1ull << (bin / 64 % 64));
    } else {
        large_.erase(h.large_it);
    }
    hole_at_.erase(hole_at_.find(h.addr));
    hole_ending_.erase(hole_ending_.find(h.addr + h.size));
    h.next = unused_nodes_;
    unused_nodes_ = n;
    --holes_;
}

uint32_t GuestHeap::first_hole(uint32_t min_size) const {
    const uint32_t bin = (min_size + 7u) >> 3;
    if (bin < kSmallBins) {
        uint32_t w = bin / 64;
        uint64_t bits = bin_bits_[w] & (~0ull << (bin % 64));
        if (bits == 0) {
            /* The next word with a bit, through the summary. */
            ++w;
            for (uint32_t s = w / 64; s < kSmallBins / 64 / 64; ++s) {
                const uint64_t words = bin_words_[s] & (s == w / 64 ? ~0ull << (w % 64) : ~0ull);
                if (words != 0) {
                    w = s * 64 + (uint32_t)std::countr_zero(words);
                    bits = bin_bits_[w];
                    break;
                }
            }
        }
        if (bits != 0) return bin_head_[w * 64 + (uint32_t)std::countr_zero(bits)];
    }
    const auto it = large_.lower_bound(min_size);
    return it == large_.end() ? kNone : it->second;
}

uint32_t GuestHeap::next_hole(uint32_t n) const {
    const FreeNode &h = nodes_[n];
    if ((h.size >> 3) < kSmallBins) return h.next != kNone ? h.next : first_hole(h.size + 8);
    const auto it = std::next(h.large_it);
    return it == large_.end() ? kNone : it->second;
}

void GuestHeap::take(uint32_t addr, uint32_t size, uint32_t lr) {
    allocated_.insert(addr, size);
    in_use_ += size;
    if (in_use_ > peak_in_use_) peak_in_use_ = in_use_;
    log_op(alloc_log_, addr, size, lr);
}

/* --- the heap --------------------------------------------------------------- */

void GuestHeap::report_exhausted(uint32_t want, uint32_t align) {
    constexpr int kMaxReports = 8;
    if (exhausted_reports_ >= kMaxReports) return;
    ++exhausted_reports_;

    /* The largest hole matters as much as the total: a heap with 100MB free in
     * thousands of small pieces cannot serve one 4MB texture, and the fix for
     * that is not a bigger heap. */
    uint32_t largest = 0;
    for (uint32_t n = first_hole(1); n != kNone; n = next_hole(n)) largest = nodes_[n].size;
    pvz2_log("[heap] EXHAUSTED -- %u bytes%s refused. in use %llu / %u MB "
                "(peak %llu MB), %zu free holes, largest %u KB",
                want, align > 8 ? " (aligned)" : "", (unsigned long long)(in_use_ >> 20), total_ >> 20,
                (unsigned long long)(peak_in_use_ >> 20), holes_, largest >> 10);
    if (exhausted_reports_ == kMaxReports) {
        pvz2_log("[heap] further exhaustion reports suppressed");
    }
    std::fflush(stdout);
}

void GuestHeap::for_each_live(const std::function<void(uint32_t, uint32_t)> &fn) {
    std::lock_guard<std::mutex> lk(lock_);
    allocated_.for_each(fn);
}

void GuestHeap::usage(uint64_t &in_use, uint64_t &peak, uint64_t &total) {
    std::lock_guard<std::mutex> lk(lock_);
    in_use = in_use_;
    peak = peak_in_use_;
    total = total_;
}

void GuestHeap::init(uint32_t base, uint32_t size) {
    base_ = base;
    total_ = size;
    in_use_ = peak_in_use_ = 0;
    exhausted_reports_ = 0;
    std::fill(std::begin(bin_head_), std::end(bin_head_), kNone);
    std::fill(std::begin(bin_tail_), std::end(bin_tail_), kNone);
    std::fill(std::begin(bin_bits_), std::end(bin_bits_), 0ull);
    std::fill(std::begin(bin_words_), std::end(bin_words_), 0ull);
    insert_free({base, size & ~7u});
    /* [runtime] heap_quarantine=N: hold the N most-recently-freed blocks out of
     * the reuse pool. If the wcscmp loop vanishes with a large N, the
     * corruption is definitively reuse of a prematurely-freed key buffer
     * (the freed bytes stay intact until reuse, so the map key keeps
     * reading as the correct string). Off (0) by default. */
    quarantine_depth_ = pvz2_config()->heap_quarantine;
}

uint32_t GuestHeap::alloc(uint32_t n, uint32_t lr) {
    std::lock_guard<std::mutex> lock(lock_);
    if (n == 0) n = 1;
    n = (n + 7u) & ~7u;

    /* Smallest block that fits, rather than the first one that does: it leaves
     * the large holes intact for the large requests instead of shaving every
     * one of them down. */
    const uint32_t hole = first_hole(n);
    if (hole == kNone) {
        report_exhausted(n, 8);
        return 0;
    }
    const uint32_t addr = nodes_[hole].addr, size = nodes_[hole].size;
    remove_hole(hole);
    /* The remainder was interior to the block just taken, so it cannot be
     * adjacent to any other free block -- no coalescing pass needed. */
    if (size > n) add_hole(addr + n, size - n);
    take(addr, n, lr);
    return addr;
}

uint32_t GuestHeap::alloc_aligned(uint32_t n, uint32_t align, uint32_t lr) {
    /* Round the request up to a power of two, as the C standard requires of the
     * caller anyway, so the mask below is valid for anything we are handed. */
    uint32_t pow2 = 8;
    while (pow2 < align && pow2 < 0x10000000u) pow2 <<= 1;
    if (pow2 <= 8) return alloc(n, lr);

    std::lock_guard<std::mutex> lock(lock_);
    if (n == 0) n = 1;
    n = (n + 7u) & ~7u;

    /* memalign is rare -- the engine uses it for vertex and texture staging
     * buffers -- so a scan is affordable here in a way it is not in alloc().
     * Starting at the first that fits skips every hole too small to be a
     * candidate whatever its alignment. */
    for (uint32_t hole = first_hole(n); hole != kNone; hole = next_hole(hole)) {
        const uint32_t base = nodes_[hole].addr;
        const uint32_t end = base + nodes_[hole].size;
        const uint32_t addr = (base + pow2 - 1) & ~(pow2 - 1);
        if (addr < base || addr + n > end) continue; /* alignment padding doesn't fit */

        /* Carve the aligned span out and give the head/tail remainders back,
         * so alignment padding is reusable instead of leaked. */
        remove_hole(hole); /* must not loop again */
        if (addr > base) insert_free({base, addr - base});
        if (addr + n < end) insert_free({addr + n, end - (addr + n)});
        take(addr, n, lr);
        return addr;
    }
    report_exhausted(n, align);
    return 0;
}

void GuestHeap::free_ptr(uint32_t addr, uint32_t lr) {
    if (addr == 0) return;
    std::lock_guard<std::mutex> lock(lock_);
    uint32_t *const live = allocated_.find(addr);
    if (live == nullptr) return; /* not ours, or double free: ignore rather than crash */
    const uint32_t n = *live;
    allocated_.erase(live);
    in_use_ -= (in_use_ >= n) ? n : in_use_;
    log_op(free_log_, addr, n, lr);

    if (quarantine_depth_ > 0) {
        quarantine_.push_back({addr, n});
        if (quarantine_.size() <= quarantine_depth_) return; /* not yet eligible for reuse */
        Block released = quarantine_.front();
        quarantine_.pop_front();
        insert_free(released);
        return;
    }
    insert_free({addr, n});
}

uint32_t GuestHeap::size_of(uint32_t addr) {
    std::lock_guard<std::mutex> lock(lock_);
    const uint32_t *const live = allocated_.find(addr);
    return live != nullptr ? *live : 0;
}

void GuestHeap::query_addr(uint32_t x, bool &currently_live, uint32_t &live_base,
                OpRec &out_alloc, OpRec &out_free) {
    std::lock_guard<std::mutex> lock(lock_);
    currently_live = false;
    live_base = 0;
    allocated_.for_each([&](uint32_t addr, uint32_t size) {
        if (x >= addr && x < addr + size) { currently_live = true; live_base = addr; }
    });
    out_alloc = find_covering(alloc_log_, x);
    out_free = find_covering(free_log_, x);
}

std::string GuestHeap::history(uint32_t x) {
    std::lock_guard<std::mutex> lock(lock_);
    struct Rec { char tag; OpRec r; };
    std::vector<Rec> recs;
    for (const auto &r : alloc_log_.recs) if (x >= r.addr && x < r.addr + r.size) recs.push_back({'A', r});
    for (const auto &r : free_log_.recs)  if (x >= r.addr && x < r.addr + r.size) recs.push_back({'F', r});
    std::sort(recs.begin(), recs.end(), [](const Rec &a, const Rec &b) { return a.r.seq < b.r.seq; });
    std::string s;
    char buf[160];
    for (const auto &rc : recs) {
        std::snprintf(buf, sizeof(buf), "    %c seq=%llu base=0x%08x sz=%u lr=0x%08x\n",
                      rc.tag, (unsigned long long)rc.r.seq, rc.r.addr, rc.r.size, rc.r.lr);
        s += buf;
    }
    return s;
}

void GuestHeap::insert_free(Block blk) {
    if (const uint32_t *next = hole_at_.find(blk.addr + blk.size)) {
        const uint32_t n = *next;
        blk.size += nodes_[n].size;
        remove_hole(n);
    }
    if (const uint32_t *prev = hole_ending_.find(blk.addr)) {
        const uint32_t n = *prev;
        blk.addr = nodes_[n].addr;
        blk.size += nodes_[n].size;
        remove_hole(n);
    }
    add_hole(blk.addr, blk.size);
}

void GuestHeap::log_op(OpLog &log, uint32_t addr, uint32_t size, uint32_t lr) {
    const OpRec rec{addr, size, lr, ++op_seq_};
    if (log.recs.size() < kOpLogMax) {
        log.recs.push_back(rec);
        return;
    }
    log.recs[log.at] = rec;
    log.at = (log.at + 1) % kOpLogMax;
}

GuestHeap::OpRec GuestHeap::find_covering(const OpLog &log, uint32_t x) {
    OpRec best{0, 0, 0, 0}; /* the latest one, whatever its place in the ring */
    for (const OpRec &r : log.recs)
        if (x >= r.addr && x < r.addr + r.size && r.seq > best.seq) best = r;
    return best;
}

}  // namespace pvz2native
