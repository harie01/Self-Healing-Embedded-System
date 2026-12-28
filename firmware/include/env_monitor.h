#ifndef AEGIS_ENV_MONITOR_H
#define AEGIS_ENV_MONITOR_H

/*
 * F-07: Temperature & supply/current monitoring for STM32L432KCU6.
 *   - VDD calculated from internal VREFINT (factory calibration constant typical 1212 mV @ 3.0 V).
 *   - Die temperature computed using STM32L4 linear slope approximation (calibrated on target).
 *   - Shunt current uses Rev A R14 = 0.1 ohm formula: I_mA = V_shunt_uV / R_mOhm.
 *     Note: On Rev A there is NO onboard current-sense amplifier, so adc_read_shunt_mv returns
 *     HW_ERR_UNSUPPORTED until Rev B adds a CSA (pending gate RB-02).
 */

#include "stm32l432_hal_if.h"

typedef struct {
    uint32_t vdd_mv;
    int32_t  temp_deci_c;      /* temperature in 0.1 deg C (e.g., 250 = 25.0 C) */
    int32_t  current_ma;       /* valid only when current_valid == true */
    bool     current_valid;
} aegis_env_reading_t;

hw_status_t env_monitor_sample(const aegis_hw_ops_t *hw, aegis_env_reading_t *out);

#endif /* AEGIS_ENV_MONITOR_H */
