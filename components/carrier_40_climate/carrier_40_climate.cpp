#include "carrier_40_climate.h"

#include <cmath>

#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome::carrier_40_climate {

static const char *const TAG = "climate.carrier_40";

// Timings measured from the known-working 40-bit Pronto captures.
static constexpr uint32_t HEADER_MARK_US = 8440;
static constexpr uint32_t HEADER_SPACE_US = 4280;
static constexpr uint32_t BIT_MARK_US = 500;
static constexpr uint32_t ONE_SPACE_US = 1630;
static constexpr uint32_t ZERO_SPACE_US = 570;
static constexpr uint32_t REPEAT_GAP_US = 70000;
static constexpr uint32_t CARRIER_HZ = 38000;
static constexpr uint8_t FRAME_BITS = 40;
static constexpr uint8_t FRAME_REPEATS = 3;

// Byte 2 combines a mode base with one of these fan values.
static constexpr uint8_t MODE_AUTO = 0x20;
static constexpr uint8_t MODE_COOL = 0x40;
static constexpr uint8_t MODE_HEAT = 0x60;
static constexpr uint8_t MODE_FAN_ONLY = 0x80;
static constexpr uint8_t MODE_DRY = 0xA0;

static constexpr uint8_t FAN_LOW = 0x07;
static constexpr uint8_t FAN_MEDIUM = 0x0F;
static constexpr uint8_t FAN_HIGH = 0x17;
static constexpr uint8_t FAN_AUTO = 0x1F;

static constexpr uint8_t POWER_ON = 0xC0;
static constexpr uint8_t POWER_OFF = 0x40;

uint8_t Carrier40Climate::mode_code_(climate::ClimateMode mode) {
  switch (mode) {
    case climate::CLIMATE_MODE_HEAT_COOL:
      return MODE_AUTO;
    case climate::CLIMATE_MODE_HEAT:
      return MODE_HEAT;
    case climate::CLIMATE_MODE_FAN_ONLY:
      return MODE_FAN_ONLY;
    case climate::CLIMATE_MODE_DRY:
      return MODE_DRY;
    case climate::CLIMATE_MODE_COOL:
    default:
      return MODE_COOL;
  }
}

uint8_t Carrier40Climate::fan_code_(climate::ClimateFanMode fan_mode) {
  switch (fan_mode) {
    case climate::CLIMATE_FAN_LOW:
      return FAN_LOW;
    case climate::CLIMATE_FAN_MEDIUM:
      return FAN_MEDIUM;
    case climate::CLIMATE_FAN_HIGH:
      return FAN_HIGH;
    case climate::CLIMATE_FAN_AUTO:
    default:
      return FAN_AUTO;
  }
}

bool Carrier40Climate::decode_mode_(uint8_t value,
                                    climate::ClimateMode &mode) {
  switch (value & 0xE0) {
    case MODE_AUTO:
      mode = climate::CLIMATE_MODE_HEAT_COOL;
      return true;
    case MODE_COOL:
      mode = climate::CLIMATE_MODE_COOL;
      return true;
    case MODE_HEAT:
      mode = climate::CLIMATE_MODE_HEAT;
      return true;
    case MODE_FAN_ONLY:
      mode = climate::CLIMATE_MODE_FAN_ONLY;
      return true;
    case MODE_DRY:
      mode = climate::CLIMATE_MODE_DRY;
      return true;
    default:
      return false;
  }
}

bool Carrier40Climate::decode_fan_(uint8_t value,
                                   climate::ClimateFanMode &fan_mode) {
  switch (value & 0x1F) {
    case FAN_LOW:
      fan_mode = climate::CLIMATE_FAN_LOW;
      return true;
    case FAN_MEDIUM:
      fan_mode = climate::CLIMATE_FAN_MEDIUM;
      return true;
    case FAN_HIGH:
      fan_mode = climate::CLIMATE_FAN_HIGH;
      return true;
    case FAN_AUTO:
      fan_mode = climate::CLIMATE_FAN_AUTO;
      return true;
    default:
      return false;
  }
}

uint8_t Carrier40Climate::next_sequence_() {
  const uint8_t current = this->sequence_;
  this->sequence_ =
      current == 0xF0 ? 0xC0 : static_cast<uint8_t>(current + 0x10);
  return current;
}

void Carrier40Climate::transmit_state() {
  const bool power_on = this->mode != climate::CLIMATE_MODE_OFF;

  climate::ClimateMode requested_mode =
      power_on ? this->mode : this->last_on_mode_;
  climate::ClimateFanMode requested_fan =
      power_on ? this->fan_mode.value_or(climate::CLIMATE_FAN_AUTO)
               : this->last_on_fan_;
  uint8_t requested_temperature =
      power_on
          ? static_cast<uint8_t>(std::lround(clamp<float>(
                this->target_temperature, CARRIER40_TEMP_MIN,
                CARRIER40_TEMP_MAX)))
          : this->last_on_temperature_;

  // These two modes are locked by the physical remote.
  if (requested_mode == climate::CLIMATE_MODE_DRY) {
    requested_temperature = 20;
    requested_fan = climate::CLIMATE_FAN_LOW;
  } else if (requested_mode == climate::CLIMATE_MODE_HEAT_COOL) {
    requested_fan = climate::CLIMATE_FAN_AUTO;
  }

  if (power_on) {
    this->target_temperature = requested_temperature;
    this->fan_mode = requested_fan;
    this->last_on_mode_ = requested_mode;
    this->last_on_fan_ = requested_fan;
    this->last_on_temperature_ = requested_temperature;
  }

  const uint8_t byte0 = this->next_sequence_();
  const uint8_t byte1 =
      mode_code_(requested_mode) | fan_code_(requested_fan);
  const uint8_t byte2 = requested_temperature;
  const uint8_t byte3 = power_on ? POWER_ON : POWER_OFF;
  const uint8_t byte4 =
      static_cast<uint8_t>(byte0 + byte1 + byte2 + byte3);

  const uint64_t frame = (static_cast<uint64_t>(byte0) << 32) |
                         (static_cast<uint64_t>(byte1) << 24) |
                         (static_cast<uint64_t>(byte2) << 16) |
                         (static_cast<uint64_t>(byte3) << 8) | byte4;

  ESP_LOGD(TAG, "Sending Carrier40 frame: %02X %02X %02X %02X %02X",
           byte0, byte1, byte2, byte3, byte4);
  this->transmit_frame_(frame);
}

void Carrier40Climate::transmit_frame_(uint64_t frame) {
  auto transmit = this->transmitter_->transmit();
  auto *data = transmit.get_data();
  data->set_carrier_frequency(CARRIER_HZ);
  data->reserve(FRAME_REPEATS * (2 + FRAME_BITS * 2 + 1) +
                (FRAME_REPEATS - 1));

  for (uint8_t repeat = 0; repeat < FRAME_REPEATS; repeat++) {
    data->item(HEADER_MARK_US, HEADER_SPACE_US);
    for (uint64_t mask = 1ULL << (FRAME_BITS - 1); mask != 0; mask >>= 1) {
      data->item(BIT_MARK_US,
                 (frame & mask) != 0 ? ONE_SPACE_US : ZERO_SPACE_US);
    }
    data->mark(BIT_MARK_US);
    if (repeat + 1 < FRAME_REPEATS)
      data->space(REPEAT_GAP_US);
  }

  transmit.perform();
}

bool Carrier40Climate::on_receive(remote_base::RemoteReceiveData data) {
  if (!data.expect_item(HEADER_MARK_US, HEADER_SPACE_US))
    return false;

  uint64_t frame = 0;
  for (uint8_t bit = 0; bit < FRAME_BITS; bit++) {
    frame <<= 1;
    if (data.expect_item(BIT_MARK_US, ONE_SPACE_US)) {
      frame |= 1;
    } else if (!data.expect_item(BIT_MARK_US, ZERO_SPACE_US)) {
      return false;
    }
  }

  const uint8_t byte0 = static_cast<uint8_t>(frame >> 32);
  const uint8_t byte1 = static_cast<uint8_t>(frame >> 24);
  const uint8_t byte2 = static_cast<uint8_t>(frame >> 16);
  const uint8_t byte3 = static_cast<uint8_t>(frame >> 8);
  const uint8_t byte4 = static_cast<uint8_t>(frame);

  if ((byte0 & 0xC0) != 0xC0 || (byte0 & 0x0F) != 0)
    return false;
  if (byte3 != POWER_ON && byte3 != POWER_OFF)
    return false;
  if (byte2 < CARRIER40_TEMP_MIN || byte2 > CARRIER40_TEMP_MAX)
    return false;
  if (static_cast<uint8_t>(byte0 + byte1 + byte2 + byte3) != byte4)
    return false;

  climate::ClimateMode decoded_mode;
  climate::ClimateFanMode decoded_fan;
  if (!decode_mode_(byte1, decoded_mode) || !decode_fan_(byte1, decoded_fan))
    return false;

  this->last_on_mode_ = decoded_mode;
  this->last_on_fan_ = decoded_fan;
  this->last_on_temperature_ = byte2;
  this->sequence_ =
      byte0 == 0xF0 ? 0xC0 : static_cast<uint8_t>(byte0 + 0x10);
  this->target_temperature = byte2;
  this->fan_mode = decoded_fan;
  this->mode =
      byte3 == POWER_ON ? decoded_mode : climate::CLIMATE_MODE_OFF;

  ESP_LOGD(TAG, "Received Carrier40 frame: %02X %02X %02X %02X %02X",
           byte0, byte1, byte2, byte3, byte4);
  this->publish_state();
  return true;
}

}  // namespace esphome::carrier_40_climate
