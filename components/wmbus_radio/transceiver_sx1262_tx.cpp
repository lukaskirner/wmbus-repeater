// SPDX-License-Identifier: GPL-3.0-or-later
// Local addition, not part of upstream: GFSK transmit for the SX1262.
#include "transceiver_sx1262.h"
#include "esphome/core/hal.h"

namespace esphome {
namespace wmbus_radio {

bool SX1262::transmit(const std::vector<uint8_t> &payload, uint32_t deviation_hz, int8_t power_dbm) {
  if (payload.empty() || payload.size() > 255) return false;
  if (power_dbm > 14) power_dbm = 14;
  if (power_dbm < -9) power_dbm = -9;
  const uint32_t br = (32000000UL * 32UL) / 100000UL;
  const uint32_t fdev = (uint32_t) (((uint64_t) deviation_hz << 25) / 32000000UL);

  this->cmd_write_(0x80, {0x01});  // SetStandby(XOSC): ends reception
  // TX_DONE and TIMEOUT are latched but not routed to DIO1: the receiver task
  // must not take them for a received frame.
  this->cmd_write_(0x08, {0x02, 0x01, 0, 0, 0, 0, 0, 0});
  this->cmd_write_(0x02, {0xFF, 0xFF});
  this->cmd_write_(0x9D, {0x01});  // DIO2 switches the antenna to TX
  this->set_rf_frequency_(this->configured_frequency_hz_);
  this->cmd_write_(0x8B, {(uint8_t) (br >> 16), (uint8_t) (br >> 8), (uint8_t) br, 0x09 /* BT 0.5 */, 0x0A,
                          (uint8_t) (fdev >> 16), (uint8_t) (fdev >> 8), (uint8_t) fdev});
  // 16 preamble chips, 64 sync chips, fixed length, no CRC, no whitening. The
  // wM-Bus preamble (01 01 ...) is part of the sync field, so its phase towards
  // the 0x543D sync word does not depend on the chip's own preamble pattern.
  this->cmd_write_(0x8C, {0x00, 0x10, 0x00, 0x40, 0x00, 0x00, (uint8_t) payload.size(), 0x01, 0x00});
  this->write_register_(0x06C0, {0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x54, 0x3D});
  // Datasheet 15.2: PA clamping, better resistance to antenna mismatch.
  this->write_register_(0x08D8, {(uint8_t) (this->read_register8_(0x08D8) | 0x1E)});
  this->cmd_write_(0x95, {0x04, 0x07, 0x00, 0x01});         // SetPaConfig, SX1262
  this->cmd_write_(0x8E, {(uint8_t) power_dbm, 0x02});      // SetTxParams, 40 us ramp
  this->cmd_write_(0x8F, {0x00, 0x00});                     // buffer base

  this->wait_while_busy_();
  this->delegate_->begin_transaction();
  this->delegate_->transfer(0x0E);  // WriteBuffer
  this->delegate_->transfer(0x00);
  for (uint8_t b : payload) this->delegate_->transfer(b);
  this->delegate_->end_transaction();
  this->wait_while_busy_();

  this->cmd_write_(0x83, {0x00, 0x19, 0x00});  // SetTx, chip gives up after 100 ms
  bool done = false;
  const uint32_t start = millis();
  while ((uint32_t) (millis() - start) < 150) {
    const uint16_t irq = this->get_irq_status_();
    if (irq & 0x0001) {
      done = true;
      break;
    }
    if (irq & 0x0200) break;
    delay(1);
  }

  // Back to exactly the receive configuration of setup().
  this->cmd_write_(0x80, {0x01});
  this->cmd_write_(0x9D, {uint8_t(this->dio2_rf_switch_ ? 0x01 : 0x00)});
  this->send_gfsk_params_();
  // The sync word has to be back before restart_rx(): it takes a first byte other
  // than 0x54 for a chip that was reset and would set the whole chip up again.
  if (this->listen_mode_ == LISTEN_MODE_S1)
    this->set_s1_sync_word_();
  else
    this->set_sync_word_(0x3D);
  this->restart_rx();
  return done;
}

}  // namespace wmbus_radio
}  // namespace esphome
