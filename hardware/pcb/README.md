# munink main board (rev A)

A 4-layer board that replaces the protoboard. It mounts behind the e-paper panel on foam, which also holds the panel flat against the window. All parts sit on one side, facing the cover. The panel ribbon goes through a slot and plugs into an FPC connector on the parts side.

**Full design documentation, one file per subsystem:** [docs/README.md](docs/README.md).

Everything is generated from `design.py`. That one file holds the parts, pins, nets and placement. Don't edit the schematic or the board by hand and then regenerate: the scripts overwrite both.

| File | What |
|---|---|
| `design.py` | Parts, pin-to-net maps, placement in enclosure coordinates, board outline, slot, holes |
| `munink.kicad_sch` | Root schematic; one sheet per subsystem (`usb`, `charger`, `battery`, `buck`, `mcu`, `sensors`, `epaper`, `ui`, `testpoints` `.kicad_sch`) with KiCad library symbols |
| `schlib.py` | Reads KiCad's symbol libraries (from your KiCad install, or `KICAD_SYMBOL_DIR`) and writes them in KiCad 7 syntax |
| `schcheck.py` | Overlap check for the schematic: text against text, wires, bodies and pins. `gen_sch.py` output should report 0 |
| `munink.kicad_wks` | Title block in Arial |
| `munink.kicad_pcb` | Placed, routed and poured board (KiCad 7 format, opens in 8 and 9) |
| `make_pdfs.py` | Builds `docs/schematic.pdf` and `docs/assy.pdf` (searchable text) |
| `gen_docs.py` | Fills the part, pin and connection tables in `docs/*.md` from `design.py` and `lcsc.py` |
| `munink.pretty/` | Custom footprint: BQ25180 DSBGA (YBG0008, 0.4 mm pitch, per the datasheet land pattern) |
| `lib/Espressif.pretty/` | ESP32-C6-MINI-1 footprint from espressif/kicad-libraries (CC-BY-SA 4.0, see `lib/Espressif.LICENSE.md`) |
| `fab/` | JLCPCB files: `munink-gerbers.zip`, `munink-BOM-JLC.csv`, `munink-CPL-JLC.csv` |
| `docs/` | Schematic PDF and board renders |

## Board

- 97.6 x 45.5 mm, 4 layers, 1.6 mm. Stackup:
  - F.Cu: parts and signals.
  - In1: GND plane.
  - In2: 3V3 plane.
  - B.Cu: signals plus a GND pour.
- Rules (JLCPCB 4-layer):
  - 0.15 mm clearance; 0.2 mm signal traces; 0.3 mm power traces.
  - Vias 0.5/0.3 mm for signals and 0.6/0.3 mm for planes (0.3 mm min drill keeps JLC in the standard via tier).
- Coordinates: enclosure X and Z, as in `hardware/cad/munink_bus.py`. KiCad shows the board as seen from the cover: `kx = 140 - X`, `ky = 70 - Z`.
- Mounting: 4 x M2 x 4 self-tapping screws into printed standoffs on the display wall. The hole positions are in both `design.py` (`MOUNT_HOLES`) and `munink_bus.py` (`PCB_HOLES`); keep them in sync.

## What's on it

- **Power:**
  - USB in through hand-soldered wires (J1) or a JST PH4 (J2), with ESD protection (D1).
  - BQ25180 charger (U1); TPS62840 buck to 3.3 V (U2).
  - DW01A + FS8205A protection (U4, Q1); MAX17048 fuel gauge (U3).
- **MCU:** ESP32-C6-MINI-1 (U5). Its antenna overhangs nothing, and copper is kept clear under it on every layer.
- **Sensors:** LIS2DW12 accelerometer (U6) and TMP1075 temperature sensor (U7), on the shared I2C bus.
- **Panel:**
  - TPS22917 load switch (U8) gates the panel's 3V3.
  - The panel boost circuit and caps follow the GDEY029T94 spec's reference circuit (section 12): 47 µH, AO3400A (meets the Si1308EDL specs listed there), 1 MΩ gate pull-down, 2.2 Ω sense, MBR0530 x3, 1 µF/25 V on every rail.
  - The panel ribbon plugs into J5, a bottom-contact FPC connector.
- **Buttons:**
  - BOOT (SW1, GPIO9): setup mode, and download mode if held at reset.
  - BTN (SW2 on the board, plus the rear button wired to J7, both on the charger's TS/MR): press to wake, hold 2 to 3 s for off or mode, hold 10 s for ship mode; press 2 s or plug in USB to wake from ship mode. J8 is a spare second button on IO4.
- **Headlights:** two 3 mm RGB LEDs wired to J6 at the front edge, driven from IO14, IO15 and IO5 through R14 to R19. See `docs/10-headlights-buttons.md`.
- **Current jumpers:** 0 Ω resistors. Lift one and put a meter across its pads:
  - JP1 `I_BAT`: everything from the battery.
  - JP2 `I_MCU`: the module.
  - JP3 `I_SENS`: accelerometer and temperature sensor.
- **Test points:** 18 pads in a 5 mm grid, labeled by net, so a pogo-pin jig can reach them.

## I2C addresses

| Part | Address |
|---|---|
| LIS2DW12 | 0x19 (SA0 tied to VDD) |
| MAX17048 | 0x36 |
| TMP1075 | 0x48 |
| BQ25180 | 0x6A |

## GPIO map (ESP32-C6)

| GPIO | Net | Notes |
|---|---|---|
| 0 | ACC_INT1 | LP GPIO, wakes from deep sleep |
| 1 | CHG_INT | charger /INT, open drain |
| 2 | SENS_ALERT | fuel gauge /ALRT and TMP1075 ALERT, shared, open drain |
| 3 | EPD_PWR_EN | panel load switch, 100k pull-down |
| 6 / 7 | I2C_SDA / I2C_SCL | LP I2C pins |
| 8 | ESP_IO8 | strap, 10k pull-up |
| 9 | BTN_BOOT | strap, 10k pull-up, BOOT button |
| 12 / 13 | USB D- / D+ | USB Serial/JTAG: flashing and CLI |
| 16 / 17 | UART_TX / UART_RX | test pads only |
| 18-23 | EPD MOSI, SCK, CS, DC, RST, BUSY | |

## Firmware notes

- **Charger watchdog:** the BQ25180's I2C watchdog resets every charger register after 160 s without I2C traffic, which drops charge current back to 10 mA. Disable the watchdog at boot. Then set ICHG; 300 mA is code 57.
- **Charger ship mode:** writing 0b10 to EN_RST_SHIP (register 0x9) enters ship mode, waking on the button or on adapter insertion.
- **Panel power:** drive the EPD pins low or hi-Z before turning EPD_PWR_EN off, or the panel gets powered back through its I/O pins.
- **Accelerometer address:** 0x19. SA0 is tied to VDD because its internal pull-up can't be turned off; tied to GND it would draw about 150 uA.
- **Gauge and temp sensor:** put the MAX17048 in hibernate and the TMP1075 in shutdown or one-shot mode between readings to keep sleep current near 20 uA.

## Checked against the datasheets

- **BQ25180:** ball map and land pattern from the datasheet (0.4 mm pitch, 0.23 mm NSMD pads).
- **LIS2DW12:** pin numbering matches KiCad's `LGA-12_2x2mm_P0.5mm` (pins 1 to 4 down the left side, top view). CS and SA0 both go to VDD, so neither internal pull-up draws current.
- **ESP32-C6-MINI-1:** pin map matches Espressif's DevKitM-1 schematic (USB on 17/18, EN on 8). The antenna keepout from Espressif's footprint covers all four copper layers, and the antenna end sits on the board edge.
- **GDEY029T94:** pinout and reference circuit from the spec: pin 4 is NC, VSH2 is on 5, VGH and VGL are on 21 and 23, and VPP (19) is left open.
- **Ribbon:**
  - The spec drawing puts the contacts on the display side.
  - Pin 1 is at the top in the drawing; in the bus the panel is rotated 180°, so pin 1 sits at the bottom and lands on connector pad 1.
  - The S-bend through the slot keeps the contacts facing the board, so J5 must be bottom-contact.
  - The 6.2 mm stiffener sets the slot-to-connector distance: the connector opening is 3.75 mm past the slot.
  - The 14.4 mm tail leaves about 2 mm of slack.

- **TPS62840 (DLC):** pinout matches. R4 = 267 kΩ (E96) selects 3.3 V. The 4.7 µF input cap, 2.2 µH inductor and 10 µF output cap match the datasheet's typical application.
- **FH12-24S-0.5SH(55):** a bottom-contact part, per the Hirose catalog. It takes a 0.3 mm FPC (the panel tail is 0.3 ± 0.03 mm), wants at least 3.5 mm of exposed contacts and at least 4.5 mm of stiffener (the panel's is 6.2 mm), and its land pattern matches the KiCad footprint.

- **Battery:** J3 uses the Adafruit/SparkFun JST-PH convention: pad 1 is + (red), pad 2 is - (black), silk "+ -". Buy Adafruit cells, or check any other brand's lead order before plugging it in.
- **Ribbon bend:** the protoboard build already bends the ribbon this way.

## Before ordering: still to verify

1. **JLCPCB stock:** LCSC numbers are filled in from `lcsc.py` (merged to one line per LCSC number). Re-check stock in the JLC BOM tool at upload; the ESP32-C6-MINI-1-N4 and TPS62840 may need pre-ordering. D2 to D4 are B5819W (40 V Schottky, Basic) in place of MBR0530, same SOD-123 footprint.
2. **CPL rotations:** check JLCPCB's placement preview; SOT-23 and the module are the usual suspects.
3. **Via-in-pad under the module:** order tented vias; plugged vias (POFV) are optional.

## Regenerating

Needs KiCad 7 (its Python `pcbnew`), Java 17+, and the Freerouting 2.x jar.

```bash
export FREEROUTING_JAR=~/tools/freerouting-2.0.1.jar
./fullrun.sh 100           # schematic, board, pre-routes, fan-out, autoroute (+ retries), pours, DRC summary
python3 cleanup.py         # if DRC lists dangling tracks
python3 silk_place.py      # move reference designators clear of pads and other silk
python3 check.py           # DRC summary (silk and library warnings hidden)
python3 export_fab.py      # needs the gerbers/drill/pos first:
kicad-cli pcb export gerbers -l "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts" --subtract-soldermask -o fab/ munink.kicad_pcb
kicad-cli pcb export drill --format excellon --excellon-separate-th -o fab/ munink.kicad_pcb
kicad-cli pcb export pos --format csv --units mm --side front --use-drill-file-origin -o fab/munink-pos.csv munink.kicad_pcb
```

Scripts:
- `gen_sch.py`: writes the schematic and symbol library. All text is Arial; pin names and numbers are drawn as symbol text, because KiCad 7 always draws pin text in its stroke font. Active-low pins end in # (TrueType text drops overbars). Run `python3 schcheck.py` after any layout change.
- `gen_pcb.py`: writes the board: outline, parts, silk, planes and keepouts (including no top-layer tracks under the module).
- `preroute.py`: hand routes around the TPS62840, whose 0.5 mm pins the autorouter tangles.
- `cleanup.py`: removes short dangling pieces the router leaves on the hand routes.
- `fanout.py`: adds plane vias next to every GND and 3V3 pad.
- `route.py` and `ses_import.py`: run Freerouting and bring the result back. KiCad 7's own SES import needs the GUI, so `ses_import.py` replaces it.

Current state:
- DRC: 0 errors, 0 unconnected.
- Remaining warnings: only footprint silk clipped at the board edge, and "footprint differs from library" because the system libraries aren't in this project's table.
- The schematic netlist and the board pads match pin for pin.
