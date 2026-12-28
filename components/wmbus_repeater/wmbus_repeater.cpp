// SPDX-License-Identifier: GPL-3.0-or-later
#include "wmbus_repeater.h"

#include <algorithm>
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome {
namespace wmbus_repeater {

static const char *const TAG = "repeater";

void WMBusRepeater::setup() {
  this->radio_->add_frame_handler([this](wmbus_radio::Frame *frame) { this->on_frame_(frame); });
}

void WMBusRepeater::on_frame_(wmbus_radio::Frame *frame) {
  Bytes t = frame->data();
  if (t.size() < 12) return;
  const uint32_t id = (uint32_t) t[7] << 24 | (uint32_t) t[6] << 16 | (uint32_t) t[5] << 8 | t[4];
  const int rssi = frame->rssi();
  const bool listed =
      this->all_meters_ || std::find(this->meters_.begin(), this->meters_.end(), id) != this->meters_.end();

  const HopResult hop = mark_repeated(t);
  if (hop == HopResult::WRONG_TYPE || hop == HopResult::ALREADY_REPEATED) {
    ESP_LOGI(TAG, "%08X  %d dBm  not repeated: %s", (unsigned) id, rssi,
             hop == HopResult::WRONG_TYPE ? "not a meter broadcast" : "already repeated once");
    return;
  }
  const bool unmarked = hop == HopResult::NO_HOP_BIT;
  if (!listed) {
    ESP_LOGI(TAG, "%08X  %d dBm  %s  CI %02X  hop bit: %s  (not in the meters list)", (unsigned) id, rssi,
             wmbus_radio::link_mode_name(frame->link_mode()), t[10], unmarked ? "NO" : "yes");
    return;
  }
  if (unmarked && !this->repeat_unmarked_) {
    ESP_LOGW(TAG, "%08X  %d dBm  not repeated: telegram has no hop bit (CI %02X), see repeat_unmarked",
             (unsigned) id, rssi, t[10]);
    return;
  }

  const uint32_t now = millis();
  const auto last = this->last_queued_.find(id);
  if (last != this->last_queued_.end() && (uint32_t) (now - last->second) < this->min_interval_ms_) {
    ESP_LOGD(TAG, "%08X  %d dBm  skipped: min_interval", (unsigned) id, rssi);
    return;
  }
  if (this->jobs_.size() >= MAX_JOBS) {
    ESP_LOGW(TAG, "%08X  not repeated: queue full", (unsigned) id);
    return;
  }

  if (frame->link_mode() != wmbus_radio::LinkMode::T1 && frame->link_mode() != wmbus_radio::LinkMode::C1) return;
  TxMode mode = frame->link_mode() == wmbus_radio::LinkMode::C1 ? TxMode::C1 : TxMode::T1;
  if (this->mode_ == TRANSMIT_T1) mode = TxMode::T1;
  if (this->mode_ == TRANSMIT_C1) mode = TxMode::C1;
  Job job;
  job.id = id;
  job.payload = build_payload(t, mode, mode == TxMode::C1 && frame->format() == "B");
  if (job.payload.empty()) {
    ESP_LOGW(TAG, "%08X  not repeated: too long for the radio buffer (%u bytes)", (unsigned) id,
             (unsigned) t.size());
    return;
  }
  job.queued_ms = now;
  job.delay_ms = this->delay_min_ms_ + random_uint32() % (this->delay_max_ms_ - this->delay_min_ms_ + 1);
  job.mode = mode == TxMode::C1 ? "C1" : "T1";
  job.deviation_hz = mode == TxMode::C1 ? 45000 : 50000;
  ESP_LOGI(TAG, "%08X  %d dBm  received, repeating in %.1f s", (unsigned) id, rssi, job.delay_ms / 1000.0f);
  this->last_queued_[id] = now;
  this->jobs_.push_back(std::move(job));
}

uint32_t WMBusRepeater::airtime_last_hour_us_(uint32_t now) {
  while (!this->sent_.empty() && (uint32_t) (now - this->sent_.front().ms) >= 3600000UL) this->sent_.pop_front();
  uint32_t sum = 0;
  for (const auto &s : this->sent_) sum += s.airtime_us;
  return sum;
}

void WMBusRepeater::loop() {
  const uint32_t now = millis();
  if (this->sending_) {
    const auto state = this->radio_->poll_tx();
    if (state == wmbus_radio::Radio::TX_REQUESTED) return;
    this->sending_ = false;
    if (state == wmbus_radio::Radio::TX_DONE) {
      ESP_LOGI(TAG, "%08X  SENT, airtime used in the last hour: %.2f of 3.60 s", (unsigned) this->sending_id_,
               this->airtime_last_hour_us_(now) / 1e6f);
    } else {
      ESP_LOGE(TAG, "%08X  transmission FAILED: the radio did not report completion", (unsigned) this->sending_id_);
    }
  }
  for (auto it = this->jobs_.begin(); it != this->jobs_.end(); ++it) {
    if ((uint32_t) (now - it->queued_ms) < it->delay_ms) continue;
    const uint32_t airtime = airtime_us(it->payload.size());
    if (this->airtime_last_hour_us_(now) + airtime > AIRTIME_LIMIT_US) {
      ESP_LOGW(TAG, "%08X  dropped: hourly airtime limit (0.1 %%) reached", (unsigned) it->id);
    } else if (this->radio_->request_tx(std::move(it->payload), it->deviation_hz, this->power_dbm_)) {
      ESP_LOGD(TAG, "%08X  sending as %s", (unsigned) it->id, it->mode);
      this->sent_.push_back({now, airtime});
      this->sending_ = true;
      this->sending_id_ = it->id;
    }
    this->jobs_.erase(it);
    return;
  }
}

void WMBusRepeater::dump_config() {
  ESP_LOGCONFIG(TAG, "wM-Bus repeater:");
  if (this->all_meters_) {
    ESP_LOGCONFIG(TAG, "  Meters: all");
  } else if (this->meters_.empty()) {
    ESP_LOGCONFIG(TAG, "  Meters: none listed, LISTEN ONLY");
  }
  for (uint32_t id : this->meters_) ESP_LOGCONFIG(TAG, "  Meter: %08X", (unsigned) id);
  ESP_LOGCONFIG(TAG, "  Transmit mode: %s, %d dBm",
                this->mode_ == TRANSMIT_SAME ? "as received" : (this->mode_ == TRANSMIT_T1 ? "T1" : "C1"),
                (int) this->power_dbm_);
  ESP_LOGCONFIG(TAG, "  Delay: %u-%u ms, at most one repeat per meter every %u s", (unsigned) this->delay_min_ms_,
                (unsigned) this->delay_max_ms_, (unsigned) (this->min_interval_ms_ / 1000));
  ESP_LOGCONFIG(TAG, "  Telegrams without hop bit: %s", this->repeat_unmarked_ ? "repeated unchanged" : "ignored");
}

}  // namespace wmbus_repeater
}  // namespace esphome
