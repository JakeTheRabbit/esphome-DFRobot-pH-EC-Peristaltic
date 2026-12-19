#ifndef __DFRobot_ADS1115_PH__
#define __DFRobot_ADS1115_PH__


#include "esphome/core/component.h"
#include "esphome/core/automation.h"
#include "esphome/core/preferences.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/ads1115_adc/ads1115_adc.h"

#include <cmath>
#include <string>

// An ideal glass electrode gives 59.16 mV/pH at 25 C. The DFRobot V2 board amplifies by 3, so
// the board output moves 177.48 mV per pH unit. Calibration is checked on the SPAN between two
// buffers, never on absolute voltages: the offset depends on which electrode is fitted, the span
// is physics. A worn electrode loses slope, so a span within +-25% of ideal is accepted.
#define PH_MV_PER_PH_IDEAL 177.48f
#define PH_SPAN_TOLERANCE 0.25f

// Plausible range for the board's own output, used to catch a value entered in volts instead of
// millivolts, a floating input, or a plain typo.
#define PH_VOLTAGE_MIN 0.0f
#define PH_VOLTAGE_MAX 3300.0f

// A calibration point is only captured when the last readings agree within this many mV
// (about 0.03 pH). A probe that is still settling in the buffer is rejected, not saved.
#define PH_STABLE_SPREAD_MV 6.0f

#define PH_MAX_SAMPLES 15

namespace esphome{
    namespace dfrobot_ads1115_ph_ {

         enum PHPoint : uint8_t { PH_POINT_ACID = 0, PH_POINT_NEUTRAL = 1, PH_POINT_ALKALINE = 2 };

         // Stored in flash. A point counts as calibrated only when its bit in valid_mask is set,
         // so the mode (2 point or 3 point) is known straight after boot.
         struct PHCalibration {
             float voltage[3];
             float temperature[3];
             uint8_t valid_mask;
         } __attribute__((packed));

         class DigitalSwitch;
         class DFRobotADS1115PH : public PollingComponent{
            protected:
            uint8_t _channel ;
            float _buffer[3]{4.0f, 7.0f, 10.0f};
            float _yamlVoltage[3]{2032.44f, 1500.0f, NAN};   // fallback when a point is not calibrated
            float _temperature{25.0f};            // fallback, used when no live probe reading is available
            float _calibrationTemperature{25.0f}; // temperature the YAML voltages were measured at
            bool  _tempCompensation{false};

            uint8_t _samples{5};
            float _window[PH_MAX_SAMPLES];
            uint8_t _windowCount{0};
            uint8_t _windowIndex{0};

            PHCalibration _cal{};
            ESPPreferenceObject _pref;
            std::string _lastStatus;

            sensor::Sensor *_ph_sensor{nullptr} ;
            sensor::Sensor *_temperature_sensor{nullptr} ;
            sensor::Sensor *_raw_voltage_sensor{nullptr} ;
            sensor::Sensor *_slope_sensor{nullptr} ;
            text_sensor::TextSensor *_status_sensor{nullptr} ;
            dfrobot_ads1115_ph_::DigitalSwitch *_calibration_mode_switch{nullptr} ;
            ads1115_adc_::ADS1115_ADC * _ads1115_adc;

            bool is_calibrated_(uint8_t p) const { return this->_cal.valid_mask & (1 << p); }
            float voltage_(uint8_t p) const { return this->is_calibrated_(p) ? this->_cal.voltage[p] : this->_yamlVoltage[p]; }
            bool has_alkaline_() const { return this->is_calibrated_(PH_POINT_ALKALINE) || !std::isnan(this->_yamlVoltage[PH_POINT_ALKALINE]); }
            float segment_cal_temperature_(uint8_t p) const;
            float segment_slope_(uint8_t p) const;   // mV per pH between point p and neutral, at its calibration temperature
            float ideal_span_(uint8_t p, float temperature) const;
            bool span_ok_(uint8_t p, float span, float temperature) const;
            float window_median_() const;
            float window_spread_() const;
            void publish_status_(const std::string &status);
            void publish_slope_();

            public:
            void setup()override ;
            void update() override ;
            void dump_config() override;
            float get_setup_priority() const override { return esphome::setup_priority::LATE-100; }
            float readPH(float voltage, float temperature); // voltage to pH value, with temperature compensation
            float get_temperature(); // live probe reading when valid, configured fallback otherwise

            void calibrate(uint8_t point);   // capture the current settled voltage as this buffer
            void reset_calibration();         // forget flash calibration, fall back to the YAML voltages

            void set_channel (uint8_t ch){this->_channel = ch ;}
            void set_temperature(float t){this->_temperature = t ;}
            void set_calibration_temperature(float t){this->_calibrationTemperature = t ;}
            void set_temperature_compensation(bool b){this->_tempCompensation = b ;}
            void set_temperature_sensor(sensor::Sensor *s){this->_temperature_sensor = s ;}
            void set_cal_acidVoltage(float v){this->_yamlVoltage[PH_POINT_ACID] = v ;}
            void set_cal_neutralVoltage(float v){this->_yamlVoltage[PH_POINT_NEUTRAL] = v ;}
            void set_cal_alkalineVoltage(float v){this->_yamlVoltage[PH_POINT_ALKALINE] = v ;}
            void set_buffers(float acid, float neutral, float alkaline){this->_buffer[0] = acid ; this->_buffer[1] = neutral ; this->_buffer[2] = alkaline ;}
            void set_samples(uint8_t n){this->_samples = n ;}
            void set_calibration_mode_switch(dfrobot_ads1115_ph_::DigitalSwitch  *sw){this->_calibration_mode_switch = sw ;}
            void set_ph_sensor(sensor::Sensor *s){this->_ph_sensor = s ;}
            void set_raw_voltage_sensor(sensor::Sensor *s){this->_raw_voltage_sensor = s ;}
            void set_slope_sensor(sensor::Sensor *s){this->_slope_sensor = s ;}
            void set_status_sensor(text_sensor::TextSensor *s){this->_status_sensor = s ;}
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

        template<typename... Ts> class CalibrateAction : public Action<Ts...>, public Parented<DFRobotADS1115PH> {
            public:
            explicit CalibrateAction(uint8_t point) : point_(point) {}
            void play(const Ts &...x) override { this->parent_->calibrate(this->point_); }
            protected:
            uint8_t point_;
        };

        template<typename... Ts> class ResetCalibrationAction : public Action<Ts...>, public Parented<DFRobotADS1115PH> {
            public:
            void play(const Ts &...x) override { this->parent_->reset_calibration(); }
        };
    };

};

#endif
