# SPDX-License-Identifier: CERN-OHL-P-2.0
# Copyright (c) 2026 Dean Electronics
"""Single source of truth for the DeanFlux DF1 board: parts, nets, LCSC numbers.

Every part: ref, symbol lib_id, value, footprint, lcsc, pin->net map, block (for
schematic grouping), dnp flag.  Pins not listed are marked no-connect.
"""

PARTS = []


def part(ref, sym, value, fp, lcsc, pins, block, dnp=False, desc=""):
    PARTS.append(dict(ref=ref, sym=sym, value=value, fp=fp, lcsc=lcsc,
                      pins={str(k): v for k, v in pins.items()}, block=block,
                      dnp=dnp, desc=desc))


# ---------------------------------------------------------------- footprints
R0402 = "Resistor_SMD:R_0402_1005Metric"
C0402 = "Capacitor_SMD:C_0402_1005Metric"
C0603 = "Capacitor_SMD:C_0603_1608Metric"
C0805 = "Capacitor_SMD:C_0805_2012Metric"

# ---------------------------------------------------------------- LCSC parts
LCSC = {
    "10k": "C25744", "1k": "C11702", "4.7k": "C25900", "100k": "C25741", "2.2k": "C25879",
    "47k": "C25792", "22R": "C25092", "33R": "C25105",
    "100nF": "C1525", "15pF": "C1548", "1uF": "C52923", "10nF": "C15195",
    "4.7uF_0402": "C23733", "10uF_0603": "C19702", "22uF_0603": "C59461",
    "10uF_0805": "C15850", "22uF_0805": "C45783", "100uF_1206": "C15008",
}


def R(ref, val, a, b, block, dnp=False):
    part(ref, "Device:R", val.replace("R", "Ω") if val.endswith("R") else val,
         R0402, LCSC[val], {1: a, 2: b}, block, dnp)


def C(ref, val, a, b, block, size="0402", dnp=False):
    fp = {"0402": C0402, "0603": C0603, "0805": C0805,
          "1206": "Capacitor_SMD:C_1206_3216Metric"}[size]
    key = val if val in LCSC else "%s_%s" % (val, size)
    part(ref, "Device:C", val, fp, LCSC[key], {1: a, 2: b}, block, dnp)


# ================================================================= POWER
part("J1", "Connector_Generic:Conn_01x04", "Floppy power (Berg)",
     "deanflux:TE_171826-4_1x04_P2.50mm_Horizontal", "C590635",
     {1: "+5V_IN", 2: "GND", 3: "GND", 4: None}, "power",
     desc="TE 171826-4, pin1 +5V, pin4 +12V unused")
# Polyfuse + TVS: a cable plugged in wrong (12 V on the 5 V pin) makes D1
# conduct and F1 trip instead of feeding 12 V to the board indefinitely.
part("F1", "Device:Polyfuse", "1.1A/33V", "Fuse:Fuse_1812_4532Metric", "C269134",
     {1: "+5V_IN", 2: "+5V"}, "power")
part("D1", "Diode:SMAJ5.0A", "SMAJ5.0A", "Diode_SMD:D_SMA", "C2925443",
     {1: "+5V", 2: "GND"}, "power")
C("C1", "22uF", "+5V", "GND", "power", "0805")
C("C2", "100nF", "+5V", "GND", "power")
part("U2", "Regulator_Linear:AMS1117-3.3", "AMS1117-3.3",
     "Package_TO_SOT_SMD:SOT-223-3_TabPin2", "C6186",
     {1: "GND", 2: "+3V3", 3: "+5V"}, "power")
C("C3", "10uF", "+5V", "GND", "power", "0805")
C("C4", "22uF", "+3V3", "GND", "power", "0805")
# AMS1117 needs a solid tantalum output capacitor for stability (datasheet)
part("C40", "Device:C_Polarized", "100uF 6.3V tant", "Capacitor_Tantalum_SMD:CP_EIA-3528-21_Kemet-B",
     "C16133", {1: "+3V3", 2: "GND"}, "power")
C("C5", "100nF", "+3V3", "GND", "power")
part("D2", "Device:LED", "PWR/ACT red", "LED_SMD:LED_0603_1608Metric", "C2286",
     {1: "GND", 2: "LED_A"}, "power")          # LED: 1=K 2=A
R("R11", "1k", "LED_ACT", "LED_A", "power")
R("R12", "100k", "+5V", "VSENSE", "power")
R("R13", "47k", "VSENSE", "GND", "power")
C("C33", "100nF", "VSENSE", "GND", "power")

# ================================================================= MCU
mcu = {
    # power
    5: "+3V3", 15: "+3V3", 24: "+3V3", 29: "+3V3", 41: "+3V3", 50: "+3V3",
    60: "+3V3", 76: "+3V3",
    10: "+1V1", 32: "+1V1", 51: "+1V1",
    59: "+3V3", 68: "+3V3", 69: "+3V3",
    61: "VREG_AVDD", 62: "GND", 63: "VREG_LX", 64: "+3V3", 65: "+1V1",
    81: "GND",
    30: "XIN", 31: "XOUT", 33: "SWCLK", 34: "SWDIO", 35: "RUN",
    66: "USB_DM", 67: "USB_DP",
    70: "QSPI_SD3", 71: "QSPI_SCLK", 72: "QSPI_SD0", 73: "QSPI_SD2",
    74: "QSPI_SD1", 75: "QSPI_SS",
    # GPIO0/1: USB VBUS switch
    77: "VBUS_EN", 78: "VBUS_FLG",
    # GPIO4..19: floppy bus (MCU side, after buffers)
    1: "M_PIN2_IN", 2: "M_PIN2_OUT", 3: "M_INDEX", 4: "M_SEL0",
    6: "M_SEL1", 7: "M_SEL2", 8: "M_MOTOR", 9: "M_DIR",
    11: "M_STEP", 12: "M_WDATA", 13: "M_WGATE", 14: "M_TRK00",
    16: "M_WPT", 17: "M_RDATA", 18: "M_SIDE", 19: "M_PIN34",
    # GPIO34..39 UI, GPIO40 ADC, GPIO47 PSRAM CS
    43: "OLED_SDA", 44: "OLED_SCL", 45: "ROT_A", 46: "ROT_B", 47: "ROT_SW",
    48: "LED_ACT", 49: "VSENSE", 58: "PSRAM_CS",
    # GPIO2/3/20/21: drive-select jumpers J7 (D0, D1, M0, M1; jumper = 0 V)
    79: "JMP_D0", 80: "JMP_D1", 20: "JMP_M0", 21: "JMP_M1",
    # GPIO22: bus pin 6 (DS3) through the spare LVC14 gate
    22: "M_SEL3",
    # GPIO24/25: UART1 TX/RX on test pads (debug console)
    25: "DBG_TX", 26: "DBG_RX",
    # GPIO26..31: microSD.  SPI1 = CLK 26 / CMD(TX) 27 / DAT0(RX) 28, DAT3 = CS;
    # DAT0..DAT3 consecutive (28..31) for a later 4-bit PIO SDIO driver.
    27: "SD_CLK_M", 28: "SD_CMD", 36: "SD_DAT0", 37: "SD_DAT1", 38: "SD_DAT2", 39: "SD_DAT3",
    # GPIO32: SD card power, active low (P-FET Q7)
    40: "SD_PWR_N",
}
part("U1", "MCU_RaspberryPi:RP2354B", "RP2354B",
     "Package_DFN_QFN:QFN-80-1EP_10x10mm_P0.4mm_EP3.4x3.4mm_ThermalVias",
     "C39843328", mcu, "mcu")
for i, n in enumerate([5, 15, 24, 29, 41, 50, 60, 76]):
    C("C%d" % (10 + i), "100nF", "+3V3", "GND", "mcu")
for i in range(3):
    C("C%d" % (18 + i), "100nF", "+1V1", "GND", "mcu")
C("C21", "4.7uF", "+3V3", "GND", "mcu")            # VREG_VIN
R("R1", "33R", "+3V3", "VREG_AVDD", "mcu")
C("C22", "4.7uF", "VREG_AVDD", "GND", "mcu")
# the inductor Raspberry Pi specifies for the RP2350 core regulator
part("L1", "Device:L", "3.3uH AOTA-B201610S", "Inductor_SMD:L_Abracon_AOTA-B201610S",
     "C42411119", {1: "VREG_LX", 2: "+1V1"}, "mcu")
C("C23", "4.7uF", "+1V1", "GND", "mcu")
C("C24", "100nF", "+3V3", "GND", "mcu")            # ADC_AVDD
C("C25", "100nF", "+3V3", "GND", "mcu")            # USB_OTP_VDD
C("C26", "100nF", "+3V3", "GND", "mcu")            # QSPI_IOVDD
C("C27", "10uF", "+3V3", "GND", "mcu", "0603")
part("Y1", "Device:Crystal_GND24", "12MHz ABM8-272-T3",
     "Crystal:Crystal_SMD_3225-4Pin_3.2x2.5mm", "C20625731",
     {1: "XIN", 2: "GND", 3: "XO_X", 4: "GND"}, "mcu")
C("C28", "15pF", "XIN", "GND", "mcu")
C("C29", "15pF", "XO_X", "GND", "mcu")
R("R2", "1k", "XOUT", "XO_X", "mcu")
R("R3", "10k", "+3V3", "RUN", "mcu")
part("SW2", "Switch:SW_Push", "RESET", "Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A",
     "C318884", {1: "RUN", 2: "GND"}, "mcu")
R("R4", "1k", "QSPI_SS", "BOOT_SW", "mcu")
part("SW1", "Switch:SW_Push", "BOOTSEL", "Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A",
     "C318884", {1: "BOOT_SW", 2: "GND"}, "mcu")
part("J5", "Connector_Generic:Conn_01x03", "SWD",
     "Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Horizontal", "C492411",
     {1: "SWCLK", 2: "GND", 3: "SWDIO"}, "mcu")
# Optional PSRAM (not assembled)
# AP Memory APS6404L-3SQN-SN: 64 Mbit (8 MB) QSPI PSRAM, 3.3 V, SOP-8 (C3028887).
# Pin-compatible alternatives: APS6404L-3SQR-SN, Espressif ESP-PSRAM64H.
part("U9", "Memory_RAM:APS6404L-3SQRx-SN", "APS6404L-3SQN-SN (DNP)",
     "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm", "C3028887",
     {1: "PSRAM_CS", 2: "QSPI_SD1", 3: "QSPI_SD2", 4: "GND", 5: "QSPI_SD0",
      6: "QSPI_SCLK", 7: "QSPI_SD3", 8: "+3V3"}, "mcu", dnp=True)
R("R14", "10k", "+3V3", "PSRAM_CS", "mcu", dnp=True)
C("C34", "100nF", "+3V3", "GND", "mcu", dnp=True)

# ================================================================= USB HOST
part("J2", "Connector:USB_A", "USB-A host", "Connector_USB:USB_A_Molex_67643_Horizontal",
     "C2798029", {1: "VBUS", 2: "USB_DN_C", 3: "USB_DP_C", 4: "GND", "SH": "GND"}, "usb")
# 22R (JLC Basic) instead of the reference 27R (Extended only): the difference
# is irrelevant at USB full speed
R("R5", "22R", "USB_DM", "USB_DN_C", "usb")
R("R6", "22R", "USB_DP", "USB_DP_C", "usb")
part("U5", "Power_Protection:USBLC6-2SC6", "USBLC6-2SC6",
     "Package_TO_SOT_SMD:SOT-23-6", "C2827654",
     {1: "USB_DP_C", 6: "USB_DP_C", 3: "USB_DN_C", 4: "USB_DN_C", 2: "GND", 5: "VBUS"}, "usb")
part("U4", "Power_Management:AP2171W", "AP2171WG-7", "Package_TO_SOT_SMD:SOT-23-5",
     "C110466", {1: "VBUS", 2: "GND", 3: "VBUS_FLG", 4: "VBUS_EN", 5: "+5V"}, "usb")
R("R7", "100k", "VBUS_EN", "GND", "usb")
R("R8", "10k", "+3V3", "VBUS_FLG", "usb")
C("C30", "1uF", "+5V", "GND", "usb")
C("C31", "22uF", "VBUS", "GND", "usb", "0805")
C("C32", "22uF", "VBUS", "GND", "usb", "0805")
C("C41", "100uF", "VBUS", "GND", "usb", "1206")       # USB host bulk capacitance

# ================================================================= UI
part("J3", "Connector_Generic:Conn_01x04", "OLED (GND VCC SCL SDA)",
     "Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Horizontal", "C492412",
     {1: "GND", 2: "+3V3", 3: "OLED_SCL", 4: "OLED_SDA"}, "ui")
R("R9", "4.7k", "+3V3", "OLED_SCL", "ui")
R("R10", "4.7k", "+3V3", "OLED_SDA", "ui")
# Rotary encoder with push switch, PCB mounted, shaft parallel to the board
# 6.5 mm above it, M7 bushing through the bezel.  Filter per Bourns
# application note: 10k pull-up at the contact, 10k + 10nF to the MCU.
part("SW3", "Device:RotaryEncoder_Switch", "PEC09-2320F-S0015",
     "Rotary_Encoder:RotaryEncoder_Bourns_Horizontal_PEC09-2xxxF-Sxxxx", "C22402590",
     {"A": "ENC_A", "B": "ENC_B", "C": "GND", "S1": "ENC_SW", "S2": "GND"}, "ui")
for k, (raw, out) in enumerate((("ENC_A", "ROT_A"), ("ENC_B", "ROT_B"), ("ENC_SW", "ROT_SW"))):
    R("R%d" % (40 + 2 * k), "10k", "+3V3", raw, "ui")
    R("R%d" % (41 + 2 * k), "10k", raw, out, "ui")
    C("C%d" % (37 + k), "10nF", out, "GND", "ui")

# ================================================================= FLOPPY BUS
bus = {2: "FD_PIN2", 4: None, 6: "FD_SEL3", 8: "FD_INDEX", 10: "FD_SEL0",
       12: "FD_SEL1", 14: "FD_SEL2", 16: "FD_MOTOR", 18: "FD_DIR",
       20: "FD_STEP", 22: "FD_WDATA", 24: "FD_WGATE", 26: "FD_TRK00",
       28: "FD_WPT", 30: "FD_RDATA", 32: "FD_SIDE", 34: "FD_PIN34"}
for odd in range(1, 34, 2):
    bus[odd] = "GND"
part("J6", "Connector_Generic:Conn_02x17_Odd_Even", "Floppy bus 34p",
     "Connector_IDC:IDC-Header_2x17_P2.54mm_Horizontal", "C79866", bus, "bus")

# Inputs: 1k termination to +5V, then SN74LVC14A (5V tolerant inputs, 3V3 out)
INPUTS = [("PIN2", "PIN2_IN"), ("SEL0", "SEL0"), ("SEL1", "SEL1"), ("SEL2", "SEL2"),
          ("MOTOR", "MOTOR"), ("DIR", "DIR"), ("STEP", "STEP"), ("WDATA", "WDATA"),
          ("WGATE", "WGATE"), ("SIDE", "SIDE"), ("SEL3", "SEL3")]
# 2.2k termination (lighter load on Amiga CIA outputs, still fine for PC
# open-collector hosts).  JP1 (bridged by default) feeds all ten resistors;
# cut it to run without termination, e.g. as second drive on a terminated bus.
part("JP1", "Jumper:SolderJumper_2_Bridged", "TERM",
     "Jumper:SolderJumper-2_P1.3mm_Bridged_RoundedPad1.0x1.5mm", "",
     {1: "+5V", 2: "TERM5V"}, "bus")
def term_ref(i):
    return "R%d" % (20 + i) if i < 10 else "R46"          # R30.. are taken by the outputs


for i, (b, m) in enumerate(INPUTS):
    R(term_ref(i), "2.2k", "TERM5V", "FD_" + b, "bus")
# 74HC14 gate pins: (in, out) per unit
GATES = [(1, 2), (3, 4), (5, 6), (9, 8), (11, 10), (13, 12)]
for u, chunk in (("U6", INPUTS[0:6]), ("U7", INPUTS[6:11])):
    pm = {7: "GND", 14: "+3V3"}
    for g, (inp, outp) in enumerate(GATES):
        if g < len(chunk):
            b, m = chunk[g]
            pm[inp] = "FD_" + b
            pm[outp] = "M_" + m
        else:
            pm[inp] = "GND"
            pm[outp] = None
    part(u, "74xx:74HC14", "SN74LVC14APW", "Package_SO:TSSOP-14_4.4x5mm_P0.65mm",
         "C7663", pm, "bus")
C("C35", "100nF", "+3V3", "GND", "bus")
C("C36", "100nF", "+3V3", "GND", "bus")

# Outputs: BSS138K open drain (RDS(on) <= 2.5 ohm guaranteed at VGS = 1.8 V,
# 58 pF).  4.7k gate pull-down: strong enough to hold the FET off through
# reset despite RP2350 erratum E9 (pad leakage with weak pull-downs).
OUTPUTS = [("PIN2_OUT", "PIN2"), ("INDEX", "INDEX"), ("TRK00", "TRK00"),
           ("WPT", "WPT"), ("RDATA", "RDATA"), ("PIN34", "PIN34")]
for i, (m, b) in enumerate(OUTPUTS):
    part("Q%d" % (i + 1), "Transistor_FET:BSS138", "BSS138K",
         "Package_TO_SOT_SMD:SOT-23", "C255592",
         {1: "M_" + m, 2: "GND", 3: "FD_" + b}, "bus")
    R("R%d" % (30 + i), "4.7k", "M_" + m, "GND", "bus")


# ================================================================= DRIVE SELECT JUMPERS
# Right-angle 2x4 header at the rear edge; the pins reach through the rear
# wall so jumpers can be set with the drive installed.  Each pair = GPIO
# (internal pull-up) + GND; a jumper reads as 1.
#   M1 M0: 00 = everything from DEANFLUX.CFG, 01 = PC, 10 = Shugart, 11 = Amiga
#   D1 D0: drive DS0..DS3 (bus pins 10, 12, 14, 6)
part("J7", "Connector_Generic:Conn_02x04_Odd_Even", "DRIVE SELECT",
     "Connector_PinHeader_2.54mm:PinHeader_2x04_P2.54mm_Horizontal", "C492432",
     {1: "JMP_D0", 2: "GND", 3: "JMP_D1", 4: "GND", 5: "JMP_M0", 6: "GND",
      7: "JMP_M1", 8: "GND"}, "ui")

# ================================================================= microSD
# Internal image library: hinged (flip-top, latching) socket, card power
# switched by a P-FET so a hung card can be power-cycled.  Pull-ups go to the
# switched rail so an unpowered card is never back-fed.
part("J8", "Connector:Micro_SD_Card", "microSD (hinged)",
     "Connector_Card:microSD_HC_Molex_47219-2001", "C164170",
     {1: "SD_DAT2", 2: "SD_DAT3", 3: "SD_CMD", 4: "SD_VDD", 5: "SD_CLK", 6: "GND",
      7: "SD_DAT0", 8: "SD_DAT1", "SH": "GND"}, "sd")
part("Q7", "Transistor_FET:AO3401A", "AO3401A", "Package_TO_SOT_SMD:SOT-23", "C15127",
     {1: "SD_GATE", 2: "+3V3", 3: "SD_VDD"}, "sd")
R("R50", "100k", "+3V3", "SD_GATE", "sd")          # card off during reset/boot
R("R51", "1k", "SD_PWR_N", "SD_GATE", "sd")        # slows the turn-on edge
C("C42", "10uF", "SD_VDD", "GND", "sd", "0805")
C("C43", "100nF", "SD_VDD", "GND", "sd")
for k, n in enumerate(("SD_CMD", "SD_DAT0", "SD_DAT1", "SD_DAT2", "SD_DAT3")):
    R("R%d" % (52 + k), "10k", "SD_VDD", n, "sd")
R("R57", "22R", "SD_CLK_M", "SD_CLK", "sd")         # clock series termination

# ================================================================= TEST PADS
TESTPOINTS = [("TP1", "+5V"), ("TP2", "+3V3"), ("TP3", "+1V1"), ("TP4", "GND"),
              ("TP5", "VBUS"), ("TP6", "M_RDATA"), ("TP7", "M_WDATA"), ("TP8", "M_WGATE"),
              ("TP9", "M_STEP"), ("TP10", "M_INDEX"), ("TP11", "DBG_TX"), ("TP12", "DBG_RX"),
              ("TP13", "GND")]
for ref, n in TESTPOINTS:
    part(ref, "Connector:TestPoint", n, "TestPoint:TestPoint_Pad_D1.5mm", "", {1: n}, "power")

# ================================================================= MECHANICAL
for i in range(4):
    part("H%d" % (i + 1), "Mechanical:MountingHole", "M3", "MountingHole:MountingHole_3.2mm_M3",
         "", {}, "power")


def nets():
    out = {}
    for p in PARTS:
        for pin, n in p["pins"].items():
            if n:
                out.setdefault(n, []).append((p["ref"], pin))
    return out


if __name__ == "__main__":
    ns = nets()
    for n in sorted(ns):
        print("%-12s %s" % (n, ns[n]))
    single = [n for n in ns if len(ns[n]) < 2]
    print("PARTS", len(PARTS), "NETS", len(ns), "single-pin nets:", single)
