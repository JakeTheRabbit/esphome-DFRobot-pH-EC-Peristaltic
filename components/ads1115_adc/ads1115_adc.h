#ifndef __ADS1115_ADC__
#define __ADS1115_ADC__

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/components/i2c/i2c.h"

// Register map. The ADS1115 is a two register device for this purpose: write the config
// register to start a conversion, poll it for completion, then read the conversion register.
#define ADS1115_REG_CONVERSION 0x00
#define ADS1115_REG_CONFIG     0x01

// Config register fields.
#define ADS1115_CONFIG_OS_SINGLE        0x8000  // write: start a single conversion
#define ADS1115_CONFIG_OS_READY         0x8000  // read: set when NOT currently converting
#define ADS1115_CONFIG_PGA_6P144V       0x0000  // +-6.144 V full scale
#define ADS1115_CONFIG_MODE_SINGLE      0x0100  // single shot
#define ADS1115_CONFIG_DR_128SPS        0x0080  // 128 samples per second, ~7.8 ms per conversion
#define ADS1115_CONFIG_COMP_QUE_DISABLE 0x0003  // comparator off, ALERT/RDY pin high impedance

// Single-ended MUX selections for AIN0..AIN3.
#define ADS1115_MUX_SINGLE_0 0x4000
#define ADS1115_MUX_SINGLE_1 0x5000
#define ADS1115_MUX_SINGLE_2 0x6000
#define ADS1115_MUX_SINGLE_3 0x7000

// At +-6.144 V full scale over a signed 16 bit result: 6.144 / 32768 = 187.5 uV per count.
// This is the SCALING range, not an input tolerance - absolute maximum on any input pin is
// still VDD + 0.3 V regardless of the gain setting.
#define ADS1115_LSB_VOLTS (6.144f / 32768.0f)

namespace esphome{
    namespace ads1115_adc_ {

        class ADS1115_ADC : public Component, public i2c::I2CDevice {
            private:
             bool write_config_(uint16_t config);
             bool read_register16_(uint8_t reg, uint16_t &value);
             bool read_channel_(uint8_t ch, int16_t &counts);

            public:
             void setup() override ;
             void dump_config() override;
             float get_setup_priority() const override { return esphome::setup_priority::DATA; }
             // Returns false if the conversion could not be completed. Callers must not publish
             // a value when this returns false - the contents of volts are undefined.
             bool analogRead(uint8_t ch, float &volts);
        };

    };

};

#endif
