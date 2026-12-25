#pragma once
// Native gzip (RFC 1952) + DEFLATE (RFC 1951) stream decompression.
//
// Windows does not ship gzip.exe (and tar.exe only unpacks tar
// archives, not a bare gzip stream), so the Windows disk-import path
// decompresses .img.gz images with this header instead of requiring
// gzip on PATH. The Linux path keeps using the system gzip binary;
// this header is OS-free and unit-tested on both OSes so the Windows
// behaviour is pinned by CI, not by a real-hardware run.
//
// Semantics mirror `gzip -dc` for the import use case:
//  - multi-member streams are decompressed member by member;
//  - each member's CRC32 and ISIZE trailer are verified;
//  - trailing garbage after the last member is an error;
//  - with limit > 0, output stops at limit bytes (prefix inspection):
//    limit_reached is set and the rest of the stream (incl. CRC) is
//    not verified, exactly like stopping the gzip child early. A
//    stream that ends exactly at the limit is fully verified.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <istream>
#include <string>
#include <vector>

namespace lsm::runtime::gzip_inflate {

struct Result {
  bool ok = false;
  bool limit_reached = false;
  bool sink_failed = false;  // the output sink returned false
  uint64_t bytes_out = 0;
  std::string error;  // detail when !ok && !sink_failed
};

namespace detail {

inline const std::array<uint32_t, 256>& crc_table() {
  static const std::array<uint32_t, 256> table = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k)
        c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
      t[i] = c;
    }
    return t;
  }();
  return table;
}

inline uint32_t crc_update(uint32_t crc, const uint8_t* p, size_t n) {
  const auto& t = crc_table();
  for (size_t i = 0; i < n; ++i)
    crc = t[(crc ^ p[i]) & 0xff] ^ (crc >> 8);
  return crc;
}

// Buffered byte source over an istream, with a DEFLATE bit reader on
// top. Bits are consumed LSB-first within each byte (RFC 1951 §3.1.1);
// Huffman codes are packed starting with the most-significant bit of
// the code, which the canonical decode below accounts for.
class BitReader {
 public:
  explicit BitReader(std::istream& in) : in_(in) {}

  // Next raw byte, or -1 at end of stream. Only valid when the bit
  // buffer is empty (member header/trailer parsing).
  int next_byte() {
    if (pos_ >= len_ && !fill()) return -1;
    return buf_[pos_++];
  }
  bool at_eof() {
    if (pos_ < len_) return false;
    return !fill();
  }

  // Ensure up to n bits are buffered; returns how many are available
  // (fewer than n only at end of stream).
  int fill_bits(int n) {
    while (bitcnt_ < n) {
      if (pos_ >= len_ && !fill()) break;
      bitbuf_ |= static_cast<uint32_t>(buf_[pos_++]) << bitcnt_;
      bitcnt_ += 8;
    }
    return bitcnt_;
  }
  uint32_t peek_bits(int n) {
    fill_bits(n);
    return n == 32 ? bitbuf_ : (bitbuf_ & ((1u << n) - 1u));
  }
  void drop_bits(int n) {
    bitbuf_ >>= n;
    bitcnt_ -= n;
  }
  // Read n bits (n <= 16); false when the stream ends first.
  bool bits(int n, uint32_t& value) {
    if (fill_bits(n) < n) return false;
    value = peek_bits(n);
    drop_bits(n);
    return true;
  }
  // Discard bits up to the next byte boundary, then read raw bytes
  // (stored blocks and the member trailer). False on truncation.
  bool align_and_read(uint8_t* dst, size_t n) {
    drop_bits(bitcnt_ % 8);
    size_t done = 0;
    while (done < n) {
      if (bitcnt_ >= 8) {
        dst[done++] = static_cast<uint8_t>(bitbuf_ & 0xff);
        drop_bits(8);
        continue;
      }
      if (pos_ >= len_ && !fill()) return false;
      size_t take = std::min(n - done, len_ - pos_);
      std::memcpy(dst + done, buf_.data() + pos_, take);
      pos_ += take;
      done += take;
    }
    return true;
  }

 private:
  bool fill() {
    if (eof_) return false;
    in_.read(reinterpret_cast<char*>(buf_.data()),
             static_cast<std::streamsize>(buf_.size()));
    len_ = static_cast<size_t>(in_.gcount());
    pos_ = 0;
    if (len_ == 0) {
      eof_ = true;
      return false;
    }
    return true;
  }

  std::istream& in_;
  std::array<uint8_t, 64 * 1024> buf_{};
  size_t pos_ = 0, len_ = 0;
  bool eof_ = false;
  uint32_t bitbuf_ = 0;
  int bitcnt_ = 0;
};

// Canonical Huffman decoder with a 9-bit primary lookup table.
struct Huffman {
  static constexpr int kTableBits = 9;
  std::array<uint16_t, 16> counts{};   // codes per length (1..15)
  std::vector<uint16_t> symbols;       // symbols sorted by code
  // Primary table: (symbol << 4) | code length; length 0 = longer
  // code, decode bit by bit. Index bits are the next stream bits
  // LSB-first, i.e. the code reversed.
  std::array<uint16_t, 1 << kTableBits> table{};

  // lengths[i] = code length for symbol i (0 = unused). False for an
  // over-subscribed or (except the single-code case) incomplete set,
  // matching zlib's strictness.
  bool build(const uint8_t* lengths, size_t n) {
    counts.fill(0);
    for (size_t i = 0; i < n; ++i) {
      if (lengths[i] > 15) return false;
      counts[lengths[i]]++;
    }
    if (counts[0] == n) return false;  // no codes at all
    // Over-subscribed / incomplete check (zlib inflate_table rules):
    // a single code of length 1 is the one allowed incomplete set.
    int left = 1;
    for (int len = 1; len <= 15; ++len) {
      left <<= 1;
      left -= counts[len];
      if (left < 0) return false;
    }
    if (left > 0 && !(n - counts[0] == 1 && counts[1] == 1)) return false;
    std::array<uint16_t, 16> offs{};
    offs[1] = 0;
    for (int len = 1; len < 15; ++len)
      offs[len + 1] = offs[len] + counts[len];
    symbols.assign(n - counts[0], 0);
    for (size_t i = 0; i < n; ++i)
      if (lengths[i]) symbols[offs[lengths[i]]++] = static_cast<uint16_t>(i);
    // Primary table from the canonical codes.
    table.fill(0);
    std::array<uint32_t, 16> next_code{};
    uint32_t code = 0;
    for (int len = 1; len <= 15; ++len) {
      code = (code + counts[len - 1]) << 1;
      next_code[len] = code;
    }
    size_t idx = 0;
    for (int len = 1; len <= 15; ++len) {
      for (int i = 0; i < counts[len]; ++i, ++idx) {
        uint32_t c = next_code[len]++;
        if (len > kTableBits) continue;
        // Reverse the len-bit code: stream bits arrive LSB-first.
        uint32_t rev = 0;
        for (int b = 0; b < len; ++b)
          rev = (rev << 1) | ((c >> b) & 1u);
        uint16_t entry = static_cast<uint16_t>((symbols[idx] << 4) | len);
        for (uint32_t fill = rev; fill < table.size();
             fill += (1u << len))
          table[fill] = entry;
      }
    }
    return true;
  }

  // Decode one symbol; -1 on truncation/invalid code.
  int decode(BitReader& br) const {
    int avail = br.fill_bits(kTableBits);
    if (avail > 0) {
      uint16_t entry = table[br.peek_bits(kTableBits)];
      int len = entry & 0xf;
      if (len > 0) {
        if (len > avail) return -1;
        br.drop_bits(len);
        return entry >> 4;
      }
    }
    // Bit-by-bit canonical decode for codes longer than the table
    // (and for a stream ending inside a short code, which then fails
    // as truncated instead of matching zero padding).
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; ++len) {
      uint32_t bit = 0;
      if (!br.bits(1, bit)) return -1;
      code = (code << 1) | static_cast<int>(bit);
      int count = counts[len];
      if (code - first < count) return symbols[index + (code - first)];
      index += count;
      first = (first + count) << 1;
    }
    return -1;
  }
};

inline const Huffman& fixed_literal() {
  static const Huffman h = [] {
    std::array<uint8_t, 288> lengths{};
    for (int i = 0; i < 144; ++i) lengths[i] = 8;
    for (int i = 144; i < 256; ++i) lengths[i] = 9;
    for (int i = 256; i < 280; ++i) lengths[i] = 7;
    for (int i = 280; i < 288; ++i) lengths[i] = 8;
    Huffman out;
    out.build(lengths.data(), lengths.size());
    return out;
  }();
  return h;
}
inline const Huffman& fixed_distance() {
  static const Huffman h = [] {
    std::array<uint8_t, 32> lengths{};
    lengths.fill(5);
    Huffman out;
    out.build(lengths.data(), lengths.size());
    return out;
  }();
  return h;
}

constexpr std::array<uint16_t, 29> kLengthBase = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::array<uint8_t, 29> kLengthExtra = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr std::array<uint16_t, 30> kDistanceBase = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
    8193, 12289, 16385, 24577};
constexpr std::array<uint8_t, 30> kDistanceExtra = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
constexpr std::array<uint8_t, 19> kCodeLengthOrder = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

}  // namespace detail

// Decompress a gzip stream from `in`, passing decompressed chunks to
// sink(const uint8_t*, size_t) -> bool. Stops early (ok, with
// limit_reached) once limit > 0 output bytes have been produced and
// more would follow.
template <typename Sink>
Result decompress(std::istream& in, uint64_t limit, Sink&& sink) {
  using namespace detail;
  Result result;
  BitReader br(in);
  std::array<uint8_t, 32 * 1024> window{};
  size_t window_pos = 0;
  std::vector<uint8_t> out;
  out.reserve(64 * 1024);
  uint32_t crc = 0xffffffffu;       // running, pre-final-xor
  uint64_t member_bytes = 0;        // output in the current member
  bool any_member = false;

  auto fail = [&](const char* detail_msg) {
    result.error = detail_msg;
    return result;
  };
  auto flush = [&]() -> bool {
    if (out.empty()) return true;
    crc = crc_update(crc, out.data(), out.size());
    if (!sink(out.data(), out.size())) {
      result.sink_failed = true;
      return false;
    }
    out.clear();
    return true;
  };
  // Emit one byte. Returns 1 normally, 0 when the limit stops output
  // (byte not emitted), -1 on sink failure.
  auto emit = [&](uint8_t byte) -> int {
    if (limit > 0 && result.bytes_out >= limit) {
      result.limit_reached = true;
      return 0;
    }
    window[window_pos] = byte;
    window_pos = (window_pos + 1) & (window.size() - 1);
    out.push_back(byte);
    ++result.bytes_out;
    ++member_bytes;
    if (out.size() >= 64 * 1024 && !flush()) return -1;
    return 1;
  };

  for (;;) {
    // --- member header (RFC 1952 §2.3) ---
    uint32_t header_crc = 0xffffffffu;
    auto header_byte = [&]() -> int {
      int b = br.next_byte();
      if (b >= 0) {
        uint8_t u = static_cast<uint8_t>(b);
        header_crc = crc_update(header_crc, &u, 1);
      }
      return b;
    };
    int id1 = header_byte();
    if (id1 < 0) {
      if (!any_member) return fail("empty gzip stream");
      break;  // clean end after a member
    }
    if (id1 != 0x1f || header_byte() != 0x8b)
      return fail(any_member ? "trailing garbage after gzip member"
                             : "not a gzip stream");
    if (header_byte() != 8) return fail("unsupported gzip method");
    int flg = header_byte();
    if (flg < 0) return fail("truncated gzip header");
    if (flg & 0xe0) return fail("reserved gzip flags set");
    for (int i = 0; i < 6; ++i)  // MTIME(4) + XFL + OS
      if (header_byte() < 0) return fail("truncated gzip header");
    if (flg & 0x04) {  // FEXTRA
      int lo = header_byte(), hi = header_byte();
      if (lo < 0 || hi < 0) return fail("truncated gzip header");
      for (int i = 0, xlen = lo | (hi << 8); i < xlen; ++i)
        if (header_byte() < 0) return fail("truncated gzip header");
    }
    if (flg & 0x08) {  // FNAME, zero-terminated
      int b;
      do {
        b = header_byte();
        if (b < 0) return fail("truncated gzip header");
      } while (b != 0);
    }
    if (flg & 0x10) {  // FCOMMENT, zero-terminated
      int b;
      do {
        b = header_byte();
        if (b < 0) return fail("truncated gzip header");
      } while (b != 0);
    }
    if (flg & 0x02) {  // FHCRC: low 16 bits of the header CRC32
      int lo = br.next_byte(), hi = br.next_byte();
      if (lo < 0 || hi < 0) return fail("truncated gzip header");
      uint32_t want = static_cast<uint32_t>(lo | (hi << 8));
      if (want != ((header_crc ^ 0xffffffffu) & 0xffff))
        return fail("gzip header CRC mismatch");
    }
    any_member = true;
    crc = 0xffffffffu;
    member_bytes = 0;

    // --- DEFLATE blocks (RFC 1951 §3.2) ---
    bool final_block = false;
    while (!final_block) {
      uint32_t v = 0;
      if (!br.bits(1, v)) return fail("truncated deflate stream");
      final_block = v != 0;
      if (!br.bits(2, v)) return fail("truncated deflate stream");
      if (v == 0) {  // stored
        std::array<uint8_t, 4> len_bytes{};
        if (!br.align_and_read(len_bytes.data(), len_bytes.size()))
          return fail("truncated deflate stream");
        uint32_t len = len_bytes[0] | (len_bytes[1] << 8);
        uint32_t nlen = len_bytes[2] | (len_bytes[3] << 8);
        if (len != (nlen ^ 0xffff)) return fail("stored block length check failed");
        std::array<uint8_t, 8192> chunk{};
        while (len > 0) {
          size_t take = std::min<size_t>(len, chunk.size());
          if (!br.align_and_read(chunk.data(), take))
            return fail("truncated deflate stream");
          len -= static_cast<uint32_t>(take);
          for (size_t i = 0; i < take; ++i) {
            int r = emit(chunk[i]);
            if (r < 0) return result;
            if (r == 0) {
              flush();
              result.ok = !result.sink_failed;
              return result;
            }
          }
        }
        continue;
      }
      if (v == 3) return fail("invalid deflate block type");
      Huffman dynamic_lit, dynamic_dist;
      const Huffman* lit = &fixed_literal();
      const Huffman* dist = &fixed_distance();
      if (v == 2) {  // dynamic Huffman
        uint32_t hlit = 0, hdist = 0, hclen = 0;
        if (!br.bits(5, hlit) || !br.bits(5, hdist) || !br.bits(4, hclen))
          return fail("truncated deflate stream");
        hlit += 257;
        hdist += 1;
        hclen += 4;
        if (hlit > 288 || hdist > 32)
          return fail("invalid dynamic Huffman table size");
        std::array<uint8_t, 19> cl_lengths{};
        for (uint32_t i = 0; i < hclen; ++i) {
          uint32_t len = 0;
          if (!br.bits(3, len)) return fail("truncated deflate stream");
          cl_lengths[kCodeLengthOrder[i]] = static_cast<uint8_t>(len);
        }
        Huffman cl;
        if (!cl.build(cl_lengths.data(), cl_lengths.size()))
          return fail("invalid code-length Huffman table");
        std::array<uint8_t, 288 + 32> lengths{};
        size_t total = hlit + hdist, i = 0;
        while (i < total) {
          int sym = cl.decode(br);
          if (sym < 0) return fail("truncated deflate stream");
          if (sym < 16) {
            lengths[i++] = static_cast<uint8_t>(sym);
            continue;
          }
          uint32_t extra = 0;
          size_t repeat = 0;
          uint8_t value = 0;
          if (sym == 16) {
            if (i == 0) return fail("repeat with no previous code length");
            if (!br.bits(2, extra)) return fail("truncated deflate stream");
            repeat = 3 + extra;
            value = lengths[i - 1];
          } else if (sym == 17) {
            if (!br.bits(3, extra)) return fail("truncated deflate stream");
            repeat = 3 + extra;
          } else if (sym == 18) {
            if (!br.bits(7, extra)) return fail("truncated deflate stream");
            repeat = 11 + extra;
          } else {
            return fail("invalid code-length symbol");
          }
          if (i + repeat > total)
            return fail("code lengths overrun the table");
          while (repeat--) lengths[i++] = value;
        }
        if (lengths[256] == 0)
          return fail("missing end-of-block code");
        if (!dynamic_lit.build(lengths.data(), hlit))
          return fail("invalid literal/length Huffman table");
        // A single distance code of length 1 (with the other slot
        // unused) is what zlib emits for distance-free blocks; the
        // Huffman builder accepts that one incomplete set. An
        // all-zero distance table is only valid when no match is
        // ever used, which zlib also rejects up front, so reject it.
        if (!dynamic_dist.build(lengths.data() + hlit, hdist))
          return fail("invalid distance Huffman table");
        lit = &dynamic_lit;
        dist = &dynamic_dist;
      }
      for (;;) {
        int sym = lit->decode(br);
        if (sym < 0) return fail("truncated or invalid deflate stream");
        if (sym < 256) {
          int r = emit(static_cast<uint8_t>(sym));
          if (r < 0) return result;
          if (r == 0) {
            flush();
            result.ok = !result.sink_failed;
            return result;
          }
          continue;
        }
        if (sym == 256) break;
        if (sym > 285) return fail("invalid length symbol");
        size_t li = static_cast<size_t>(sym - 257);
        uint32_t length = kLengthBase[li];
        if (kLengthExtra[li]) {
          uint32_t extra = 0;
          if (!br.bits(kLengthExtra[li], extra))
            return fail("truncated deflate stream");
          length += extra;
        }
        int dsym = dist->decode(br);
        if (dsym < 0 || dsym > 29) return fail("invalid distance symbol");
        uint32_t distance = kDistanceBase[dsym];
        if (kDistanceExtra[dsym]) {
          uint32_t extra = 0;
          if (!br.bits(kDistanceExtra[dsym], extra))
            return fail("truncated deflate stream");
          distance += extra;
        }
        if (distance > member_bytes)
          return fail("distance too far back");
        size_t from = (window_pos + window.size() - distance) &
                      (window.size() - 1);
        for (uint32_t i = 0; i < length; ++i) {
          uint8_t byte = window[from];
          from = (from + 1) & (window.size() - 1);
          int r = emit(byte);
          if (r < 0) return result;
          if (r == 0) {
            flush();
            result.ok = !result.sink_failed;
            return result;
          }
        }
      }
    }

    // --- member trailer: CRC32 + ISIZE ---
    if (!flush()) return result;
    std::array<uint8_t, 8> trailer{};
    if (!br.align_and_read(trailer.data(), trailer.size()))
      return fail("truncated gzip trailer");
    uint32_t want_crc = trailer[0] | (trailer[1] << 8) |
                        (trailer[2] << 16) |
                        (static_cast<uint32_t>(trailer[3]) << 24);
    uint32_t want_isize = trailer[4] | (trailer[5] << 8) |
                          (trailer[6] << 16) |
                          (static_cast<uint32_t>(trailer[7]) << 24);
    if (want_crc != (crc ^ 0xffffffffu))
      return fail("gzip CRC mismatch");
    if (want_isize != static_cast<uint32_t>(member_bytes & 0xffffffffu))
      return fail("gzip size mismatch");
  }
  result.ok = true;
  return result;
}

}  // namespace lsm::runtime::gzip_inflate
