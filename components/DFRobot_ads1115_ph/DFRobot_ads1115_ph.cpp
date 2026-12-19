#include "DFRobot_ads1115_ph.h"
#include "esphome/core/log.h"

#include <algorithm>
#include <cmath>

static const char * TAG ="PH Sensor";

// Guard rails for the live temperature probe. A disconnected DS18B20 reports 85.0 C on
// power-on reset, which would silently poison the compensation, so anything outside this
// range falls back to the configured value instead of being trusted.
static constexpr float TEMPERATURE_MIN_VALID = 0.0f;
static constexpr float TEMPERATURE_MAX_VALID = 50.0f;
static constexpr float KELVIN = 273.15f;
static constexpr float NERNST_REFERENCE_K = 298.15f;

static const char *const POINT_NAME[3] = {"acid", "neutral", "alkaline"};

namespace esphome{
 namespace dfrobot_ads1115_ph_{
    void DFRobotADS1115PH::dump_config(){
       ESP_LOGCONFIG(TAG, "PH Sensor");
       ESP_LOGCONFIG(TAG, "  Channel : %d", this->_channel);
       for(uint8_t p = 0 ; p < 3 ; p++){
           if(this->is_calibrated_(p)){
               ESP_LOGCONFIG(TAG, "  pH %.2f : %.2f mV at %.1f C (calibrated, flash)", this->_buffer[p], this->_cal.voltage[p], this->_cal.temperature[p]);
           } else if(!std::isnan(this->_yamlVoltage[p])){
               ESP_LOGCONFIG(TAG, "  pH %.2f : %.2f mV (YAML fallback)", this->_buffer[p], this->_yamlVoltage[p]);
           } else {
               ESP_LOGCONFIG(TAG, "  pH %.2f : not set", this->_buffer[p]);
           }
       }
       ESP_LOGCONFIG(TAG, "  Mode : %s", this->has_alkaline_() ? "3 point (piecewise)" : "2 point");
       ESP_LOGCONFIG(TAG, "  Acid slope : %.1f %% of ideal", this->segment_slope_(PH_POINT_ACID) / (this->ideal_span_(PH_POINT_ACID, this->segment_cal_temperature_(PH_POINT_ACID)) / (this->_buffer[1] - this->_buffer[0])) * 100.0f);
       ESP_LOGCONFIG(TAG, "  Median window : %d readings", this->_samples);
       ESP_LOGCONFIG(TAG, "  Temperature source : %s", this->_temperature_sensor != nullptr ? "live sensor" : "fixed value");
       ESP_LOGCONFIG(TAG, "  Fallback temperature : %.2f C", this->_temperature);
       ESP_LOGCONFIG(TAG, "  Temperature compensation : %s", this->_tempCompensation ? "ON" : "OFF");
    }

    void DFRobotADS1115PH::setup(){
        this->_pref = this->_ph_sensor->make_entity_preference<PHCalibration>(0x70480001UL);
        if(!this->_pref.load(&this->_cal)){
            this->_cal = PHCalibration{};
        }
        // Anything stored that fails the range check is ignored rather than trusted.
        for(uint8_t p = 0 ; p < 3 ; p++){
            if(this->is_calibrated_(p) && (std::isnan(this->_cal.voltage[p]) || this->_cal.voltage[p] < PH_VOLTAGE_MIN || this->_cal.voltage[p] > PH_VOLTAGE_MAX)){
                ESP_LOGW(TAG, "Stored %s calibration %.2f mV is invalid - ignoring it", POINT_NAME[p], this->_cal.voltage[p]);
                this->_cal.valid_mask &= ~(1 << p);
            }
        }

        // Validate the spans between the buffers actually in use.
        for(uint8_t p : {PH_POINT_ACID, PH_POINT_ALKALINE}){
            if(p == PH_POINT_ALKALINE && !this->has_alkaline_()) continue;
            float span = p == PH_POINT_ACID ? this->voltage_(p) - this->voltage_(PH_POINT_NEUTRAL)
                                            : this->voltage_(PH_POINT_NEUTRAL) - this->voltage_(p);
            float t = this->segment_cal_temperature_(p);
            if(!this->span_ok_(p, span, t)){
                ESP_LOGE(TAG, "PH Calibration Error: %s to neutral span is %.2f mV, expected about %.0f mV",
                         POINT_NAME[p], span, this->ideal_span_(p, t));
                ESP_LOGE(TAG, "A span well below that usually means a worn out electrode or a buffer mix-up");
            }
        }
        this->publish_status_("Waiting for readings");
    }

    float DFRobotADS1115PH::get_temperature(){
        if(this->_temperature_sensor != nullptr && this->_temperature_sensor->has_state()){
            float t = this->_temperature_sensor->state ;
            if(!std::isnan(t) && t > TEMPERATURE_MIN_VALID && t < TEMPERATURE_MAX_VALID){
                return t ;
            }
            ESP_LOGW(TAG, "Temperature probe reported %.2f C, outside [%.1f , %.1f] - falling back to %.2f C", t, TEMPERATURE_MIN_VALID, TEMPERATURE_MAX_VALID, this->_temperature);
        }
        return this->_temperature ;
    }

    float DFRobotADS1115PH::segment_cal_temperature_(uint8_t p) const {
        // Each point remembers the buffer temperature it was captured at. A point still on its
        // YAML voltage uses calibration_temperature.
        float a = this->is_calibrated_(p) ? this->_cal.temperature[p] : this->_calibrationTemperature;
        float n = this->is_calibrated_(PH_POINT_NEUTRAL) ? this->_cal.temperature[PH_POINT_NEUTRAL] : this->_calibrationTemperature;
        return (a + n) / 2.0f;
    }

    float DFRobotADS1115PH::segment_slope_(uint8_t p) const {
        float vn = this->voltage_(PH_POINT_NEUTRAL);
        if(p == PH_POINT_ACID){
            return (this->voltage_(PH_POINT_ACID) - vn) / (this->_buffer[PH_POINT_NEUTRAL] - this->_buffer[PH_POINT_ACID]);
        }
        return (vn - this->voltage_(PH_POINT_ALKALINE)) / (this->_buffer[PH_POINT_ALKALINE] - this->_buffer[PH_POINT_NEUTRAL]);
    }

    float DFRobotADS1115PH::ideal_span_(uint8_t p, float temperature) const {
        return PH_MV_PER_PH_IDEAL * (temperature + KELVIN) / NERNST_REFERENCE_K
               * std::fabs(this->_buffer[PH_POINT_NEUTRAL] - this->_buffer[p]);
    }

    bool DFRobotADS1115PH::span_ok_(uint8_t p, float span, float temperature) const {
        float ideal = this->ideal_span_(p, temperature);
        return span > ideal * (1.0f - PH_SPAN_TOLERANCE) && span < ideal * (1.0f + PH_SPAN_TOLERANCE);
    }

    float DFRobotADS1115PH::window_median_() const {
        float sorted[PH_MAX_SAMPLES];
        uint8_t n = std::min<uint8_t>(this->_windowCount, PH_MAX_SAMPLES);
        std::copy(this->_window, this->_window + n, sorted);
        std::sort(sorted, sorted + n);
        return sorted[n / 2];
    }

    float DFRobotADS1115PH::window_spread_() const {
        auto mm = std::minmax_element(this->_window, this->_window + this->_windowCount);
        return *mm.second - *mm.first;
    }

    void DFRobotADS1115PH::publish_status_(const std::string &status){
        if(this->_status_sensor != nullptr && status != this->_lastStatus){
            this->_status_sensor->publish_state(status);
        }
        this->_lastStatus = status;
    }

    void DFRobotADS1115PH::publish_slope_(){
        if(this->_slope_sensor == nullptr) return;
        float t = this->segment_cal_temperature_(PH_POINT_ACID);
        float ideal_per_ph = this->ideal_span_(PH_POINT_ACID, t) / (this->_buffer[PH_POINT_NEUTRAL] - this->_buffer[PH_POINT_ACID]);
        this->_slope_sensor->publish_state(this->segment_slope_(PH_POINT_ACID) / ideal_per_ph * 100.0f);
    }

    void DFRobotADS1115PH::update(){
        if(_ads1115_adc->is_failed()){
            ESP_LOGE(TAG, "The ADS1115 Module is not correctly initialized");
            this->publish_status_("ADC not found");
            return ;
        }

        float  voltage = 0;
        if(!_ads1115_adc->analogRead(_channel, voltage)){
            // Publishing nothing makes the entity go stale in Home Assistant. Publishing a value
            // derived from a failed read would look like a real pH and be acted on.
            ESP_LOGW(TAG, "ADS1115 read failed on channel %d - not publishing a PH value", this->_channel);
            this->publish_status_("ADC read failed");
            return ;
        }

        // One fresh conversion per update into a rolling window. The median rejects single
        // spikes without blocking the main loop for several conversions in a row.
        this->_window[this->_windowIndex] = voltage * 1000.0f;
        this->_windowIndex = (this->_windowIndex + 1) % this->_samples;
        if(this->_windowCount < this->_samples) this->_windowCount++;
        float mv = this->window_median_();

        if(this->_raw_voltage_sensor != nullptr) this->_raw_voltage_sensor->publish_state(mv);
        this->publish_slope_();

        float temperature = this->get_temperature();
        if(this->_calibration_mode_switch != nullptr && this->_calibration_mode_switch->state){
          ESP_LOGD(TAG, "Calibration mode: %.2f mV (spread %.2f mV over %d readings) at %.2f C",
                   mv, this->window_spread_(), this->_windowCount, temperature);
          this->publish_status_("Calibration mode");
          return ;
        }

        float phValue = this->readPH(mv, temperature);
        if(std::isnan(phValue)){
            ESP_LOGE(TAG, "Calibration gives a zero or reversed slope - recalibrate");
            this->publish_status_("Bad calibration");
            return ;
        }
        ESP_LOGD(TAG, "%.2f mV at %.2f C -> pH %.3f", mv, temperature, phValue);
        this->_ph_sensor->publish_state(phValue) ;
        this->publish_status_("Measuring");
    }

    float DFRobotADS1115PH::readPH(float voltage, float temperature){
        // The board output falls as pH rises, so a voltage above neutral is on the acid side.
        // With a third point the alkaline side gets its own slope, otherwise the acid slope is
        // extended across pH 7.
        float vn = this->voltage_(PH_POINT_NEUTRAL);
        uint8_t seg = (voltage >= vn || !this->has_alkaline_()) ? PH_POINT_ACID : PH_POINT_ALKALINE;
        float slope = this->segment_slope_(seg);
        if(!(slope > 0.0f)){
            return NAN;
        }

        if(this->_tempCompensation){
            // The calibration pins the electrode slope at the temperature the buffers were
            // measured at. The Nernstian slope (mV per pH) is proportional to absolute
            // temperature, so it is rescaled about the neutral (isopotential) point.
            slope *= (temperature + KELVIN) / (this->segment_cal_temperature_(seg) + KELVIN);
        }

        return this->_buffer[PH_POINT_NEUTRAL] + (vn - voltage) / slope;
    }

    void DFRobotADS1115PH::calibrate(uint8_t p){
        char msg[96];
        if(this->_windowCount < this->_samples){
            snprintf(msg, sizeof(msg), "Cal rejected: need %d readings, have %d", this->_samples, this->_windowCount);
            ESP_LOGW(TAG, "%s", msg);
            this->publish_status_(msg);
            return ;
        }

        float spread = this->window_spread_();
        if(spread > PH_STABLE_SPREAD_MV){
            snprintf(msg, sizeof(msg), "Cal rejected: not settled (%.1f mV spread)", spread);
            ESP_LOGW(TAG, "%s", msg);
            this->publish_status_(msg);
            return ;
        }

        float mv = this->window_median_();
        if(mv < PH_VOLTAGE_MIN || mv > PH_VOLTAGE_MAX){
            snprintf(msg, sizeof(msg), "Cal rejected: %.0f mV out of range", mv);
            ESP_LOGW(TAG, "%s", msg);
            this->publish_status_(msg);
            return ;
        }

        // Check the span against whichever other points are already calibrated. Only points
        // calibrated on this electrode count: YAML voltages may belong to a different probe.
        float temperature = this->get_temperature();
        for(uint8_t q = 0 ; q < 3 ; q++){
            if(q == p || !this->is_calibrated_(q)) continue;
            if(p != PH_POINT_NEUTRAL && q != PH_POINT_NEUTRAL) continue;
            uint8_t outer = (p == PH_POINT_NEUTRAL) ? q : p;
            float v_outer = (p == PH_POINT_NEUTRAL) ? this->_cal.voltage[q] : mv;
            float v_neutral = (p == PH_POINT_NEUTRAL) ? mv : this->_cal.voltage[q];
            float span = outer == PH_POINT_ACID ? v_outer - v_neutral : v_neutral - v_outer;
            if(!this->span_ok_(outer, span, temperature)){
                snprintf(msg, sizeof(msg), "Cal rejected: %s span %.0f mV, expected ~%.0f",
                         POINT_NAME[outer], span, this->ideal_span_(outer, temperature));
                ESP_LOGW(TAG, "%s - wrong buffer, or a worn electrode", msg);
                this->publish_status_(msg);
                return ;
            }
        }

        this->_cal.voltage[p] = mv;
        this->_cal.temperature[p] = temperature;
        this->_cal.valid_mask |= (1 << p);
        if(!this->_pref.save(&this->_cal) || !global_preferences->sync()){
            ESP_LOGE(TAG, "Saving calibration to flash failed");
            this->publish_status_("Cal not saved: flash error");
            return ;
        }

        snprintf(msg, sizeof(msg), "Calibrated pH %.2f: %.1f mV at %.1f C", this->_buffer[p], mv, temperature);
        ESP_LOGI(TAG, "%s", msg);
        this->publish_status_(msg);
        this->publish_slope_();
    }

    void DFRobotADS1115PH::reset_calibration(){
        this->_cal = PHCalibration{};
        this->_pref.save(&this->_cal);
        global_preferences->sync();
        ESP_LOGI(TAG, "Calibration cleared - using YAML voltages");
        this->publish_status_("Calibration reset");
        this->publish_slope_();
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
