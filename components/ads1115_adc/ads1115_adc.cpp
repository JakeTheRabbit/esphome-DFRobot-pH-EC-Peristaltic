#include "ads1115_adc.h"
#include "esphome/core/log.h"

static const char * TAG ="ADS1115";

// A conversion at 128 SPS takes about 7.8 ms. This bound exists so a failed bus reports an
// error instead of spinning - the previous Adafruit-based implementation busy-waited on
// conversion completion with no timeout, which hung the loop until the watchdog rebooted.
static const uint32_t CONVERSION_TIMEOUT_MS = 100;

static const uint16_t MUX_SINGLE[4] = {
    ADS1115_MUX_SINGLE_0,
    ADS1115_MUX_SINGLE_1,
    ADS1115_MUX_SINGLE_2,
    ADS1115_MUX_SINGLE_3,
};

namespace esphome{
    namespace ads1115_adc_ {

             bool ADS1115_ADC::read_register16_(uint8_t reg, uint16_t &value){
                 uint8_t data[2];
                 if(this->read_register(reg, data, 2) != i2c::ERROR_OK){
                     return false ;
                 }
                 value = ((uint16_t)data[0] << 8) | (uint16_t)data[1];
                 return true ;
             }

             bool ADS1115_ADC::write_config_(uint16_t config){
                 uint8_t data[2] = { (uint8_t)(config >> 8), (uint8_t)(config & 0xFF) };
                 return this->write_register(ADS1115_REG_CONFIG, data, 2) == i2c::ERROR_OK ;
             }

             void ADS1115_ADC::setup(){
                 // Prove the device is actually there before anything depends on it.
                 uint16_t config = 0;
                 if(!this->read_register16_(ADS1115_REG_CONFIG, config)){
                     ESP_LOGE(TAG, "ADS1115 did not respond - check the address and the I2C bus");
                     this->mark_failed();
                     return ;
                 }
                 ESP_LOGD(TAG, "ADS1115 found, config register reads 0x%04X", config);
             }

             void ADS1115_ADC::dump_config(){
                 ESP_LOGCONFIG(TAG, "ADS1115 ADC");
                 LOG_I2C_DEVICE(this);
                 ESP_LOGCONFIG(TAG, "  Gain : +-6.144 V full scale (187.5 uV per count)");
                 ESP_LOGCONFIG(TAG, "  Data rate : 128 SPS (single shot)");
                 if(this->is_failed()){
                     ESP_LOGE(TAG, "  Communication with the ADS1115 failed");
                 }
             }

             bool ADS1115_ADC::read_channel_(uint8_t ch, int16_t &counts){
                 uint16_t config = ADS1115_CONFIG_OS_SINGLE
                                 | MUX_SINGLE[ch]
                                 | ADS1115_CONFIG_PGA_6P144V
                                 | ADS1115_CONFIG_MODE_SINGLE
                                 | ADS1115_CONFIG_DR_128SPS
                                 | ADS1115_CONFIG_COMP_QUE_DISABLE;

                 if(!this->write_config_(config)){
                     return false ;
                 }

                 uint32_t started = millis();
                 uint16_t status = 0;
                 while(true){
                     if(!this->read_register16_(ADS1115_REG_CONFIG, status)){
                         return false ;
                     }
                     if(status & ADS1115_CONFIG_OS_READY){
                         break ;   // OS bit high means the device is no longer converting
                     }
                     if(millis() - started > CONVERSION_TIMEOUT_MS){
                         return false ;
                     }
                     delay(1);
                 }

                 uint16_t raw = 0;
                 if(!this->read_register16_(ADS1115_REG_CONVERSION, raw)){
                     return false ;
                 }
                 counts = (int16_t)raw;
                 return true ;
             }

             bool ADS1115_ADC::analogRead(uint8_t ch, float &volts){
                 if(ch > 3){
                     ESP_LOGE(TAG, "Channel %d is out of range [0 - 3]", ch);
                     return false ;
                 }

                 // The ADS1115 multiplexes a single converter across all four inputs through a
                 // switched capacitor front end. The first conversion after a channel change can
                 // still carry charge from the previously sampled channel, so it is taken and
                 // thrown away before the reading that gets used.
                 int16_t counts = 0;
                 for(uint8_t attempt = 0 ; attempt < 2 ; attempt++){
                     if(!this->read_channel_(ch, counts)){
                         ESP_LOGW(TAG, "Conversion failed on channel %d - check the I2C bus", ch);
                         return false ;
                     }
                 }

                 volts = (float)counts * ADS1115_LSB_VOLTS;
                 return true ;
             }
    };

};
