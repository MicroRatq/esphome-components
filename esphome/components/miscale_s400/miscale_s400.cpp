#include "miscale_s400.h"

#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#include <cstring>

#include <mbedtls/ccm.h>

#ifdef USE_ESP32

namespace esphome {
namespace miscale_s400 {

static const char *const TAG = "miscale_s400";
static const char *const BODY_TYPE_NAMES[] = {"obese", "overweight", "thick-set", "lack-exercise", "balanced",
                                              "balanced-muscular", "skinny", "balanced-skinny", "skinny-muscular"};

void MiScaleS400::set_bindkey(const std::string &bindkey) {
  memset(this->bindkey_.data(), 0, this->bindkey_.size());
  if (bindkey.size() != 32) {
    return;
  }
  char temp[3] = {0};
  for (size_t i = 0; i < this->bindkey_.size(); i++) {
    strncpy(temp, &(bindkey.c_str()[i * 2]), 2);
    this->bindkey_[i] = std::strtoul(temp, nullptr, 16);
  }
}

void MiScaleS400::dump_config() {
  ESP_LOGCONFIG(TAG, "Mi Scale S400");
  ESP_LOGCONFIG(TAG, "  MAC Address: %s", format_hex_pretty(this->address_to_bytes_().data(), 6).c_str());
  if (this->has_profile_()) {
    ESP_LOGCONFIG(TAG, "  Profile: sex=%s age=%d height=%dcm", this->sex_ == Sex::MALE ? "male" : "female",
                  this->age_, this->height_cm_);
  } else {
    ESP_LOGCONFIG(TAG, "  Profile: not configured, body composition disabled");
  }
  LOG_SENSOR("  ", "Shoe Weight", this->shoe_weight_sensor_);
  LOG_SENSOR("  ", "Weight Raw", this->weight_raw_sensor_);
  LOG_SENSOR("  ", "Heart Rate", this->heart_rate_sensor_);
  LOG_SENSOR("  ", "Heart Rate Raw", this->heart_rate_raw_sensor_);
  LOG_SENSOR("  ", "Impedance", this->impedance_sensor_);
  LOG_SENSOR("  ", "Impedance Raw", this->impedance_raw_sensor_);
  LOG_SENSOR("  ", "Profile ID", this->profile_id_sensor_);
  LOG_SENSOR("  ", "Device Timestamp", this->device_timestamp_sensor_);
  LOG_SENSOR("  ", "RSSI", this->rssi_sensor_);
  LOG_SENSOR("  ", "BMI", this->bmi_sensor_);
  LOG_SENSOR("  ", "Ideal Weight", this->ideal_weight_sensor_);
  LOG_SENSOR("  ", "Fat Percentage", this->fat_percentage_sensor_);
  LOG_SENSOR("  ", "Water Percentage", this->water_percentage_sensor_);
  LOG_SENSOR("  ", "Protein Percentage", this->protein_percentage_sensor_);
  LOG_SENSOR("  ", "Muscle Mass", this->muscle_mass_sensor_);
  LOG_SENSOR("  ", "Bone Mass", this->bone_mass_sensor_);
  LOG_SENSOR("  ", "BMR", this->bmr_sensor_);
  LOG_SENSOR("  ", "Metabolic Age", this->metabolic_age_sensor_);
  LOG_SENSOR("  ", "Visceral Fat", this->visceral_fat_sensor_);
  if (this->body_type_sensor_ != nullptr) {
    ESP_LOGCONFIG(TAG, "  Body Type: configured");
  }
}

bool MiScaleS400::parse_device(const esp32_ble_tracker::ESPBTDevice &device) {
  if (device.address_uint64() != this->address_) {
    return false;
  }

  bool handled = false;
  for (const auto &service_data : device.get_service_datas()) {
    if (service_data.uuid != esp32_ble_tracker::ESPBTUUID::from_uint16(FE95_SERVICE_UUID)) {
      continue;
    }

    auto parsed = this->parse_mibeacon_(service_data.data);
    if (!parsed.has_value()) {
      continue;
    }
    if (!(parsed->encrypted && parsed->obj_included)) {
      continue;
    }

    std::vector<uint8_t> plaintext;
    bool used_reversed_mac = false;
    if (!this->decrypt_measurement_payload_(*parsed, plaintext, used_reversed_mac)) {
      ESP_LOGV(TAG, "Decrypt failed for frame from %s", device.address_str().c_str());
      continue;
    }

    for (const auto &obj : this->iter_objects_(plaintext)) {
      if (obj.truncated || obj.obj_id != OBJ_S400) {
        continue;
      }
      auto s400 = this->parse_s400_obj_(obj.payload);
      if (!s400.has_value()) {
        continue;
      }
      if (s400->data == 0) {
        ESP_LOGV(TAG, "Ignoring empty/final S400 frame from %s", device.address_str().c_str());
        continue;
      }
      if (s400->mass_raw == 0 && s400->impedance_raw > 0) {
        ESP_LOGD(TAG, "Decoded impedance-only S400 follow-up frame from %s using %s MAC order",
                 device.address_str().c_str(), used_reversed_mac ? "reversed" : "normal");
      } else {
      ESP_LOGD(TAG, "Decoded S400 frame from %s using %s MAC order", device.address_str().c_str(),
               used_reversed_mac ? "reversed" : "normal");
      }
      this->publish_measurement_(*s400, device.get_rssi());
      handled = true;
    }
  }

  return handled;
}

optional<MiScaleS400::ParsedMiBeacon> MiScaleS400::parse_mibeacon_(const std::vector<uint8_t> &data) const {
  if (data.size() < 5) {
    return {};
  }

  ParsedMiBeacon out{};
  out.frame_ctrl = uint16_t(data[0]) | (uint16_t(data[1]) << 8);
  out.product_id = uint16_t(data[2]) | (uint16_t(data[3]) << 8);
  out.frame_counter = data[4];

  const bool mac_included = ((out.frame_ctrl >> 4) & 1) != 0;
  const bool capability_included = ((out.frame_ctrl >> 5) & 1) != 0;
  out.obj_included = ((out.frame_ctrl >> 6) & 1) != 0;
  out.encrypted = ((out.frame_ctrl >> 3) & 1) != 0;

  size_t pos = 5;
  if (mac_included) {
    if (data.size() < pos + 6) {
      return {};
    }
    std::array<uint8_t, 6> embedded_mac{};
    for (size_t i = 0; i < 6; i++) {
      embedded_mac[i] = data[pos + 5 - i];
    }
    out.embedded_mac = embedded_mac;
    pos += 6;
  }

  if (capability_included) {
    if (data.size() < pos + 1) {
      return {};
    }
    const uint8_t capability = data[pos];
    pos += 1;
    if ((capability & 0x20) != 0) {
      if (data.size() < pos + 1) {
        return {};
      }
      pos += 1;
    }
  }

  out.payload.assign(data.begin() + pos, data.end());
  return out;
}

bool MiScaleS400::decrypt_measurement_payload_(const ParsedMiBeacon &parsed, std::vector<uint8_t> &plaintext,
                                               bool &used_reversed_mac) const {
  if (parsed.payload.size() < 8) {
    return false;
  }

  const size_t ciphertext_len = parsed.payload.size() - 7;
  const uint8_t *ciphertext = parsed.payload.data();
  const uint8_t *random_num = parsed.payload.data() + ciphertext_len;
  const uint8_t *mic = parsed.payload.data() + ciphertext_len + 3;
  const uint8_t aad = 0x11;

  std::array<uint8_t, 6> mac_bytes = parsed.embedded_mac.value_or(this->address_to_bytes_());
  std::array<uint8_t, 2> product_id{{uint8_t(parsed.product_id & 0xFF), uint8_t(parsed.product_id >> 8)}};

  plaintext.resize(ciphertext_len);

  for (int mode = 0; mode < 2; mode++) {
    std::array<uint8_t, 12> nonce{};
    if (mode == 0) {
      for (size_t i = 0; i < 6; i++) {
        nonce[i] = mac_bytes[i];
      }
    } else {
      for (size_t i = 0; i < 6; i++) {
        nonce[i] = mac_bytes[5 - i];
      }
    }
    nonce[6] = product_id[0];
    nonce[7] = product_id[1];
    nonce[8] = parsed.frame_counter;
    nonce[9] = random_num[0];
    nonce[10] = random_num[1];
    nonce[11] = random_num[2];

    mbedtls_ccm_context ctx;
    mbedtls_ccm_init(&ctx);
    int ret = mbedtls_ccm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, this->bindkey_.data(), this->bindkey_.size() * 8);
    if (ret == 0) {
      ret = mbedtls_ccm_auth_decrypt(&ctx, ciphertext_len, nonce.data(), nonce.size(), &aad, sizeof(aad), ciphertext,
                                     plaintext.data(), mic, 4);
    }
    mbedtls_ccm_free(&ctx);

    if (ret == 0) {
      used_reversed_mac = mode == 1;
      return true;
    }
  }

  plaintext.clear();
  return false;
}

std::vector<MiScaleS400::ParsedObject> MiScaleS400::iter_objects_(const std::vector<uint8_t> &payload) const {
  std::vector<ParsedObject> objects;
  size_t pos = 0;
  while (pos + 3 <= payload.size()) {
    ParsedObject obj{};
    obj.obj_id = uint16_t(payload[pos]) | (uint16_t(payload[pos + 1]) << 8);
    const uint8_t obj_len = payload[pos + 2];
    pos += 3;

    if (pos + obj_len > payload.size()) {
      obj.truncated = true;
      obj.payload.assign(payload.begin() + pos, payload.end());
      objects.push_back(obj);
      break;
    }

    obj.truncated = false;
    obj.payload.assign(payload.begin() + pos, payload.begin() + pos + obj_len);
    objects.push_back(obj);
    pos += obj_len;
  }
  return objects;
}

optional<MiScaleS400::ParsedS400> MiScaleS400::parse_s400_obj_(const std::vector<uint8_t> &payload) const {
  if (payload.size() != 9) {
    return {};
  }

  ParsedS400 out{};
  out.profile_id = payload[0];
  out.data = uint32_t(payload[1]) | (uint32_t(payload[2]) << 8) | (uint32_t(payload[3]) << 16) |
             (uint32_t(payload[4]) << 24);
  out.device_ts = uint32_t(payload[5]) | (uint32_t(payload[6]) << 8) | (uint32_t(payload[7]) << 16) |
                  (uint32_t(payload[8]) << 24);
  out.mass_raw = out.data & 0x7FF;
  out.heart_rate_raw = (out.data >> 11) & 0x7F;
  out.impedance_raw = out.data >> 18;
  return out;
}

void MiScaleS400::publish_measurement_(const ParsedS400 &parsed, int rssi) const {
  if (this->profile_id_sensor_ != nullptr) {
    this->profile_id_sensor_->publish_state(parsed.profile_id);
  }
  if (this->device_timestamp_sensor_ != nullptr) {
    this->device_timestamp_sensor_->publish_state(parsed.device_ts);
  }
  if (this->weight_raw_sensor_ != nullptr) {
    this->weight_raw_sensor_->publish_state(parsed.mass_raw);
  }
  if (this->heart_rate_raw_sensor_ != nullptr) {
    this->heart_rate_raw_sensor_->publish_state(parsed.heart_rate_raw);
  }
  if (this->impedance_raw_sensor_ != nullptr) {
    this->impedance_raw_sensor_->publish_state(parsed.impedance_raw);
  }
  if (this->rssi_sensor_ != nullptr) {
    this->rssi_sensor_->publish_state(rssi);
  }

  if (parsed.mass_raw > 0) {
    // The S400 stores weight in the low 11 bits of the packed data field.
    // When mass_raw is zero, the frame is an impedance-only follow-up frame
    // and should not overwrite the last valid weight/heart-rate reading.
    const float shoe_weight = parsed.mass_raw / 10.0f;
    if (this->shoe_weight_sensor_ != nullptr) {
      this->shoe_weight_sensor_->publish_state(shoe_weight);
    }
    if (this->heart_rate_sensor_ != nullptr && parsed.heart_rate_raw > 0 && parsed.heart_rate_raw < 127) {
      this->heart_rate_sensor_->publish_state(parsed.heart_rate_raw + 50);
    }
  }

  if (this->impedance_sensor_ != nullptr && parsed.impedance_raw > 0) {
    this->impedance_sensor_->publish_state(parsed.impedance_raw / 10.0f);
  }

  if (this->has_profile_() && parsed.mass_raw > 0 && parsed.impedance_raw > 0) {
    const float weight_kg = parsed.mass_raw / 10.0f;
    const float impedance_ohm = parsed.impedance_raw / 10.0f;
    auto body = this->compute_body_composition_(weight_kg, impedance_ohm);
    if (body.has_value()) {
      if (this->bmi_sensor_ != nullptr)
        this->bmi_sensor_->publish_state(body->bmi);
      if (this->ideal_weight_sensor_ != nullptr)
        this->ideal_weight_sensor_->publish_state(body->ideal_weight);
      if (this->fat_percentage_sensor_ != nullptr)
        this->fat_percentage_sensor_->publish_state(body->fat_percentage);
      if (this->water_percentage_sensor_ != nullptr)
        this->water_percentage_sensor_->publish_state(body->water_percentage);
      if (this->protein_percentage_sensor_ != nullptr)
        this->protein_percentage_sensor_->publish_state(body->protein_percentage);
      if (this->muscle_mass_sensor_ != nullptr)
        this->muscle_mass_sensor_->publish_state(body->muscle_mass);
      if (this->bone_mass_sensor_ != nullptr)
        this->bone_mass_sensor_->publish_state(body->bone_mass);
      if (this->bmr_sensor_ != nullptr)
        this->bmr_sensor_->publish_state(body->bmr);
      if (this->metabolic_age_sensor_ != nullptr)
        this->metabolic_age_sensor_->publish_state(body->metabolic_age);
      if (this->visceral_fat_sensor_ != nullptr)
        this->visceral_fat_sensor_->publish_state(body->visceral_fat);
      if (this->body_type_sensor_ != nullptr)
        this->body_type_sensor_->publish_state(BODY_TYPE_NAMES[body->body_type - 1]);
      ESP_LOGD(TAG, "Computed body composition: fat=%.1f water=%.1f muscle=%.2f body_type=%s",
               body->fat_percentage, body->water_percentage, body->muscle_mass,
               BODY_TYPE_NAMES[body->body_type - 1]);
    }
  }
}

optional<BodyCompositionResult> MiScaleS400::compute_body_composition_(float weight_kg, float impedance_ohm) const {
  if (!this->has_profile_() || weight_kg <= 0.0f || impedance_ohm <= 0.0f) {
    return {};
  }

  BodyCompositionResult out{};
  out.bmi = this->get_bmi_(weight_kg);
  out.ideal_weight = this->get_ideal_weight_();
  out.metabolic_age = this->get_metabolic_age_(weight_kg, impedance_ohm);
  out.protein_percentage = this->get_protein_percentage_(weight_kg, impedance_ohm);
  out.bmr = this->get_bmr_(weight_kg);
  out.fat_percentage = this->get_fat_percentage_(weight_kg, impedance_ohm);
  out.muscle_mass = this->get_muscle_mass_(weight_kg, impedance_ohm);
  out.bone_mass = this->get_bone_mass_(weight_kg, impedance_ohm);
  out.visceral_fat = this->get_visceral_fat_(weight_kg);
  out.water_percentage = this->get_water_percentage_(weight_kg, impedance_ohm);
  out.body_type = this->get_body_type_(weight_kg, impedance_ohm) + 1;
  return out;
}

float MiScaleS400::check_value_overflow_(float value, float min, float max) const {
  if (value < min)
    return min;
  if (value > max)
    return max;
  return value;
}

float MiScaleS400::get_lbm_coefficient_(float weight_kg, float impedance_ohm) const {
  float lbm = (this->height_cm_ * 9.058f / 100.0f) * (this->height_cm_ / 100.0f);
  lbm += weight_kg * 0.32f + 12.226f;
  lbm -= impedance_ohm * 0.0068f;
  lbm -= this->age_ * 0.0542f;
  return lbm;
}

float MiScaleS400::get_fat_percentage_(float weight_kg, float impedance_ohm) const {
  float value = 0.8f;
  if (this->sex_ == Sex::FEMALE && this->age_ <= 49) {
    value = 9.25f;
  } else if (this->sex_ == Sex::FEMALE && this->age_ > 49) {
    value = 7.25f;
  }

  float lbm = this->get_lbm_coefficient_(weight_kg, impedance_ohm);
  float coefficient = 1.0f;
  if (this->sex_ == Sex::MALE && weight_kg < 61.0f) {
    coefficient = 0.98f;
  } else if (this->sex_ == Sex::FEMALE && weight_kg > 60.0f) {
    coefficient = this->height_cm_ > 160 ? 1.03f : 0.96f;
  } else if (this->sex_ == Sex::FEMALE && weight_kg < 50.0f) {
    coefficient = this->height_cm_ > 160 ? 1.03f : 1.02f;
  }

  float fat_percentage = (1.0f - (((lbm - value) * coefficient) / weight_kg)) * 100.0f;
  if (fat_percentage > 63.0f) {
    fat_percentage = 75.0f;
  }
  return this->check_value_overflow_(fat_percentage, 5.0f, 75.0f);
}

float MiScaleS400::get_water_percentage_(float weight_kg, float impedance_ohm) const {
  float water_percentage = (100.0f - this->get_fat_percentage_(weight_kg, impedance_ohm)) * 0.7f;
  float coefficient = water_percentage <= 50.0f ? 1.02f : 0.98f;
  if (water_percentage * coefficient >= 65.0f) {
    water_percentage = 75.0f;
  }
  return this->check_value_overflow_(water_percentage * coefficient, 35.0f, 75.0f);
}

float MiScaleS400::get_bone_mass_(float weight_kg, float impedance_ohm) const {
  float base = this->sex_ == Sex::FEMALE ? 0.245691014f : 0.18016894f;
  float bone_mass = (base - (this->get_lbm_coefficient_(weight_kg, impedance_ohm) * 0.05158f)) * -1.0f;
  bone_mass += bone_mass > 2.2f ? 0.1f : -0.1f;
  if (this->sex_ == Sex::FEMALE && bone_mass > 5.1f) {
    bone_mass = 8.0f;
  } else if (this->sex_ == Sex::MALE && bone_mass > 5.2f) {
    bone_mass = 8.0f;
  }
  return this->check_value_overflow_(bone_mass, 0.5f, 8.0f);
}

float MiScaleS400::get_muscle_mass_(float weight_kg, float impedance_ohm) const {
  float muscle_mass = weight_kg - ((this->get_fat_percentage_(weight_kg, impedance_ohm) * 0.01f) * weight_kg) -
                      this->get_bone_mass_(weight_kg, impedance_ohm);
  if (this->sex_ == Sex::FEMALE && muscle_mass >= 84.0f) {
    muscle_mass = 120.0f;
  } else if (this->sex_ == Sex::MALE && muscle_mass >= 93.5f) {
    muscle_mass = 120.0f;
  }
  return this->check_value_overflow_(muscle_mass, 10.0f, 120.0f);
}

float MiScaleS400::get_visceral_fat_(float weight_kg) const {
  float subcalc;
  float vfal;
  if (this->sex_ == Sex::FEMALE) {
    if (weight_kg > (13.0f - (this->height_cm_ * 0.5f)) * -1.0f) {
      float subsubcalc = ((this->height_cm_ * 1.45f) + (this->height_cm_ * 0.1158f) * this->height_cm_) - 120.0f;
      subcalc = weight_kg * 500.0f / subsubcalc;
      vfal = (subcalc - 6.0f) + (this->age_ * 0.07f);
    } else {
      subcalc = 0.691f + (this->height_cm_ * -0.0024f) + (this->height_cm_ * -0.0024f);
      vfal = (((this->height_cm_ * 0.027f) - (subcalc * weight_kg)) * -1.0f) + (this->age_ * 0.07f) - this->age_;
    }
  } else if (this->height_cm_ < weight_kg * 1.6f) {
    subcalc = ((this->height_cm_ * 0.4f) - (this->height_cm_ * (this->height_cm_ * 0.0826f))) * -1.0f;
    vfal = ((weight_kg * 305.0f) / (subcalc + 48.0f)) - 2.9f + (this->age_ * 0.15f);
  } else {
    subcalc = 0.765f + this->height_cm_ * -0.0015f;
    vfal = (((this->height_cm_ * 0.143f) - (weight_kg * subcalc)) * -1.0f) + (this->age_ * 0.15f) - 5.0f;
  }
  return this->check_value_overflow_(vfal, 1.0f, 50.0f);
}

float MiScaleS400::get_bmr_(float weight_kg) const {
  float bmr;
  if (this->sex_ == Sex::MALE) {
    bmr = 877.8f + weight_kg * 14.916f;
    bmr -= this->height_cm_ * 0.726f;
    bmr -= this->age_ * 8.976f;
    if (bmr > 2322.0f)
      bmr = 5000.0f;
  } else {
    bmr = 864.6f + weight_kg * 10.2036f;
    bmr -= this->height_cm_ * 0.39336f;
    bmr -= this->age_ * 6.204f;
    if (bmr > 2996.0f)
      bmr = 5000.0f;
  }
  return this->check_value_overflow_(bmr, 500.0f, 10000.0f);
}

float MiScaleS400::get_metabolic_age_(float weight_kg, float impedance_ohm) const {
  float metabolic_age;
  if (this->sex_ == Sex::MALE) {
    metabolic_age = (this->height_cm_ * -0.7471f) + (weight_kg * 0.9161f) + (this->age_ * 0.4184f) +
                    (impedance_ohm * 0.0517f) + 54.2267f;
  } else {
    metabolic_age = (this->height_cm_ * -1.1165f) + (weight_kg * 1.5784f) + (this->age_ * 0.4615f) +
                    (impedance_ohm * 0.0415f) + 83.2548f;
  }
  return this->check_value_overflow_(metabolic_age, 15.0f, 80.0f);
}

float MiScaleS400::get_ideal_weight_() const {
  return this->sex_ == Sex::MALE ? (this->height_cm_ - 80) * 0.7f : (this->height_cm_ - 70) * 0.6f;
}

float MiScaleS400::get_bmi_(float weight_kg) const {
  float height_m = this->height_cm_ / 100.0f;
  return this->check_value_overflow_(weight_kg / (height_m * height_m), 10.0f, 90.0f);
}

float MiScaleS400::get_protein_percentage_(float weight_kg, float impedance_ohm) const {
  float protein_percentage = (this->get_muscle_mass_(weight_kg, impedance_ohm) / weight_kg) * 100.0f;
  protein_percentage -= this->get_water_percentage_(weight_kg, impedance_ohm);
  return this->check_value_overflow_(protein_percentage, 5.0f, 32.0f);
}

std::array<float, 2> MiScaleS400::get_muscle_mass_scale_() const {
  if ((this->sex_ == Sex::MALE && this->height_cm_ >= 170) || (this->sex_ == Sex::FEMALE && this->height_cm_ >= 160)) {
    return this->sex_ == Sex::FEMALE ? std::array<float, 2>{36.5f, 42.6f} : std::array<float, 2>{49.4f, 59.5f};
  }
  if ((this->sex_ == Sex::MALE && this->height_cm_ >= 160) || (this->sex_ == Sex::FEMALE && this->height_cm_ >= 150)) {
    return this->sex_ == Sex::FEMALE ? std::array<float, 2>{32.9f, 37.6f} : std::array<float, 2>{44.0f, 52.5f};
  }
  return this->sex_ == Sex::FEMALE ? std::array<float, 2>{29.1f, 34.8f} : std::array<float, 2>{38.5f, 46.6f};
}

std::array<float, 4> MiScaleS400::get_fat_percentage_scale_() const {
  if (this->age_ < 12) {
    return this->sex_ == Sex::FEMALE ? std::array<float, 4>{12.0f, 21.0f, 30.0f, 34.0f}
                                      : std::array<float, 4>{7.0f, 16.0f, 25.0f, 30.0f};
  }
  if (this->age_ < 14) {
    return this->sex_ == Sex::FEMALE ? std::array<float, 4>{15.0f, 24.0f, 33.0f, 37.0f}
                                      : std::array<float, 4>{7.0f, 16.0f, 25.0f, 30.0f};
  }
  if (this->age_ < 16) {
    return this->sex_ == Sex::FEMALE ? std::array<float, 4>{18.0f, 27.0f, 36.0f, 40.0f}
                                      : std::array<float, 4>{7.0f, 16.0f, 25.0f, 30.0f};
  }
  if (this->age_ < 18) {
    return this->sex_ == Sex::FEMALE ? std::array<float, 4>{20.0f, 28.0f, 37.0f, 41.0f}
                                      : std::array<float, 4>{7.0f, 16.0f, 25.0f, 30.0f};
  }
  if (this->age_ < 40) {
    return this->sex_ == Sex::FEMALE ? std::array<float, 4>{21.0f, 28.0f, 35.0f, 40.0f}
                                      : std::array<float, 4>{11.0f, 17.0f, 22.0f, 27.0f};
  }
  if (this->age_ < 60) {
    return this->sex_ == Sex::FEMALE ? std::array<float, 4>{22.0f, 29.0f, 36.0f, 41.0f}
                                      : std::array<float, 4>{12.0f, 18.0f, 23.0f, 28.0f};
  }
  return this->sex_ == Sex::FEMALE ? std::array<float, 4>{23.0f, 30.0f, 37.0f, 42.0f}
                                    : std::array<float, 4>{14.0f, 20.0f, 25.0f, 30.0f};
}

int MiScaleS400::get_body_type_(float weight_kg, float impedance_ohm) const {
  const auto fat_scale = this->get_fat_percentage_scale_();
  const auto muscle_scale = this->get_muscle_mass_scale_();
  float fat = this->get_fat_percentage_(weight_kg, impedance_ohm);
  float muscle = this->get_muscle_mass_(weight_kg, impedance_ohm);
  int factor;
  if (fat > fat_scale[2]) {
    factor = 0;
  } else if (fat < fat_scale[1]) {
    factor = 2;
  } else {
    factor = 1;
  }
  if (muscle > muscle_scale[1]) {
    return 2 + (factor * 3);
  }
  if (muscle < muscle_scale[0]) {
    return factor * 3;
  }
  return 1 + (factor * 3);
}

std::array<uint8_t, 6> MiScaleS400::address_to_bytes_() const {
  std::array<uint8_t, 6> out{};
  for (int i = 0; i < 6; i++) {
    out[i] = (this->address_ >> ((5 - i) * 8)) & 0xFF;
  }
  return out;
}

}  // namespace miscale_s400
}  // namespace esphome

#endif
