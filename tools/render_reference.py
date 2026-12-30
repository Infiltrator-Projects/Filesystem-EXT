#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the paginated PDF and attach the exact offline source kit."""
from hashlib import sha256
from html import escape
from io import BytesIO
from pathlib import Path
import re
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

from reportlab.lib import colors
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase.pdfdoc import (PDFArray, PDFDictionary, PDFName,
                                     PDFStream, PDFString)
from reportlab.pdfgen.canvas import Canvas
from reportlab.platypus import Paragraph, Table, TableStyle

root = Path(__file__).resolve().parents[1]
doc = (root / 'reference/EXT.md').read_text(encoding='utf-8')
chapters = [s.strip().split('\n', 1) for s in doc.split('\n## ')[1:]]
parts = re.findall(r'^\| ([^|]+) \| \[\d\d ', doc, re.M)
assert len(parts) == 7 and len(chapters) == 56
for n, (heading, body) in enumerate(chapters, 1):
    dest = re.sub('[^a-z0-9 -]', '', heading.lower()).replace(' ', '-')
    assert heading.startswith(f'{n:02} ') and f'[{heading}](#{dest})' in doc

# Only explicit inputs. Do not sweep the working tree for attachments.
def source_kit():
    data = {}
    def add(name, expected=None):
        path = root / name
        assert not path.is_symlink() and '..' not in Path(name).parts
        content = path.read_bytes()
        if expected and sha256(content).hexdigest() != expected:
            raise ValueError(f'Input changed since manifest: {name}')
        data[name] = content
    for manifest in ['docs/PROVIDER.sha256', 'reference/SOURCES.sha256']:
        add(manifest)
        for line in data[manifest].decode().splitlines():
            digest, path = line.split('  ', 1)
            add(path, digest)
    for path in ('LICENSE reference/EXT.md reference/SOURCES tests/README.md '
                 'tests/geometry.cpp tests/host.hpp tests/lifecycle.cpp tests/media.c '
                 'tests/media.sh tests/reader.cpp tests/sanitize.sh tests/handbook.cpp '
                 'tests/handbook.sh tests/linux/boot.sh tests/linux/diagnose.py '
                 'tests/linux/exchange.cpp tests/linux/init.c tests/linux/kernel.sh '
                 'tests/linux/tools.sh').split():
        add(path)
    data['OFFLINE.sha256'] = ''.join(
        f'{sha256(data[name]).hexdigest()}  {name}\n' for name in sorted(data)
    ).encode()
    out = BytesIO()
    with ZipFile(out, 'w') as z:
        for name in sorted(data):
            entry = ZipInfo(name)
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            z.writestr(entry, data[name], compress_type=ZIP_DEFLATED, compresslevel=9)
    return out.getvalue(), len(data)


def attach(canvas, name, data):
    doc = canvas._doc
    embedded = PDFStream(PDFDictionary({
        'Type': PDFName('EmbeddedFile'),
        'Params': PDFDictionary({'Size': len(data)})}), content=data,
        filters=[])
    spec = PDFDictionary({'Type': PDFName('Filespec'), 'F': PDFString(name),
                          'Desc': PDFString('EXT source, historical drivers and offline tests'),
                          'EF': PDFDictionary({'F': doc.Reference(embedded)})})
    names = PDFArray([PDFString(name), doc.Reference(spec)])
    doc.Catalog.Names = PDFDictionary({'EmbeddedFiles': PDFDictionary({'Names': names})})


zip_bytes, files = source_kit()
output = root / 'docs/EXT.pdf'
w, h = A4
pad = 41
width = w - 2*pad
ink, teal, muted, fog, rule = '#112E43', '#006F69', '#486478', '#EDF4F5', '#C8D9DF'
mint, amber, white, blue = '#6BE0C3', '#FFBB69', '#FFFFFF', '#285471'
bold, plain, mono = 'Helvetica-Bold', 'Helvetica', 'Courier'
c = Canvas(str(output), pagesize=A4, invariant=True, pageCompression=1, pdfVersion=(1, 6))
c.setTitle('Linux EXT | Implementation handbook')
c.setAuthor('Infiltrator Projects')
c.setSubject('Original Linux Extended File System (EXT1), i386 linked-list format')
attach(c, 'EXT-offline.zip', zip_bytes)


def rect(x, y, dx, dy, colour):
    c.setFillColor(colors.HexColor(colour))
    c.rect(x, y, dx, dy, stroke=0, fill=1)


def label(x, y, text, size=10, colour=ink, font=plain, right=False, bound=None):
    tw = c.stringWidth(text, font, size)
    assert tw <= (bound if bound else x if right else w-x)+0.1, (text, tw, bound)
    c.setFillColor(colors.HexColor(colour))
    c.setFont(font, size)
    (c.drawRightString if right else c.drawString)(x, y, text)


def jump(key, x, y, dx, dy):
    c.linkRect('', key, (x, y, x+dx, y+dy), thickness=0)


def frame(page, title, key):
    c.bookmarkPage(key)
    c.addOutlineEntry(title, key, 0)
    rect(pad, h-48, width, 1, teal)
    label(pad, h-36, 'INFILTRATOR PROJECTS    /    LINUX EXT', 9, teal, bold)
    part = 'CONTENTS' if page <= 3 else parts[(page-4)//8].upper()
    label(w-pad, h-36, part, 9, muted, bold, True)
    rect(pad, 43, width, 0.75, rule)
    label(pad, 26, 'CONTENTS', 8.4, teal, bold)
    jump('toc1', pad, 20, 55, 17)
    label(pad+73, 26, 'SUBJECT INDEX', 8.4, teal, bold)
    jump('ch56', pad+73, 20, 78, 17)
    label(w-pad, 26, f'{page:02}    /    {len(chapters)+3}', 9, ink, bold, True)


def cover():
    c.bookmarkPage('title')
    c.addOutlineEntry('Linux EXT', 'title')
    rect(0, 0, w, h, ink)
    rect(pad, h-57, width, 1.2, mint)
    label(pad, h-42, 'INFILTRATOR PROJECTS     /     FILESYSTEMS', 10, mint, bold)
    label(w-pad, h-42, 'ENGINEERING REFERENCE', 9, white, bold, True)
    label(pad-2, h-129, 'THE ORIGINAL EXTENDED FILE SYSTEM', 12, mint, bold)
    label(pad-4, h-210, 'Linux EXT', 78, white, bold)
    label(pad-1, h-258, 'Implementation handbook', 31, white, plain)
    label(pad, h-305, 'The i386 disk format, filesystem operations and recovery', 15, '#C3DAE2')
    label(pad, 436, 'INSIDE THE 16 KB SPECIMEN     /     CHAPTER 37', 10, amber, bold)
    jump('ch37', pad, 429, width, 22)
    labels = ['Boot','Super','Inodes','Root','Data A','Indirect','Data Z','Link','Folder d']+['Free']*6+['Head']
    for i, name in enumerate(labels):
        x, y = pad + i%8*width/8, 351-(i//8)*77
        bg = [blue]*3 + [teal]*6 + ['#223F54']*6 + ['#904B1A']
        rect(x, y, width/8-3, 73, bg[i])
        label(x+7, y+44, f'{i:02}', 18, white, bold)
        label(x+7, y+13, name, 9.3, white, plain)
    label(pad, 244, 'One tile represents one 1,024-byte block. The final free block carries the stack.', 11, '#D3E4EB')
    rect(pad, 174, width, 1, blue)
    label(pad, 145, 'OFFLINE EDITION', 10, mint, bold)
    label(pad, 117, '56 chapters with an attached source archive', 18, white, bold)
    label(pad, 94, 'Chapter 01 explains how to extract the provider, original drivers and tests.', 11.5, '#D3E4EB')
    label(pad, 44, 'OPEN CONTENTS   >', 10, amber, bold)
    jump('toc1', pad, 35, 140, 26)
    label(w-pad, 44, 'EXT1    /    0x137D    /    COMMON V2', 9.4, white, bold, True)
    c.showPage()


def contents(second):
    frame(2+second, 'Contents, '+('33 to 56' if second else '01 to 32'), 'toc'+str(second+1))
    label(pad, h-87, 'Contents', 28, ink, bold)
    label(w-pad, h-84, 'CHAPTERS 33 TO 56' if second else 'CHAPTERS 01 TO 32', 10, teal, bold, True)
    jump('toc1' if second else 'toc2', w-pad-145, h-94, 145, 26)
    y = h-113
    for part in (range(4, 7) if second else range(4)):
        rect(pad, y-4, width, 19, fog)
        label(pad+6, y+1, parts[part].upper(), 9.4, teal, bold)
        label(w-pad-7, y+1, 'PAGE', 8.3, muted, bold, True)
        y -= 21
        for j in range(8):
            n = part*8+j+1
            title = chapters[n-1][0][3:]
            label(pad+6, y, f'{n:02}', 10, teal, bold)
            label(pad+42, y, title, 11.1, ink)
            label(w-pad-7, y, f'{n+3:02}', 10.3, ink, bold, True)
            jump('ch'+str(n), pad, y-4, width, 16)
            y -= 17
        y -= 5
    if second:
        rect(pad, y-105, width, 107, ink)
        label(pad+12, y-19, 'START WITH A TASK', 9.5, mint, bold)
        for j, (n, text) in enumerate([(6, 'Recognise a volume'),(20,'Write a formatter'),
                                       (37, 'Build an image by hand'), (47, 'Recover a lost free list'),
                                       (52, 'Compile without a network'), (56, 'Look up a field or operation')]):
            x, yy = pad+12+(j%2)*249, y-43-(j//2)*23
            label(x, yy, f'{n:02}', 10, amber, bold)
            label(x+26, yy, text, 10.5, white)
            jump('ch'+str(n), x, yy-4, 223, 17)
    else:
        label(w-pad, 65, 'CONTINUE TO CHAPTERS 33 TO 56   >', 9, teal, bold, True)
        jump('toc2', w-pad-200, 58, 200, 20)
    c.showPage()


# Small vector maps are keyed to the numbered examples. Coordinates within
# each cell are text labels. Variable-size groups are explicitly identified.
maps = {
    5: ('FIRST 4,096-BYTE SECTOR    /    EXAMPLE WITH F = 3',
        [('0','Boot'),('1,024','Superblock'),('2,048','Inode table'),('3,072','Root')]),
    8: ('ONE INODE    /    BYTE RANGES',
        [('0 to 15','Metadata'), ('16 to 51','Nine direct words'), ('52 to 55','Single'), ('56 to 59','Double'), ('60 to 63','Triple')]),
    11: ('ADDRESS TREE    /    FIRST LOGICAL BLOCK AT EACH DEPTH',
         [('0','Direct'), ('9','Single'), ('265','Double'), ('65,801','Triple')]),
    13: ('SIX BYTES BEGINNING AT 9,214    /    HEXADECIMAL',
         [('41','Block 8'), ('42','Block 8')]+[('00','Hole')]*4),
    16: ('FREE BLOCK RECORD    /    BYTE RANGES',
         [('0 to 3','Count'), ('4 to 1,019','Up to 254 members'), ('1,020 to 1,023','Next header')]),
    17: ('FREE INODE STACK    /    AN INITIAL HEAD OF 16',
         [('3','First pop'), ('4 to 15','Next twelve pops'), ('16','Header consumed'), ('Next group','Read its count')]),
    18: ('EXAMPLE    /    TEN RETIRED BLOCKS',
         [('9 leaves','Direct words'), ('1 good block','Single pointer page'), ('1 leaf','Indirect entry 0')]),
    20: ('FORMAT BARRIERS    /    EACH PHASE ENDS IN A FLUSH',
         [('01','Clear signature'), ('02','Write structures'), ('03','Publish superblock')]),
    22: ('ONE 16-BYTE ENTRY FOR hi    /    OFFSETS',
         [('0 to 3','Inode 3'), ('4 to 5','Stride 16'), ('6 to 7','Length 2'), ('8 to 9','68 69'), ('10 to 15','Padding')]),
    24: ('REUSE    /    REMOVING THE MIDDLE RECORD FREES 72 BYTES',
         [('16 bytes','Free'), ('24 bytes','Remove'), ('32 bytes','Free')]),
    28: ('OPEN FILE    /    PERSISTENT LINKS AND TRANSIENT HANDLES',
         [('Create and open','1 link, 1 handle'), ('Link another name','2 links, 1 handle'), ('Remove both','0 links, 1 handle'), ('Close','Slot returned')]),
    34: ('MOUNT TOKEN    /    ONE OPERATION',
         [('Under guard','Claim slot'), ('Guard released','Perform I/O'), ('Under guard','Release busy state')]),
    35: ('EDIT LIFETIME    /    SUCCESS PATH',
         [('Stage','Preserve original'), ('Publish','Send edits'), ('Superblock','Send counters'), ('Flush','Release originals')]),
    37: ('SPECIMEN    /    DATA REGION',
         [('3','Root'), ('4, 5, 6','File and pointer'), ('7','Target'), ('8','Directory d'), ('9 to 15','Free')]),
    41: ('FOLLOWING /d/also    /    LAST BYTE',
         [('Inode 3','Zone 9'), ('Block 5','Word 0'), ('Block 6','Byte 0'), ('0x5A','Z')]),
    44: ('LOGICAL BLOCK 65,801    /    THREE INDIRECTIONS',
         [('11','Top pointer'), ('12','Middle pointer'), ('13','Bottom pointer'), ('14','Data')]),
    47: ('REBUILT STACKS    /    SPECIMEN',
         [('Inode 16','10 members'), ('11 slots','Including head'), ('Block 15','6 members'), ('7 blocks','Including head')]),
    49: ('VOLUME ALLOCATION    /    FIRST BYTE OF EACH RANGE',
         [('0','Reserved'), ('3,072','Allocated'), ('9,216','Free')])
}


def figure(n, y):
    title, cells = maps[n]
    label(pad, y-9, title, 8.6, teal, bold)
    span = width / len(cells)
    for i, (a, b) in enumerate(cells):
        x = pad + i*span
        rect(x, y-58, span-1, 42, [ink, teal, blue, '#2B606E'][i%4])
        label(x+6, y-32, a, 10, white, bold, bound=span-12)
        label(x+6, y-48, b, 9.1, white, plain, bound=span-12)
    return y-72


col = {1:[123], 3:[110], 6:[46,41,119], 7:[126], 8:[48,45,101], 9:[78,70],
       11:[124,44,81], 12:[70,40,103], 16:[143,174], 19:[115,116,110,105],
       21:[115,63], 22:[94,91], 24:[105,55], 26:[212], 29:[197,141],
       30:[64,94], 31:[139], 32:[110], 33:[98,172], 36:[162,150], 37:[145,214,73],
       42:[95,177], 43:[70,62], 44:[125], 49:[143,108,142], 50:[53,106],
       51:[45,175], 54:[162], 55:[96], 56:[143,112,144]}


def para(text, size, font=plain, colour=ink, leading=1.36):
    text = escape(re.sub(r'\[([^]]+)\]\([^)]+\)', r'\1', text))
    text = re.sub(r'`([^`]+)`', r'<font name="Courier-Bold" color="#174D60">\1</font>', text)
    return Paragraph(text, ParagraphStyle('copy',fontName=font,fontSize=size,leading=size*leading,
                                         textColor=colors.HexColor(colour),splitLongWords=False))


def table(n, raw, size):
    rows = [[x.strip() for x in line.strip('|').split('|')] for line in raw.splitlines()]
    del rows[1]
    widths = col[n] + [width-sum(col[n])]
    data = []
    for j, row in enumerate(rows):
        assert len(row) == len(widths), (n, row)
        cells = []
        for k, cell in enumerate(row):
            style = bold if not j or k==0 else plain
            if n == 56 and j and k in (1,3):
                cell = re.sub(r'(\d\d)', r'<a href="#ch\1">\1</a>', cell)
                cell = re.sub(r'#ch0(\d)', r'#ch\1', cell)
                cells.append(Paragraph(cell, ParagraphStyle('index', fontName=bold, fontSize=size,
                                                             leading=size*1.23, textColor=colors.HexColor(teal))))
            else:
                cells.append(para(cell, size, style, white if not j else ink, 1.23))
        data.append(cells)
    grid = Table(data, colWidths=widths)
    grid.setStyle(TableStyle([
        ('BACKGROUND',(0,0),(-1,0),colors.HexColor(teal)),
        ('ROWBACKGROUNDS',(0,1),(-1,-1),[colors.HexColor(fog),colors.white]),
        ('VALIGN',(0,0),(-1,-1),'MIDDLE'),
        ('TOPPADDING',(0,0),(-1,-1),size*.40),
        ('BOTTOMPADDING',(0,0),(-1,-1),size*.41),
        ('LINEBELOW',(0,-1),(-1,-1),.65,colors.HexColor(rule))]))
    return grid


def layout(n, body, size):
    items = []
    chunks = re.split(r'(```.*?```)', body.strip(), flags=re.S)
    blocks = [x.strip() for j,part in enumerate(chunks)
              for x in ([part] if j%2 else part.strip().split('\n\n')) if x.strip()]
    for block in blocks:
        if block.startswith('```'):
            assert block.endswith('```')
            lines = block.splitlines()[1:-1]
            glyphs = max(len(line) for line in lines)
            scale = min(10.15,size*.91,(width-24)/(.6*glyphs))
            assert scale > 8.3, (n,scale)
            obj = (lines,scale)
            height = 15 + len(lines)*scale*1.27
        else:
            if block.startswith('|'):
                obj = table(n,block,min(size*.88,10.15))
            elif block.startswith('### '):
                obj = para(block[4:],size+1.15,bold,teal,1.15)
            else:
                obj = para(block,size)
            _,height = obj.wrap(width,h)
        gap = 5 if block.startswith('### ') else size*.9
        items.append((obj,height,gap))
    return items, sum(a+b for _,a,b in items)-items[-1][-1]


def page(n,title,body):
    frame(n+3, title, 'ch'+str(n))
    label(pad, h-85, f'{n:02}', 21, teal, bold)
    title = title[3:]
    title_size = min(23.5, (width-44) / c.stringWidth(title,bold,1))
    label(pad+43, h-85, title, title_size, ink, bold, bound=width-43)
    top = h-106
    if n in maps:
        top = figure(n,top)
    for step in range(24):
        size = 11.7 - 0.1*step
        items, used = layout(n,body,size)
        if used <= top-61:
            break
    else:
        raise ValueError((n,used,top))
    print(f'{n:02}    body {size:.1f} pt    bottom {top-used:.1f}')
    y = top
    for obj,height,gap in items:
        if isinstance(obj,tuple):
            lines,scale = obj
            rect(pad,y-height,width,height,'#E7F0F4')
            rect(pad,y-height,2.5,height,blue)
            for j,line in enumerate(lines):
                label(pad+11,y-6-scale-j*scale*1.27,line,scale,ink,mono,bound=width-21)
        else:
            obj.drawOn(c,pad,y-height)
        y -= height + gap
    c.showPage()


cover()
contents(False)
contents(True)
for idx,(title, body) in enumerate(chapters,1):
    page(idx,title,body)
c.save()
print(f'{len(chapters)+3} pages / {files} offline files / {len(zip_bytes)} compressed bytes')
