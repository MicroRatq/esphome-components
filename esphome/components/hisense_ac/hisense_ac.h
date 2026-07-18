#pragma once

#include "esphome.h"
#include "IRremoteESP8266.h"
#include "ir_Kelon.h"

#if __has_include("esphome/components/climate/climate.h")

#include "esphome/components/climate/climate.h"
#include "esphome/components/sensor/sensor.h"

#include <driver/rmt_common.h>
#include <driver/rmt_encoder.h>
#include <driver/rmt_tx.h>

#include <memory>
#include <vector>

class HisenseAC : public esphome::Component, public esphome::climate::Climate {
 public:
  esphome::sensor::Sensor *sensor_{nullptr};
  bool light_enabled_{true};
  bool light_pending_{false};
  esphome::InternalGPIOPin *ir_pin_{nullptr};

  void set_ir_pin(esphome::InternalGPIOPin *pin) { this->ir_pin_ = pin; }

  void set_sensor(esphome::sensor::Sensor *sensor) { this->sensor_ = sensor; }

  bool is_light_enabled() const { return this->light_enabled_; }

  void apply_light_option(bool enabled) {
    this->initialize_ir_();
    if (!this->ac_) {
      return;
    }

    if (enabled == this->light_enabled_) {
      return;
    }

    this->light_enabled_ = enabled;
    this->light_pending_ = true;
    this->ac_->setLight(enabled);
    this->send_current_state_();
    this->publish_state();
  }

  void send_current_state_() {
    if (!this->ac_) {
      return;
    }

    this->initialize_rmt_();

    uint8_t raw[kKelon168StateLength];
    memcpy(raw, this->ac_->getRaw(true), kKelon168StateLength);

    uint8_t tx_raw[kKelon168StateLength];
    this->bit_reverse_frame_(raw, tx_raw, kKelon168StateLength);

    if (!this->rmt_available_) {
      ESP_LOGE("DEBUG", "RMT TX unavailable; IR send skipped");
      this->light_pending_ = false;
      return;
    }

    this->send_via_rmt_(tx_raw, kKelon168StateLength);
    this->light_pending_ = false;
  }

 protected:
  std::unique_ptr<IRKelon168Ac> ac_;
  rmt_channel_handle_t rmt_channel_{NULL};
  rmt_encoder_handle_t rmt_copy_encoder_{NULL};
  bool rmt_init_attempted_{false};
  bool rmt_available_{false};

  static constexpr uint32_t kRmtResolutionHz = 1000000;
  static constexpr size_t kRmtMemBlockSymbols = 64;
  static constexpr size_t kRmtQueueDepth = 1;
  static constexpr uint32_t kCarrierFrequencyHz = 38000;
  static constexpr float kCarrierDutyCycle = 0.5f;

  static constexpr uint16_t kHdrMark = 9000;
  static constexpr uint16_t kHdrSpace = 4600;
  static constexpr uint16_t kBitMark = 560;
  static constexpr uint16_t kOneSpace = 1680;
  static constexpr uint16_t kZeroSpace = 600;
  static constexpr uint16_t kFooterSpace = 8000;
  static constexpr uint32_t kFinalGap = 80000;

  static constexpr size_t kSection1Size = 6;
  static constexpr size_t kSection2Size = 8;
  static constexpr size_t kSection3Size = 7;

  void append_rmt_symbol_(std::vector<rmt_symbol_word_t> &symbols, uint16_t duration0, uint8_t level0,
                          uint16_t duration1, uint8_t level1) {
    rmt_symbol_word_t symbol{};
    symbol.level0 = level0;
    symbol.duration0 = duration0;
    symbol.level1 = level1;
    symbol.duration1 = duration1;
    symbols.push_back(symbol);
  }

  uint8_t bit_reverse_byte_(uint8_t value) {
    uint8_t reversed = 0;
    for (uint8_t bit = 0; bit < 8; bit++) {
      reversed = static_cast<uint8_t>((reversed << 1) | (value & 0x01));
      value >>= 1;
    }
    return reversed;
  }

  void bit_reverse_frame_(const uint8_t *src, uint8_t *dst, size_t size) {
    for (size_t i = 0; i < size; i++) {
      dst[i] = this->bit_reverse_byte_(src[i]);
    }
  }

  void build_section_symbols_(const uint8_t *data, size_t size, bool has_header,
                               uint16_t footer_gap, std::vector<rmt_symbol_word_t> &symbols) {
    if (has_header) {
      this->append_rmt_symbol_(symbols, kHdrMark, 1, kHdrSpace, 0);
    }

    for (size_t byte_index = 0; byte_index < size; byte_index++) {
      uint8_t value = data[byte_index];
      for (uint8_t bit = 0; bit < 8; bit++, value >>= 1) {
        const bool is_one = value & 0x01;
        this->append_rmt_symbol_(symbols, kBitMark, 1, is_one ? kOneSpace : kZeroSpace, 0);
      }
    }

    uint16_t gap = (footer_gap > 0x7FFF) ? 0x7FFF : footer_gap;
    this->append_rmt_symbol_(symbols, kBitMark, 1, gap, 0);
  }

  void build_rmt_frame_(const uint8_t *data, size_t size, std::vector<rmt_symbol_word_t> &symbols) {
    symbols.clear();
    size_t total_bits = size * 8 + 3;
    symbols.reserve(total_bits + 8);

    this->build_section_symbols_(data, kSection1Size, true, kFooterSpace, symbols);
    this->build_section_symbols_(data + kSection1Size, kSection2Size, false, kFooterSpace, symbols);
    this->build_section_symbols_(data + kSection1Size + kSection2Size, size - kSection1Size - kSection2Size, false,
                                 kFinalGap, symbols);
  }

  void initialize_rmt_() {
    if (this->rmt_init_attempted_) {
      return;
    }
    this->rmt_init_attempted_ = true;
    this->rmt_available_ = false;

    if (this->ir_pin_ == nullptr) {
      ESP_LOGE("DEBUG", "IR output pin is not configured for RMT");
      return;
    }

    rmt_tx_channel_config_t tx_config{};
    tx_config.gpio_num = static_cast<gpio_num_t>(this->ir_pin_->get_pin());
    tx_config.clk_src = RMT_CLK_SRC_DEFAULT;
    tx_config.resolution_hz = kRmtResolutionHz;
    tx_config.mem_block_symbols = kRmtMemBlockSymbols;
    tx_config.trans_queue_depth = kRmtQueueDepth;
    tx_config.flags.invert_out = false;
    tx_config.flags.with_dma = false;
    tx_config.flags.io_loop_back = false;
    tx_config.flags.io_od_mode = false;
    tx_config.flags.allow_pd = false;
    tx_config.flags.init_level = 0;

    esp_err_t err = rmt_new_tx_channel(&tx_config, &this->rmt_channel_);
    if (err != ESP_OK) {
      ESP_LOGE("DEBUG", "rmt_new_tx_channel failed: %d", err);
      this->rmt_channel_ = NULL;
      return;
    }

    rmt_copy_encoder_config_t copy_config{};
    err = rmt_new_copy_encoder(&copy_config, &this->rmt_copy_encoder_);
    if (err != ESP_OK) {
      ESP_LOGE("DEBUG", "rmt_new_copy_encoder failed: %d", err);
      if (this->rmt_channel_ != NULL) {
        rmt_del_channel(this->rmt_channel_);
      }
      this->rmt_channel_ = NULL;
      this->rmt_copy_encoder_ = NULL;
      return;
    }

    err = rmt_enable(this->rmt_channel_);
    if (err != ESP_OK) {
      ESP_LOGE("DEBUG", "rmt_enable failed: %d", err);
      if (this->rmt_copy_encoder_ != NULL) {
        rmt_del_encoder(this->rmt_copy_encoder_);
      }
      if (this->rmt_channel_ != NULL) {
        rmt_del_channel(this->rmt_channel_);
      }
      this->rmt_copy_encoder_ = NULL;
      this->rmt_channel_ = NULL;
      return;
    }

    rmt_carrier_config_t carrier{};
    carrier.frequency_hz = kCarrierFrequencyHz;
    carrier.duty_cycle = kCarrierDutyCycle;
    carrier.flags.polarity_active_low = false;
    carrier.flags.always_on = false;
    err = rmt_apply_carrier(this->rmt_channel_, &carrier);
    if (err != ESP_OK) {
      ESP_LOGE("DEBUG", "rmt_apply_carrier failed: %d", err);
      rmt_disable(this->rmt_channel_);
      if (this->rmt_copy_encoder_ != NULL) {
        rmt_del_encoder(this->rmt_copy_encoder_);
      }
      if (this->rmt_channel_ != NULL) {
        rmt_del_channel(this->rmt_channel_);
      }
      this->rmt_copy_encoder_ = NULL;
      this->rmt_channel_ = NULL;
      return;
    }

    this->rmt_available_ = true;
    ESP_LOGI("DEBUG", "RMT TX initialized on GPIO%u", static_cast<unsigned>(this->ir_pin_->get_pin()));
  }

  void send_via_rmt_(const uint8_t *data, size_t size) {
    this->initialize_rmt_();
    if (this->rmt_channel_ == NULL || this->rmt_copy_encoder_ == NULL) {
      ESP_LOGE("DEBUG", "RMT TX handles are unavailable");
      return;
    }

    std::vector<rmt_symbol_word_t> symbols;
    this->build_rmt_frame_(data, size, symbols);

    rmt_transmit_config_t transmit_config{};
    transmit_config.loop_count = 0;
    transmit_config.flags.eot_level = 0;
    transmit_config.flags.queue_nonblocking = 0;

    esp_err_t err = rmt_transmit(this->rmt_channel_, this->rmt_copy_encoder_, symbols.data(),
                                  symbols.size() * sizeof(rmt_symbol_word_t), &transmit_config);
    if (err != ESP_OK) {
      ESP_LOGE("DEBUG", "rmt_transmit failed: %d", err);
      return;
    }

    err = rmt_tx_wait_all_done(this->rmt_channel_, -1);
    if (err != ESP_OK) {
      ESP_LOGE("DEBUG", "rmt_tx_wait_all_done failed: %d", err);
    }
  }

  void initialize_ir_() {
    if (this->ir_pin_ == nullptr) {
      ESP_LOGE("DEBUG", "IR output pin is not configured");
      return;
    }
    if (this->ac_) {
      return;
    }

    this->ac_ = std::make_unique<IRKelon168Ac>(this->ir_pin_->get_pin());
  }

  void setup() override {
    if (this->sensor_) {
      this->sensor_->add_on_state_callback([this](float state) {
        this->current_temperature = state;
        this->publish_state();
      });
      this->current_temperature = this->sensor_->state;
    } else {
      this->current_temperature = NAN;
    }

    auto restore = this->restore_state_();
    if (restore.has_value()) {
      restore->apply(this);
    } else {
      this->mode = esphome::climate::CLIMATE_MODE_OFF;
      this->target_temperature = roundf(std::clamp(
          this->current_temperature, static_cast<float>(kKelon168MinTemp), static_cast<float>(kKelon168MaxTemp)));
      this->fan_mode = esphome::climate::CLIMATE_FAN_AUTO;
      this->swing_mode = esphome::climate::CLIMATE_SWING_OFF;
    }

    if (isnan(this->target_temperature)) {
      this->target_temperature = 25;
    }

    this->mode = esphome::climate::CLIMATE_MODE_OFF;
    this->light_enabled_ = true;

    this->initialize_ir_();
    if (!this->ac_) {
      return;
    }

    this->ac_->begin();
    this->ac_->setModel(kelon168_ac_remote_model_t::DG11R201);
    this->ac_->setPower(false);
    this->ac_->setLight(true);

    if (this->mode != esphome::climate::CLIMATE_MODE_OFF) {
      this->ac_->setPower(true);
    }

    this->apply_climate_state_to_ac_(true);
    this->send_current_state_();
    this->publish_state();
  }

  esphome::climate::ClimateTraits traits() {
    auto traits = esphome::climate::ClimateTraits();
    if (this->sensor_ != nullptr) {
      traits.add_feature_flags(esphome::climate::CLIMATE_SUPPORTS_CURRENT_TEMPERATURE);
    }

    traits.add_supported_mode(esphome::climate::CLIMATE_MODE_OFF);
    traits.add_supported_mode(esphome::climate::CLIMATE_MODE_AUTO);
    traits.add_supported_mode(esphome::climate::CLIMATE_MODE_HEAT);
    traits.add_supported_mode(esphome::climate::CLIMATE_MODE_COOL);
    traits.add_supported_mode(esphome::climate::CLIMATE_MODE_FAN_ONLY);
    traits.add_supported_mode(esphome::climate::CLIMATE_MODE_DRY);

    traits.add_supported_fan_mode(esphome::climate::CLIMATE_FAN_AUTO);
    traits.add_supported_fan_mode(esphome::climate::CLIMATE_FAN_LOW);
    traits.add_supported_fan_mode(esphome::climate::CLIMATE_FAN_MEDIUM);
    traits.add_supported_fan_mode(esphome::climate::CLIMATE_FAN_HIGH);
    traits.add_supported_fan_mode(esphome::climate::CLIMATE_FAN_FOCUS);
    traits.add_supported_fan_mode(esphome::climate::CLIMATE_FAN_QUIET);

    traits.add_supported_swing_mode(esphome::climate::CLIMATE_SWING_OFF);
    traits.add_supported_swing_mode(esphome::climate::CLIMATE_SWING_VERTICAL);

    traits.set_visual_max_temperature(kKelon168MaxTemp);
    traits.set_visual_min_temperature(kKelon168MinTemp);
    traits.set_visual_temperature_step(1);

    return traits;
  }

  void apply_climate_state_to_ac_(bool initialize) {
    if (!this->ac_) {
      return;
    }

    if (this->mode == esphome::climate::CLIMATE_MODE_OFF) {
      this->ac_->setPower(false);
      return;
    }

    this->ac_->setPower(true);

    switch (this->mode) {
      case esphome::climate::CLIMATE_MODE_HEAT:
        this->ac_->setMode(kKelon168Heat);
        break;
      case esphome::climate::CLIMATE_MODE_COOL:
        this->ac_->setMode(kKelon168Cool);
        break;
      case esphome::climate::CLIMATE_MODE_DRY:
        this->ac_->setMode(kKelon168Dry);
        break;
      case esphome::climate::CLIMATE_MODE_FAN_ONLY:
        this->ac_->setMode(kKelon168Fan);
        break;
      case esphome::climate::CLIMATE_MODE_AUTO:
      default:
        this->ac_->setMode(kKelon168Auto);
        break;
    }

    if (this->mode != esphome::climate::CLIMATE_MODE_AUTO) {
      this->ac_->setTemp(static_cast<uint8_t>(this->target_temperature));
    }

    switch (this->fan_mode.value_or(esphome::climate::CLIMATE_FAN_AUTO)) {
      case esphome::climate::CLIMATE_FAN_LOW:
        this->ac_->setFan(kKelon168FanLow);
        break;
      case esphome::climate::CLIMATE_FAN_MEDIUM:
        this->ac_->setFan(kKelon168FanMedium);
        break;
      case esphome::climate::CLIMATE_FAN_HIGH:
        this->ac_->setFan(kKelon168FanHigh);
        break;
      case esphome::climate::CLIMATE_FAN_FOCUS:
        this->ac_->setFan(kKelon168FanMax);
        break;
      case esphome::climate::CLIMATE_FAN_QUIET:
        this->ac_->setFan(kKelon168FanMin);
        break;
      case esphome::climate::CLIMATE_FAN_AUTO:
      default:
        this->ac_->setFan(kKelon168FanAuto);
        break;
    }

    if (this->swing_mode.has_value()) {
      this->ac_->setSwing(this->swing_mode == esphome::climate::CLIMATE_SWING_VERTICAL);
    } else {
      this->ac_->setSwing(false);
    }
  }

  void control(const esphome::climate::ClimateCall &call) override {
    this->initialize_ir_();
    if (!this->ac_) {
      return;
    }

    if (call.get_mode().has_value()) {
      this->mode = *call.get_mode();
    }

    if (call.get_target_temperature().has_value()) {
      this->target_temperature = *call.get_target_temperature();
    }

    if (call.get_fan_mode().has_value()) {
      this->fan_mode = call.get_fan_mode();
    }

    if (call.get_swing_mode().has_value()) {
      this->swing_mode = *call.get_swing_mode();
    }

    this->apply_climate_state_to_ac_(false);
    this->send_current_state_();
    this->publish_state();
  }
};

#endif
