# 8. Board, layout and fabrication

## Board

| Item | Value |
|---|---|
| Size | 97.6 × 45.5 mm, 1.6 mm FR-4 |
| Layers | 4: F.Cu (parts, signals), In1 (solid GND plane), In2 (3V3 plane), B.Cu (signals, GND pour) |
| Parts | top side only. The bottom faces the panel and has foam only (silk: "PANEL SIDE: foam only, no parts") |
| Finish | ENIG (flat pads for the 0.4 mm and 0.5 mm parts) |
| Slot | 1.4 × 16.0 mm, non-plated, for the panel ribbon |
| Mounting | 4 × M2 (2.2 mm holes) onto the enclosure standoffs, M2 × 4 screws |

The board sits behind the panel with its parts facing the cover. KiCad's front view is the view from the cover.

## Mechanical parts

<!-- gen:parts Mechanical -->
| Ref | Value | Footprint | MPN | LCSC | JLC | Position X, Z, rot |
|---|---|---|---|---|---|---|
| H1 | M2 | `MountingHole_2.2mm_M2` |  |  |  | 2.4, 3.3, 0° |
| H2 | M2 | `MountingHole_2.2mm_M2` |  |  |  | 41.0, 3.3, 0° |
| H3 | M2 | `MountingHole_2.2mm_M2` |  |  |  | 77.0, 3.3, 0° |
| H4 | M2 | `MountingHole_2.2mm_M2` |  |  |  | 92.0, 42.0, 0° |
| FID1 | Fiducial | `Fiducial_1mm_Mask2mm` |  |  |  | 21.0, 2.5, 0° |
| FID2 | Fiducial | `Fiducial_1mm_Mask2mm` |  |  |  | 21.0, 43.0, 0° |
| FID3 | Fiducial | `Fiducial_1mm_Mask2mm` |  |  |  | 84.0, 35.6, 0° |
<!-- /gen -->

## Test points

All on the top side, 1.0 mm pads, in a 3 × 6 grid at the front end of the board, each labelled on the silk.

<!-- gen:testpoints -->
| TP | Net | Position X, Z |
|---|---|---|
| TP1 | `VBUS` | 6.5, 41.0 |
| TP2 | `VSYS` | 11.5, 41.0 |
| TP3 | `VBAT` | 16.5, 41.0 |
| TP4 | `3V3` | 6.5, 35.5 |
| TP5 | `3V3_EPD` | 11.5, 35.5 |
| TP6 | `GND` | 16.5, 35.5 |
| TP7 | `USB_DP` | 6.5, 30.0 |
| TP8 | `USB_DN` | 11.5, 30.0 |
| TP9 | `UART_TX` | 16.5, 30.0 |
| TP10 | `UART_RX` | 6.5, 24.5 |
| TP11 | `ESP_EN` | 11.5, 24.5 |
| TP12 | `BTN_BOOT` | 16.5, 24.5 |
| TP13 | `I2C_SDA` | 6.5, 19.0 |
| TP14 | `I2C_SCL` | 11.5, 19.0 |
| TP15 | `CHG_INT` | 16.5, 19.0 |
| TP16 | `EPD_BUSY` | 6.5, 13.5 |
| TP17 | `BAT_P` | 11.5, 13.5 |
| TP18 | `GND` | 16.5, 13.5 |
<!-- /gen -->

## Design rules (net classes)

| Class | Track | Clearance | Via (pad / drill) | Nets |
|---|---|---|---|---|
| Default | 0.20 mm | 0.15 mm | 0.5 / 0.3 mm | signals |
| Power | 0.25 mm | 0.15 mm | 0.6 / 0.3 mm | `VBUS`, `VSYS`, `VBAT`, `BAT_P`, `BAT_NEG`, `FET_D`, `GND`, `3V3`, `3V3_MCU`, `3V3_EPD`, `BUCK_SW`, `EPD_SW`, `EPD_RESE`, `EPD_PUMP` |
| USB | 0.25 mm | 0.15 mm | 0.5 / 0.3 mm | `USB_DP`, `USB_DN` |

The smallest drill is 0.3 mm on purpose. JLC's 0.25 mm via option adds required extras that doubled the PCB price.

## Keepouts

| Keepout | Layers | Blocks |
|---|---|---|
| ESP32 antenna (from Espressif's footprint) | all copper | tracks, vias, pads, pours |
| Under the ESP32 module | F.Cu | tracks (vias allowed, via-in-pad on its GND pads) |
| Panel slot | all | tracks and pours within 0.45 mm of the slot |
| Board edge | all | a 0.4 mm band |
| Mounting holes | all | 2.3 mm radius |
| Fiducials | all | 1.3 mm radius |

## How the board is generated

Everything is scripted in `hardware/pcb/`:

```mermaid
flowchart LR
  D["design.py"] --> S["gen_sch.py: schematic + symbols"]
  D --> P["gen_pcb.py: outline, parts, planes, keepouts, silk"]
  P --> PR["preroute.py: locked buck routing"]
  PR --> F["fanout.py: GND/3V3 vias"]
  F --> R["route.py: Freerouting + ses_import.py"]
  R --> PO["pour on F/B"] --> C["check.py: DRC"]
  C --> X["export_fab.py: gerbers, drill, BOM, CPL"]
  D --> G["gen_docs.py: tables in these docs"]
```

- **Full rebuild:** `./fullrun.sh` runs everything from `gen_sch.py` to the DRC. It re-routes the whole board, so the copper changes every time.
- **Finished by hand after Freerouting:** the last full route (with the headlights and buttons) left two connections open: `HL1_R` (R14 to J6 pin 2) and `SENS_ALERT` (U3 pin 5). A small grid router added them, then `cleanup.py`, `silk_place.py` and DRC ran as usual. Those two tracks, and the J6 pin-label silk, live only in `munink.kicad_pcb`. A full rebuild gives different routing and may need the same touch-up.
- **Hand-soldered pads:** J1 (USB), J6 (headlights), J7 (rear button) and J8 (spare button) are left out of the JLC BOM and CPL. Solder the wires from the parts side and trim them flush on the panel side.
- **Symbol UUIDs:** `gen_sch.py` reuses the symbol UUIDs in `sym_uuids.json`, so regenerating the schematic doesn't break the board's links to it.
- **Fab files only:** after any board edit, run `python3 export_fab.py`, then `python3 gen_docs.py`.

## Fabrication files

| File | Purpose |
|---|---|
| `fab/munink-gerbers.zip` | gerbers and drill files, upload to JLC |
| `fab/munink-BOM-JLC.csv` | BOM with LCSC numbers, one line per part number |
| `fab/munink-CPL-JLC.csv` | placement for top-side parts |
| `lcsc.py` | LCSC part picks keyed by value, with notes on substitutes |
| `docs/schematic.pdf` | schematic plus parts list, searchable; rebuild with `python3 make_pdfs.py` |
| `docs/assy.pdf` | top assembly drawing, assembly notes, BOM and placement, searchable; same script |

## JLCPCB order settings (rev A)

**PCB**

| Option | Setting | Why |
|---|---|---|
| Layers / thickness | 4, 1.6 mm, FR-4 TG135 | |
| Delivery format | Panel by JLCPCB, 1 column × 2 rows, V-cut, 5 mm rails on the left and right | Standard assembly needs at least 70 × 70 mm; the board is 45.5 mm tall |
| Surface finish | ENIG, 1 µ" | flat pads for the fine-pitch parts |
| Via covering | Epoxy filled and capped (needs horizontal electroless plating) | via-in-pad under the ESP32 module |
| Min via hole | 0.3 mm (0.4/0.45 mm) | the 0.25 mm option adds 4-wire testing and TG155 |
| Confirm production file | Yes | check the panel and the V-cut next to the module |
| Mark on PCB | Remove mark | |

**Assembly**

| Option | Setting | Why |
|---|---|---|
| Assembly type | Standard, top side | 0.4 mm BGA (BQ25180) and LGA parts |
| Edge rails / fiducials | Added by JLCPCB | |
| Confirm parts placement | Yes | catch rotation and offset errors |
| Depanel before delivery | Yes | the V-cut runs along the ESP32 module's edge |
| Remark | ask them to align U5 to its pads, flush with the board edge | JLC's 3D model sits about 2 to 3 mm off |

**Cost:** for 5 panels (10 boards), all assembled, the quote was about $339 before shipping. Parts were about $141, feeder loading about $53 and X-ray about $25.

## Panelization note

The V-cut between the two boards in each panel runs along the long edge where the ESP32 module's antenna end sits. Let JLC depanel. If you snap boards by hand, bend away from the module side.

## Known DRC exceptions

- `lib_footprint_issues`: footprints differ from the installed KiCad library versions. Cosmetic.
- `silk_edge_clearance`: six silk items within 0.2 mm of the edge. JLC clips silk at the edge.
