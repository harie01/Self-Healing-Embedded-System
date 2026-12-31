"""Static regression checks for the NUCLEO SPI1 GPIO alternate-function setup."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SYSTEM = (ROOT / "firmware/src/system_stm32l432.c").read_text(encoding="utf-8")
PINS = (ROOT / "firmware/include/board_pins.h").read_text(encoding="utf-8")


class NucleoSpiPinConfigTests(unittest.TestCase):
    def test_nucleo_profile_selects_pb3_pb4_pb5_af5(self):
        self.assertIn("GPIO_MODER(GPIOB_BASE) |=  ((2UL << 6) | (2UL << 8) | (2UL << 10));", SYSTEM)
        self.assertIn("GPIO_AFRL(GPIOB_BASE) |=  ((5UL << 12) | (5UL << 16) | (5UL << 20));", SYSTEM)
        self.assertIn("PB3=SCK, PB4=MISO, PB5=MOSI (AF5)", SYSTEM)

    def test_nucleo_profile_does_not_enable_pa5_pa6_pa7_as_spi(self):
        gpio = SYSTEM.split("/* PA0/PA1/PA4 outputs;", 1)[1]
        nucleo = gpio.split("#elif defined(AEGIS_BOARD_NUCLEO_L432KC)", 1)[1].split("#else", 1)[0]
        self.assertNotIn("(2UL << 10) | (2UL << 12) | (2UL << 14)", nucleo)
        self.assertIn("PA5/PA6/PA7 remain inputs", nucleo)

    def test_b2m_profile_routes_spi1_and_i2c1_on_distinct_pin_groups(self):
        gpio = SYSTEM.split("/* PA0/PA1/PA4 outputs;", 1)[1]
        b2m = gpio.split("#if defined(AEGIS_BOARD_B2M)", 1)[1].split("#elif", 1)[0]
        self.assertIn("(5UL << 20) | (5UL << 24) | (5UL << 28)", b2m)
        self.assertIn("(6UL << 12) | (6UL << 16) | (6UL << 20)", b2m)
        self.assertIn("(4UL << 24) | (4UL << 28)", b2m)

    def test_rev_a_profile_retains_pa5_pa6_pa7_spi(self):
        gpio = SYSTEM.split("/* PA0/PA1/PA4 outputs;", 1)[1]
        rev_a = gpio.split("#else", 1)[1].split("#endif", 1)[0]
        self.assertIn("(5UL << 20) | (5UL << 24) | (5UL << 28)", rev_a)
        self.assertIn("BOARD_PIN_SPI_SCK_BIT         5U", PINS)
        self.assertIn("BOARD_PIN_SPI_MISO_BIT        6U", PINS)
        self.assertIn("BOARD_PIN_SPI_MOSI_BIT        7U", PINS)


if __name__ == "__main__":
    unittest.main()
