"""
munink main board: one source of truth for parts, pins, nets and placement.

Placement is in enclosure coordinates (see hardware/cad/munink_bus.py):
  X = along the bus, 0 at the front bumper; Z = height, 0 at the wheel bottoms.
The board sits behind the panel, parts facing the cover. KiCad's front side
(F.Cu) is the side facing the cover, so the KiCad view is the view from the
cover: kx = 140 - X, ky = 70 - Z.
"""

KX0, KY0 = 140.0, 70.0


def k(x, z):
    return KX0 - x, KY0 - z


# Board outline (enclosure coords): between the screw posts, floor to roof
BOARD_X0, BOARD_X1 = 25.0, 122.6
BOARD_Z0, BOARD_Z1 = 9.0, 54.5
# Slot for the panel ribbon, just past the panel's rear end
SLOT_X0, SLOT_X1 = 109.5, 110.9
SLOT_Z0, SLOT_Z1 = 27.35, 43.35
MOUNT_HOLES = [(27.4, 12.3), (66.0, 12.3), (102.0, 12.3), (117.0, 51.0)]

FP = {
    "R0402": "Resistor_SMD:R_0402_1005Metric",
    "R0603": "Resistor_SMD:R_0603_1608Metric",
    "R0805": "Resistor_SMD:R_0805_2012Metric",
    "C0402": "Capacitor_SMD:C_0402_1005Metric",
    "C0603": "Capacitor_SMD:C_0603_1608Metric",
    "C0805": "Capacitor_SMD:C_0805_2012Metric",
    "TP": "TestPoint:TestPoint_Pad_D1.0mm",
}

PARTS = []


def part(ref, value, fp, pins, at, mpn="", names=None, label=None, group="", dnp=False):
    """pins: {pad: net} (net None = not connected). at: (X, Z, rot)."""
    PARTS.append(dict(ref=ref, value=value, fp=FP.get(fp, fp), pins=pins, at=at, mpn=mpn,
                      names=names or {}, label=label, group=group, dnp=dnp))


def two(ref, value, fp, a, b, at, mpn="", group="", label=None):
    part(ref, value, fp, {"1": a, "2": b}, at, mpn, group=group, label=label)


# ---------------------------------------------------------------- USB input
G = "USB input"
part("J1", "USB wires (TH)", "Connector_PinHeader_2.54mm:PinHeader_1x04_P2.54mm_Vertical",
     {"1": "VBUS", "2": "USB_DN", "3": "USB_DP", "4": "GND"}, (79.0, 12.3, 90),
     names={"1": "VBUS", "2": "D-", "3": "D+", "4": "GND"}, label="USB  V D- D+ G", group=G)
part("J2", "USB wires (JST PH4)", "Connector_JST:JST_PH_B4B-PH-SM4-TB_1x04-1MP_P2.00mm_Vertical",
     {"1": "VBUS", "2": "USB_DN", "3": "USB_DP", "4": "GND", "MP": None}, (91.0, 14.6, 0),
     mpn="B4B-PH-SM4-TB(LF)(SN)", names={"1": "VBUS", "2": "D-", "3": "D+", "4": "GND", "MP": "MP"},
     label="USB  V D- D+ G", group=G)
part("D1", "USBLC6-2SC6", "Package_TO_SOT_SMD:SOT-23-6",
     {"1": "USB_DP", "2": "GND", "3": "USB_DN", "4": "USB_DN", "5": "VBUS", "6": "USB_DP"},
     (88.0, 22.5, 0), mpn="USBLC6-2SC6",
     names={"1": "IO1", "2": "GND", "3": "IO2", "4": "IO2", "5": "VBUS", "6": "IO1"}, group=G)

# ---------------------------------------------------------------- Charger
G = "Charger"
part("U1", "BQ25180", "munink:TI_DSBGA-8_YBG_P0.4mm",
     {"A1": "CHG_INT", "A2": "VBUS", "B1": "I2C_SCL", "B2": "VSYS",
      "C1": "I2C_SDA", "C2": "VBAT", "D1": "CHG_TS", "D2": "GND"},
     (80.0, 24.0, 90), mpn="BQ25180YBGR",
     names={"A1": "~{INT}", "A2": "IN", "B1": "SCL", "B2": "SYS", "C1": "SDA", "C2": "BAT",
            "D1": "TS/~{MR}", "D2": "GND"}, group=G)
two("C1", "1u 25V", "C0603", "VBUS", "GND", (83.0, 21.4, 0), group=G)
two("C2", "10u 10V", "C0603", "VSYS", "GND", (83.6, 24.2, 90), group=G)
two("C3", "1u 10V", "C0402", "VBAT", "GND", (83.0, 27.2, 0), group=G)
two("RT1", "NTC 10k B3435", "R0402", "CHG_TS", "GND", (77.6, 26.6, 90),
    mpn="NCP15XH103F03RC", group=G)
# SW2 is the user button (bench copy of the rear button on J7): the charger times presses on
# TS/MR and raises CHG_INT; a long press resets or ships the board even if the firmware is hung.
part("SW2", "BTN", "Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A", {"1": "CHG_TS", "2": "GND"},
     (47.5, 29.0, 0), mpn="TS-1187A-B-A-B", label="BTN", group=G)
two("R1", "10k", "R0402", "CHG_INT", "3V3", (77.2, 21.4, 0), group=G)

# ---------------------------------------------------------------- Battery
G = "Battery"
part("J3", "LiPo (JST PH2)", "Connector_JST:JST_PH_B2B-PH-SM4-TB_1x02-1MP_P2.00mm_Vertical",
     {"1": "BAT_P", "2": "BAT_NEG", "MP": None}, (56.0, 14.6, 0), mpn="B2B-PH-SM4-TB(LF)(SN)",
     names={"1": "+", "2": "-", "MP": "MP"}, label="BATT", group=G)
part("U4", "DW01A", "Package_TO_SOT_SMD:SOT-23-6",
     {"1": "DSG_GATE", "2": "DW01_CS", "3": "CHG_GATE", "4": None, "5": "DW01_VCC", "6": "BAT_NEG"},
     (50.0, 23.5, 0), mpn="DW01A",
     names={"1": "OD", "2": "CS", "3": "OC", "4": "TD", "5": "VCC", "6": "GND"}, group=G)
part("Q1", "FS8205A", "Package_SO:TSSOP-8_4.4x3mm_P0.65mm",
     {"1": "FET_D", "2": "BAT_NEG", "3": "BAT_NEG", "4": "DSG_GATE", "5": "CHG_GATE",
      "6": "GND", "7": "GND", "8": "FET_D"}, (57.5, 23.5, 0), mpn="FS8205A",
     names={"1": "D", "2": "S1", "3": "S1", "4": "G1", "5": "G2", "6": "S2", "7": "S2", "8": "D"},
     group=G)
two("R2", "100", "R0402", "BAT_P", "DW01_VCC", (46.0, 23.5, 90), group=G)
two("C4", "100n", "C0402", "DW01_VCC", "BAT_NEG", (53.5, 27.0, 0), group=G)
two("R3", "1k", "R0402", "DW01_CS", "GND", (50.0, 20.5, 0), group=G)
two("JP1", "0R (I_BAT)", "R0805", "BAT_P", "VBAT", (63.0, 22.0, 90), label="I_BAT", group=G)
part("U3", "MAX17048", "Package_DFN_QFN:DFN-8-1EP_2x2mm_P0.5mm_EP0.7x1.3mm",
     {"1": "GND", "2": "VBAT", "3": "VBAT", "4": "GND", "5": "SENS_ALERT", "6": "GND",
      "7": "I2C_SCL", "8": "I2C_SDA", "9": "GND"}, (65.5, 27.5, 0), mpn="MAX17048G+T10",
     names={"1": "CTG", "2": "CELL", "3": "VDD", "4": "GND", "5": "~{ALRT}", "6": "QSTRT",
            "7": "SCL", "8": "SDA", "9": "EP"}, group=G)
two("C5", "100n", "C0402", "VBAT", "GND", (62.5, 27.5, 90), group=G)

# ---------------------------------------------------------------- 3.3 V buck
G = "3V3 buck"
part("U2", "TPS62840DLC", "Package_DFN_QFN:Texas_VSON-HR-8_1.5x2mm_P0.5mm",
     {"1": "GND", "2": "VSYS", "3": "GND", "4": "VSYS", "5": "BUCK_VSET", "6": "GND",
      "7": "BUCK_SW", "8": "3V3"}, (93.0, 26.5, 180), mpn="TPS62840DLCR",
     names={"1": "GND", "2": "VIN", "3": "MODE", "4": "EN", "5": "VSET", "6": "STOP",
            "7": "SW", "8": "VOS"}, group=G)
two("C6", "4u7 10V", "C0603", "VSYS", "GND", (89.8, 26.5, 90), group=G)
two("L1", "2u2", "Inductor_SMD:L_Murata_DFE201610P", "BUCK_SW", "3V3", (96.6, 26.5, 270),
    mpn="DFE201610E-2R2M", group=G)
two("C7", "10u 6V3", "C0603", "3V3", "GND", (99.3, 26.5, 90), group=G)
two("R4", "267k 1%", "R0402", "BUCK_VSET", "GND", (93.0, 29.5, 0), group=G)

# ---------------------------------------------------------------- MCU
G = "MCU"
esp = {"1": "GND", "2": "GND", "3": "3V3_MCU", "4": None, "5": "SENS_ALERT", "6": "EPD_PWR_EN",
       "7": None, "8": "ESP_EN", "9": "BTN2", "10": "LED_B", "11": "GND", "12": "ACC_INT1",
       "13": "CHG_INT", "14": "GND", "15": "I2C_SDA", "16": "I2C_SCL", "17": "USB_DN",
       "18": "USB_DP", "19": "LED_R", "20": "LED_G", "21": None, "22": "ESP_IO8", "23": "BTN_BOOT",
       "24": "EPD_MOSI", "25": "EPD_SCK", "26": "EPD_CS", "27": "EPD_DC", "28": "EPD_RST",
       "29": "EPD_BUSY", "30": "UART_RX", "31": "UART_TX", "32": None, "33": None, "34": None,
       "35": None}
esp.update({str(n): "GND" for n in range(36, 54)})
esp_names = {"1": "GND", "2": "GND", "3": "3V3", "4": "NC", "5": "IO2", "6": "IO3", "7": "NC",
             "8": "EN", "9": "IO4", "10": "IO5", "11": "GND", "12": "IO0", "13": "IO1",
             "14": "GND", "15": "IO6", "16": "IO7", "17": "IO12/D-", "18": "IO13/D+",
             "19": "IO14", "20": "IO15", "21": "NC", "22": "IO8", "23": "IO9", "24": "IO18",
             "25": "IO19", "26": "IO20", "27": "IO21", "28": "IO22", "29": "IO23",
             "30": "RXD0", "31": "TXD0", "32": "NC", "33": "NC", "34": "NC", "35": "NC"}
esp_names.update({str(n): "GND" for n in range(36, 54)})
part("U5", "ESP32-C6-MINI-1-N4", "Espressif:ESP32-C6-MINI-1", esp, (114.3, 15.8, 90),
     mpn="ESP32-C6-MINI-1-N4", names=esp_names, group=G)
two("C8", "10u 6V3", "C0603", "3V3_MCU", "GND", (103.5, 21.0, 90), group=G)
two("C9", "100n", "C0402", "3V3_MCU", "GND", (103.5, 18.0, 90), group=G)
two("R5", "10k", "R0402", "3V3_MCU", "ESP_EN", (101.5, 25.0, 0), group=G)
two("C10", "1u", "C0402", "ESP_EN", "GND", (101.5, 23.0, 0), group=G)
two("R6", "10k", "R0402", "3V3_MCU", "BTN_BOOT", (98.5, 23.0, 0), group=G)
two("R7", "10k", "R0402", "3V3_MCU", "ESP_IO8", (98.5, 21.0, 0), group=G)
part("SW1", "BOOT", "Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A", {"1": "BTN_BOOT", "2": "GND"},
     (47.5, 37.5, 0), mpn="TS-1187A-B-A-B", label="BOOT", group=G)
two("JP2", "0R (I_MCU)", "R0805", "3V3", "3V3_MCU", (104.0, 26.5, 90), label="I_MCU", group=G)
two("R8", "4k7", "R0402", "I2C_SDA", "3V3", (74.0, 36.0, 90), group=G)
two("R9", "4k7", "R0402", "I2C_SCL", "3V3", (75.5, 36.0, 90), group=G)
two("R10", "10k", "R0402", "SENS_ALERT", "3V3", (77.0, 36.0, 90), group=G)

# ---------------------------------------------------------------- Sensors
G = "Sensors"
two("JP3", "0R (I_SENS)", "R0805", "3V3", "3V3_SENS", (81.0, 36.5, 90), label="I_SENS", group=G)
# SA0 (pin 3) to VDD: its internal pull-up can't be disabled, so tying it to GND costs ~150 uA.
# Address is 0x19.
part("U6", "LIS2DW12", "Package_LGA:LGA-12_2x2mm_P0.5mm",
     {"1": "I2C_SCL", "2": "3V3_SENS", "3": "3V3_SENS", "4": "I2C_SDA", "5": "GND", "6": "GND",
      "7": "GND", "8": "GND", "9": "3V3_SENS", "10": "3V3_SENS", "11": None, "12": "ACC_INT1"},
     (78.0, 43.0, 0), mpn="LIS2DW12TR",
     names={"1": "SCL", "2": "CS", "3": "SA0", "4": "SDA", "5": "NC", "6": "GND", "7": "RES",
            "8": "GND", "9": "VDD", "10": "VDD_IO", "11": "INT2", "12": "INT1"}, group=G)
two("C11", "100n", "C0402", "3V3_SENS", "GND", (81.0, 43.0, 90), group=G)
two("C12", "100n", "C0402", "3V3_SENS", "GND", (78.0, 46.0, 0), group=G)
part("U7", "TMP1075", "Package_SO:VSSOP-8_3.0x3.0mm_P0.65mm",
     {"1": "I2C_SDA", "2": "I2C_SCL", "3": "SENS_ALERT", "4": "GND", "5": "GND", "6": "GND",
      "7": "GND", "8": "3V3_SENS"}, (64.0, 44.0, 0), mpn="TMP1075DGKR",
     names={"1": "SDA", "2": "SCL", "3": "ALERT", "4": "GND", "5": "A2", "6": "A1", "7": "A0",
            "8": "V+"}, group=G)
two("C13", "100n", "C0402", "3V3_SENS", "GND", (64.0, 48.0, 0), group=G)

# ---------------------------------------------------------------- E-paper
G = "E-paper"
part("U8", "TPS22917DBVR", "Package_TO_SOT_SMD:SOT-23-6",
     {"1": "3V3", "2": "GND", "3": "EPD_PWR_EN", "4": None, "5": "3V3_EPD", "6": "3V3_EPD"},
     (96.0, 36.0, 0), mpn="TPS22917DBVR",
     names={"1": "VIN", "2": "GND", "3": "ON", "4": "CT", "5": "QOD", "6": "VOUT"}, group=G)
two("R11", "100k", "R0402", "EPD_PWR_EN", "GND", (96.0, 32.5, 0), group=G)
two("C14", "1u", "C0402", "3V3", "GND", (92.5, 36.0, 90), group=G)
two("C15", "4u7 25V", "C0805", "3V3_EPD", "GND", (100.0, 36.0, 90), group=G)
two("C16", "1u 25V", "C0603", "3V3_EPD", "GND", (103.0, 36.0, 90), group=G)
# Panel FPC pin map, from the GDEY029T94 spec (section 5) and its reference circuit (section 12).
# Pin 4 is NC, VGH/VGL are on 21/23, VSH2 is on 5, VPP is left open.
PANEL = ["NC", "GDR", "RESE", "NC", "VSH2", "TSCL", "TSDA", "BS1", "BUSY", "RES#", "D/C#", "CS#",
         "SCL", "SDA", "VDDIO", "VCI", "VSS", "VDD", "VPP", "VSH1", "VGH", "VSL", "VGL", "VCOM"]
PANEL_NET = {"NC": None, "GDR": "EPD_GDR", "RESE": "EPD_RESE", "VSH2": "EPD_VSH2", "TSCL": None,
             "TSDA": None, "BS1": "GND", "BUSY": "EPD_BUSY", "RES#": "EPD_RST", "D/C#": "EPD_DC",
             "CS#": "EPD_CS", "SCL": "EPD_SCK", "SDA": "EPD_MOSI", "VDDIO": "3V3_EPD", "VCI": "3V3_EPD",
             "VSS": "GND", "VDD": "EPD_VDD", "VPP": None, "VSH1": "EPD_VSH1", "VGH": "EPD_VGH",
             "VSL": "EPD_VSL", "VGL": "EPD_VGL", "VCOM": "EPD_VCOM"}
# The connector is symmetric, so which pad a panel pin lands on depends only on the ribbon.
# Spec drawing (display side view) has pin 1 at the top with the ribbon on the left; in the bus the
# ribbon is at the rear, so the panel is rotated 180 deg and pin 1 is at the bottom (low Z), which is
# connector pad 1. The S-bend through the slot keeps the contact side (display side) facing the
# board, so J5 must be a bottom-contact connector.
PANEL_PIN1_ON_PAD24 = False
fpc, fpc_names = {"MP": None}, {"MP": "MP"}
for i, nm in enumerate(PANEL):
    pad = str(24 - i) if PANEL_PIN1_ON_PAD24 else str(i + 1)
    fpc[pad] = PANEL_NET[nm]
    fpc_names[pad] = f"{i + 1}:{nm}"
# Front (ribbon side) of the connector must sit >= 3.7 mm past the slot so the 6.2 mm stiffener
# lies flat: slot far edge 110.9 + 1 mm bend + 2.7 mm of stiffener outside the connector.
part("J5", "Panel FPC 24p 0.5mm (bottom contact)", "Connector_FFC-FPC:Hirose_FH12-24S-0.5SH_1x24-1MP_P0.50mm_Horizontal",
     fpc, (119.1, 35.9, 90), mpn="FH12-24S-0.5SH(55)", names=fpc_names, label="PANEL", group=G)
# Boost: below the connector, next to GDR/RESE (pins 2, 3)
part("Q2", "AO3400A", "Package_TO_SOT_SMD:SOT-23", {"1": "EPD_GDR", "2": "EPD_RESE", "3": "EPD_SW"},
     (119.3, 24.75, 0), mpn="AO3400A", names={"1": "G", "2": "S", "3": "D"}, group=G)
two("L2", "47u 0.5A", "Inductor_SMD:L_Cenker_CKCS3015", "3V3_EPD", "EPD_SW", (112.0, 24.7, 0),
    mpn="CKCS3015-47uH", group=G)
two("R12", "1M", "R0402", "EPD_GDR", "GND", (114.9, 24.75, 90), group=G)
two("R13", "2R2 1%", "R0603", "EPD_RESE", "GND", (116.4, 24.75, 90), group=G)
two("C17", "4u7 25V", "C0805", "EPD_SW", "EPD_PUMP", (105.3, 30.0, 90), group=G)
# MBR0530 in SOD-123: pad 1 = cathode, pad 2 = anode
part("D2", "MBR0530", "Diode_SMD:D_SOD-123", {"1": "EPD_VGH", "2": "EPD_SW"}, (107.8, 30.5, 90),
     mpn="MBR0530T1G", names={"1": "K", "2": "A"}, group=G)
part("D3", "MBR0530", "Diode_SMD:D_SOD-123", {"1": "EPD_PUMP", "2": "EPD_VGL"}, (107.8, 36.4, 90),
     mpn="MBR0530T1G", names={"1": "K", "2": "A"}, group=G)
part("D4", "MBR0530", "Diode_SMD:D_SOD-123", {"1": "GND", "2": "EPD_PUMP"}, (105.3, 36.4, 90),
     mpn="MBR0530T1G", names={"1": "K", "2": "A"}, group=G)
# Panel rail caps, all 1u/25V per the reference circuit
for i, (net, x, z) in enumerate([
        ("EPD_VDD", 112.4, 46.6), ("EPD_VSH1", 114.4, 46.6), ("EPD_VGH", 116.4, 46.6),
        ("EPD_VSL", 118.4, 46.6), ("EPD_VGL", 120.4, 46.6), ("EPD_VCOM", 121.6, 50.5),
        ("EPD_VSH2", 104.6, 41.8)]):
    two(f"C{18 + i}", "1u 25V", "C0603", net, "GND", (x, z, 90), group=G)

# ---------------------------------------------------------------- Headlights and buttons
# Two through-hole 3 mm common-anode RGB LEDs in the bus's headlights, wired to J6 at the front
# edge; both show the same color. Each LED has its own resistors so neither hogs the current.
# The rear button (beside the USB-C) wires to J7, in parallel with SW2 on TS/MR. J8 is a spare
# second button on IO4 (wake-capable), unpopulated by default.
G = "Headlights and buttons"
HL = ["3V3", "HL1_R", "HL1_G", "HL1_B", "3V3", "HL2_R", "HL2_G", "HL2_B"]
part("J6", "Headlights (wires)", "Connector_PinHeader_2.54mm:PinHeader_1x08_P2.54mm_Vertical",
     {str(i + 1): n for i, n in enumerate(HL)}, (27.0, 35.0, 0),
     names={str(i + 1): n for i, n in enumerate(["A1", "R1", "G1", "B1", "A2", "R2", "G2", "B2"])},
     label="HEADLIGHTS", group=G)
for i, (led, col, val) in enumerate([(1, "R", "470"), (1, "G", "220"), (1, "B", "100"),
                                     (2, "R", "470"), (2, "G", "220"), (2, "B", "100")]):
    two(f"R{14 + i}", val, "R0402", f"LED_{col}", f"HL{led}_{col}", (31.0 + 2.0 * i, 17.5, 90), group=G)
part("J7", "Button (wires)", "Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical",
     {"1": "CHG_TS", "2": "GND"}, (104.6, 51.5, 270), names={"1": "BTN", "2": "GND"},
     label="BTN", group=G)
part("J8", "Button 2 (wires, spare)", "Connector_PinHeader_2.54mm:PinHeader_1x02_P2.54mm_Vertical",
     {"1": "BTN2", "2": "GND"}, (98.0, 51.5, 270), names={"1": "BTN2", "2": "GND"},
     label="BTN2", group=G)
two("R20", "10k", "R0402", "3V3", "BTN2", (95.0, 51.5, 0), group=G)

# ---------------------------------------------------------------- Test points
G = "Test points"
TPS = ["VBUS", "VSYS", "VBAT", "3V3", "3V3_EPD", "GND",
       "USB_DP", "USB_DN", "UART_TX", "UART_RX", "ESP_EN", "BTN_BOOT",
       "I2C_SDA", "I2C_SCL", "CHG_INT", "EPD_BUSY", "BAT_P", "GND"]
for i, net in enumerate(TPS):
    col, row = i % 3, i // 3
    part(f"TP{i + 1}", net, "TP", {"1": net}, (31.5 + col * 5.0, 50.0 - row * 5.5, 0),
         label=net, group=G)

# ---------------------------------------------------------------- Mechanical
for i, (x, z) in enumerate(MOUNT_HOLES):
    part(f"H{i + 1}", "M2", "MountingHole:MountingHole_2.2mm_M2", {}, (x, z, 0), group="Mechanical")
for i, (x, z) in enumerate([(46.0, 11.5), (46.0, 52.0), (109.0, 44.6)]):
    part(f"FID{i + 1}", "Fiducial", "Fiducial:Fiducial_1mm_Mask2mm", {}, (x, z, 0), group="Mechanical")


# ---------------------------------------------------------------- Net classes
POWER_NETS = {"VBUS", "VSYS", "VBAT", "BAT_P", "BAT_NEG", "FET_D", "GND", "3V3", "3V3_MCU",
              "3V3_EPD", "BUCK_SW", "EPD_SW", "EPD_RESE", "EPD_PUMP"}


def nets():
    out = {}
    for p in PARTS:
        for pad, net in p["pins"].items():
            if net:
                out.setdefault(net, []).append((p["ref"], pad))
    return out


if __name__ == "__main__":
    n = nets()
    for net in sorted(n):
        flag = "  <-- single pin" if len(n[net]) < 2 else ""
        print(f"{net:12s} {len(n[net]):3d}{flag}")
    print(len(PARTS), "parts")
