#ifndef __DFRobot_ADS1115_EC__
#define __DFRobot_ADS1115_EC__


#include "esphome/core/component.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/ads1115_adc/ads1115_adc.h"
#include<Arduino.h>


#define RES2 820.0
#define ECREF 200.0

// A K value of exactly 1.0 on both ranges is the "never calibrated" default.
#define EC_KVALUE_UNCALIBRATED 1.0


namespace esphome{
    namespace dfrobot_ads1115_ec_ {
         class DigitalSwitch;
         class DFRobotADS1115EC : public PollingComponent{
            protected:
            uint8_t _channel ;

            float  _ecvalue;
            float  _kvalue;
            float  _kvalueLow;
            float  _kvalueHigh;
            float  _voltage;
            float  _temperature; // fallback, used when no live probe reading is available
            float  _rawEC;


            sensor::Sensor *_ec_sensor{nullptr} ;
            sensor::Sensor *_temperature_sensor{nullptr} ;
            dfrobot_ads1115_ec_::DigitalSwitch *_calibration_mode_switch{nullptr} ;
            ads1115_adc_::ADS1115_ADC * _ads1115_adc;
            public:
            void setup()override ;
            void update() override ;

            void dump_config() override;
            float get_setup_priority() const override { return esphome::setup_priority::LATE-100; }
            float readEC(float voltage, float temperature); // voltage to EC value, with temperature compensation
            float get_temperature(); // live probe reading when valid, configured fallback otherwise
            void set_channel (uint8_t ch){this->_channel = ch ;}
            void set_temperature(float t){this->_temperature = t ;}
            void set_temperature_sensor(sensor::Sensor *s){this->_temperature_sensor = s ;}
            void set_cal_kvalue_low(float kv){this->_kvalueLow = kv ;}
            void set_cal_kvalue_high(float kv){this->_kvalueHigh = kv ;}
            void set_calibration_mode_switch(dfrobot_ads1115_ec_::DigitalSwitch  *sw){this->_calibration_mode_switch = sw ;}
            void set_ec_sensor(sensor::Sensor *s){this->_ec_sensor = s ;}
            void set_ads1115(ads1115_adc_::ADS1115_ADC *ads){this->_ads1115_adc = ads ;}
         };


         class DigitalSwitch: public switch_::Switch, public Component{
            public:
            DigitalSwitch(){

            }


            void setup() override;
            void write_state(bool state) override;
            void dump_config() override;

            bool pinState ;
        };
    };

};

#endif
