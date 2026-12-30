#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Regenerate the checked-in manual. Only documentation authors need ReportLab."""
from pathlib import Path
import re
from html import escape
from reportlab.lib import colors
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfgen.canvas import Canvas
from reportlab.platypus import Paragraph, Table, TableStyle

root = Path(__file__).resolve().parents[1]
version = (root / "VERSION").read_text().strip()
source = (root / "reference/EXT.md").read_text().strip().split("\n## ")
chapters = [s.split("\n", 1) for s in source[1:]]
out = root / "docs/EXT.pdf"
out.parent.mkdir(exist_ok=True)
w, h = A4
pad, width = 44, w - 88
ink, teal, muted, paper, line = "#132C42", "#006F67", "#466075", "#EFF5F6", "#CEDDE1"
c = Canvas(str(out), pagesize=A4, invariant=True, pageCompression=1)
c.setTitle("Linux EXT | Disk format and implementation reference")
c.setAuthor("Infiltrator Projects")


def label(x, y, content, size=10, colour=ink, font="Helvetica", right=False):
    c.setFillColor(colors.HexColor(colour))
    c.setFont(font, size)
    assert c.stringWidth(content, font, size) < (x if right else w-x)
    (c.drawRightString if right else c.drawString)(x, y, content)


def rect(x, y, dx, dy, colour):
    c.setFillColor(colors.HexColor(colour))
    c.rect(x, y, dx, dy, stroke=0, fill=1)


def frame(n, name):
    c.bookmarkPage(str(n))
    c.addOutlineEntry(name, str(n))
    label(pad, h-41, "INFILTRATOR PROJECTS    /    FILESYSTEMS", 9, teal, "Helvetica-Bold")
    label(w-pad, h-41, "EXT     /     " + version, 9, ink, "Helvetica-Bold", True)
    rect(pad, h-54, width, 1, teal)
    rect(pad, 46, width, .8, line)
    label(pad, 29, "LINUX EXT     /     DISK FORMAT AND IMPLEMENTATION", 8, muted, "Helvetica-Bold")
    label(w-pad, 29, f"{n+1:02}     /     {len(chapters)+1:02}", 9, teal, "Helvetica-Bold", True)


def para(text, size, header=False):
    text = escape(re.sub(r"\[([^]]+)\]\([^)]+\)", r"\1", text))
    text = re.sub(r"`([^`]+)`", r'<font name="Courier-Bold">\1</font>', text)
    return Paragraph(text, ParagraphStyle("text", fontName="Helvetica-Bold" if header else "Helvetica",
        fontSize=size, leading=size*1.35, textColor=colors.white if header else colors.HexColor(ink)))


def draw(item, y):
    _, height = item.wrap(width, h)
    item.drawOn(c, pad, y-height)
    return y-height-11


def strip(y, desc, parts):
    label(pad, y, desc, 8.4, teal, "Helvetica-Bold")
    for i, (a, b) in enumerate(parts):
        span = width/len(parts)
        x = pad + i*span
        rect(x, y-55, span-2, 44, [ink, teal, "#31566C", "#255060"][i%4])
        for text, offset, size, font in [(a, 29, 10.4, "Helvetica-Bold"), (b, 44, 9, "Helvetica")]:
            assert c.stringWidth(text, font, size) < span-12, text
            label(x+8, y-offset, text, size, "#FFFFFF", font)
    return y-74


frame(0, "Contents")
rect(pad, h-270, width, 192, ink)
rect(pad, h-270, 6, 192, "#19BEA4")
label(pad+23, h-122, "TECHNICAL REFERENCE     /     ORIGINAL EXTENDED FILE SYSTEM", 10, "#94E7DB", "Helvetica-Bold")
label(pad+21, h-192, "Linux EXT", 55, "#FFFFFF", "Helvetica-Bold")
label(pad+24, h-233, "Disk layout, file operations and recovery", 17, "#DAE7EC")
y = draw(para(source[0].split("\n", 1)[1].strip(), 12), h-295)
y = strip(y-9, "FORMAT AT A GLANCE", [("0x137D", "Signature"), ("1,024 bytes", "Block size"),
          ("64 bytes", "Inode size"), ("255 bytes", "Name limit")])
label(pad, y-7, "CONTENTS", 9, teal, "Helvetica-Bold")
for i, (title, _) in enumerate(chapters, 1):
    y -= 34
    rect(pad, y-8, width, .6, line)
    label(pad, y, title, 12, ink, "Helvetica-Bold")
    label(w-pad, y, f"{i+1:02}", 11, teal, "Helvetica-Bold", True)
    c.linkRect("", str(i), (pad, y-7, w-pad, y+16), relative=0, thickness=0)
assert y > 60
c.showPage()

figures = {
    1: ("LOGICAL LAYOUT    /    BLOCKS IN ASCENDING ORDER",
        [("Block 0", "Boot area"), ("Block 1", "Superblock"), ("Block 2 onward", "Inode table"), ("First data zone", "Data and lists")]),
    2: ("EXAMPLE    /    LOCATING INODE 17",
        [("16 earlier slots", "16 × 64 bytes"), ("Table offset", "1,024 bytes"), ("Absolute offset", "3,072 bytes"), ("Block 3", "First slot")]),
    3: ("EXAMPLE    /    FIRST TRIPLE-INDIRECT BLOCK, L = 65,801",
        [("Inode", "Zone word 11"), ("Level 1", "Index 0"), ("Level 2", "Index 0"), ("Level 3", "Index 0 to data")]),
    4: ("FREE BLOCK HEADER    /    BYTE OFFSETS",
        [("0 to 3", "Count"), ("4 to 1,019", "254 block numbers"), ("1,020 to 1,023", "Next header")]),
    5: ("DIRECTORY RECORD    /    BYTE OFFSETS",
        [("0 to 3", "Inode number"), ("4 to 5", "Record length"), ("6 to 7", "Name length"), ("8 onward", "Name and padding")]),
    6: ("16 MB EXAMPLE    /    INITIAL BLOCK ASSIGNMENTS",
        [("0 and 1", "Boot and superblock"), ("2 to 257", "Inode table"), ("258", "Root directory"), ("259 to 16,383", "Free blocks")]),
    7: ("EXPLICIT FREE-LIST RECOVERY    /    OPERATION ORDER",
        [("01   Inspect", "Prove ownership"), ("02   Reconstruct", "Stage candidate lists"), ("03   Repair", "Write and flush"), ("04   Verify", "Remount and check")])
}
for i, (title, body) in enumerate(chapters, 1):
    frame(i, title)
    label(pad, h-93, title, 24, ink, "Helvetica-Bold")
    y = strip(h-121, *figures[i])
    for block in body.strip().split("\n\n"):
        if not block.startswith("|"):
            y = draw(para(block, 11.2 if i not in (1, 2) else 10.5), y)
            continue
        rows = [[x.strip() for x in row.strip("|").split("|")] for row in block.splitlines()]
        del rows[1]
        data = [[para(cell, 9.0, j==0) for cell in row] for j, row in enumerate(rows)]
        widths = [48, 43, 111, width-202] if len(data[0]) == 4 else [68, 86, width-154]
        tab = Table(data, colWidths=widths)
        tab.setStyle(TableStyle([
            ("BACKGROUND", (0, 0), (-1, 0), colors.HexColor(teal)),
            ("ROWBACKGROUNDS", (0, 1), (-1, -1), [colors.HexColor(paper), colors.white]),
            ("VALIGN", (0, 0), (-1, -1), "MIDDLE"),
            ("TOPPADDING", (0, 0), (-1, -1), 4),
            ("BOTTOMPADDING", (0, 0), (-1, -1), 4),
            ("LINEBELOW", (0, -1), (-1, -1), .6, colors.HexColor(line))]))
        y = draw(tab, y)
    if i == 4:
        y = strip(y-18, "FREE INODE HEADER    /    BYTE OFFSETS",
                  [("0 to 3", "Count"), ("4 to 59", "14 inode numbers"), ("60 to 63", "Next header")])
        y = draw(para("For example, if a free header at inode 16 contains 13 entries numbered 15 down to 3, the first allocation returns inode 3. After inode 15 has been taken the array is empty. The next allocation returns inode 16 itself and advances to the next header.", 11.2), y)
    assert y >= 46, (title, y)
    c.showPage()
c.save()
