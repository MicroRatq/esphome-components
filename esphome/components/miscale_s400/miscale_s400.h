#pragma once

#include "esphome/components/esp32_ble_tracker/esp32_ble_tracker.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/core/component.h"
#include "esphome/core/optional.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#ifdef USE_ESP32

namespace esphome {
namespace miscale_s400 {

enum Sex : uint8_t { MALE = 0, FEMALE = 1 };

struct BodyCompositionResult {
  float bmi;
  float ideal_weight;
  float metabolic_age;
  float protein_percentage;
  float bmr;
  float fat_percentage;
  float muscle_mass;
  float bone_mass;
  float visceral_fat;
  float water_percentage;
  int body_type;
};

class MiScaleS400 : public Component, public esp32_ble_tracker::ESPBTDeviceListener {
 public:
  void set_address(uint64_t address) { this->address_ = address; }
  void set_bindkey(const std::string &bindkey);
  void set_sex(int sex) { this->sex_ = static_cast<Sex>(sex); }
  void set_age(int age) {
    this->age_ = age;
    this->has_age_ = true;
  }
  void set_height(int height) {
    this->height_cm_ = height;
    this->has_height_ = true;
  }

  void set_shoe_weight_sensor(sensor::Sensor *sensor) { this->shoe_weight_sensor_ = sensor; }
  void set_weight_raw_sensor(sensor::Sensor *sensor) { this->weight_raw_sensor_ = sensor; }
  void set_heart_rate_sensor(sensor::Sensor *sensor) { this->heart_rate_sensor_ = sensor; }
  void set_heart_rate_raw_sensor(sensor::Sensor *sensor) { this->heart_rate_raw_sensor_ = sensor; }
  void set_impedance_sensor(sensor::Sensor *sensor) { this->impedance_sensor_ = sensor; }
  void set_impedance_raw_sensor(sensor::Sensor *sensor) { this->impedance_raw_sensor_ = sensor; }
  void set_profile_id_sensor(sensor::Sensor *sensor) { this->profile_id_sensor_ = sensor; }
  void set_device_timestamp_sensor(sensor::Sensor *sensor) { this->device_timestamp_sensor_ = sensor; }
  void set_rssi_sensor(sensor::Sensor *sensor) { this->rssi_sensor_ = sensor; }
  void set_bmi_sensor(sensor::Sensor *sensor) { this->bmi_sensor_ = sensor; }
  void set_ideal_weight_sensor(sensor::Sensor *sensor) { this->ideal_weight_sensor_ = sensor; }
  void set_fat_percentage_sensor(sensor::Sensor *sensor) { this->fat_percentage_sensor_ = sensor; }
  void set_water_percentage_sensor(sensor::Sensor *sensor) { this->water_percentage_sensor_ = sensor; }
  void set_protein_percentage_sensor(sensor::Sensor *sensor) { this->protein_percentage_sensor_ = sensor; }
  void set_muscle_mass_sensor(sensor::Sensor *sensor) { this->muscle_mass_sensor_ = sensor; }
  void set_bone_mass_sensor(sensor::Sensor *sensor) { this->bone_mass_sensor_ = sensor; }
  void set_bmr_sensor(sensor::Sensor *sensor) { this->bmr_sensor_ = sensor; }
  void set_metabolic_age_sensor(sensor::Sensor *sensor) { this->metabolic_age_sensor_ = sensor; }
  void set_visceral_fat_sensor(sensor::Sensor *sensor) { this->visceral_fat_sensor_ = sensor; }
  void set_body_type_sensor(text_sensor::TextSensor *sensor) { this->body_type_sensor_ = sensor; }

  bool parse_device(const esp32_ble_tracker::ESPBTDevice &device) override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

 protected:
  struct ParsedMiBeacon {
    uint16_t frame_ctrl;
    uint16_t product_id;
    uint8_t frame_counter;
    bool encrypted;
    bool obj_included;
    optional<std::array<uint8_t, 6>> embedded_mac;
    std::vector<uint8_t> payload;
  };

  struct ParsedObject {
    uint16_t obj_id;
    std::vector<uint8_t> payload;
    bool truncated;
  };

  struct ParsedS400 {
    uint8_t profile_id;
    uint32_t data;
    uint32_t device_ts;
    uint16_t mass_raw;
    uint8_t heart_rate_raw;
    uint16_t impedance_raw;
  };

  static const uint16_t FE95_SERVICE_UUID = 0xFE95;
  static const uint16_t OBJ_S400 = 0x6E16;

  uint64_t address_{0};
  std::array<uint8_t, 16> bindkey_{};
  Sex sex_{Sex::MALE};
  int age_{0};
  int height_cm_{0};
  bool has_age_{false};
  bool has_height_{false};

  sensor::Sensor *shoe_weight_sensor_{nullptr};
  sensor::Sensor *weight_raw_sensor_{nullptr};
  sensor::Sensor *heart_rate_sensor_{nullptr};
  sensor::Sensor *heart_rate_raw_sensor_{nullptr};
  sensor::Sensor *impedance_sensor_{nullptr};
  sensor::Sensor *impedance_raw_sensor_{nullptr};
  sensor::Sensor *profile_id_sensor_{nullptr};
  sensor::Sensor *device_timestamp_sensor_{nullptr};
  sensor::Sensor *rssi_sensor_{nullptr};
  sensor::Sensor *bmi_sensor_{nullptr};
  sensor::Sensor *ideal_weight_sensor_{nullptr};
  sensor::Sensor *fat_percentage_sensor_{nullptr};
  sensor::Sensor *water_percentage_sensor_{nullptr};
  sensor::Sensor *protein_percentage_sensor_{nullptr};
  sensor::Sensor *muscle_mass_sensor_{nullptr};
  sensor::Sensor *bone_mass_sensor_{nullptr};
  sensor::Sensor *bmr_sensor_{nullptr};
  sensor::Sensor *metabolic_age_sensor_{nullptr};
  sensor::Sensor *visceral_fat_sensor_{nullptr};
  text_sensor::TextSensor *body_type_sensor_{nullptr};

  optional<ParsedMiBeacon> parse_mibeacon_(const std::vector<uint8_t> &data) const;
  bool decrypt_measurement_payload_(const ParsedMiBeacon &parsed, std::vector<uint8_t> &plaintext,
                                    bool &used_reversed_mac) const;
  std::vector<ParsedObject> iter_objects_(const std::vector<uint8_t> &payload) const;
  optional<ParsedS400> parse_s400_obj_(const std::vector<uint8_t> &payload) const;
  void publish_measurement_(const ParsedS400 &parsed, int rssi) const;
  bool has_profile_() const { return this->has_age_ && this->has_height_; }
  optional<BodyCompositionResult> compute_body_composition_(float weight_kg, float impedance_ohm) const;
  float check_value_overflow_(float value, float min, float max) const;
  float get_lbm_coefficient_(float weight_kg, float impedance_ohm) const;
  float get_fat_percentage_(float weight_kg, float impedance_ohm) const;
  float get_water_percentage_(float weight_kg, float impedance_ohm) const;
  float get_bone_mass_(float weight_kg, float impedance_ohm) const;
  float get_muscle_mass_(float weight_kg, float impedance_ohm) const;
  float get_visceral_fat_(float weight_kg) const;
  float get_bmr_(float weight_kg) const;
  float get_metabolic_age_(float weight_kg, float impedance_ohm) const;
  float get_ideal_weight_() const;
  float get_bmi_(float weight_kg) const;
  float get_protein_percentage_(float weight_kg, float impedance_ohm) const;
  int get_body_type_(float weight_kg, float impedance_ohm) const;
  std::array<float, 2> get_muscle_mass_scale_() const;
  std::array<float, 4> get_fat_percentage_scale_() const;
  std::array<uint8_t, 6> address_to_bytes_() const;
};

}  // namespace miscale_s400
}  // namespace esphome

#endif
