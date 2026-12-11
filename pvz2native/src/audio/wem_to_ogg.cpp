/* Since we can't redistribute the ogg, we have to get it straight from the game
 * files if I don't want the project to get taken down or something like that.
 *
 * In-memory Wwise Vorbis (.WEM, codec 0xFFFF) to standard Ogg Vorbis converter
 * and OBB StreamingWave RSG loader. Conversion logic follows ww2ogg (BSD-3-Clause)
 * using aoTuV 6.03 packed codebooks, with no exceptions or external tools. */

#include <pvz2native/audio/wem_to_ogg.h>
#include "wwise_codebooks.h"

#include <pvz2native/log.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace pvz2native {
namespace audio {
namespace {

inline std::uint16_t rd16(const std::uint8_t *p) {
    return (std::uint16_t)p[0] | ((std::uint16_t)p[1] << 8);
}

inline std::uint32_t rd32(const std::uint8_t *p) {
    return (std::uint32_t)p[0] | ((std::uint32_t)p[1] << 8) |
           ((std::uint32_t)p[2] << 16) | ((std::uint32_t)p[3] << 24);
}

inline void wr32(std::uint8_t *p, std::uint32_t v) {
    p[0] = (std::uint8_t)(v & 0xFF);
    p[1] = (std::uint8_t)((v >> 8) & 0xFF);
    p[2] = (std::uint8_t)((v >> 16) & 0xFF);
    p[3] = (std::uint8_t)((v >> 24) & 0xFF);
}

int ilog(std::uint32_t v) {
    int ret = 0;
    while (v != 0) {
        ++ret;
        v >>= 1;
    }
    return ret;
}

std::uint32_t maptype1_quantvals(std::uint32_t entries, std::uint32_t dimensions) {
    if (dimensions == 0) return 0;
    std::uint32_t bits = (std::uint32_t)ilog(entries);
    std::uint32_t vals = entries >> ((bits - 1) * (dimensions - 1) / dimensions);
    while (true) {
        std::uint64_t acc = 1, acc1 = 1;
        for (std::uint32_t i = 0; i < dimensions; ++i) {
            acc *= vals;
            acc1 *= (vals + 1);
        }
        if (acc <= entries && acc1 > entries) return vals;
        if (acc > entries) --vals;
        else ++vals;
    }
}

/* Standard Ogg CRC32 (poly 0x04c11db7, MSB-first, no init/xorout). */
std::uint32_t ogg_crc(const std::uint8_t *data, std::size_t len) {
    static std::uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t r = i << 24;
            for (int j = 0; j < 8; ++j)
                r = (r & 0x80000000u) ? ((r << 1) ^ 0x04c11db7u) : (r << 1);
            table[i] = r;
        }
        init = true;
    }
    std::uint32_t crc = 0;
    for (std::size_t i = 0; i < len; ++i)
        crc = (crc << 8) ^ table[((crc >> 24) & 0xFFu) ^ data[i]];
    return crc;
}

struct BitReader {
    const std::uint8_t *data = nullptr;
    std::size_t size = 0;
    std::size_t bit_pos = 0;
    bool err = false;

    BitReader(const std::uint8_t *d, std::size_t s) : data(d), size(s) {}

    std::uint32_t read(int bits) {
        std::uint32_t v = 0;
        for (int i = 0; i < bits; ++i) {
            std::size_t byte_idx = bit_pos >> 3;
            if (byte_idx >= size) {
                err = true;
                return 0;
            }
            if ((data[byte_idx] >> (bit_pos & 7)) & 1u)
                v |= (1u << i);
            ++bit_pos;
        }
        return v;
    }
};

struct OggBitWriter {
    std::vector<std::uint8_t> &out;
    std::uint8_t page_buf[255 * 255];
    std::size_t payload_bytes = 0;
    std::uint8_t bit_buf = 0;
    int bits_stored = 0;
    std::uint32_t granule = 0;
    std::uint32_t seqno = 0;
    bool first_page = true;
    bool continued = false;

    explicit OggBitWriter(std::vector<std::uint8_t> &o) : out(o) {}

    void put_bit(std::uint32_t bit) {
        if (bit) bit_buf |= (std::uint8_t)(1u << bits_stored);
        ++bits_stored;
        if (bits_stored == 8) flush_bits();
    }

    void write(std::uint32_t val, int bits) {
        for (int i = 0; i < bits; ++i)
            put_bit((val >> i) & 1u);
    }

    void write_bytes(const void *src, std::size_t n) {
        const auto *p = static_cast<const std::uint8_t *>(src);
        for (std::size_t i = 0; i < n; ++i) write(p[i], 8);
    }

    void flush_bits() {
        if (bits_stored != 0) {
            if (payload_bytes == sizeof(page_buf)) {
                flush_page(true, false);
            }
            page_buf[payload_bytes++] = bit_buf;
            bit_buf = 0;
            bits_stored = 0;
        }
    }

    void flush_page(bool next_continued = false, bool last_page = false) {
        if (payload_bytes == sizeof(page_buf) || (!next_continued && (payload_bytes > 0 || bits_stored > 0))) {
            flush_bits();
        }
        if (payload_bytes == 0) return;

        std::size_t segments = (payload_bytes + 255) / 255;
        if (segments > 255) segments = 255;

        const std::size_t page_start = out.size();
        out.resize(page_start + 27 + segments + payload_bytes);
        std::uint8_t *p = out.data() + page_start;

        std::memcpy(p, "OggS", 4);
        p[4] = 0; /* version */
        std::uint8_t hdr_type = 0;
        if (continued) hdr_type |= 1;
        if (first_page) hdr_type |= 2;
        if (last_page) hdr_type |= 4;
        p[5] = hdr_type;
        wr32(p + 6, granule);
        wr32(p + 10, (granule == 0xFFFFFFFFu) ? 0xFFFFFFFFu : 0u);
        wr32(p + 14, 1u); /* stream serial */
        wr32(p + 18, seqno++);
        wr32(p + 22, 0u); /* CRC placeholder */
        p[26] = (std::uint8_t)segments;

        std::size_t rem = payload_bytes;
        for (std::size_t i = 0; i < segments; ++i) {
            if (rem >= 255) {
                p[27 + i] = 255;
                rem -= 255;
            } else {
                p[27 + i] = (std::uint8_t)rem;
                rem = 0;
            }
        }
        std::memcpy(p + 27 + segments, page_buf, payload_bytes);
        wr32(p + 22, ogg_crc(p, 27 + segments + payload_bytes));

        payload_bytes = 0;
        first_page = false;
        continued = next_continued;
    }
};

bool rebuild_codebook_by_id(std::uint32_t cb_id, OggBitWriter &os) {
    if (kWwiseCodebooksSize < 8) return false;
    const std::uint32_t offset_table = rd32(kWwiseCodebooks + kWwiseCodebooksSize - 4);
    if (offset_table >= kWwiseCodebooksSize) return false;
    const std::uint32_t cb_count = (std::uint32_t)((kWwiseCodebooksSize - offset_table) / 4);
    if (cb_id + 1 >= cb_count) return false;

    const std::uint32_t off0 = rd32(kWwiseCodebooks + offset_table + cb_id * 4);
    const std::uint32_t off1 = rd32(kWwiseCodebooks + offset_table + (cb_id + 1) * 4);
    if (off0 > off1 || off1 > offset_table) return false;

    BitReader bis(kWwiseCodebooks + off0, off1 - off0);
    const std::uint32_t dimensions = bis.read(4);
    const std::uint32_t entries = bis.read(14);
    os.write(0x564342u, 24);
    os.write(dimensions, 16);
    os.write(entries, 24);

    const std::uint32_t ordered = bis.read(1);
    os.write(ordered, 1);
    if (ordered) {
        os.write(bis.read(5), 5);
        std::uint32_t cur = 0;
        while (cur < entries) {
            std::uint32_t num = bis.read(ilog(entries - cur));
            os.write(num, ilog(entries - cur));
            cur += num;
        }
        if (cur > entries) return false;
    } else {
        const std::uint32_t cw_len_bits = bis.read(3);
        const std::uint32_t sparse = bis.read(1);
        if (cw_len_bits == 0 || cw_len_bits > 5) return false;
        os.write(sparse, 1);
        for (std::uint32_t i = 0; i < entries; ++i) {
            bool present = true;
            if (sparse) {
                std::uint32_t p = bis.read(1);
                os.write(p, 1);
                present = (p != 0);
            }
            if (present) {
                os.write(bis.read((int)cw_len_bits), 5);
            }
        }
    }

    const std::uint32_t lookup_type = bis.read(1);
    os.write(lookup_type, 4);
    if (lookup_type == 1) {
        os.write(bis.read(32), 32);
        os.write(bis.read(32), 32);
        const std::uint32_t val_len = bis.read(4);
        os.write(val_len, 4);
        os.write(bis.read(1), 1);
        const std::uint32_t qvals = maptype1_quantvals(entries, dimensions);
        for (std::uint32_t i = 0; i < qvals; ++i)
            os.write(bis.read((int)val_len + 1), (int)val_len + 1);
    }

    return !bis.err;
}

struct WwisePacket {
    std::uint16_t size = 0;
    std::uint32_t granule = 0;
    std::size_t payload_off = 0;
    std::size_t next_off = 0;
};

bool read_packet(const std::uint8_t *wem, std::size_t wem_size, std::size_t off,
                 bool no_granule, WwisePacket &out) {
    const std::size_t hdr_sz = no_granule ? 2 : 6;
    if (off + hdr_sz > wem_size) return false;
    out.size = rd16(wem + off);
    out.granule = no_granule ? 0u : rd32(wem + off + 2);
    out.payload_off = off + hdr_sz;
    out.next_off = out.payload_off + out.size;
    return out.next_off <= wem_size;
}

}  // namespace

bool wem_to_ogg(const std::uint8_t *wem, std::size_t wem_size, std::vector<std::uint8_t> &ogg_out) {
    if (!wem || wem_size < 0x56) return false;
    if (std::memcmp(wem, "RIFF", 4) != 0 || std::memcmp(wem + 8, "WAVE", 4) != 0) return false;

    std::size_t fmt_off = 0, fmt_sz = 0;
    std::size_t vorb_off = 0, vorb_sz = 0;
    std::size_t data_off = 0, data_sz = 0;

    std::size_t pos = 12;
    while (pos + 8 <= wem_size) {
        const std::uint32_t csz = rd32(wem + pos + 4);
        if (pos + 8 + csz > wem_size) break;
        if (std::memcmp(wem + pos, "fmt ", 4) == 0) {
            fmt_off = pos + 8;
            fmt_sz = csz;
        } else if (std::memcmp(wem + pos, "vorb", 4) == 0) {
            vorb_off = pos + 8;
            vorb_sz = csz;
        } else if (std::memcmp(wem + pos, "data", 4) == 0) {
            data_off = pos + 8;
            data_sz = csz;
            break;
        }
        pos += 8 + csz;
    }

    if (fmt_off == 0 || data_off == 0) return false;
    if (rd16(wem + fmt_off) != 0xFFFFu) return false;

    const std::uint16_t channels = rd16(wem + fmt_off + 2);
    const std::uint32_t sample_rate = rd32(wem + fmt_off + 4);
    const std::uint32_t avg_bps = rd32(wem + fmt_off + 8);
    if (channels == 0 || sample_rate == 0) return false;

    bool no_granule = false;
    bool mod_packets = false;
    if (vorb_off == 0) {
        if (fmt_sz != 0x42) return false;
        vorb_off = fmt_off + 0x18;
        vorb_sz = 0;
        no_granule = true;
    } else if (vorb_sz == 0x2A) {
        no_granule = true;
    }

    std::uint32_t setup_off = 0;
    std::uint32_t first_audio_off = 0;
    std::uint8_t bs0_pow = 0, bs1_pow = 0;

    if (no_granule) {
        const std::uint32_t mod_signal = rd32(wem + vorb_off + 0x04);
        if (mod_signal != 0x4A && mod_signal != 0x4B && mod_signal != 0x69 && mod_signal != 0x70)
            mod_packets = true;
        setup_off = rd32(wem + vorb_off + 0x10);
        first_audio_off = rd32(wem + vorb_off + 0x14);
        bs0_pow = wem[vorb_off + 0x28];
        bs1_pow = wem[vorb_off + 0x29];
    } else {
        setup_off = rd32(wem + vorb_off + 0x18);
        first_audio_off = rd32(wem + vorb_off + 0x1C);
        bs0_pow = wem[vorb_off + 0x30];
        bs1_pow = wem[vorb_off + 0x31];
    }

    if (data_off + first_audio_off > wem_size) return false;

    ogg_out.clear();
    ogg_out.reserve(data_sz + data_sz / 16 + 8192);
    OggBitWriter os(ogg_out);

    /* 1. Identification header */
    os.write(1, 8);
    os.write_bytes("vorbis", 6);
    os.write(0, 32);
    os.write(channels, 8);
    os.write(sample_rate, 32);
    os.write(0, 32);
    os.write(avg_bps * 8, 32);
    os.write(0, 32);
    os.write(bs0_pow, 4);
    os.write(bs1_pow, 4);
    os.write(1, 1);
    os.flush_page();

    /* 2. Comment header */
    os.write(3, 8);
    os.write_bytes("vorbis", 6);
    const char *vendor = "pvz2native";
    const std::uint32_t vlen = (std::uint32_t)std::strlen(vendor);
    os.write(vlen, 32);
    os.write_bytes(vendor, vlen);
    os.write(0, 32);
    os.write(1, 1);
    os.flush_page();

    /* 3. Setup header */
    WwisePacket setup_pkt{};
    if (!read_packet(wem, wem_size, data_off + setup_off, no_granule, setup_pkt)) return false;

    BitReader ss(wem + setup_pkt.payload_off, setup_pkt.size);
    os.write(5, 8);
    os.write_bytes("vorbis", 6);

    const std::uint32_t cb_count_m1 = ss.read(8);
    const std::uint32_t cb_count = cb_count_m1 + 1;
    os.write(cb_count_m1, 8);
    for (std::uint32_t i = 0; i < cb_count; ++i) {
        const std::uint32_t cb_id = ss.read(10);
        if (!rebuild_codebook_by_id(cb_id, os)) return false;
    }

    os.write(0, 6);  /* time_count_less1 */
    os.write(0, 16); /* dummy_time_value */

    /* Floors */
    const std::uint32_t floor_count_m1 = ss.read(6);
    const std::uint32_t floor_count = floor_count_m1 + 1;
    os.write(floor_count_m1, 6);
    for (std::uint32_t i = 0; i < floor_count; ++i) {
        os.write(1, 16); /* floor type 1 */
        const std::uint32_t parts = ss.read(5);
        os.write(parts, 5);
        std::vector<std::uint32_t> part_class(parts);
        std::uint32_t max_cls = 0;
        for (std::uint32_t j = 0; j < parts; ++j) {
            part_class[j] = ss.read(4);
            os.write(part_class[j], 4);
            if (part_class[j] > max_cls) max_cls = part_class[j];
        }
        std::vector<std::uint32_t> cls_dims(max_cls + 1);
        for (std::uint32_t j = 0; j <= max_cls; ++j) {
            const std::uint32_t d_m1 = ss.read(3);
            os.write(d_m1, 3);
            cls_dims[j] = d_m1 + 1;
            const std::uint32_t sub = ss.read(2);
            os.write(sub, 2);
            if (sub != 0) {
                const std::uint32_t mb = ss.read(8);
                os.write(mb, 8);
                if (mb >= cb_count) return false;
            }
            for (std::uint32_t k = 0; k < (1u << sub); ++k) {
                const std::uint32_t sb = ss.read(8);
                os.write(sb, 8);
                if (sb > 0 && sb - 1 >= cb_count) return false;
            }
        }
        os.write(ss.read(2), 2);
        const std::uint32_t rangebits = ss.read(4);
        os.write(rangebits, 4);
        for (std::uint32_t j = 0; j < parts; ++j) {
            for (std::uint32_t k = 0; k < cls_dims[part_class[j]]; ++k)
                os.write(ss.read((int)rangebits), (int)rangebits);
        }
    }

    /* Residues */
    const std::uint32_t res_count_m1 = ss.read(6);
    const std::uint32_t res_count = res_count_m1 + 1;
    os.write(res_count_m1, 6);
    for (std::uint32_t i = 0; i < res_count; ++i) {
        const std::uint32_t rtype = ss.read(2);
        if (rtype > 2) return false;
        os.write(rtype, 16);
        os.write(ss.read(24), 24);
        os.write(ss.read(24), 24);
        os.write(ss.read(24), 24);
        const std::uint32_t rcls_m1 = ss.read(6);
        const std::uint32_t rcls = rcls_m1 + 1;
        os.write(rcls_m1, 6);
        const std::uint32_t rcbook = ss.read(8);
        os.write(rcbook, 8);
        if (rcbook >= cb_count) return false;

        std::vector<std::uint32_t> cascade(rcls);
        for (std::uint32_t j = 0; j < rcls; ++j) {
            const std::uint32_t lo = ss.read(3);
            os.write(lo, 3);
            const std::uint32_t flag = ss.read(1);
            os.write(flag, 1);
            std::uint32_t hi = 0;
            if (flag) {
                hi = ss.read(5);
                os.write(hi, 5);
            }
            cascade[j] = hi * 8 + lo;
        }
        for (std::uint32_t j = 0; j < rcls; ++j) {
            for (int k = 0; k < 8; ++k) {
                if (cascade[j] & (1u << k)) {
                    const std::uint32_t rb = ss.read(8);
                    os.write(rb, 8);
                    if (rb >= cb_count) return false;
                }
            }
        }
    }

    /* Mappings */
    const std::uint32_t map_count_m1 = ss.read(6);
    const std::uint32_t map_count = map_count_m1 + 1;
    os.write(map_count_m1, 6);
    for (std::uint32_t i = 0; i < map_count; ++i) {
        os.write(0, 16);
        const std::uint32_t sub_flag = ss.read(1);
        os.write(sub_flag, 1);
        std::uint32_t submaps = 1;
        if (sub_flag) {
            const std::uint32_t sm_m1 = ss.read(4);
            os.write(sm_m1, 4);
            submaps = sm_m1 + 1;
        }
        const std::uint32_t polar = ss.read(1);
        os.write(polar, 1);
        if (polar) {
            const std::uint32_t steps_m1 = ss.read(8);
            os.write(steps_m1, 8);
            const int ch_bits = ilog(channels - 1);
            for (std::uint32_t j = 0; j <= steps_m1; ++j) {
                os.write(ss.read(ch_bits), ch_bits);
                os.write(ss.read(ch_bits), ch_bits);
            }
        }
        const std::uint32_t resv = ss.read(2);
        if (resv != 0) return false;
        os.write(resv, 2);
        if (submaps > 1) {
            for (std::uint32_t j = 0; j < channels; ++j)
                os.write(ss.read(4), 4);
        }
        for (std::uint32_t j = 0; j < submaps; ++j) {
            os.write(ss.read(8), 8);
            const std::uint32_t fn = ss.read(8);
            const std::uint32_t rn = ss.read(8);
            if (fn >= floor_count || rn >= res_count) return false;
            os.write(fn, 8);
            os.write(rn, 8);
        }
    }

    /* Modes */
    const std::uint32_t mode_count_m1 = ss.read(6);
    const std::uint32_t mode_count = mode_count_m1 + 1;
    os.write(mode_count_m1, 6);
    std::vector<bool> mode_blockflag(mode_count, false);
    const int mode_bits = ilog(mode_count - 1);
    for (std::uint32_t i = 0; i < mode_count; ++i) {
        const std::uint32_t bf = ss.read(1);
        os.write(bf, 1);
        mode_blockflag[i] = (bf != 0);
        os.write(0, 16);
        os.write(0, 16);
        const std::uint32_t mp = ss.read(8);
        if (mp >= map_count) return false;
        os.write(mp, 8);
    }
    os.write(1, 1);
    os.flush_page();

    if (ss.err) return false;

    /* 4. Audio packets */
    const std::size_t data_end = std::min(wem_size, data_off + data_sz);
    std::size_t off = data_off + first_audio_off;
    bool prev_blockflag = false;

    while (off < data_end) {
        WwisePacket pkt{};
        if (!read_packet(wem, data_end, off, no_granule, pkt)) break;
        os.granule = (pkt.granule == 0xFFFFFFFFu) ? 1u : pkt.granule;

        if (pkt.size > 0) {
            if (mod_packets) {
                os.write(0, 1); /* audio packet */
                BitReader pr(wem + pkt.payload_off, pkt.size);
                const std::uint32_t mode_num = pr.read(mode_bits);
                const std::uint32_t rem_bits = pr.read(8 - mode_bits);
                if (mode_num >= mode_count) return false;
                os.write(mode_num, mode_bits);

                if (mode_blockflag[mode_num]) {
                    bool next_bf = false;
                    WwisePacket npkt{};
                    if (pkt.next_off < data_end &&
                        read_packet(wem, data_end, pkt.next_off, no_granule, npkt) && npkt.size > 0) {
                        BitReader npr(wem + npkt.payload_off, npkt.size);
                        const std::uint32_t nm = npr.read(mode_bits);
                        if (nm < mode_count) next_bf = mode_blockflag[nm];
                    }
                    os.write(prev_blockflag ? 1u : 0u, 1);
                    os.write(next_bf ? 1u : 0u, 1);
                }
                prev_blockflag = mode_blockflag[mode_num];
                os.write(rem_bits, 8 - mode_bits);
                if (pkt.size > 1)
                    os.write_bytes(wem + pkt.payload_off + 1, pkt.size - 1);
            } else {
                os.write_bytes(wem + pkt.payload_off, pkt.size);
            }
        }

        off = pkt.next_off;
        os.flush_page(false, off >= data_end);
    }

    return !ogg_out.empty();
}

namespace {

struct RsgEntry {
    std::string name;
    std::uint32_t offset;
    std::uint32_t size;
};

void walk_rsg_trie(const std::uint8_t *buf, std::size_t len, std::size_t idx,
                   const std::string &prefix, std::uint32_t payload_base,
                   std::vector<RsgEntry> &out) {
    std::string cur = prefix;
    std::size_t i = idx;
    while ((i + 1) * 4 <= len) {
        const std::uint32_t w = rd32(buf + i * 4);
        const std::uint8_t ch = (std::uint8_t)(w & 0xFFu);
        const std::uint32_t sib = w >> 8;
        if (sib != 0 && sib != i) {
            walk_rsg_trie(buf, len, sib, cur, payload_base, out);
        }
        if (ch == 0) {
            if ((i + 4) * 4 <= len) {
                const std::uint32_t eo = rd32(buf + (i + 2) * 4);
                const std::uint32_t es = rd32(buf + (i + 3) * 4);
                out.push_back({cur, payload_base + eo, es});
            }
            return;
        }
        cur.push_back((char)ch);
        ++i;
    }
}

double peek_wem_duration_sec(FILE *f, std::uint64_t abs_off) {
    std::uint8_t wh[0x80];
    if (std::fseek(f, (long)abs_off, SEEK_SET) != 0) return 0.0;
    if (std::fread(wh, 1, sizeof(wh), f) < 0x56) return 0.0;
    if (std::memcmp(wh, "RIFF", 4) != 0 || std::memcmp(wh + 8, "WAVE", 4) != 0) return 0.0;
    std::size_t pos = 12;
    std::uint32_t sr = 0, samples = 0;
    while (pos + 8 <= sizeof(wh)) {
        const std::uint32_t csz = rd32(wh + pos + 4);
        if (std::memcmp(wh + pos, "fmt ", 4) == 0 && pos + 8 + 12 <= sizeof(wh)) {
            const std::uint16_t tag = rd16(wh + pos + 8);
            sr = rd32(wh + pos + 12);
            if (tag == 0xFFFFu && csz >= 0x1C && pos + 8 + 0x1C <= sizeof(wh))
                samples = rd32(wh + pos + 8 + 0x18);
        } else if (std::memcmp(wh + pos, "vorb", 4) == 0 && pos + 12 <= sizeof(wh)) {
            samples = rd32(wh + pos + 8);
        }
        pos += 8 + csz;
    }
    return (sr != 0) ? (double)samples / (double)sr : 0.0;
}

}  // namespace

bool load_obb_wem_as_ogg(const char *obb_path,
                         const char *const *candidate_names,
                         std::size_t candidate_count,
                         double fallback_dur_sec,
                         std::vector<std::uint8_t> &ogg_out) {
    if (!obb_path || !obb_path[0]) return false;
    FILE *f = std::fopen(obb_path, "rb");
    if (!f) return false;

    std::uint8_t hdr[0x40];
    if (std::fread(hdr, 1, sizeof(hdr), f) != sizeof(hdr) || std::memcmp(hdr, "1bsr", 4) != 0) {
        std::fclose(f);
        return false;
    }

    const std::uint32_t rsg_num = rd32(hdr + 0x28);
    const std::uint32_t rsg_begin = rd32(hdr + 0x2C);
    const std::uint32_t rsg_each = rd32(hdr + 0x30);

    std::uint32_t sw_off = 0, sw_sz = 0;
    std::uint8_t rec[0x90];
    for (std::uint32_t i = 0; i < rsg_num; ++i) {
        if (std::fseek(f, (long)(rsg_begin + i * rsg_each), SEEK_SET) != 0) break;
        if (std::fread(rec, 1, sizeof(rec), f) != sizeof(rec)) break;
        if (std::strncmp((const char *)rec, "StreamingWave", 0x80) == 0) {
            sw_off = rd32(rec + 0x80);
            sw_sz = rd32(rec + 0x84);
            break;
        }
    }

    if (sw_off == 0 || sw_sz == 0) {
        std::fclose(f);
        return false;
    }

    std::uint8_t rh[0x60];
    if (std::fseek(f, (long)sw_off, SEEK_SET) != 0 ||
        std::fread(rh, 1, sizeof(rh), f) != sizeof(rh) ||
        std::memcmp(rh, "pgsr", 4) != 0) {
        std::fclose(f);
        return false;
    }

    const std::uint32_t part0_off = rd32(rh + 0x14);
    const std::uint32_t name_len = rd32(rh + 0x48);
    const std::uint32_t name_off = rd32(rh + 0x4C);
    if (name_len == 0 || name_len > 4 * 1024 * 1024) {
        std::fclose(f);
        return false;
    }

    std::vector<std::uint8_t> name_buf(name_len);
    if (std::fseek(f, (long)(sw_off + name_off), SEEK_SET) != 0 ||
        std::fread(name_buf.data(), 1, name_len, f) != name_len) {
        std::fclose(f);
        return false;
    }

    std::vector<RsgEntry> entries;
    walk_rsg_trie(name_buf.data(), name_buf.size(), 0, "", part0_off, entries);

    const RsgEntry *picked = nullptr;
    for (const auto &e : entries) {
        for (std::size_t c = 0; c < candidate_count; ++c) {
            if (candidate_names[c] && e.name == candidate_names[c]) {
                picked = &e;
                break;
            }
        }
        if (picked) break;
    }
    if (!picked && fallback_dur_sec > 0.0) {
        for (const auto &e : entries) {
            if (e.size < 500000) continue;
            const double dur = peek_wem_duration_sec(f, (std::uint64_t)sw_off + e.offset);
            if (std::fabs(dur - fallback_dur_sec) < 0.5) {
                picked = &e;
                break;
            }
        }
    }

    if (!picked || picked->size == 0) {
        std::fclose(f);
        return false;
    }

    std::vector<std::uint8_t> wem_buf(picked->size);
    const bool read_ok =
        (std::fseek(f, (long)(sw_off + picked->offset), SEEK_SET) == 0) &&
        (std::fread(wem_buf.data(), 1, picked->size, f) == picked->size);
    std::fclose(f);
    if (!read_ok) return false;

    const bool ok = wem_to_ogg(wem_buf.data(), wem_buf.size(), ogg_out);
    if (ok) {
        pvz2_log("[credits] Loaded '%s' from OBB (%u -> %u Ogg bytes)",
                 picked->name.c_str(), (unsigned)wem_buf.size(), (unsigned)ogg_out.size());
    }
    return ok;
}

bool load_credits_music_from_obb(const char *obb_path, std::vector<std::uint8_t> &ogg_out) {
    static const char *const kZombieTime[] = {
        "STREAMINGWAVES\\1050713372.WEM",
        "STREAMINGWAVES\\242549548.WEM",
    };
    return load_obb_wem_as_ogg(obb_path, kZombieTime, 2, 179.89, ogg_out);
}

}  // namespace audio
}  // namespace pvz2native
