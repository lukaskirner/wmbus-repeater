// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <deque>
#include <map>
#include <vector>
#include "esphome/core/component.h"
#include "esphome/components/wmbus_radio/component.h"
#include "frame_tx.h"

namespace esphome {
namespace wmbus_repeater {

enum TransmitMode : uint8_t { TRANSMIT_SAME = 0, TRANSMIT_T1 = 1, TRANSMIT_C1 = 2 };

class WMBusRepeater : public Component {
 public:
  void set_radio(wmbus_radio::Radio *radio) { this->radio_ = radio; }
  void add_meter(uint32_t id) { this->meters_.push_back(id); }
  void set_all_meters(bool all) { this->all_meters_ = all; }
  void set_mode(TransmitMode mode) { this->mode_ = mode; }
  void set_power(int8_t dbm) { this->power_dbm_ = dbm; }
  void set_delay(uint32_t min_ms, uint32_t max_ms) {
    this->delay_min_ms_ = min_ms;
    this->delay_max_ms_ = max_ms;
  }
  void set_min_interval(uint32_t ms) { this->min_interval_ms_ = ms; }
  void set_repeat_unmarked(bool v) { this->repeat_unmarked_ = v; }

  void setup() override;
  void loop() override;
  void dump_config() override;

 protected:
  struct Job {
    uint32_t id;
    uint32_t queued_ms;
    uint32_t delay_ms;
    const char *mode;
    std::vector<uint8_t> payload;
    uint32_t deviation_hz;
  };
  struct Sent {
    uint32_t ms;
    uint32_t airtime_us;
  };

  void on_frame_(wmbus_radio::Frame *frame);
  uint32_t airtime_last_hour_us_(uint32_t now);

  // 0.1 % of an hour, the duty cycle limit of 868.7-869.2 MHz.
  static constexpr uint32_t AIRTIME_LIMIT_US = 3600000UL;
  static constexpr size_t MAX_JOBS = 24;

  wmbus_radio::Radio *radio_{nullptr};
  std::vector<uint32_t> meters_;
  bool all_meters_{false};
  bool repeat_unmarked_{false};
  TransmitMode mode_{TRANSMIT_SAME};
  int8_t power_dbm_{12};
  uint32_t delay_min_ms_{5000};
  uint32_t delay_max_ms_{25000};
  uint32_t min_interval_ms_{60000};

  std::deque<Job> jobs_;
  std::deque<Sent> sent_;
  std::map<uint32_t, uint32_t> last_queued_;
  bool sending_{false};
  uint32_t sending_id_{0};
};

}  // namespace wmbus_repeater
}  // namespace esphome
