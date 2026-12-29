#include "uart_diag.h"
#include <string.h>

static char hex_digit(uint8_t nibble) {
    nibble &= 0x0FU;
    return (nibble < 10U) ? (char)('0' + nibble) : (char)('A' + (nibble - 10U));
}

hw_status_t uart_diag_print(const aegis_hw_ops_t *hw, const char *str) {
    if (!hw || !hw->uart_write || !str) {
        return HW_ERR_INVALID;
    }
    return hw->uart_write(hw->ctx, (const uint8_t *)str, strlen(str), 100U);
}

hw_status_t uart_diag_print_hex32(const aegis_hw_ops_t *hw, const char *prefix, uint32_t val) {
    char buf[13];
    uint8_t i;
    hw_status_t st;
    if (!hw || !hw->uart_write) {
        return HW_ERR_INVALID;
    }
    if (prefix) {
        st = uart_diag_print(hw, prefix);
        if (st != HW_OK) {
            return st;
        }
    }
    buf[0] = '0';
    buf[1] = 'x';
    for (i = 0U; i < 8U; i++) {
        uint8_t shift = (uint8_t)((7U - i) * 4U);
        buf[2U + i] = hex_digit((uint8_t)(val >> shift));
    }
    buf[10] = '\r';
    buf[11] = '\n';
    buf[12] = '\0';
    return uart_diag_print(hw, buf);
}

hw_status_t uart_diag_send_telemetry(const aegis_hw_ops_t *hw, const aegis_telemetry_pkt_t *pkt) {
    uint8_t frame[2U + AEGIS_TELEMETRY_PKT_SIZE];
    if (!hw || !hw->uart_write || !pkt) {
        return HW_ERR_INVALID;
    }
    frame[0] = 0xAAU;
    frame[1] = 0x55U;
    memcpy(&frame[2], pkt->bytes, AEGIS_TELEMETRY_PKT_SIZE);
    return hw->uart_write(hw->ctx, frame, sizeof(frame), 100U);
}


hw_status_t uart_diag_print_fault_event(const aegis_hw_ops_t *hw, const aegis_fault_event_t *event) {
    hw_status_t st;
    if (hw == NULL || event == NULL) {
        return HW_ERR_INVALID;
    }
    st = uart_diag_print(hw, "FAULT EVENT\r\n");
    if (st != HW_OK) return st;
    st = uart_diag_print_hex32(hw, "  SEQUENCE     : ", event->sequence);
    if (st != HW_OK) return st;
    st = uart_diag_print_hex32(hw, "  TIMESTAMP ms : ", event->timestamp_ms);
    if (st != HW_OK) return st;
    st = uart_diag_print_hex32(hw, "  FAULT TYPE   : ", event->fault_type);
    if (st != HW_OK) return st;
    st = uart_diag_print_hex32(hw, "  TASK / BLOCK : ", ((uint32_t)event->task_id << 8U) | event->block_id);
    if (st != HW_OK) return st;
    st = uart_diag_print_hex32(hw, "  EVIDENCE     : ", event->evidence);
    if (st != HW_OK) return st;
    st = uart_diag_print_hex32(hw, "  CONFIDENCE   : ", event->confidence);
    if (st != HW_OK) return st;
    return uart_diag_print_hex32(hw, "  OUTCOME      : ", event->outcome);
}

hw_status_t uart_diag_print_status_banner(const aegis_hw_ops_t *hw,
                                          const uint8_t nor_id[3],
                                          const uint8_t fram_id[4],
                                          bool env_valid,
                                          int32_t temp_deci_c,
                                          uint32_t vdd_mv,
                                          uint32_t reset_cause) {
    uint32_t nor_packed = ((uint32_t)nor_id[0] << 16) | ((uint32_t)nor_id[1] << 8) | (uint32_t)nor_id[2];
    uint32_t fram_packed = ((uint32_t)fram_id[0] << 24) | ((uint32_t)fram_id[1] << 16) |
                           ((uint32_t)fram_id[2] << 8) | (uint32_t)fram_id[3];
    hw_status_t st;

#if defined(AEGIS_BOARD_NUCLEO_L432KC)
    st = uart_diag_print(hw, "\r\n=== AegisMem NUCLEO-L432KC (STM32L432KC) ===\r\n");
#else
    st = uart_diag_print(hw, "\r\n=== AegisMem Rev A (STM32L432KCU6) ===\r\n");
#endif
    if (st != HW_OK) {
        return st;
    }
    st = uart_diag_print_hex32(hw, "RESET CAUSE  : ", reset_cause);
    if (st != HW_OK) {
        return st;
    }
    st = uart_diag_print_hex32(hw, "NOR JEDEC ID : ", nor_packed);
    if (st != HW_OK) {
        return st;
    }
    st = uart_diag_print_hex32(hw, "FRAM RDID    : ", fram_packed);
    if (st != HW_OK) {
        return st;
    }
    if (env_valid) {
        st = uart_diag_print_hex32(hw, "VDD (mV hex) : ", vdd_mv);
        if (st != HW_OK) {
            return st;
        }
        st = uart_diag_print_hex32(hw, "MCU DIE dC   : ", (uint32_t)temp_deci_c);
        if (st != HW_OK) {
            return st;
        }
    } else {
        st = uart_diag_print(hw, "VDD (mV hex) : NA\r\nMCU DIE dC   : NA\r\n");
        if (st != HW_OK) {
            return st;
        }
    }
    return uart_diag_print(hw, "CURRENT (mA) : NA (Rev A bare R14 shunt)\r\n");
}
