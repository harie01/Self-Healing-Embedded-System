#include "env_monitor.h"
#include "board_pins.h"

/*
 * STM32L432 nominal datasheet parameters (for initial bring-up before factory cal readout):
 *   - VREFINT typical = 1212 mV (12-bit full-scale = 4095)
 *   - Internal temperature sensor: ~760 mV @ 30 C, slope = ~2.5 mV/C
 */
#define STM32L4_VREFINT_NOMINAL_MV   1212U
#define STM32L4_ADC_MAX_CODE         4095U
#define STM32L4_TS_V30_MV            760
#define STM32L4_TS_SLOPE_UV_PER_C    2500

hw_status_t env_monitor_sample(const aegis_hw_ops_t *hw, aegis_env_reading_t *out) {
    uint16_t vref_raw = 0U;
    uint16_t temp_raw = 0U;
    int32_t shunt_mv = 0;
    hw_status_t st;

    if (!hw || !out || !hw->adc_read_vrefint_raw || !hw->adc_read_temp_raw) {
        return HW_ERR_INVALID;
    }

    st = hw->adc_read_vrefint_raw(hw->ctx, &vref_raw);
    if (st != HW_OK || vref_raw == 0U) {
        return (st != HW_OK) ? st : HW_ERR_BUS;
    }
    out->vdd_mv = (STM32L4_VREFINT_NOMINAL_MV * STM32L4_ADC_MAX_CODE) / (uint32_t)vref_raw;

    st = hw->adc_read_temp_raw(hw->ctx, &temp_raw);
    if (st != HW_OK) {
        return st;
    }
    {
        int32_t v_sense_mv = (int32_t)(((uint32_t)temp_raw * out->vdd_mv) / STM32L4_ADC_MAX_CODE);
        int32_t delta_uv = (v_sense_mv - STM32L4_TS_V30_MV) * 1000;
        /* temp_deci_c = 300 + (delta_uv * 10) / 2500 */
        out->temp_deci_c = 300 + (delta_uv / (STM32L4_TS_SLOPE_UV_PER_C / 10));
    }

    out->current_valid = false;
    out->current_ma = 0;
    if (hw->adc_read_shunt_mv) {
        if (hw->adc_read_shunt_mv(hw->ctx, &shunt_mv) == HW_OK) {
            /* I = V / R; with R14 = 0.1 ohm (100 mOhm), I_mA = V_mV * 1000 / 100 = V_mV * 10 */
            out->current_ma = (shunt_mv * 1000) / (int32_t)BOARD_SHUNT_MILLIOHM;
            out->current_valid = true;
        }
    }
    return HW_OK;
}
