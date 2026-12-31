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
    st = uart_diag_print_hex32(hw, "  OUTCOME      : ", event->outcome);
    if (st != HW_OK) return st;
    return uart_diag_print_hex32(hw, "  ECRG MASK    : ", event->gate_evidence_mask);
}

static bool uart_diag_append_char(char *buffer, size_t capacity, size_t *length, char value) {
    if (buffer == NULL || length == NULL || *length >= capacity) return false;
    buffer[(*length)++] = value;
    return true;
}

static bool uart_diag_append_text(char *buffer, size_t capacity, size_t *length, const char *value) {
    if (value == NULL) return false;
    while (*value != '\0') {
        if (!uart_diag_append_char(buffer, capacity, length, *value++)) return false;
    }
    return true;
}

static bool uart_diag_append_u32(char *buffer, size_t capacity, size_t *length, uint32_t value) {
    char digits[10];
    size_t count = 0U;
    do {
        digits[count++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U && count < sizeof(digits));
    while (count > 0U) {
        if (!uart_diag_append_char(buffer, capacity, length, digits[--count])) return false;
    }
    return true;
}

/* Machine-readable event export. Each line is a standalone JSON object. This
 * formatter is deliberately libc/heap-free for the STM32 lab image. */
hw_status_t uart_diag_print_fault_event_json(const aegis_hw_ops_t *hw,
                                              const aegis_fault_event_t *event) {
    char line[256];
    size_t length = 0U;
    if (hw == NULL || hw->uart_write == NULL || event == NULL) return HW_ERR_INVALID;
#define JSON_TEXT(value) do { if (!uart_diag_append_text(line, sizeof(line), &length, (value))) return HW_ERR_INVALID; } while (0)
#define JSON_U32(value) do { if (!uart_diag_append_u32(line, sizeof(line), &length, (uint32_t)(value))) return HW_ERR_INVALID; } while (0)
    JSON_TEXT("{\"sequence\":"); JSON_U32(event->sequence);
    JSON_TEXT(",\"timestamp_ms\":"); JSON_U32(event->timestamp_ms);
    JSON_TEXT(",\"fault_type\":"); JSON_U32(event->fault_type);
    JSON_TEXT(",\"task_id\":"); JSON_U32(event->task_id);
    JSON_TEXT(",\"block_id\":"); JSON_U32(event->block_id);
    JSON_TEXT(",\"evidence\":"); JSON_U32(event->evidence);
    JSON_TEXT(",\"confidence\":"); JSON_U32(event->confidence);
    JSON_TEXT(",\"outcome\":"); JSON_U32(event->outcome);
    JSON_TEXT(",\"gate_evidence_mask\":"); JSON_U32(event->gate_evidence_mask);
    JSON_TEXT("}\r\n");
#undef JSON_TEXT
#undef JSON_U32
    return hw->uart_write(hw->ctx, (const uint8_t *)line, length, 100U);
}

#ifdef AEGIS_ENABLE_UART_DIAGNOSTICS
static char g_uart_command[96];
static size_t g_uart_command_len;

static hw_status_t uart_diag_command_reply(const aegis_hw_ops_t *hw, const char *message) {
    return uart_diag_print(hw, message);
}

#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
static void uart_diag_skip_spaces(const char **cursor) {
    while (**cursor == ' ' || **cursor == '\t') (*cursor)++;
}

static bool uart_diag_parse_number(const char **cursor, uint8_t base,
                                   uint64_t maximum, uint64_t *value) {
    const char *p = *cursor;
    uint64_t parsed = 0U;
    bool any = false;
    uart_diag_skip_spaces(&p);
    if (base == 16U && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    while (*p != '\0') {
        uint8_t digit;
        if (*p >= '0' && *p <= '9') digit = (uint8_t)(*p - '0');
        else if (*p >= 'a' && *p <= 'f') digit = (uint8_t)(*p - 'a' + 10);
        else if (*p >= 'A' && *p <= 'F') digit = (uint8_t)(*p - 'A' + 10);
        else break;
        if (digit >= base || (uint64_t)digit > maximum || parsed > (maximum - digit) / base) return false;
        parsed = parsed * base + digit;
        p++;
        any = true;
    }
    if (!any) return false;
    *cursor = p;
    *value = parsed;
    return true;
}

static bool uart_diag_parse_args(const char *command, const char *prefix,
                                 const uint8_t *bases, const uint64_t *maxima,
                                 uint64_t *values, size_t count) {
    const char *cursor;
    if (strncmp(command, prefix, strlen(prefix)) != 0) return false;
    cursor = command + strlen(prefix);
    for (size_t i = 0U; i < count; ++i) {
        if (!uart_diag_parse_number(&cursor, bases[i], maxima[i], &values[i])) return false;
        uart_diag_skip_spaces(&cursor);
    }
    return *cursor == '\0';
}
#endif /* AEGIS_ENABLE_UART_FAULT_INJECTION */

static hw_status_t uart_diag_handle_command(const aegis_hw_ops_t *hw, aegis_engine_t *eng,
                                             aegis_phys_hal_t *phal, const char *command) {
#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
    uint64_t args[4] = {0U, 0U, 0U, 0U};
#else
    (void)phal;
#endif
    if (strcmp(command, "HELP") == 0) {
#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
        return uart_diag_print(hw,
            "Commands: STATUS | EVENTS JSON | APP READ <task> | APP FILL <task> <byte-hex>\r\n"
            "FAULT FLIP <block> <word> <xor-hex> <reads> | FAULT BUS <block> <reads>\r\n"
            "FAULT TIMEOUT <block> <reads> | FAULT CLEAR\r\n");
#else
        return uart_diag_print(hw, "Commands: STATUS | EVENTS JSON\r\n");
#endif
    }
    if (strcmp(command, "STATUS") == 0) {
        hw_status_t st = uart_diag_print_hex32(hw, "SYS STATE: ", (uint32_t)eng->map.sys_state);
        if (st != HW_OK) return st;
        return uart_diag_print_hex32(hw, "JOURNAL SEQUENCE: ", eng->map.seq_num);
    }
    if (strcmp(command, "EVENTS JSON") == 0) {
        hw_status_t schema_status = uart_diag_command_reply(
            hw, "{\"schema\":\"aegismem-fault-events-v1\",\"format\":\"jsonl\"}\r\n");
        if (schema_status != HW_OK) return schema_status;
        for (uint8_t i = 0U; i < AEGIS_FAULT_LEDGER_CAPACITY; ++i) {
            const aegis_fault_event_t *event = aegis_engine_fault_event_get(eng, i);
            if (event == NULL) break;
            hw_status_t st = uart_diag_print_fault_event_json(hw, event);
            if (st != HW_OK) return st;
        }
        return HW_OK;
    }
#ifdef AEGIS_ENABLE_UART_FAULT_INJECTION
    {
        static const uint8_t bases[] = {10U};
        static const uint64_t maxima[] = {UINT32_MAX};
        if (uart_diag_parse_args(command, "APP READ ", bases, maxima, args, 1U)) {
            uint8_t record[AEGIS_RECORD_BYTES];
            char line[80];
            size_t pos = 0U;
            uint32_t task = (uint32_t)args[0];
            if (task >= AEGIS_MAX_TASKS) return uart_diag_command_reply(hw, "ERR task range\r\n");
            aegis_err_t err = aegis_engine_read_record(eng, (uint8_t)task, record);
            if (err != AEGIS_OK) return uart_diag_print_hex32(hw, "APP READ ERROR: ", (uint32_t)(int32_t)err);
            if (!uart_diag_append_text(line, sizeof(line), &pos, "APP[") ||
                !uart_diag_append_u32(line, sizeof(line), &pos, task) ||
                !uart_diag_append_text(line, sizeof(line), &pos, "] first16:")) return HW_ERR_INVALID;
            for (size_t i = 0U; i < 16U; ++i) {
                if (!uart_diag_append_char(line, sizeof(line), &pos, ' ') ||
                    !uart_diag_append_char(line, sizeof(line), &pos, hex_digit((uint8_t)(record[i] >> 4U))) ||
                    !uart_diag_append_char(line, sizeof(line), &pos, hex_digit(record[i]))) return HW_ERR_INVALID;
            }
            if (!uart_diag_append_char(line, sizeof(line), &pos, '\r') ||
                !uart_diag_append_char(line, sizeof(line), &pos, '\n')) return HW_ERR_INVALID;
            return hw->uart_write(hw->ctx, (const uint8_t *)line, pos, 100U);
        }
    }
    {
        static const uint8_t bases[] = {10U, 16U};
        static const uint64_t maxima[] = {UINT32_MAX, UINT32_MAX};
        if (uart_diag_parse_args(command, "APP FILL ", bases, maxima, args, 2U)) {
            uint8_t record[AEGIS_RECORD_BYTES];
            uint32_t task = (uint32_t)args[0];
            uint32_t value = (uint32_t)args[1];
            if (task >= AEGIS_MAX_TASKS || value > 0xFFU) return uart_diag_command_reply(hw, "ERR argument range\r\n");
            memset(record, (int)value, sizeof(record));
            aegis_err_t err = aegis_engine_write_record(eng, (uint8_t)task, record);
            if (err != AEGIS_OK) return uart_diag_print_hex32(hw, "APP WRITE ERROR: ", (uint32_t)(int32_t)err);
            return uart_diag_command_reply(hw, "APP WRITE COMMITTED\r\n");
        }
    }
    if (strcmp(command, "FAULT CLEAR") == 0) {
        aegis_phys_hal_fault_clear(phal);
        return uart_diag_command_reply(hw, "FAULT INJECTION CLEARED\r\n");
    }
    {
        static const uint8_t bases[] = {10U, 10U, 16U, 10U};
        static const uint64_t maxima[] = {UINT8_MAX, UINT8_MAX, UINT64_MAX, UINT32_MAX};
        if (uart_diag_parse_args(command, "FAULT FLIP ", bases, maxima, args, 4U)) {
            aegis_err_t err = aegis_phys_hal_fault_inject_data_xor(phal, (uint8_t)args[0],
                (uint8_t)args[1], args[2], (uint32_t)args[3]);
            return (err == AEGIS_OK) ? uart_diag_command_reply(hw, "DATA XOR INJECTION ARMED\r\n")
                                     : uart_diag_print_hex32(hw, "FAULT ERROR: ", (uint32_t)(int32_t)err);
        }
    }
    {
        static const uint8_t bases[] = {10U, 10U};
        static const uint64_t maxima[] = {UINT8_MAX, UINT32_MAX};
        if (uart_diag_parse_args(command, "FAULT BUS ", bases, maxima, args, 2U)) {
            aegis_err_t err = aegis_phys_hal_fault_inject_transport(phal, (uint8_t)args[0],
                AEGIS_ERR_BUS_ERROR, (uint32_t)args[1]);
            return (err == AEGIS_OK) ? uart_diag_command_reply(hw, "BUS ERROR INJECTION ARMED\r\n")
                                     : uart_diag_print_hex32(hw, "FAULT ERROR: ", (uint32_t)(int32_t)err);
        }
        if (uart_diag_parse_args(command, "FAULT TIMEOUT ", bases, maxima, args, 2U)) {
            aegis_err_t err = aegis_phys_hal_fault_inject_transport(phal, (uint8_t)args[0],
                AEGIS_ERR_TIMEOUT, (uint32_t)args[1]);
            return (err == AEGIS_OK) ? uart_diag_command_reply(hw, "TIMEOUT INJECTION ARMED\r\n")
                                     : uart_diag_print_hex32(hw, "FAULT ERROR: ", (uint32_t)(int32_t)err);
        }
    }
#endif /* AEGIS_ENABLE_UART_FAULT_INJECTION */
    return uart_diag_command_reply(hw, "ERR unknown command; type HELP\r\n");
}
#endif /* AEGIS_ENABLE_UART_DIAGNOSTICS */

hw_status_t uart_diag_poll_command(const aegis_hw_ops_t *hw, aegis_engine_t *eng,
                                    aegis_phys_hal_t *phal) {
#ifdef AEGIS_ENABLE_UART_DIAGNOSTICS
    if (hw == NULL || hw->uart_read_byte == NULL || eng == NULL || phal == NULL) return HW_ERR_INVALID;
    uint8_t ch = 0U;
    /* Bound RX work per main-loop pass so a noisy UART cannot starve health/watchdog work. */
    for (uint8_t budget = 0U; budget < 32U; ++budget) {
        if (hw->uart_read_byte(hw->ctx, &ch) <= 0) break;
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
