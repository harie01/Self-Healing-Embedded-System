import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Stm32FaultWatchdogConfigTests(unittest.TestCase):
    def test_iwdg_backend_is_wired_and_has_independent_timeout(self):
        system = (ROOT / "firmware/src/system_stm32l432.c").read_text(encoding="utf-8")
        watchdog = (ROOT / "firmware/src/watchdog.c").read_text(encoding="utf-8")
        pins = (ROOT / "firmware/include/board_pins.h").read_text(encoding="utf-8")
        self.assertIn("#define IWDG_BASE", system)
        self.assertIn("IWDG_KR = 0xCCCCUL", system)
        self.assertIn("IWDG_KR = 0xAAAAUL", system)
        self.assertIn("ops->iwdg_init = hw_iwdg_init", system)
        self.assertIn("ops->iwdg_refresh = hw_iwdg_refresh", system)
        self.assertIn("ops->get_time_us = hw_get_time_us", system)
        self.assertIn("s_tick_ms64", system)
        phys = (ROOT / "firmware/src/aegismem_phys_hal.c").read_text(encoding="utf-8")
        self.assertIn("phys_get_time_us", phys)
        self.assertIn("hw_adc_read_vrefint", system)
        self.assertIn("hw_adc_read_temp", system)
        self.assertIn("ADC_CCR", system)
        self.assertIn("(1UL << 22) | (1UL << 23)", system)
        self.assertIn("ADC1_INP0", system)
        self.assertIn("channel 17", system)
        self.assertIn('asm volatile("wfi"', system)
        main = (ROOT / "firmware/src/main.c").read_text(encoding="utf-8")
        self.assertIn("STACK HIGH-WATER BYTES", main)
        self.assertIn("aegis_stack_watermark_within_budget", main)
        self.assertIn("AEGIS_ERR_STACK_BUDGET", main)
        self.assertIn("BOARD_INTERNAL_WATCHDOG_TIMEOUT_MS", watchdog)
        self.assertIn("#define BOARD_INTERNAL_WATCHDOG_TIMEOUT_MS       400U", pins)

    def test_fault_vectors_capture_retained_status_before_reset(self):
        startup = (ROOT / "firmware/src/startup_stm32l432kc.c").read_text(encoding="utf-8")
        main = (ROOT / "firmware/src/main.c").read_text(encoding="utf-8")
        header = (ROOT / "firmware/include/fault_record.h").read_text(encoding="utf-8")
        self.assertIn('section(".noinit")', startup)
        for handler in ("NMI_Handler", "HardFault_Handler", "MemManage_Handler",
                        "BusFault_Handler", "UsageFault_Handler"):
            self.assertIn(handler, startup)
        self.assertIn("SCB_CFSR", startup)
        self.assertIn("SCB_HFSR", startup)
        self.assertIn("SYSRESETREQ", startup)
        self.assertIn("RETAINED FAULT EXCEPTION", main)
        self.assertIn("AEGIS_FAULT_RECORD_MAGIC", header)


if __name__ == "__main__":
    unittest.main()
