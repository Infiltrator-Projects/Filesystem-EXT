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
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase.pdfdoc import (PDFArray, PDFDictionary, PDFName,
                                     PDFStream, PDFString)
from reportlab.platypus import Paragraph, Table, TableStyle

from reference_style import (ACCENT, BOLD, HAIR, H, INK, L, MONO, NAVY, PALE,
                             SANS, SERIF, SPAN, STRONG, TINT, WHITE, Manual)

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
book = Manual(root, 'EXT', len(chapters))
c = book.c
c.setKeywords('Original Linux Extended File System EXT1 i386 linked lists Common V2')
attach(c, 'EXT-offline.zip', zip_bytes)


def cover():
    book.cover(
        ['The original Linux Extended File System (EXT1) stores free blocks and inodes in',
         'linked lists. This handbook follows the i386 disk format from creation to recovery.'],
        ('Inside the 16 KB specimen', 'ch37'),
        [(0, 'Boot area', '#506879', WHITE),
         (1, 'Superblock', NAVY, WHITE),
         (2, 'Inode table', ACCENT, WHITE),
         (3, 'Root directory', '#006960', WHITE),
         (6, 'File data A, indirect block, file data Z', '#C6B5EC', NAVY),
         (8, 'Symbolic link /s and directory /d', '#9AD6CD', NAVY),
         (14, 'Free blocks', '#D4E0E8', NAVY),
         (15, 'Free list head', '#FFCA85', NAVY)],
        [('How to read it',
          ['Read across each row. Each square represents 1,024 bytes. Block 15 is free and also holds the',
           'stack of six other free blocks. Chapter 37 accounts for every block and each of the 16 inode slots.'],
          'ch37'),
         ('Offline rebuild',
          ['This edition contains 56 chapters and an attached archive, EXT-offline.zip. Chapter 01 explains',
           'how to extract the C++20 provider, original drivers and tests. Chapter 52 walks through the build.'],
          'ch1')],
        [('contents', 'Contents, chapters 01 to 32'), ('contents2', 'Contents, chapters 33 to 56'),
         ('ch6', 'Superblock and signature 0x137D'), ('ch11', 'Block mapping'), ('ch20', 'Formatting'),
         ('ch32', 'Common V2 interface'), ('ch37', 'Build the specimen'), ('ch47', 'Recovery'),
         ('ch52', 'Offline rebuild'), ('ch54', 'Sources'), ('ch56', 'Subject index')])


def contents():
    groups = [(parts[i//8], title[3:]) for i, (title, _) in enumerate(chapters)]
    book.contents(groups[:32], 1, 32)
    book.contents(groups[32:], 33, 56,
                  [('ch6', 'Recognise a volume'), ('ch20', 'Write a formatter'),
                   ('ch37', 'Build an image by hand'), ('ch47', 'Recover a lost free list'),
                   ('ch52', 'Compile without a network'), ('ch56', 'Look up a field or operation')])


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
    book.text(L, y+9, title, 8.6, BOLD, ACCENT)
    span = SPAN / len(cells)
    for i, (a, b) in enumerate(cells):
        x = L + i*span
        book.box(x, y+16, span-1, 42, NAVY if i%2 == 0 else ACCENT)
        book.text(x+6, y+32, a, 10, BOLD, WHITE, limit=span-12)
        book.text(x+6, y+48, b, 9.1, SANS, WHITE, limit=span-12)
    return y+72


col = {1:[123], 3:[110], 6:[46,41,119], 7:[126], 8:[48,45,101], 9:[78,70],
       11:[124,44,81], 12:[70,40,103], 16:[143,174], 19:[115,116,110,105],
       21:[115,63], 22:[94,91], 24:[105,55], 26:[212], 29:[197,141],
       30:[64,94], 31:[139], 32:[110], 33:[98,172], 36:[162,150], 37:[145,214,73],
       42:[95,177], 43:[70,62], 44:[125], 49:[143,108,142], 50:[53,106],
       51:[45,175], 54:[162], 55:[96], 56:[143,112,144]}


def para(text, size, font=SANS, colour=INK, leading=1.345):
    text = escape(re.sub(r'\[([^]]+)\]\([^)]+\)', r'\1', text))
    text = re.sub(r'`([^`]+)`', rf'<font name="{STRONG}" color="{NAVY}">\1</font>', text)
    return Paragraph(text, ParagraphStyle('copy',fontName=font,fontSize=size,leading=size*leading,
                                         textColor=colors.HexColor(colour),splitLongWords=False))


def table(n, raw, size):
    rows = [[x.strip() for x in line.strip('|').split('|')] for line in raw.splitlines()]
    del rows[1]
    widths = col[n] + [SPAN-sum(col[n])]
    data = []
    for j, row in enumerate(rows):
        assert len(row) == len(widths), (n, row)
        cells = []
        for k, cell in enumerate(row):
            style = BOLD if not j else SANS
            if n == 56 and j and k in (1,3):
                cell = re.sub(r'(\d\d)', r'<a href="#ch\1">\1</a>', cell)
                cell = re.sub(r'#ch0(\d)', r'#ch\1', cell)
                cells.append(Paragraph(cell, ParagraphStyle('index', fontName=BOLD, fontSize=size,
                                                             leading=size*1.23, textColor=colors.HexColor(ACCENT))))
            else:
                cells.append(para(cell, size, style, WHITE if not j else INK, 1.23))
        data.append(cells)
    grid = Table(data, colWidths=widths)
    grid.setStyle(TableStyle([
        ('BACKGROUND',(0,0),(-1,0),colors.HexColor(NAVY)),
        ('ROWBACKGROUNDS',(0,1),(-1,-1),[colors.HexColor(TINT),colors.HexColor(PALE)]),
        ('VALIGN',(0,0),(-1,-1),'MIDDLE'),
        ('TOPPADDING',(0,0),(-1,-1),size*.40),
        ('BOTTOMPADDING',(0,0),(-1,-1),size*.41),
        ('LINEBELOW',(0,-1),(-1,-1),.65,colors.HexColor(HAIR))]))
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
            scale = min(9.3,size*.9,(SPAN-24)/(c.stringWidth("0",MONO,1)*glyphs))
            assert scale > 8.3, (n,scale)
            obj = (lines,scale)
            height = 15 + len(lines)*scale*1.27
        else:
            if block.startswith('|'):
                obj = table(n,block,min(size*.91,10.0))
            elif block.startswith('### '):
                obj = para(block[4:],size*1.42,SERIF,ACCENT,1.15)
            else:
                obj = para(block,size)
            _,height = obj.wrap(SPAN,H)
        gap = 5 if block.startswith('### ') else size*.56
        items.append((obj,height,gap))
    return items, sum(a+b for _,a,b in items)-items[-1][-1]


def page(n,title,body):
    book.mark(f'ch{n}', title)
    book.frame(title[3:], parts[(n-1)//8], n)
    top = 120
    if n in maps:
        top = figure(n, top)
    for step in range(18):
        size = round(10.9 - 0.1*step, 1)
        items, used = layout(n, body, size)
        if top+used <= 781:
            break
    else:
        raise ValueError((n, used, top))
    print(f'{n:02}    body {size:.1f} pt    bottom {H-top-used:.1f}')
    y = top
    for obj, height, gap in items:
        if isinstance(obj, tuple):
            lines, scale = obj
            book.box(L, y, SPAN, height, PALE)
            for j, line in enumerate(lines):
                book.text(L+11, y+6+scale+j*scale*1.27, line, scale, MONO, NAVY, limit=SPAN-21)
        else:
            obj.drawOn(c, L, H-y-height)
        y += height+gap
    c.showPage()


cover()
contents()
for idx, (title, body) in enumerate(chapters, 1):
    page(idx, title, body)
c.save()
print(f'{len(chapters)+3} pages / {files} offline files / {len(zip_bytes)} compressed bytes')
