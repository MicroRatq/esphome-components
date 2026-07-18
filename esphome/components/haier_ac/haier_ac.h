#pragma once

#include "esphome.h"
#include "IRremoteESP8266.h"
#include "ir_Haier.h"

#if __has_include("esphome/components/climate/climate.h")

#include "esphome/components/climate/climate.h"
#include "esphome/components/sensor/sensor.h"

#include <driver/rmt_common.h>
#include <driver/rmt_encoder.h>
#include <driver/rmt_tx.h>

#include <memory>
#include <vector>

class HaierAC : public esphome::Component, public esphome::climate::Climate {
 public:
  esphome::sensor::Sensor *sensor_{nullptr};
  std::string vertical_airflow_option_{"Top"};
  bool light_enabled_{true};
  bool light_button_pending_{false};
  esphome::InternalGPIOPin *ir_pin_{nullptr};

  void set_ir_pin(esphome::InternalGPIOPin *pin) { this->ir_pin_ = pin; }

  void set_sensor(esphome::sensor::Sensor *sensor) { this->sensor_ = sensor; }

  bool is_light_enabled() const { return this->light_enabled_; }

  uint8_t resolve_vertical_airflow_position_(const std::string &option) const {
    const bool is_heat = this->ac_ && this->ac_->getMode() == kHaierAcYrw02Heat;

    if (option == "Stop") {
      return kHaierAcYrw02SwingVOff;
    }
    if (option == "Top") {
      return is_heat ? kHaierAcYrw02SwingVTop : kHaierAcYrw02SwingVMiddle;
    }
    if (option == "Bottom") {
      return is_heat ? kHaierAcYrw02SwingVDown : kHaierAcYrw02SwingVBottom;
    }
    if (option == "Swing") {
      return kHaierAcYrw02SwingVAuto;
    }

    return is_heat ? kHaierAcYrw02SwingVTop : kHaierAcYrw02SwingVMiddle;
  }

  void set_vertical_airflow_from_option(const std::string &option) {
    this->vertical_airflow_option_ = option;
  }

  uint8_t checksum8_(const uint8_t *data, size_t len) const {
    uint8_t sum = 0;
    for (size_t i = 0; i < len; i++) {
      sum = static_cast<uint8_t>(sum + data[i]);
    }
    return sum;
  }

  void build_effective_frame_(uint8_t *frame) {
    const uint8_t *library_raw = this->ac_->getRaw();
    memcpy(frame, library_raw, kHaierACYRW02StateLength);

    frame[1] = static_cast<uint8_t>((frame[1] & 0xF0) |
                                    (this->resolve_vertical_airflow_position_(this->vertical_airflow_option_) & 0x0F));

    if (this->light_button_pending_) {
      frame[12] = static_cast<uint8_t>((frame[12] & 0xE0) | (kHaierAc160ButtonLight & 0x1F));
    }

    frame[kHaierACYRW02StateLength - 1] = this->checksum8_(frame, kHaierACYRW02StateLength - 1);
  }

  void send_current_state_() {
    if (!this->ac_) {
      return;
    }

    this->initialize_rmt_();

    uint8_t effective_raw[kHaierACYRW02StateLength];
    this->build_effective_frame_(effective_raw);

    uint8_t tx_raw[kHaierACYRW02StateLength];
    this->bit_reverse_frame_(effective_raw, tx_raw, kHaierACYRW02StateLength);

    ESP_LOGD("DEBUG", "Raw: ");
    for (int i = 0; i < kHaierACYRW02StateLength; i++) {
      ESP_LOGD("DEBUG", "%02X ", effective_raw[i]);
    }
    ESP_LOGD("DEBUG", "\n");

    if (!this->rmt_available_) {
      ESP_LOGE("DEBUG", "RMT TX unavailable; IR send skipped");
      this->light_button_pending_ = false;
      return;
    }

    this->send_via_rmt_(tx_raw, kHaierACYRW02StateLength);
    this->light_button_pending_ = false;
  }

  void apply_vertical_airflow_option(const std::string &option) {
    this->initialize_ir_();
    if (!this->ac_) {
      return;
    }

    this->set_vertical_airflow_from_option(option);
    this->send_current_state_();
    this->publish_state();
  }

  void apply_light_option(bool enabled) {
    this->initialize_ir_();
    if (!this->ac_) {
      return;
    }

    if (enabled == this->light_enabled_) {
      return;
    }

    this->light_enabled_ = enabled;
    this->light_button_pending_ = true;
    this->send_current_state_();
    this->publish_state();
  }

 protected:
  std::unique_ptr<IRHaierACYRW02> ac_;
  rmt_channel_handle_t rmt_channel_{NULL};
  rmt_encoder_handle_t rmt_copy_encoder_{NULL};
  bool rmt_init_attempted_{false};
  bool rmt_available_{false};

  static constexpr uint32_t kRmtResolutionHz = 1000000;
  static constexpr size_t kRmtMemBlockSymbols = 64;
  static constexpr size_t kRmtQueueDepth = 1;
  static constexpr uint32_t kCarrierFrequencyHz = 38000;
  static constexpr float kCarrierDutyCycle = 0.5f;

  static constexpr uint16_t kHaierAcHdr = 3000;
  static constexpr uint16_t kHaierAcHdrGap = 4300;
  static constexpr uint16_t kHaierAcBitMark = 520;
  static constexpr uint16_t kHaierAcOneSpace = 1650;
  static constexpr uint16_t kHaierAcZeroSpace = 650;
  static constexpr uint32_t kHaierAcMinGap = 150000;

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

  void build_rmt_frame_(const uint8_t *data, size_t size, std::vector<rmt_symbol_word_t> &symbols) {
    symbols.clear();
    symbols.reserve(4 + (size * 8) + 1);

    this->append_rmt_symbol_(symbols, kHaierAcHdr, 1, kHaierAcHdr, 0);
    this->append_rmt_symbol_(symbols, kHaierAcHdr, 1, kHaierAcHdrGap, 0);

    for (size_t byte_index = 0; byte_index < size; byte_index++) {
      uint8_t value = data[byte_index];
      for (uint8_t bit = 0; bit < 8; bit++, value >>= 1) {
        const bool is_one = value & 0x01;
        this->append_rmt_symbol_(symbols, kHaierAcBitMark, 1, is_one ? kHaierAcOneSpace : kHaierAcZeroSpace, 0);
      }
    }

    this->append_rmt_symbol_(symbols, kHaierAcBitMark, 1,
                             static_cast<uint16_t>(kHaierAcMinGap > 0x7FFF ? 0x7FFF : kHaierAcMinGap), 0);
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

    this->ac_ = std::make_unique<IRHaierACYRW02>(this->ir_pin_->get_pin());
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
      this->target_temperature = roundf(std::clamp(this->current_temperature, 16.0f, 30.0f));
      this->fan_mode = esphome::climate::CLIMATE_FAN_AUTO;
    }

    if (isnan(this->target_temperature)) {
      this->target_temperature = 25;
    }

    // Boot should always leave the AC powered off, while preserving the
    // restored target temperature and fan-related preferences for later use.
    this->mode = esphome::climate::CLIMATE_MODE_OFF;
    this->light_enabled_ = true;

    this->initialize_ir_();
    if (!this->ac_) {
      return;
    }

    this->ac_->begin();
    this->ac_->on();
    this->ac_->setHealth(false);
    if (this->mode == esphome::climate::CLIMATE_MODE_OFF) {
      this->ac_->off();
    } else if (this->mode == esphome::climate::CLIMATE_MODE_HEAT) {
      this->ac_->setMode(kHaierAcYrw02Heat);
    } else if (this->mode == esphome::climate::CLIMATE_MODE_COOL) {
      this->ac_->setMode(kHaierAcYrw02Cool);
    } else if (this->mode == esphome::climate::CLIMATE_MODE_DRY) {
      this->ac_->setMode(kHaierAcYrw02Dry);
    } else if (this->mode == esphome::climate::CLIMATE_MODE_FAN_ONLY) {
      this->ac_->setMode(kHaierAcYrw02Fan);
    } else if (this->mode == esphome::climate::CLIMATE_MODE_AUTO) {
      this->ac_->setMode(kHaierAcYrw02Auto);
    }

    this->ac_->setTemp(this->target_temperature);

    if (this->fan_mode == esphome::climate::CLIMATE_FAN_AUTO) {
      this->ac_->setFan(kHaierAcYrw02FanAuto);
    } else if (this->fan_mode == esphome::climate::CLIMATE_FAN_LOW) {
      this->ac_->setFan(kHaierAcYrw02FanLow);
    } else if (this->fan_mode == esphome::climate::CLIMATE_FAN_MEDIUM) {
      this->ac_->setFan(kHaierAcYrw02FanMed);
    } else if (this->fan_mode == esphome::climate::CLIMATE_FAN_HIGH) {
      this->ac_->setFan(kHaierAcYrw02FanHigh);
    }

    if (this->fan_mode == esphome::climate::CLIMATE_FAN_FOCUS) {
      this->ac_->setTurbo(true);
    } else if (this->fan_mode == esphome::climate::CLIMATE_FAN_QUIET) {
      this->ac_->setQuiet(true);
    } else {
      if (this->ac_->getTurbo()) {
        this->ac_->setTurbo(false);
      }
      if (this->ac_->getQuiet()) {
        this->ac_->setQuiet(false);
      }
    }

    this->send_current_state_();
    this->publish_state();

    ESP_LOGD("DEBUG", "Daikin A/C remote is in the following state:");
    ESP_LOGD("DEBUG", "  %s\n", this->ac_->toString().c_str());
  }

  esphome::climate::ClimateTraits traits() {
    auto traits = esphome::climate::ClimateTraits();
    if (this->sensor_ != nullptr) { traits.add_feature_flags(esphome::climate::CLIMATE_SUPPORTS_CURRENT_TEMPERATURE); }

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


    traits.set_visual_max_temperature(30);
    traits.set_visual_min_temperature(16);
    traits.set_visual_temperature_step(1);

    return traits;
  }

  void control(const esphome::climate::ClimateCall &call) override {
    if (call.get_mode().has_value()) {
      this->initialize_ir_();
      if (!this->ac_) {
        return;
      }
      esphome::climate::ClimateMode mode = *call.get_mode();
      this->ac_->on();
      if (mode == esphome::climate::CLIMATE_MODE_OFF) {
        this->ac_->off();
      } else if (mode == esphome::climate::CLIMATE_MODE_HEAT) {
        this->ac_->setMode(kHaierAcYrw02Heat);
      } else if (mode == esphome::climate::CLIMATE_MODE_COOL) {
        this->ac_->setMode(kHaierAcYrw02Cool);
      } else if (mode == esphome::climate::CLIMATE_MODE_DRY) {
        this->ac_->setMode(kHaierAcYrw02Dry);
      } else if (mode == esphome::climate::CLIMATE_MODE_FAN_ONLY) {
        this->ac_->setMode(kHaierAcYrw02Fan);
      } else if (mode == esphome::climate::CLIMATE_MODE_AUTO) {
        this->ac_->setMode(kHaierAcYrw02Auto);
      }
      this->mode = mode;
    }

    this->initialize_ir_();
    if (!this->ac_) {
      return;
    }

    if (this->ac_->getHealth()) {
      this->ac_->setHealth(false);
    }

    if (call.get_target_temperature().has_value()) {
      float temp = *call.get_target_temperature();
      this->ac_->setTemp(temp);
      this->target_temperature = temp;
    }

    if (call.get_fan_mode().has_value()) {
      esphome::climate::ClimateFanMode fan_mode = *call.get_fan_mode();
      if (fan_mode == esphome::climate::CLIMATE_FAN_AUTO) {
        this->ac_->setFan(kHaierAcYrw02FanAuto);
      } else if (fan_mode == esphome::climate::CLIMATE_FAN_LOW) {
        this->ac_->setFan(kHaierAcYrw02FanLow);
      } else if (fan_mode == esphome::climate::CLIMATE_FAN_MEDIUM) {
        this->ac_->setFan(kHaierAcYrw02FanMed);
      } else if (fan_mode == esphome::climate::CLIMATE_FAN_HIGH) {
        this->ac_->setFan(kHaierAcYrw02FanHigh);
      }

      if (fan_mode == esphome::climate::CLIMATE_FAN_FOCUS) {
        if (!this->ac_->getTurbo()) {
          this->ac_->setTurbo(true);
        }
      } else if (fan_mode == esphome::climate::CLIMATE_FAN_QUIET) {
        if (!this->ac_->getQuiet()) {
          this->ac_->setQuiet(true);
        }
      } else {
        if (this->ac_->getTurbo()) {
          this->ac_->setTurbo(false);
        }
        if (this->ac_->getQuiet()) {
          this->ac_->setQuiet(false);
        }
      }
      this->fan_mode = fan_mode;
    }

    this->send_current_state_();

    this->publish_state();

    ESP_LOGD("DEBUG", "Daikin A/C remote is in the following state:");
    ESP_LOGD("DEBUG", "  %s\n", this->ac_->toString().c_str());
  }
};

#endif
