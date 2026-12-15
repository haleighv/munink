"""LCSC / JLCPCB part picks, keyed by the part's value string in design.py.

Each entry: (LCSC number, MPN that LCSC number is, JLC class, note).
B = Basic (no setup fee), E = Extended (about $3 setup per line).
Stock moves daily: re-check in the JLC BOM tool at upload.
"""
LCSC = {
    # ICs and modules
    "BQ25180":            ("C3682423", "BQ25180YBGR", "E", ""),
    "TPS62840DLC":        ("C2071859", "TPS62840DLCR", "E", "stock has gone to 0 before"),
    "MAX17048":           ("C2682616", "MAX17048G+T10", "E", ""),
    "ESP32-C6-MINI-1-N4": ("C5736265", "ESP32-C6-MINI-1-N4", "E", "often 0 at JLC: pre-order"),
    "LIS2DW12":           ("C189624", "LIS2DW12TR", "E", "Standard PCBA only"),
    "TMP1075":            ("C2864807", "TMP1075DGKR", "E", ""),
    "TPS22917DBVR":       ("C2681320", "TPS22917DBVR", "E", ""),
    "USBLC6-2SC6":        ("C7519", "USBLC6-2SC6", "E", ""),
    "DW01A":              ("C351410", "DW01A", "E", "PUOLOP"),
    "FS8205A":            ("C5148694", "8205A", "E", "HXY TSSOP-8, same pinout; C14212 was out of stock"),
    "AO3400A":            ("C20917", "AO3400A", "B", ""),
    "MBR0530":            ("C8598", "B5819W SL", "B", "40 V SOD-123 Schottky, replaces MBR0530"),
    # Connectors, switches, sensors
    "USB wires (JST PH4)":  ("C160354", "B4B-PH-SM4-TB(LF)(SN)", "E", ""),
    "LiPo (JST PH2)":       ("C160352", "B2B-PH-SM4-TB(LF)(SN)", "E", ""),
    "Panel FPC 24p 0.5mm (bottom contact)": ("C202112", "FH12-24S-0.5SH(55)", "E", "not FH12A (top contact)"),
    "BTN":                ("C318884", "TS-1187A-B-A-B", "B", ""),
    "BOOT":               ("C318884", "TS-1187A-B-A-B", "B", ""),
    "NTC 10k B3435":      ("C77131", "NCP15XH103F03RC", "E", ""),
    # Inductors
    "2u2":                ("C337891", "DFE201610E-2R2M=P2", "E", ""),
    "47u 0.5A":           ("C206272", "SLW3015S470MST", "E", "3x3 mm, 350 mA rated / 370 mA sat"),
    # Capacitors (Samsung, Basic)
    "1u 25V":             ("C15849", "CL10A105KB8NNNC", "B", "0603 50 V X5R"),
    "10u 10V":            ("C19702", "CL10A106KP8NNNC", "B", "0603 10 V X5R"),
    "10u 6V3":            ("C19702", "CL10A106KP8NNNC", "B", "0603 10 V X5R"),
    "4u7 10V":            ("C19666", "CL10A475KO8NNNC", "B", "0603 16 V X5R"),
    "4u7 25V":            ("C1779", "CL21A475KAQNNNE", "B", "0805 25 V X5R"),
    "1u 10V":             ("C52923", "CL05A105KA5NQNC", "B", "0402 25 V X5R"),
    "1u":                 ("C52923", "CL05A105KA5NQNC", "B", "0402 25 V X5R"),
    "100n":               ("C1525", "CL05B104KO5NNNC", "B", "0402 16 V X7R"),
    # Resistors (UNI-ROYAL 0402, Basic unless noted)
    "10k":                ("C25744", "0402WGF1002TCE", "B", ""),
    "4k7":                ("C25900", "0402WGF4701TCE", "B", ""),
    "100":                ("C25076", "0402WGF1000TCE", "B", ""),
    "220":                ("C25091", "0402WGF2200TCE", "B", ""),
    "470":                ("C25117", "0402WGF4700TCE", "B", ""),
    "1k":                 ("C11702", "0402WGF1001TCE", "B", ""),
    "100k":               ("C25741", "0402WGF1003TCE", "B", ""),
    "1M":                 ("C26083", "0402WGF1004TCE", "B", ""),
    "267k 1%":            ("C226380", "AC0402FR-07267KL", "E", "YAGEO; sets 3.3 V on the buck"),
    "2R2 1%":             ("C144672", "AC0603FR-072R2L", "E", "0603"),
    "0R (I_BAT)":         ("C17477", "0805W8F0000T5E", "B", ""),
    "0R (I_MCU)":         ("C17477", "0805W8F0000T5E", "B", ""),
    "0R (I_SENS)":        ("C17477", "0805W8F0000T5E", "B", ""),
}
