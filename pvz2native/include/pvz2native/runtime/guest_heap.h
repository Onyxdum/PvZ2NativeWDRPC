#ifndef PVZ2NATIVE_RUNTIME_GUEST_HEAP_H
#define PVZ2NATIVE_RUNTIME_GUEST_HEAP_H

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace pvz2native {

/* General-purpose malloc/free heap for guest code (and our own JNI array
 * allocations), backed by a carved-out region of the emulated address
 * space. Bookkeeping (free list / allocated sizes) lives on the host side;
 * guest code only ever sees the payload pointers it asked for.
 *
 * Loading a game makes millions of allocations, so none of this may search or
 * allocate per call: holes wait in one FIFO list per size (a bitmap finds the
 * smallest size that fits; only holes of 64 KB and more are kept in a tree),
 * and flat hash tables find a block by its address and the free neighbours of
 * one that is freed. Placement is best fit, the oldest hole first among equal
 * ones -- exactly what the std::map version before it did, so the guest sees
 * the same addresses. */
class GuestHeap {
public:
    /* Forensic record kept per alloc/free so the RtNameTable use-after-free
     * (doc 9.23) can be root-caused: when a comparison later reads a "key"
     * whose bytes are heap pointers, query_addr() reports whether that
     * address is currently live and, if freed, the guest LR that freed it and
     * the guest LR that most recently re-allocated it. */
    struct OpRec { uint32_t addr, size, lr; uint64_t seq; };

    void init(uint32_t base, uint32_t size);

    uint32_t alloc(uint32_t n, uint32_t lr = 0);

    /* memalign/posix_memalign: returns a block whose address is a multiple of
     * `align` (rounded up to a power of two). Plain alloc() only promises 8,
     * and the engine does ask for more -- 128-byte alignment for its vertex and
     * texture staging buffers. Handing those a merely-8-aligned block is the
     * kind of thing that works until it doesn't. */
    uint32_t alloc_aligned(uint32_t n, uint32_t align, uint32_t lr = 0);

    void free_ptr(uint32_t addr, uint32_t lr = 0);

    uint32_t size_of(uint32_t addr);

    /* Current and peak bytes handed out, and the heap's total span. Lets a
     * periodic diagnostic show whether usage is climbing toward exhaustion --
     * the failure mode behind a game that runs fine for minutes and then hangs,
     * because operator new returning 0 aborts the guest (see report_exhausted). */
    void usage(uint64_t &in_use, uint64_t &peak, uint64_t &total);

    /* Calls fn(addr, size) for every live block, with the heap lock held (fn must not
     * allocate or free guest memory). For the object census in diagnostics/verbose. */
    void for_each_live(const std::function<void(uint32_t, uint32_t)> &fn);

    /* Forensics for a suspected use-after-free address. Fills out_alloc/out_free
     * with the most-recent alloc/free record whose block covered `x` (seq==0
     * meaning "no record"), and reports whether `x` is currently live. */
    void query_addr(uint32_t x, bool &currently_live, uint32_t &live_base,
                    OpRec &out_alloc, OpRec &out_free);

    /* Full chronological birth/death timeline of every block that ever
     * covered `x`, so a use-after-free can be traced back to the premature
     * free (not just the last one). */
    std::string history(uint32_t x);

private:
    struct Block { uint32_t addr, size; };

    static constexpr uint32_t kNone = 0xFFFFFFFFu;

    /* A hole. In a list by size when small, in large_ otherwise. Unused nodes are chained through `next`. */
    struct FreeNode {
        uint32_t addr = 0, size = 0;
        uint32_t prev = kNone, next = kNone;
        std::multimap<uint32_t, uint32_t>::iterator large_it{};
    };

    /* Address -> number, open addressing with linear probing. 0 is no valid key (no block lives there). */
    class AddrTable {
    public:
        AddrTable();
        uint32_t *find(uint32_t key);
        void insert(uint32_t key, uint32_t value); /* `key` must not be in the table */
        void erase(uint32_t *value);               /* a pointer find() gave */
        template <typename Fn> void for_each(Fn fn) const {
            for (const Slot &s : slots_)
                if (s.key != 0) fn(s.key, s.value);
        }

    private:
        struct Slot { uint32_t key = 0, value = 0; };
        size_t home(uint32_t key) const { return (key * 0x9E3779B97F4A7C15ull) >> shift_; }
        void place(uint32_t key, uint32_t value);
        std::vector<Slot> slots_;
        size_t count_ = 0;
        unsigned shift_ = 0;
    };

    /* The last kOpLogMax records, the oldest ones overwritten. */
    struct OpLog {
        std::vector<OpRec> recs;
        size_t at = 0; /* next to write once full */
    };

    void add_hole(uint32_t addr, uint32_t size);
    void remove_hole(uint32_t node);
    uint32_t first_hole(uint32_t min_size) const; /* smallest that fits, oldest first; kNone = none */
    uint32_t next_hole(uint32_t node) const;      /* the one after it in that order */
    void take(uint32_t addr, uint32_t size, uint32_t lr);

    /* Adds a hole, merging it with the neighbouring free
     * blocks on either side if they are adjacent. */
    void insert_free(Block blk);

    void log_op(OpLog &log, uint32_t addr, uint32_t size, uint32_t lr);
    static OpRec find_covering(const OpLog &log, uint32_t x);

    /* Says out loud that an allocation could not be served. Called with lock_
     * held, from both alloc paths.
     *
     * Exhaustion used to be a bare `return 0`, and that silence cost a long
     * hunt once already: `operator new` returning 0 makes the guest throw
     * std::bad_alloc, our call frames carry no handler (LR is the halt
     * sentinel), so the unwinder walks to the bottom of the stack and calls
     * abort() -- and the visible symptom is not "out of memory" but an engine
     * that runs frames forever without ever loading a resource group or drawing
     * anything. Capped, because a game that has run out will ask again. */
    void report_exhausted(uint32_t want, uint32_t align);

    static constexpr size_t kOpLogMax = 16384;
    static constexpr uint32_t kSmallBins = 8192; /* sizes below 64 KB, in steps of 8 */
    std::vector<FreeNode> nodes_;
    uint32_t unused_nodes_ = kNone;
    size_t holes_ = 0;
    uint32_t bin_head_[kSmallBins], bin_tail_[kSmallBins];
    uint64_t bin_bits_[kSmallBins / 64], bin_words_[kSmallBins / 64 / 64];
    std::multimap<uint32_t, uint32_t> large_; /* size -> node */
    AddrTable hole_at_;     /* first address of a hole -> node */
    AddrTable hole_ending_; /* address just past a hole -> node */
    AddrTable allocated_;   /* address -> size */
    OpLog alloc_log_, free_log_;
    std::deque<Block> quarantine_;
    uint32_t quarantine_depth_ = 0;
    uint64_t op_seq_ = 0;

    /* Enough to say how full the heap was when a request failed, which is the
     * difference between "genuinely too small" and "fragmented". */
    uint32_t base_ = 0, total_ = 0;
    uint64_t in_use_ = 0, peak_in_use_ = 0;
    int exhausted_reports_ = 0;

    std::mutex lock_;
};

}  // namespace pvz2native

#endif
