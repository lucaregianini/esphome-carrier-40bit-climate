#pragma once

#include <cinttypes>

#include "esphome/components/climate_ir/climate_ir.h"

namespace esphome::carrier_40_climate {

static constexpr uint8_t CARRIER40_TEMP_MIN = 18;
static constexpr uint8_t CARRIER40_TEMP_MAX = 30;

class Carrier40Climate final : public climate_ir::ClimateIR {
 public:
  Carrier40Climate()
      : climate_ir::ClimateIR(
            CARRIER40_TEMP_MIN, CARRIER40_TEMP_MAX, 1.0f, true, true,
            {climate::CLIMATE_FAN_AUTO, climate::CLIMATE_FAN_LOW,
             climate::CLIMATE_FAN_MEDIUM, climate::CLIMATE_FAN_HIGH},
            {}) {}

 protected:
  void transmit_state() override;
  bool on_receive(remote_base::RemoteReceiveData data) override;

  void transmit_frame_(uint64_t frame);
  uint8_t next_sequence_();

  static uint8_t mode_code_(climate::ClimateMode mode);
  static uint8_t fan_code_(climate::ClimateFanMode fan_mode);
  static bool decode_mode_(uint8_t value, climate::ClimateMode &mode);
  static bool decode_fan_(uint8_t value, climate::ClimateFanMode &fan_mode);

  climate::ClimateMode last_on_mode_{climate::CLIMATE_MODE_COOL};
  climate::ClimateFanMode last_on_fan_{climate::CLIMATE_FAN_AUTO};
  uint8_t last_on_temperature_{24};
  uint8_t sequence_{0xE0};
};

}  // namespace esphome::carrier_40_climate

