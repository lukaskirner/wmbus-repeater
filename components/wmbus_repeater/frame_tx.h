// SPDX-License-Identifier: GPL-3.0-or-later
// wM-Bus telegram -> on-air bytes. No ESPHome dependency, tested on a PC.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#include "esphome/components/wmbus_radio/dll_crc.h"

namespace esphome {
namespace wmbus_repeater {

using Bytes = std::vector<uint8_t>;

enum class HopResult : uint8_t { MARKED, ALREADY_REPEATED, NO_HOP_BIT, WRONG_TYPE };

// Sets the hop bit, as a one-way OMS repeater has to. `t` is a telegram without
// link-layer CRCs: L C M M ID ID ID ID V T CI ...
// The bit is in the CC field of the extended link layer if there is one,
// otherwise in the configuration word of a short or long transport header.
inline HopResult mark_repeated(Bytes &t) {
  if (t.size() < 12) return HopResult::WRONG_TYPE;
  if (t[1] != 0x44 && t[1] != 0x46) return HopResult::WRONG_TYPE;  // SND-NR, SND-IR
  const uint8_t ci = t[10];
  if (ci >= 0x8C && ci <= 0x8F) {
    if (t[11] & 0x12) return HopResult::ALREADY_REPEATED;  // hop bit 0x10, repeated access 0x02
    t[11] |= 0x10;
    return HopResult::MARKED;
  }
  size_t cfg = 0;
  if (ci == 0x7A) cfg = 13;       // short header: ACC STS CFG CFG
  else if (ci == 0x72) cfg = 21;  // long header: ID4 M2 V T ACC STS CFG CFG
  if (cfg == 0 || t.size() < cfg + 2) return HopResult::NO_HOP_BIT;
  const uint8_t mode = t[cfg + 1] & 0x1F;
  if (mode != 0 && mode != 5) return HopResult::NO_HOP_BIT;
  if (t[cfg] & 0x03) return HopResult::ALREADY_REPEATED;
  t[cfg] |= 0x01;
  return HopResult::MARKED;
}

inline void append_with_crc(Bytes &out, const uint8_t *data, size_t len) {
  const uint16_t crc = wmbus_common::crc16_en13757(data, len);
  out.insert(out.end(), data, data + len);
  out.push_back((uint8_t) (crc >> 8));
  out.push_back((uint8_t) crc);
}

// Format A: 10 bytes + CRC, then blocks of up to 16 bytes + CRC.
inline Bytes add_crc_a(Bytes t) {
  t[0] = (uint8_t) (t.size() - 1);
  Bytes out;
  append_with_crc(out, t.data(), 10);
  for (size_t pos = 10; pos < t.size(); pos += 16)
    append_with_crc(out, t.data() + pos, t.size() - pos < 16 ? t.size() - pos : 16);
  return out;
}

// Format B: one CRC up to 128 bytes, a second one above; L counts the CRCs.
// Empty = too long for this format.
inline Bytes add_crc_b(Bytes t) {
  const bool two = t.size() + 2 > 128;
  const size_t total = t.size() + (two ? 4 : 2);
  if (total > 256) return {};
  t[0] = (uint8_t) (total - 1);
  Bytes out;
  append_with_crc(out, t.data(), two ? 126 : t.size());
  if (two) append_with_crc(out, t.data() + 126, t.size() - 126);
  return out;
}

// T mode line code: every 4 bits become 6 chips.
inline Bytes encode_3of6(const Bytes &in) {
  static const uint8_t CODE[16] = {0x16, 0x0D, 0x0E, 0x0B, 0x1C, 0x19, 0x1A, 0x13,
                                   0x2C, 0x25, 0x26, 0x23, 0x34, 0x31, 0x32, 0x29};
  Bytes out;
  uint32_t acc = 0;
  unsigned bits = 0;
  for (uint8_t b : in) {
    acc = (acc << 12) | (uint32_t) (CODE[b >> 4] << 6) | CODE[b & 0x0F];
    bits += 12;
    while (bits >= 8) {
      bits -= 8;
      out.push_back((uint8_t) (acc >> bits));
    }
    acc &= (1U << bits) - 1U;
  }
  if (bits) out.push_back((uint8_t) ((acc << (8 - bits)) | (0x55 >> bits)));  // alternating postamble
  return out;
}

enum class TxMode : uint8_t { T1, C1 };

// Everything after the 0x543D sync word. Empty = does not fit the radio's
// 255-byte buffer.
inline Bytes build_payload(const Bytes &telegram, TxMode mode, bool format_b) {
  if (telegram.size() < 12 || telegram.size() > 256) return {};
  Bytes out;
  if (mode == TxMode::T1) {
    out = encode_3of6(add_crc_a(telegram));
  } else {
    const Bytes body = format_b ? add_crc_b(telegram) : add_crc_a(telegram);
    if (body.empty()) return {};
    out = {0x54, (uint8_t) (format_b ? 0x3D : 0xCD)};
    out.insert(out.end(), body.begin(), body.end());
  }
  if (out.size() > 255) return {};
  return out;
}

// 80 preamble and sync chips plus payload at 100 kchip/s, ramps included.
inline uint32_t airtime_us(size_t payload_len) { return (uint32_t) (80 + payload_len * 8) * 10 + 100; }

}  // namespace wmbus_repeater
}  // namespace esphome
