#include "DFRobot_ads1115_ec.h"
#include "esphome/core/log.h"

#include <cmath>

static const char * TAG ="EC Sensor";

// Guard rails for the live temperature probe. A disconnected DS18B20 reports 85.0 C on
// power-on reset, which at 1.85%/C would halve the reported EC, so anything outside this
// range falls back to the configured value instead of being trusted.
static constexpr float TEMPERATURE_MIN_VALID = 0.0f;
static constexpr float TEMPERATURE_MAX_VALID = 50.0f;

namespace esphome{
 namespace dfrobot_ads1115_ec_{
    void DFRobotADS1115EC::dump_config(){
       ESP_LOGCONFIG(TAG, "EC Sensor Setting UP ");
       ESP_LOGCONFIG(TAG, "EC Sensor Connected to Channel : %d ", this->_channel);
       ESP_LOGCONFIG(TAG, "EC Kvalue LOW Calibration is : %.2f ", this->_kvalueLow);
       ESP_LOGCONFIG(TAG, "EC Kvalue HIGH Calibration is : %.2f ", this->_kvalueHigh);
       ESP_LOGCONFIG(TAG, "EC Sensor Temperature Source : %s ", this->_temperature_sensor != nullptr ? "live sensor" : "fixed value");
       ESP_LOGCONFIG(TAG, "EC Sensor Fallback Temperature is : %.2f C", this->_temperature);
    }

    void DFRobotADS1115EC::setup(){
         this->_kvalue =  this->_kvalueLow;

         // Calibration mode writes the K values to RAM only. They are lost on reboot, so a config
         // still holding the defaults means the probe is running uncalibrated whatever was found
         // during the last calibration session.
         if(this->_kvalueLow == EC_KVALUE_UNCALIBRATED && this->_kvalueHigh == EC_KVALUE_UNCALIBRATED){
             ESP_LOGW(TAG, "kvalue_low and kvalue_high are both %.1f - this EC probe is UNCALIBRATED", (float)EC_KVALUE_UNCALIBRATED);
             ESP_LOGW(TAG, "Run calibration mode in 1.413 mS/cm or 12.88 mS/cm buffer");
             ESP_LOGW(TAG, "Then copy the logged KValue into the yaml - it is NOT saved across a reboot");
         }
    }

    float DFRobotADS1115EC::get_temperature(){
        if(this->_temperature_sensor != nullptr && this->_temperature_sensor->has_state()){
            float t = this->_temperature_sensor->state ;
            if(!std::isnan(t) && t > TEMPERATURE_MIN_VALID && t < TEMPERATURE_MAX_VALID){
                return t ;
            }
            ESP_LOGW(TAG, "Temperature probe reported %.2f C, outside [%.1f , %.1f] - falling back to %.2f C", t, TEMPERATURE_MIN_VALID, TEMPERATURE_MAX_VALID, this->_temperature);
        }
        return this->_temperature ;
    }

    void DFRobotADS1115EC::update(){
        if(_ads1115_adc->is_failed()){
            ESP_LOGE(TAG, "The ADS1115 Module is not correctly initialized");
            return ;
        }

        float  voltage = 0, compECsolution;
        if(!_ads1115_adc->analogRead(_channel, voltage)){
            // Publishing nothing makes the entity go stale in Home Assistant. Publishing a value
            // derived from a failed read would look like a real EC and be acted on.
            ESP_LOGW(TAG, "ADS1115 read failed on channel %d - not publishing an EC value", this->_channel);
            return ;
        }

        voltage = voltage*1000;
        float temperature = this->get_temperature();
        if(this->_calibration_mode_switch->state){
          this->_rawEC = 1000*voltage/RES2/ECREF;
          ESP_LOGD(TAG, "Calibration mode of the EC Sensor ");
          ESP_LOGD(TAG, "Please put the probe into the 1413us/cm or 12.88ms/cm buffer solution");
          ESP_LOGD(TAG, "Copy the following KValue into your configuration");
          ESP_LOGD(TAG, "The buffer temperature is : %.2f C", temperature);
          if((this->_rawEC>0.9)&&(this->_rawEC<1.9))
          {                         //recognize 1.413us/cm buffer solution
            compECsolution = 1.413*(1.0+0.0185*(temperature-25.0));  //temperature compensation
            ESP_LOGD(TAG, "Recognized 1.413us/cm buffer solution");
          }else if((this->_rawEC>9)&&(this->_rawEC<16.8))
          {                    //recognize 12.88ms/cm buffer solution
            compECsolution = 12.88*(1.0+0.0185*(temperature-25.0));  //temperature compensation
            ESP_LOGD(TAG, "Recognized 12.88ms/cm buffer solution");
          }else
          {
            ESP_LOGE(TAG, "Calibration Error from Buffer Solution ");
            ESP_LOGE(TAG, "Check the Buffer solution used for the calibration ");
            return ;
          }
          ESP_LOGD(TAG, "Checking the KValue");
          float KValueTemp = RES2*ECREF*compECsolution/1000.0/voltage;
          if((KValueTemp>0.5) && (KValueTemp<1.5))
          {
            if((this->_rawEC>0.9)&&(this->_rawEC<1.9))
            {
                this->_kvalueLow =  KValueTemp;
                ESP_LOGD(TAG, "The Calibration KValue LOW is : %.2f", KValueTemp);
                ESP_LOGW(TAG, "Copy this into kvalue_low in the yaml - it is NOT saved across a reboot");
            }else if((this->_rawEC>9)&&(this->_rawEC<16.8))
            {
                this->_kvalueHigh =  KValueTemp;
                ESP_LOGD(TAG, "The Calibration KValue HIGH is : %.2f", KValueTemp);
                ESP_LOGW(TAG, "Copy this into kvalue_high in the yaml - it is NOT saved across a reboot");
            }
            return ;
          }else{
            ESP_LOGE(TAG, "KValue Error : The KValue %.2f is outside the range [0.5 , 1.5]", KValueTemp);
          }
          return ;
        }

        float ecValue = this->readEC(voltage, temperature);
        this->_ec_sensor->publish_state(ecValue) ;
    }

    float DFRobotADS1115EC::readEC(float voltage, float temperature){
        float value = 0,valueTemp = 0;
        this->_rawEC = 1000*voltage/RES2/ECREF;
        valueTemp = this->_rawEC * this->_kvalue;
        //automatic shift process
        //First Range:(0,2); Second Range:(2,20)
        if(valueTemp > 2.5){
            this->_kvalue = this->_kvalueHigh;
        }else if(valueTemp < 2.0){
            this->_kvalue = this->_kvalueLow;
        }

        value = this->_rawEC * this->_kvalue;             //calculate the EC value after automatic shift
        value = value / (1.0+0.0185*(temperature-25.0));  //temperature compensation
        this->_ecvalue = value;                           //store the EC value for Serial CMD calibration
        return value;
    }



    void DigitalSwitch::setup(){
       this->pinState = true ;
    }
    void DigitalSwitch::write_state(bool state){
        this->pinState = state ;
        this->publish_state(state);

    }
    void DigitalSwitch::dump_config(){

    }
 };
};
