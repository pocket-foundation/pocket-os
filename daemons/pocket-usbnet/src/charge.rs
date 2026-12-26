// SPDX-License-Identifier: AGPL-3.0-only
//! Charging speed while a computer is connected.
//!
//! Once a host configures the gadget, the vendor AXP2202 driver takes the port
//! for a plain computer port and allows 500 mA (device tree `pmu_usbpc_cur`);
//! the running system eats much of that. This raises it to 1500 mA. Only the
//! exact 500 mA value is ever replaced, so a wall charger's limit stays as the
//! driver set it. The input voltage floor goes up with it: a weak port that
//! sags makes the charger chip draw less by itself.
//!
//! `/sys/class/axp/axp_reg`: writing `RR` selects a register, `RRVV` writes one.

use std::fs;

const AXP_REG: &str = "/sys/class/axp/axp_reg";
/// Input voltage floor, bits 3:0, 3.88 V + 80 mV steps.
const REG_VFLOOR: u8 = 0x16;
/// Input current limit, bits 5:0, 100 mA + 50 mA steps.
const REG_ILIMIT: u8 = 0x17;

const PC_500_MA: u8 = 0x08;
const FAST_1500_MA: u8 = 0x1c;
const FLOOR_4_36_V: u8 = 0x06;

/// `REG[0x17]=0x88` -> 0x88, only when it names the register asked for.
fn parse(text: &str, reg: u8) -> Option<u8> {
    let rest = text.trim().strip_prefix("REG[0x")?;
    let (addr, val) = rest.split_once("]=0x")?;
    if u8::from_str_radix(addr, 16).ok()? != reg {
        return None;
    }
    u8::from_str_radix(val, 16).ok()
}

/// The new register value when the limit is the driver's 500 mA, else None.
fn raised(ilimit: u8) -> Option<u8> {
    (ilimit & 0x3f == PC_500_MA).then_some((ilimit & 0xc0) | FAST_1500_MA)
}

fn read(reg: u8) -> Option<u8> {
    fs::write(AXP_REG, format!("{reg:02x}\n")).ok()?;
    parse(&fs::read_to_string(AXP_REG).ok()?, reg)
}

fn write(reg: u8, val: u8) -> bool {
    fs::write(AXP_REG, format!("{reg:02x}{val:02x}\n")).is_ok() && read(reg) == Some(val)
}

/// Keeps the voltage floor it replaced, to put it back when the cable goes.
#[derive(Default)]
pub struct Charge {
    old_floor: Option<u8>,
}

impl Charge {
    /// Call while a host is connected. True when the limit was just raised.
    pub fn raise(&mut self) -> bool {
        let Some(new) = read(REG_ILIMIT).and_then(raised) else {
            return false;
        };
        // The floor first: never the higher current without it.
        let Some(floor) = read(REG_VFLOOR) else {
            return false;
        };
        if floor & 0x0f < FLOOR_4_36_V {
            if !write(REG_VFLOOR, (floor & 0xf0) | FLOOR_4_36_V) {
                return false;
            }
            self.old_floor.get_or_insert(floor);
        }
        write(REG_ILIMIT, new)
    }

    /// Call when the cable is gone or the daemon stops.
    pub fn restore(&mut self) {
        if let Some(f) = self.old_floor.take() {
            write(REG_VFLOOR, f);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_only_the_register_asked_for() {
        assert_eq!(parse("REG[0x17]=0x88\n", 0x17), Some(0x88));
        assert_eq!(parse("REG[0x16]=0x1\n", 0x16), Some(0x01));
        assert_eq!(parse("REG[0x0]=0x39\n", 0x17), None);
        assert_eq!(parse("", 0x17), None);
    }

    #[test]
    fn replaces_only_500_ma_and_keeps_the_top_bits() {
        assert_eq!(raised(0x88), Some(0x9c));
        assert_eq!(raised(0x08), Some(0x1c));
        assert_eq!(raised(0xb0), None); // 2500 mA, a wall charger
        assert_eq!(raised(0x9c), None); // already raised
    }
}
