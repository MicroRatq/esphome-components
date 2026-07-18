#include "esphome.h"

class PM25Sensor : public Component, public UARTDevice {
 public:
  PM25Sensor(UARTComponent *parent) : UARTDevice(parent) {}

  Sensor *pm25_sensor = new Sensor();

  void setup() override {
    // Initialization code
  }

  void loop() override {
    if (available() >= 32) {
      uint8_t buffer[32];
      read_array(buffer, 32);

      if (buffer[0] == 0x43 && buffer[1] == 0x4D && buffer[2] == 0x00 && buffer[3] == 0x1C) {
        uint16_t pm25_value = (buffer[6] << 8) | buffer[7];
        pm25_sensor->publish_state(pm25_value);
      }
    }
  }
};
