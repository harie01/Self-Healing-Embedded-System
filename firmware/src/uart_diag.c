#include "uart_diag.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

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

bool uart_diag_telemetry_due(aegis_telemetry_policy_t *policy,
                             const aegis_telemetry_pkt_t *pkt) {
    bool changed;
    if (policy == NULL || pkt == NULL) {
        return false;
    }

    /* Bytes 4..15 are the state payload. Sequence and CRC change every encode
     * and therefore must not trigger a transmission by themselves. */
    changed = (policy->initialized == false) ||
              (memcmp(policy->last_state, &pkt->bytes[4], sizeof(policy->last_state)) != 0);
    if (changed || policy->heartbeat_cycles >= 3U) {
        memcpy(policy->last_state, &pkt->bytes[4], sizeof(policy->last_state));
        policy->initialized = true;
        policy->heartbeat_cycles = 0U;
        return true;
    }

    policy->heartbeat_cycles++;
    return false;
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

#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
static char g_uart_command[96];
static size_t g_uart_command_len;

static hw_status_t uart_diag_command_reply(const aegis_hw_ops_t *hw, const char *message) {
    return uart_diag_print(hw, message);
}

static hw_status_t uart_diag_handle_command(const aegis_hw_ops_t *hw, aegis_engine_t *eng,
                                             aegis_phys_hal_t *phal, const char *command) {
    unsigned task = 0U, block = 0U, word = 0U, reads = 0U, value = 0U;
    unsigned long long mask = 0ULL;
    if (strcmp(command, "HELP") == 0) {
        return uart_diag_print(hw,
            "Commands: STATUS | APP READ <task> | APP FILL <task> <byte-hex>\r\n"
            "FAULT FLIP <block> <word> <xor-hex> <reads> | FAULT BUS <block> <reads>\r\n"
            "FAULT TIMEOUT <block> <reads> | FAULT CLEAR\r\n");
    }
    if (strcmp(command, "STATUS") == 0) {
        hw_status_t st = uart_diag_print_hex32(hw, "SYS STATE: ", (uint32_t)eng->map.sys_state);
        if (st != HW_OK) return st;
        return uart_diag_print_hex32(hw, "JOURNAL SEQUENCE: ", eng->map.seq_num);
    }
    if (sscanf(command, "APP READ %u", &task) == 1 && strncmp(command, "APP READ ", 9U) == 0) {
        uint8_t record[AEGIS_RECORD_BYTES];
        if (task >= AEGIS_MAX_TASKS) return uart_diag_command_reply(hw, "ERR task range\r\n");
        aegis_err_t err = aegis_engine_read_record(eng, (uint8_t)task, record);
        if (err != AEGIS_OK) return uart_diag_print_hex32(hw, "APP READ ERROR: ", (uint32_t)(int32_t)err);
        char line[64];
        size_t pos = (size_t)snprintf(line, sizeof(line), "APP[%u] first16:", task);
        for (size_t i = 0U; i < 16U && pos + 3U < sizeof(line); ++i) {
            line[pos++] = ' ';
            line[pos++] = hex_digit((uint8_t)(record[i] >> 4U));
            line[pos++] = hex_digit(record[i]);
        }
        line[pos++] = '\r'; line[pos++] = '\n'; line[pos] = '\0';
        return uart_diag_print(hw, line);
    }
    if (sscanf(command, "APP FILL %u %x", &task, &value) == 2 && strncmp(command, "APP FILL ", 9U) == 0) {
        uint8_t record[AEGIS_RECORD_BYTES];
        if (task >= AEGIS_MAX_TASKS || value > 0xFFU) return uart_diag_command_reply(hw, "ERR argument range\r\n");
        memset(record, (int)value, sizeof(record));
        aegis_err_t err = aegis_engine_write_record(eng, (uint8_t)task, record);
        if (err != AEGIS_OK) return uart_diag_print_hex32(hw, "APP WRITE ERROR: ", (uint32_t)(int32_t)err);
        return uart_diag_command_reply(hw, "APP WRITE COMMITTED\r\n");
    }
    if (strcmp(command, "FAULT CLEAR") == 0) {
        aegis_phys_hal_fault_clear(phal);
        return uart_diag_command_reply(hw, "FAULT INJECTION CLEARED\r\n");
    }
    if (sscanf(command, "FAULT FLIP %u %u %llx %u", &block, &word, &mask, &reads) == 4) {
        aegis_err_t err = aegis_phys_hal_fault_inject_data_xor(phal, (uint8_t)block,
            (uint8_t)word, (uint64_t)mask, (uint32_t)reads);
        return (err == AEGIS_OK) ? uart_diag_command_reply(hw, "DATA XOR INJECTION ARMED\r\n")
                                 : uart_diag_print_hex32(hw, "FAULT ERROR: ", (uint32_t)(int32_t)err);
    }
    if (sscanf(command, "FAULT BUS %u %u", &block, &reads) == 2) {
        aegis_err_t err = aegis_phys_hal_fault_inject_transport(phal, (uint8_t)block,
            AEGIS_ERR_BUS_ERROR, (uint32_t)reads);
        return (err == AEGIS_OK) ? uart_diag_command_reply(hw, "BUS ERROR INJECTION ARMED\r\n")
                                 : uart_diag_print_hex32(hw, "FAULT ERROR: ", (uint32_t)(int32_t)err);
    }
    if (sscanf(command, "FAULT TIMEOUT %u %u", &block, &reads) == 2) {
        aegis_err_t err = aegis_phys_hal_fault_inject_transport(phal, (uint8_t)block,
            AEGIS_ERR_TIMEOUT, (uint32_t)reads);
        return (err == AEGIS_OK) ? uart_diag_command_reply(hw, "TIMEOUT INJECTION ARMED\r\n")
                                 : uart_diag_print_hex32(hw, "FAULT ERROR: ", (uint32_t)(int32_t)err);
    }
    return uart_diag_command_reply(hw, "ERR unknown command; type HELP\r\n");
}
#endif

hw_status_t uart_diag_poll_command(const aegis_hw_ops_t *hw, aegis_engine_t *eng,
                                    aegis_phys_hal_t *phal) {
#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
    if (hw == NULL || hw->uart_read_byte == NULL || eng == NULL || phal == NULL) return HW_ERR_INVALID;
    uint8_t ch = 0U;
    while (hw->uart_read_byte(hw->ctx, &ch) > 0) {
        if (ch == '\r' || ch == '\n') {
            if (g_uart_command_len != 0U) {
                g_uart_command[g_uart_command_len] = '\0';
                hw_status_t st = uart_diag_handle_command(hw, eng, phal, g_uart_command);
                g_uart_command_len = 0U;
                if (st != HW_OK) return st;
            }
        } else if (ch >= 0x20U && ch <= 0x7EU) {
            if (g_uart_command_len + 1U < sizeof(g_uart_command)) {
                g_uart_command[g_uart_command_len++] = (char)ch;
            } else {
                g_uart_command_len = 0U;
                (void)uart_diag_print(hw, "ERR command too long\r\n");
            }
        }
    }
    return HW_OK;
#else
    (void)hw; (void)eng; (void)phal;
    return HW_ERR_UNSUPPORTED;
#endif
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
