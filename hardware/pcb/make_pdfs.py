"""Build docs/schematic.pdf and docs/assy.pdf. Both have real (searchable) text.

schematic.pdf: the KiCad schematic, then a parts list (ref, value, MPN, LCSC).
assy.pdf:      top assembly drawing (F.Fab + outline, A3), assembly notes,
               then the placement and BOM tables.

Run from hardware/pcb:  python3 make_pdfs.py
Needs KiCad 7 (kicad-cli, pcbnew python), reportlab and pypdf.
"""
import csv
import os
import re
import subprocess
import sys
import tempfile

from pypdf import PdfReader, PdfWriter
from reportlab.lib import colors
from reportlab.lib.pagesizes import A3, A4, landscape
from reportlab.lib.styles import getSampleStyleSheet
from reportlab.lib.units import mm
from reportlab.platypus import (KeepTogether, PageBreak, Paragraph, SimpleDocTemplate, Spacer,
                                Table, TableStyle)

import design as D
from lcsc import LCSC

HERE = os.path.dirname(os.path.abspath(__file__))
os.chdir(HERE)
TMP = tempfile.mkdtemp(prefix="munink_pdf_")
REV = "A"
SS = getSampleStyleSheet()
H1, H2, BODY = SS["Heading1"], SS["Heading2"], SS["BodyText"]
SMALL = SS["BodyText"].clone("small", fontSize=8, leading=10)


def run(*cmd):
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)


def lcsc_for(p):
    lc, mpn, cls, note = LCSC.get(p["value"], ("", p["mpn"], "", ""))
    return lc, mpn or "", cls, note


def placed(p):
    return not p["ref"].startswith(("TP", "H", "FID")) and p["ref"] != "J1"


def grid(rows, widths, head=True, font=8):
    t = Table(rows, colWidths=widths, repeatRows=1 if head else 0)
    st = [("FONT", (0, 0), (-1, -1), "Helvetica", font),
          ("GRID", (0, 0), (-1, -1), 0.25, colors.grey),
          ("VALIGN", (0, 0), (-1, -1), "TOP")]
    if head:
        st += [("FONT", (0, 0), (-1, 0), "Helvetica-Bold", font),
               ("BACKGROUND", (0, 0), (-1, 0), colors.HexColor("#e8e8e8"))]
    t.setStyle(TableStyle(st))
    return t


def footer(title):
    def draw(c, doc):
        c.saveState()
        c.setFont("Helvetica", 7)
        c.drawString(doc.leftMargin, 8 * mm, f"munink main board rev {REV}  |  {title}")
        c.drawRightString(doc.pagesize[0] - doc.rightMargin, 8 * mm, f"page {doc.page}")
        c.restoreState()
    return draw


def parts_rows():
    rows = [["Ref", "Value", "MPN", "LCSC", "JLC", "Footprint", "Subsystem"]]
    for p in D.PARTS:
        if p["ref"].startswith(("TP", "H", "FID")):
            continue
        lc, mpn, cls, _ = lcsc_for(p)
        if p["ref"] == "J1":
            lc, cls = "hand-solder", ""
        rows.append([p["ref"], p["value"], mpn, lc, cls, p["fp"].split(":")[-1][:34], p["group"]])
    return rows


# ---------------------------------------------------------------- schematic
def schematic():
    sheet = os.path.join(TMP, "sheet.pdf")
    run("kicad-cli", "sch", "export", "pdf", "-o", sheet, "munink.kicad_sch")
    plist = os.path.join(TMP, "parts.pdf")
    doc = SimpleDocTemplate(plist, pagesize=landscape(A4), leftMargin=12 * mm, rightMargin=12 * mm,
                            topMargin=12 * mm, bottomMargin=14 * mm, title="munink schematic parts list")
    story = [Paragraph(f"munink main board rev {REV}: parts list", H1),
             Paragraph("Every part on the schematic, with the manufacturer part number and the LCSC "
                       "number used for JLCPCB assembly. Test points, mounting holes and fiducials are "
                       "listed in assy.pdf. Active-low pin names appear in the schematic search text "
                       "as ~{NAME}, for example TS/~{MR}.", BODY),
             Spacer(1, 4 * mm),
             grid(parts_rows(), [18 * mm, 42 * mm, 52 * mm, 24 * mm, 10 * mm, 70 * mm, 36 * mm])]
    doc.build(story, onFirstPage=footer("schematic parts list"), onLaterPages=footer("schematic parts list"))
    merge([sheet, plist], "docs/schematic.pdf", "munink main board rev A: schematic")


# ---------------------------------------------------------------- assembly
PLOT = r'''
import pcbnew, sys
b = pcbnew.LoadBoard(sys.argv[1])
P = lambda x, y: pcbnew.VECTOR2I(pcbnew.FromMM(x), pcbnew.FromMM(y))
# Fab outlines and labels for parts whose library footprints have none.
for f in b.GetFootprints():
    r = f.GetReference()
    pos = f.GetPosition()
    if r.startswith(("TP", "H")) or r == "U1":
        # TPs and holes already carry a Fab reference; they only lack an outline.
        if r.startswith(("TP", "H")):
            c = pcbnew.PCB_SHAPE(b); c.SetShape(pcbnew.SHAPE_T_CIRCLE)
            c.SetCenter(pos); c.SetEnd(pcbnew.VECTOR2I(pos.x + pcbnew.FromMM(0.6 if r.startswith("TP") else 1.1), pos.y))
            c.SetLayer(pcbnew.F_Fab); c.SetWidth(pcbnew.FromMM(0.1)); b.Add(c)
        if r != "U1":
            continue
        t = pcbnew.PCB_TEXT(b); t.SetText(r); t.SetLayer(pcbnew.F_Fab)
        off = 1.3 if r.startswith(("TP", "H")) else 1.4
        t.SetPosition(pcbnew.VECTOR2I(pos.x, pos.y + pcbnew.FromMM(off)))
        t.SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(0.6), pcbnew.FromMM(0.6)))
        t.SetTextThickness(pcbnew.FromMM(0.1)); b.Add(t)
tb = b.GetTitleBlock()
tb.SetTitle("munink main board: top assembly")
tb.SetRevision("A")
tb.SetComment(0, "Top side only. Reference designators on the Fab layer; pin 1 at the chamfered corner.")
tb.SetComment(1, "J1 is hand-soldered and not placed by the assembler. See the notes and tables that follow.")
pc = pcbnew.PLOT_CONTROLLER(b)
po = pc.GetPlotOptions()
po.SetOutputDirectory(sys.argv[2])
po.SetPlotFrameRef(False)  # the frame would scale with the board; a title strip is added later
po.SetAutoScale(True)
po.SetMirror(False)
po.SetPlotValue(False)
po.SetPlotReference(True)
po.SetBlackAndWhite(True)
po.SetDrillMarksType(pcbnew.DRILL_MARKS_NO_DRILL_SHAPE)
pc.SetLayer(pcbnew.F_Fab)
pc.OpenPlotfile("assy_top", pcbnew.PLOT_FORMAT_PDF, "Top assembly")
seq = pcbnew.LSEQ(); seq.push_back(pcbnew.F_Fab); seq.push_back(pcbnew.Edge_Cuts)
pc.PlotLayers(seq)
pc.ClosePlot()
'''

NOTES = [
    ("Board", [
        "97.6 x 45.5 mm, 1.6 mm FR-4, 4 layers, ENIG. All parts on the top side; the bottom faces the panel "
        "and carries foam only.",
        "Delivered as a 1 x 2 V-cut panel with 5 mm rails on the short sides. The V-cut runs along the edge "
        "where the ESP32 module's antenna sits: depanel by machine, or bend away from the module side.",
    ]),
    ("Placement checks (confirm at JLC parts review)", [
        "U5 ESP32-C6-MINI-1: antenna end flush with the board edge, pads aligned to the land pattern. "
        "JLC's 3D model is offset about 2 to 3 mm; place by pads, not by the model.",
        "U1 BQ25180 (DSBGA-8, 0.4 mm): ball A1 at the pin-1 mark. X-ray inspection required.",
        "U2, U3, U4, U6, U7, U8, Q1, D1: pin 1 at the chamfered corner of the Fab outline.",
        "D2, D3, D4 (B5819W): cathode band toward the pad marked K (VGH for D2, PUMP for D3, GND for D4).",
        "J5 FH12-24S-0.5SH(55): bottom-contact FPC connector, opening toward the ribbon slot, pad 1 at the "
        "low-Z end (silk \"1\").",
        "J2, J3: vertical JST PH headers; J3 pad 1 is battery + (silk \"+ -\").",
    ]),
    ("Hand assembly after delivery", [
        "J1 (0.1 inch header, USB wires): fit only if not using J2. Order V, D-, D+, G (silk).",
        "Battery: JST PH 2-pin, pin 1 = + (red), Adafruit convention. Check the lead colours of other brands "
        "before plugging in.",
        "Panel: ribbon through the slot in an S-bend, contacts toward the board, fully seated, then close "
        "the actuator.",
        "Mount with 4 x M2 x 4 mm screws onto the enclosure standoffs (H1 to H4).",
    ]),
    ("Measurement links", [
        "JP1 (I_BAT), JP2 (I_MCU), JP3 (I_SENS): 0 ohm 0805. Lift one end and put an ammeter across the "
        "pads to measure battery, MCU or sensor current. Refit for normal use.",
    ]),
]


def assembly():
    tmpbrd = os.path.join(TMP, "assy.kicad_pcb")
    with open("munink.kicad_pcb") as f, open(tmpbrd, "w") as g:
        # A3 landscape sheet for the drawing (the board file itself stays A4).
        g.write(re.sub(r'\(paper "[^"]*"\)', '(paper "A3")', f.read(), count=1))
    script = os.path.join(TMP, "plot.py")
    open(script, "w").write(PLOT)
    run(sys.executable, script, tmpbrd, TMP)
    drawing = os.path.join(TMP, "assy-assy_top.pdf")
    drawing = titled(drawing)

    # Placement from the JLC CPL, BOM data from design.py/lcsc.py.
    cpl = {r["Designator"]: r for r in csv.DictReader(open("fab/munink-CPL-JLC.csv"))}
    place = [["Ref", "Value", "MPN", "LCSC", "X (mm)", "Y (mm)", "Rot", "Side", "Placed by"]]
    for p in D.PARTS:
        if p["ref"].startswith("FID"):
            continue
        lc, mpn, _, _ = lcsc_for(p)
        c = cpl.get(p["ref"])
        x = c["Mid X"].replace("mm", "") if c else ""
        y = c["Mid Y"].replace("mm", "") if c else ""
        rot = c["Rotation"] if c else ""
        by = "JLC" if c else ("hand" if p["ref"] == "J1" else "not a part")
        if p["ref"].startswith(("TP", "H")):
            lc = mpn = ""
            x = y = rot = ""
            net = p["pins"].get("1") or ""
            mpn = f"test point: {net}" if p["ref"].startswith("TP") else "M2 mounting hole"
        place.append([p["ref"], p["value"], mpn, lc, x, y, rot, "top", by])

    bom = [["Qty", "Refs", "Value", "MPN", "LCSC", "JLC", "Note"]]
    for r in csv.DictReader(open("fab/munink-BOM-JLC.csv")):
        bom.append([r["Qty"], Paragraph(r["Designator"].replace(",", ", "), SMALL),
                    Paragraph(r["Comment"], SMALL), r["MPN"], r["LCSC Part #"], r["JLC class"],
                    Paragraph(r["Note"], SMALL)])

    tables = os.path.join(TMP, "tables.pdf")
    doc = SimpleDocTemplate(tables, pagesize=landscape(A3), leftMargin=15 * mm, rightMargin=15 * mm,
                            topMargin=15 * mm, bottomMargin=15 * mm, title="munink assembly notes")
    story = [Paragraph(f"munink main board rev {REV}: assembly notes", H1)]
    for head, items in NOTES:
        story.append(Paragraph(head, H2))
        story += [Paragraph("&bull; " + i, BODY) for i in items]
    story += [PageBreak(), Paragraph("Bill of materials (as ordered from JLCPCB)", H1),
              Paragraph("One line per LCSC part number. JLC class: B = Basic, E = Extended.", BODY),
              Spacer(1, 3 * mm),
              grid(bom, [12 * mm, 75 * mm, 55 * mm, 55 * mm, 22 * mm, 12 * mm, 160 * mm]),
              PageBreak(), Paragraph("Placement", H1),
              Paragraph("Positions are the part centres as sent to JLCPCB (board coordinates, mm, KiCad "
                        "origin; rotation in degrees). Test points and holes are listed for reference.",
                        BODY),
              Spacer(1, 3 * mm),
              grid(place, [16 * mm, 50 * mm, 70 * mm, 22 * mm, 20 * mm, 20 * mm, 14 * mm, 12 * mm, 22 * mm])]
    doc.build(story, onFirstPage=footer("assembly"), onLaterPages=footer("assembly"))
    merge([drawing, tables], "docs/assy.pdf", "munink main board rev A: assembly")


def titled(fn):
    """Put a title strip and notes on the plotted drawing page."""
    from reportlab.pdfgen import canvas
    page = PdfReader(fn).pages[0]
    w, h = float(page.mediabox.width), float(page.mediabox.height)
    ov = os.path.join(TMP, "overlay.pdf")
    c = canvas.Canvas(ov, pagesize=(w, h))
    c.setFont("Helvetica-Bold", 16)
    c.drawString(15 * mm, h - 15 * mm, f"munink main board rev {REV}: top assembly")
    c.setFont("Helvetica", 9)
    lines = ["View from the parts side (toward the enclosure cover). All parts on the top side; the bottom "
             "faces the panel and carries foam only.",
             "Fab layer: part outlines and reference designators; pin 1 is at the chamfered corner or notch. "
             "J1 is hand-soldered (not placed by the assembler).",
             "Notes, BOM and placement tables follow on the next pages. Board 97.6 x 45.5 mm, 1.6 mm, 4 layers."]
    for i, t in enumerate(lines):
        c.drawString(15 * mm, h - 22 * mm - i * 4.5 * mm, t)
    c.setFont("Helvetica", 8)
    c.drawRightString(w - 15 * mm, 10 * mm, f"munink main board rev {REV}  |  assembly  |  page 1")
    c.save()
    page.merge_page(PdfReader(ov).pages[0])
    out = os.path.join(TMP, "drawing_titled.pdf")
    wr = PdfWriter(); wr.add_page(page)
    with open(out, "wb") as f:
        wr.write(f)
    return out


def merge(parts, out, title):
    w = PdfWriter()
    for fn in parts:
        for page in PdfReader(fn).pages:
            w.add_page(page)
    w.add_metadata({"/Title": title, "/Author": "munink"})
    with open(out, "wb") as f:
        w.write(f)
    print("wrote", out, len(w.pages), "pages")


if __name__ == "__main__":
    schematic()
    assembly()
