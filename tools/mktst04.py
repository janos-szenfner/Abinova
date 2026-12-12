#!/usr/bin/env python3
"""TST04 importer regression fixtures.

Generates the minimal documents that pin the importer behaviors landed
in OXML02/OXML04/OXML06-08, ODF01, WP02 and MTH01-02 into an output
directory (default ./test/wp/tst04 relative to the CWD — pass the
target dir as argv[1]).

  o02_altchunk.docx   -- w:altChunk -> chunk1.html (OXML02)
  o04_fallback.docx   -- mc:AlternateContent chart w/ VML fallback,
                         bare c:chart and bare dgm diagram (OXML04)
  o06_revisions.docx  -- w:ins/w:del/w:moveFrom/w:moveTo + deleted
                         paragraph mark (OXML03/OXML06)
  o07_struxmarks.docx -- cellIns/cellDel + pPrChange/rPrChange/
                         sectPrChange (OXML07)
  o08_cs.docx         -- w:cs complex-script run property
  o01_objects.odt     -- draw:object MathML + chart-with-preview (ODF01)
  wpd02_hdrftr.wpd    -- WP6 header/footer groups + footnote-in-header
                         (WP02; wpd04.wpd and wpd_img_*.wpd come from
                         mkwpd04.py/mkwpdimg.py)
  math.md / math.tex  -- $...$/$$...$$ and equation-env math (MTH01/02)

The .wpd builder follows the WP6.1 container layout used by
mkwpd04.py/mkwpdimg.py: function groups in the document stream whose
prefix ids reference index packets (GeneralTextPacket type 0x08 holds
the subdocument streams).
"""
import struct
import zlib
import zipfile
import os
import sys

OUT = sys.argv[1] if len(sys.argv) > 1 else 'test/wp/tst04'
os.makedirs(OUT, exist_ok=True)


def mkpng(w, h, rgb):
    def chunk(t, d):
        return (struct.pack('>I', len(d)) + t + d
                + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff))
    ihdr = struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)
    raw = b''.join(b'\x00' + rgb * w for _ in range(h))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', ihdr)
            + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


PNG_BLUE = mkpng(48, 32, b'\x20\x20\xcc')
PNG_GREEN = mkpng(48, 32, b'\x20\xcc\x20')
PNG_RED = mkpng(48, 32, b'\xcc\x20\x20')


def write(name, data):
    mode = 'wb' if isinstance(data, (bytes, bytearray)) else 'w'
    with open(os.path.join(OUT, name), mode) as f:
        f.write(data)
    print('wrote', os.path.join(OUT, name))


# ==== docx scaffolding ====================================================

W_NS = 'http://schemas.openxmlformats.org/wordprocessingml/2006/main'
R_NS = 'http://schemas.openxmlformats.org/officeDocument/2006/relationships'

DOCX_HEAD = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'
    '<w:document xmlns:w="%s" xmlns:r="%s" '
    'xmlns:wp="http://schemas.openxmlformats.org/drawingml/2006/'
    'wordprocessingDrawing" '
    'xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main" '
    'xmlns:pic="http://schemas.openxmlformats.org/drawingml/2006/'
    'picture" '
    'xmlns:mc="http://schemas.openxmlformats.org/markup-compatibility/'
    '2006" '
    'xmlns:c="http://schemas.openxmlformats.org/drawingml/2006/chart" '
    'xmlns:dgm="http://schemas.openxmlformats.org/drawingml/2006/'
    'diagram" '
    'xmlns:v="urn:schemas-microsoft-com:vml" '
    'xmlns:o="urn:schemas-microsoft-com:office:office">\n'
    '<w:body>\n' % (W_NS, R_NS))
DOCX_TAIL = '</w:body>\n</w:document>\n'

ROOT_RELS = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'
    '<Relationships xmlns="http://schemas.openxmlformats.org/package/'
    '2006/relationships">'
    '<Relationship Id="rId1" Target="word/document.xml" '
    'Type="http://schemas.openxmlformats.org/officeDocument/2006/'
    'relationships/officeDocument"/>'
    '</Relationships>\n')

CONTENT_TYPES = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'
    '<Types xmlns="http://schemas.openxmlformats.org/package/2006/'
    'content-types">'
    '<Default Extension="rels" ContentType="application/vnd.openxmlformats-'
    'package.relationships+xml"/>'
    '<Default Extension="xml" ContentType="application/xml"/>'
    '<Default Extension="png" ContentType="image/png"/>'
    '<Default Extension="html" ContentType="text/html"/>'
    '<Default Extension="rtf" ContentType="text/rtf"/>'
    '<Override PartName="/word/document.xml" ContentType="application/vnd.'
    'openxmlformats-officedocument.wordprocessingml.document.main+xml"/>'
    '<Override PartName="/word/settings.xml" ContentType="application/vnd.'
    'openxmlformats-officedocument.wordprocessingml.settings+xml"/>'
    '</Types>\n')


def make_docx(path, document_body, doc_rels, extra_parts, content_types=None):
    rels = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'
            '<Relationships xmlns="http://schemas.openxmlformats.org/'
            'package/2006/relationships">')
    for rid, rtype, target in doc_rels:
        rels += ('<Relationship Id="%s" Type="%s" Target="%s"/>'
                 % (rid, rtype, target))
    rels += '</Relationships>\n'
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('[Content_Types].xml',
                   content_types if content_types else CONTENT_TYPES)
        z.writestr('_rels/.rels', ROOT_RELS)
        z.writestr('word/document.xml', DOCX_HEAD + document_body + DOCX_TAIL)
        z.writestr('word/_rels/document.xml.rels', rels)
        for name, data in extra_parts:
            z.writestr(name, data)
    print('wrote', path)


REL = 'http://schemas.openxmlformats.org/officeDocument/2006/relationships/'

SETTINGS_TRACK = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'
    '<w:settings xmlns:w="http://schemas.openxmlformats.org/'
    'wordprocessingml/2006/main"><w:trackChanges/></w:settings>\n')


# ==== o02_altchunk.docx ===================================================

make_docx(
    os.path.join(OUT, 'o02_altchunk.docx'),
    '<w:p><w:r><w:t>Before chunk.</w:t></w:r></w:p>\n'
    '<w:altChunk r:id="rIdChunk1"/>\n'
    '<w:p><w:r><w:t>After chunk.</w:t></w:r></w:p>\n'
    '<w:sectPr/>\n',
    [('rIdChunk1', REL + 'aFChunk', 'chunk1.html')],
    [('word/chunk1.html',
      '<html><body><p>Chunk grafted <b>BOLDCHUNK</b> here.</p>'
      '</body></html>')])


# ==== o04_fallback.docx ===================================================

chart_space = (
    '<?xml version="1.0" encoding="UTF-8"?>\n'
    '<c:chartSpace xmlns:c="http://schemas.openxmlformats.org/drawingml/'
    '2006/chart" xmlns:r="%s"><c:chart><c:plotArea/></c:chart>'
    '</c:chartSpace>\n' % R_NS)
dgm_data = (
    '<?xml version="1.0" encoding="UTF-8"?>\n'
    '<dgm:dataModel xmlns:dgm="http://schemas.openxmlformats.org/'
    'drawingml/2006/diagram"/>\n')

ac_chart_drawing = (
    '<w:p><w:r><w:drawing><mc:AlternateContent>'
    '<mc:Choice Requires="c">'
    '<wp:inline distT="0" distB="0" distL="0" distR="0">'
    '<wp:extent cx="1524000" cy="914400"/>'
    '<a:graphic><a:graphicData uri="http://schemas.openxmlformats.org/'
    'drawingml/2006/chart">'
    '<c:chart r:id="rIdChart1"/></a:graphicData></a:graphic>'
    '</wp:inline></mc:Choice>'
    '<mc:Fallback>'
    '<w:pict><v:shape id="chart_fb" type="#_x0000_t75" '
    'style="width:120pt;height:72pt">'
    '<v:imagedata r:id="rIdImg1" o:title="chart1"/>'
    '</v:shape></w:pict>'
    '</mc:Fallback>'
    '</mc:AlternateContent></w:drawing></w:r></w:p>\n')

bare_chart_drawing = (
    '<w:p><w:r><w:drawing>'
    '<wp:inline distT="0" distB="0" distL="0" distR="0">'
    '<wp:extent cx="1524000" cy="914400"/>'
    '<a:graphic><a:graphicData uri="http://schemas.openxmlformats.org/'
    'drawingml/2006/chart">'
    '<c:chart r:id="rIdChart2"/></a:graphicData></a:graphic>'
    '</wp:inline></w:drawing></w:r></w:p>\n')

bare_dgm_drawing = (
    '<w:p><w:r><w:drawing>'
    '<wp:inline distT="0" distB="0" distL="0" distR="0">'
    '<wp:extent cx="1524000" cy="914400"/>'
    '<a:graphic><a:graphicData uri="http://schemas.openxmlformats.org/'
    'drawingml/2006/diagram">'
    '<dgm:relIds r:dm="rIdDgm1" r:lo="rIdDgmLo" r:qs="rIdDgmQs" '
    'r:cs="rIdDgmCs"/></a:graphicData></a:graphic>'
    '</wp:inline></w:drawing></w:r></w:p>\n')

make_docx(
    os.path.join(OUT, 'o04_fallback.docx'),
    ac_chart_drawing + bare_chart_drawing + bare_dgm_drawing
    + '<w:p><w:r><w:t>tail</w:t></w:r></w:p>\n<w:sectPr/>\n',
    [('rIdChart1', REL + 'chart', 'charts/chart1.xml'),
     ('rIdImg1', REL + 'image', 'media/image1.png'),
     ('rIdChart2', REL + 'chart', 'charts/chart2.xml'),
     ('rIdDgm1', REL + 'diagramData', 'diagrams/data1.xml'),
     ('rIdDgmLo', REL + 'diagramLayout', 'diagrams/layout1.xml'),
     ('rIdDgmQs', REL + 'diagramQuickStyle', 'diagrams/qs1.xml'),
     ('rIdDgmCs', REL + 'diagramColors', 'diagrams/cs1.xml')],
    [('word/media/image1.png', PNG_BLUE),
     ('word/charts/chart1.xml', chart_space),
     ('word/charts/chart2.xml', chart_space),
     ('word/diagrams/data1.xml', dgm_data),
     ('word/diagrams/layout1.xml', '<?xml version="1.0"?>\n<dgm:layoutDef '
      'xmlns:dgm="http://schemas.openxmlformats.org/drawingml/2006/'
      'diagram"/>\n'),
     ('word/diagrams/qs1.xml', '<?xml version="1.0"?>\n<dgm:styleDef '
      'xmlns:dgm="http://schemas.openxmlformats.org/drawingml/2006/'
      'diagram"/>\n'),
     ('word/diagrams/cs1.xml', '<?xml version="1.0"?>\n<dgm:colorsDef '
      'xmlns:dgm="http://schemas.openxmlformats.org/drawingml/2006/'
      'diagram"/>\n')])


# ==== o09_chartparts.docx =================================================
# a chart whose part carries the full satellite structure real Word
# charts have: embedded workbook + chart style + colors, all related
# through the chart part's own .rels — round-trip must keep every byte

o09_ct = CONTENT_TYPES.replace(
    '</Types>',
    '<Override PartName="/word/charts/chart1.xml" ContentType="application/'
    'vnd.openxmlformats-officedocument.drawingml.chart+xml"/>'
    '<Override PartName="/word/embeddings/Microsoft_Excel_Worksheet1.xlsx" '
    'ContentType="application/vnd.openxmlformats-officedocument.'
    'spreadsheetml.sheet"/>'
    '<Override PartName="/word/charts/style1.xml" ContentType="application/'
    'vnd.ms-office.chartstyle+xml"/>'
    '<Override PartName="/word/charts/colors1.xml" ContentType="application/'
    'vnd.ms-office.chartcolorstyle+xml"/>'
    '</Types>')

o09_chart = (
    '<?xml version="1.0" encoding="UTF-8"?>\n'
    '<c:chartSpace xmlns:c="http://schemas.openxmlformats.org/drawingml/'
    '2006/chart" xmlns:r="%s">'
    '<c:chart><c:title><c:tx><c:rich>'
    '<a:bodyPr xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/'
    'main"/>'
    '<a:p xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main">'
    '<a:r><a:t>Quarterly sales</a:t></a:r></a:p>'
    '</c:rich></c:tx></c:title>'
    '<c:plotArea><c:layout/><c:barChart><c:barDir val="col"/>'
    '<c:grouping val="clustered"/>'
    '<c:ser><c:idx val="0"/>'
    '<c:tx><c:strRef><c:f>Sheet1!$B$1</c:f><c:strCache><c:ptCount val="1"/>'
    '<c:pt idx="0"><c:v>North</c:v></c:pt></c:strCache></c:strRef></c:tx>'
    '<c:cat><c:strRef><c:f>Sheet1!$A$2:$A$3</c:f><c:strCache>'
    '<c:ptCount val="2"/>'
    '<c:pt idx="0"><c:v>Q1</c:v></c:pt><c:pt idx="1"><c:v>Q2</c:v></c:pt>'
    '</c:strCache></c:strRef></c:cat>'
    '<c:val><c:numRef><c:f>Sheet1!$B$2:$B$3</c:f><c:numCache>'
    '<c:ptCount val="2"/>'
    '<c:pt idx="0"><c:v>10</c:v></c:pt><c:pt idx="1"><c:v>25</c:v></c:pt>'
    '</c:numCache></c:numRef></c:val></c:ser>'
    '</c:barChart></c:plotArea>'
    '<c:externalData r:id="rId1"><c:autoUpdate val="0"/></c:externalData>'
    '</c:chart></c:chartSpace>\n' % R_NS)

o09_chart_rels = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'
    '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/'
    'relationships">'
    '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/'
    'officeDocument/2006/relationships/package" Target="../embeddings/'
    'Microsoft_Excel_Worksheet1.xlsx"/>'
    '<Relationship Id="rId2" Type="http://schemas.microsoft.com/office/'
    '2011/relationships/chartStyle" Target="style1.xml"/>'
    '<Relationship Id="rId3" Type="http://schemas.microsoft.com/office/'
    '2011/relationships/chartColorStyle" Target="colors1.xml"/>'
    '</Relationships>\n')

o09_style = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'
    '<cs:chartStyle xmlns:cs="http://schemas.microsoft.com/office/drawing/'
    '2012/chartStyle" xmlns:a="http://schemas.openxmlformats.org/'
    'drawingml/2006/main">'
    '<cs:axisTitle><cs:lnRef idx="0"/><cs:fillRef idx="0"/>'
    '<cs:effectRef idx="0"/><cs:fontRef idx="minor"/></cs:axisTitle>'
    '</cs:chartStyle>\n')

o09_colors = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'
    '<cs:colorStyle xmlns:cs="http://schemas.microsoft.com/office/drawing/'
    '2012/chartStyle" xmlns:a="http://schemas.openxmlformats.org/'
    'drawingml/2006/main" meth="cycle" id="10">'
    '<a:schemeClr val="accent1"/></cs:colorStyle>\n')


def o09_xlsx():
    import io
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('[Content_Types].xml',
                   '<?xml version="1.0"?><Types xmlns="http://schemas.'
                   'openxmlformats.org/package/2006/content-types">'
                   '<Default Extension="rels" ContentType="application/'
                   'vnd.openxmlformats-package.relationships+xml"/>'
                   '<Default Extension="xml" ContentType="application/'
                   'xml"/>'
                   '<Override PartName="/xl/workbook.xml" ContentType="'
                   'application/vnd.openxmlformats-officedocument.'
                   'spreadsheetml.sheet.main+xml"/>'
                   '<Override PartName="/xl/worksheets/sheet1.xml" '
                   'ContentType="application/vnd.openxmlformats.'
                   'officedocument.spreadsheetml.worksheet+xml"/>'
                   '</Types>')
        z.writestr('_rels/.rels',
                   '<?xml version="1.0"?><Relationships xmlns="http://'
                   'schemas.openxmlformats.org/package/2006/relationships">'
                   '<Relationship Id="rId1" Type="http://schemas.openxml'
                   'formats.org/officeDocument/2006/relationships/'
                   'officeDocument" Target="xl/workbook.xml"/>'
                   '</Relationships>')
        z.writestr('xl/workbook.xml',
                   '<?xml version="1.0"?><workbook xmlns="http://schemas.'
                   'openxmlformats.org/spreadsheetml/2006/main" '
                   'xmlns:r="http://schemas.openxmlformats.org/'
                   'officeDocument/2006/relationships"><sheets><sheet '
                   'name="Sheet1" sheetId="1" r:id="rId1"/></sheets>'
                   '</workbook>')
        z.writestr('xl/_rels/workbook.xml.rels',
                   '<?xml version="1.0"?><Relationships xmlns="http://'
                   'schemas.openxmlformats.org/package/2006/relationships">'
                   '<Relationship Id="rId1" Type="http://schemas.openxml'
                   'formats.org/officeDocument/2006/relationships/'
                   'worksheet" Target="worksheets/sheet1.xml"/>'
                   '</Relationships>')
        z.writestr('xl/worksheets/sheet1.xml',
                   '<?xml version="1.0"?><worksheet xmlns="http://schemas.'
                   'openxmlformats.org/spreadsheetml/2006/main">'
                   '<sheetData>'
                   '<row r="1"><c r="A1" t="inlineStr"><is><t/></is></c>'
                   '<c r="B1" t="inlineStr"><is><t>North</t></is></c></row>'
                   '<row r="2"><c r="A2" t="inlineStr"><is><t>Q1</t></is>'
                   '</c><c r="B2"><v>10</v></c></row>'
                   '<row r="3"><c r="A3" t="inlineStr"><is><t>Q2</t></is>'
                   '</c><c r="B3"><v>25</v></c></row>'
                   '</sheetData></worksheet>')
    return buf.getvalue()


make_docx(
    os.path.join(OUT, 'o09_chartparts.docx'),
    bare_chart_drawing.replace('rIdChart2', 'rIdChart1')
    + '<w:p><w:r><w:t>tail</w:t></w:r></w:p>\n<w:sectPr/>\n',
    [('rIdChart1', REL + 'chart', 'charts/chart1.xml')],
    [('word/charts/chart1.xml', o09_chart),
     ('word/charts/_rels/chart1.xml.rels', o09_chart_rels),
     ('word/charts/style1.xml', o09_style),
     ('word/charts/colors1.xml', o09_colors),
     ('word/embeddings/Microsoft_Excel_Worksheet1.xlsx', o09_xlsx())],
    content_types=o09_ct)


# ==== o10_richcharts.docx ================================================
# one inline chart per supported type, all data carried as pure
# c:numLit/c:strLit literals (no references, no caches): line, pie,
# scatter, area and a horizontal bar — exercises the literal parse path
# end to end

def lit_series(idx, name, cats, vals):
    cat_pts = ''.join(
        '<c:pt idx="%d"><c:v>%s</c:v></c:pt>' % (i, c)
        for i, c in enumerate(cats))
    val_pts = ''.join(
        '<c:pt idx="%d"><c:v>%s</c:v></c:pt>' % (i, v)
        for i, v in enumerate(vals))
    return (
        '<c:ser><c:idx val="%d"/>'
        '<c:tx><c:strRef><c:f>Sheet1!$%s$1</c:f><c:strCache>'
        '<c:ptCount val="1"/><c:pt idx="0"><c:v>%s</c:v></c:pt>'
        '</c:strCache></c:strRef></c:tx>'
        '<c:cat><c:strLit><c:ptCount val="%d"/>%s</c:strLit></c:cat>'
        '<c:val><c:numLit><c:ptCount val="%d"/>%s</c:numLit></c:val>'
        '</c:ser>' % (idx, chr(ord('B') + idx), name,
                      len(cats), cat_pts, len(vals), val_pts))


def lit_chart(chart_type, title, series_xml, extra=''):
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<c:chartSpace xmlns:c="http://schemas.openxmlformats.org/drawingml/'
        '2006/chart" xmlns:r="%s">'
        '<c:chart><c:title><c:tx><c:rich>'
        '<a:bodyPr xmlns:a="http://schemas.openxmlformats.org/drawingml/'
        '2006/main"/>'
        '<a:p xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/'
        'main"><a:r><a:t>%s</a:t></a:r></a:p>'
        '</c:rich></c:tx></c:title>'
        '<c:plotArea><c:layout/><c:%s>%s%s</c:%s>'
        '</c:plotArea></c:chart></c:chartSpace>\n'
        % (R_NS, title, chart_type, extra, series_xml, chart_type))


o10_charts = {
    'line': lit_chart(
        'lineChart', 'Line literal',
        lit_series(0, 'Alpha', ['Q1', 'Q2', 'Q3'], ['3', '7', '5'])),
    'pie': lit_chart(
        'pieChart', 'Pie literal',
        lit_series(0, 'Shares', ['A', 'B', 'C'], ['40', '35', '25'])),
    'scatter': lit_chart(
        'scatterChart', 'Scatter literal',
        lit_series(0, 'Cloud', ['1', '2', '3'], ['2', '9', '4']),
        '<c:scatterStyle val="marker"/>'),
    'area': lit_chart(
        'areaChart', 'Area literal',
        lit_series(0, 'Fill', ['X', 'Y'], ['8', '4'])),
    'bar': lit_chart(
        'barChart', 'Bar literal horizontal',
        lit_series(0, 'Hbar', ['E', 'F'], ['6', '12']),
        '<c:barDir val="bar"/><c:grouping val="clustered"/>'),
}

o10_ct = CONTENT_TYPES.replace(
    '</Types>',
    ''.join(
        '<Override PartName="/word/charts/%s.xml" ContentType="application/'
        'vnd.openxmlformats-officedocument.drawingml.chart+xml"/>'
        % name for name in o10_charts)
    + '</Types>')

o10_body = ''.join(
    '<w:p><w:r><w:drawing>'
    '<wp:inline distT="0" distB="0" distL="0" distR="0">'
    '<wp:extent cx="1524000" cy="914400"/>'
    '<a:graphic><a:graphicData uri="http://schemas.openxmlformats.org/'
    'drawingml/2006/chart">'
    '<c:chart r:id="rIdC%s"/></a:graphicData></a:graphic>'
    '</wp:inline></w:drawing></w:r></w:p>\n' % name
    for name in o10_charts) + '<w:sectPr/>\n'

make_docx(
    os.path.join(OUT, 'o10_richcharts.docx'),
    o10_body,
    [('rIdC%s' % name, REL + 'chart', 'charts/%s.xml' % name)
     for name in o10_charts],
    [('word/charts/%s.xml' % name, xml) for name, xml in o10_charts.items()],
    content_types=o10_ct)


# ==== o11_anchoredchart.docx =============================================
# a floating (wp:anchor) chart — must import into a positioned frame and
# export back as wp:anchor, not collapse to inline

o11_ct = o09_ct

o11_chart = (
    '<?xml version="1.0" encoding="UTF-8"?>\n'
    '<c:chartSpace xmlns:c="http://schemas.openxmlformats.org/drawingml/'
    '2006/chart" xmlns:r="%s">'
    '<c:chart><c:title><c:tx><c:rich>'
    '<a:bodyPr xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/'
    'main"/>'
    '<a:p xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main">'
    '<a:r><a:t>Anchored chart</a:t></a:r></a:p>'
    '</c:rich></c:tx></c:title>'
    '<c:plotArea><c:layout/><c:barChart><c:barDir val="col"/>'
    '<c:grouping val="clustered"/>'
    '<c:ser><c:idx val="0"/>'
    '<c:cat><c:strLit><c:ptCount val="2"/>'
    '<c:pt idx="0"><c:v>Q1</c:v></c:pt><c:pt idx="1"><c:v>Q2</c:v></c:pt>'
    '</c:strLit></c:cat>'
    '<c:val><c:numLit><c:ptCount val="2"/>'
    '<c:pt idx="0"><c:v>10</c:v></c:pt><c:pt idx="1"><c:v>25</c:v></c:pt>'
    '</c:numLit></c:val></c:ser>'
    '</c:barChart></c:plotArea>'
    '<c:externalData r:id="rId1"><c:autoUpdate val="0"/></c:externalData>'
    '</c:chart></c:chartSpace>\n' % R_NS)

o11_body = (
    '<w:p><w:r><w:t>before</w:t></w:r>'
    '<w:r><w:drawing>'
    '<wp:anchor distT="0" distB="0" distL="0" distR="0" simplePos="0" '
    'allowOverlap="0" layoutInCell="1" locked="0" behindDoc="0" '
    'relativeHeight="0">'
    '<wp:simplePos x="0" y="0"/>'
    '<wp:positionH relativeFrom="column"><wp:posOffset>914400</wp:posOffset>'
    '</wp:positionH>'
    '<wp:positionV relativeFrom="paragraph"><wp:posOffset>457200'
    '</wp:posOffset></wp:positionV>'
    '<wp:extent cx="1524000" cy="914400"/>'
    '<wp:effectExtent l="0" t="0" r="0" b="0"/>'
    '<wp:wrapSquare wrapText="bothSides"/>'
    '<wp:docPr id="41" name="anchoredchart"/>'
    '<wp:cNvGraphicFramePr><a:graphicFrameLocks noChangeAspect="1"/>'
    '</wp:cNvGraphicFramePr>'
    '<a:graphic><a:graphicData uri="http://schemas.openxmlformats.org/'
    'drawingml/2006/chart">'
    '<c:chart r:id="rIdChart1"/></a:graphicData></a:graphic>'
    '</wp:anchor></w:drawing></w:r></w:p>\n'
    '<w:p><w:r><w:t>after</w:t></w:r></w:p>\n<w:sectPr/>\n')

make_docx(
    os.path.join(OUT, 'o11_anchoredchart.docx'),
    o11_body,
    [('rIdChart1', REL + 'chart', 'charts/chart1.xml')],
    [('word/charts/chart1.xml', o11_chart),
     ('word/charts/_rels/chart1.xml.rels', o09_chart_rels),
     ('word/charts/style1.xml', o09_style),
     ('word/charts/colors1.xml', o09_colors),
     ('word/embeddings/Microsoft_Excel_Worksheet1.xlsx', o09_xlsx())],
    content_types=o11_ct)



# ==== o12_smartart.docx ==================================================
# two SmartArt diagrams whose data parts point at real pre-computed
# dsp:drawing shape caches: one inline and one floating.  The drawing
# shapes are deliberately simple but use the same vocabulary real Word
# writes (preset geometry, scheme/srgb fills, DrawingML text).

o12_ct = CONTENT_TYPES.replace(
    '</Types>',
    '<Override PartName="/word/diagrams/data1.xml" ContentType="application/'
    'vnd.openxmlformats-officedocument.drawingml.diagramData+xml"/>'
    '<Override PartName="/word/diagrams/data2.xml" ContentType="application/'
    'vnd.openxmlformats-officedocument.drawingml.diagramData+xml"/>'
    '<Override PartName="/word/diagrams/layout1.xml" ContentType="application/'
    'vnd.openxmlformats-officedocument.drawingml.diagramLayout+xml"/>'
    '<Override PartName="/word/diagrams/qs1.xml" ContentType="application/'
    'vnd.openxmlformats-officedocument.drawingml.diagramStyle+xml"/>'
    '<Override PartName="/word/diagrams/cs1.xml" ContentType="application/'
    'vnd.openxmlformats-officedocument.drawingml.diagramColors+xml"/>'
    '<Override PartName="/word/diagrams/drawing1.xml" ContentType="application/'
    'vnd.ms-office.drawingml.diagramDrawing+xml"/>'
    '<Override PartName="/word/diagrams/drawing2.xml" ContentType="application/'
    'vnd.ms-office.drawingml.diagramDrawing+xml"/>'
    '</Types>')

DGM_NS = 'http://schemas.openxmlformats.org/drawingml/2006/diagram'
DSP_NS = 'http://schemas.microsoft.com/office/drawing/2008/diagram'
A_NS = 'http://schemas.openxmlformats.org/drawingml/2006/main'


def o12_data(drawing_rel, tag):
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<dgm:dataModel xmlns:dgm="%s" xmlns:a="%s">'
        '<dgm:ptLst><dgm:pt modelId="{5743A57A-0000-4000-8000-000000000001}" '
        'type="doc"><dgm:prSet loTypeId="urn:microsoft.com/office/officeart/'
        '2005/8/layout/default" loCatId="list" qsTypeId="urn:microsoft.com/'
        'office/officeart/2005/8/quickstyle/simple1" qsCatId="simple" '
        'csTypeId="urn:microsoft.com/office/officeart/2005/8/colors/colorful1" '
        'csCatId="colorful"/></dgm:pt></dgm:ptLst>'
        '<dgm:cxnLst/><dgm:bg/><dgm:whole/><dgm:extLst>'
        '<a:ext uri="http://schemas.microsoft.com/office/drawing/2008/diagram">'
        '<dsp:dataModelExt xmlns:dsp="%s" relId="%s" minVer="http://schemas.'
        'openxmlformats.org/drawingml/2006/diagram"/>'
        '</a:ext></dgm:extLst><!--%s--></dgm:dataModel>\n'
        % (DGM_NS, A_NS, DSP_NS, drawing_rel, tag))


def o12_shape(model, x, y, cx, cy, prst, fill, text):
    # Beta (model 2) deliberately omits the run-level solidFill and relies
    # on dsp:style/a:fontRef, which is how real diagram caches usually carry
    # the text color.
    textfill = ('' if model == 2 else
                '<a:solidFill><a:srgbClr val="FFFFFF"/></a:solidFill>')
    return (
        '<dsp:sp modelId="{5743A57A-0000-4000-8000-%012d}">'
        '<dsp:nvSpPr><dsp:cNvPr id="%d" name="shape%d"/><dsp:cNvSpPr/>'
        '</dsp:nvSpPr><dsp:spPr>'
        '<a:xfrm><a:off x="%d" y="%d"/><a:ext cx="%d" cy="%d"/></a:xfrm>'
        '<a:prstGeom prst="%s"><a:avLst/></a:prstGeom>'
        '<a:solidFill><a:srgbClr val="%s"/></a:solidFill>'
        '<a:ln w="12700"><a:solidFill><a:srgbClr val="FFFFFF"/></a:solidFill>'
        '</a:ln></dsp:spPr>'
        '<dsp:style><a:fontRef idx="minor"><a:srgbClr val="FFFFFF"/>'
        '</a:fontRef></dsp:style>'
        '<dsp:txBody><a:bodyPr anchor="ctr" lIns="45720" tIns="22860" '
        'rIns="45720" bIns="22860"><a:noAutofit/></a:bodyPr><a:lstStyle/>'
        '<a:p><a:pPr algn="ctr"/><a:r><a:rPr lang="en-US" sz="1400" b="1">'
        '%s</a:rPr>'
        '<a:t>%s</a:t></a:r></a:p></dsp:txBody>'
        '</dsp:sp>'
        % (model, model, model, x, y, cx, cy, prst, fill, textfill, text))


def o12_cxnsp(model, x, y, cx, cy, fill):
    return (
        '<dsp:cxnSp modelId="{5743A57A-0000-4000-8000-%012d}">'
        '<dsp:nvCxnSpPr><dsp:cNvPr id="%d" name="connector%d"/>'
        '<dsp:cNvCxnSpPr/></dsp:nvCxnSpPr><dsp:spPr>'
        '<a:xfrm><a:off x="%d" y="%d"/><a:ext cx="%d" cy="%d"/></a:xfrm>'
        '<a:prstGeom prst="straightConnector1"><a:avLst/></a:prstGeom>'
        '<a:ln w="19050"><a:solidFill><a:srgbClr val="%s"/></a:solidFill>'
        '</a:ln></dsp:spPr></dsp:cxnSp>'
        % (model, model, model, x, y, cx, cy, fill))


def o12_drawing(shapes, tag):
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<dsp:drawing xmlns:dgm="%s" xmlns:dsp="%s" xmlns:a="%s">'
        '<dsp:spTree><dsp:nvGrpSpPr><dsp:cNvPr id="0" name=""/>'
        '<dsp:cNvGrpSpPr/></dsp:nvGrpSpPr><dsp:grpSpPr/>%s'
        '</dsp:spTree><!--%s--></dsp:drawing>\n'
        % (DGM_NS, DSP_NS, A_NS, shapes, tag))


o12_shapes1 = (
    o12_shape(1, 91440, 182880, 800100, 914400, 'roundRect', '4472C4', 'Alpha')
    + o12_shape(2, 971550, 182880, 800100, 914400, 'roundRect', '70AD47', 'Beta')
    + o12_shape(3, 1851660, 182880, 800100, 914400, 'roundRect', 'ED7D31', 'Gamma'))
o12_shapes2 = (
    o12_cxnsp(6, 914400, 502920, 457200, 182880, '4472C4')
    + o12_shape(4, 457200, 137160, 914400, 914400, 'ellipse', '5B9BD5', 'North')
    + o12_shape(5, 1371600, 319440, 914400, 548640, 'chevron', 'FFC000', 'South'))

o12_inline = (
    '<w:p><w:r><w:t>before smartart</w:t></w:r>'
    '<w:r><w:drawing>'
    '<wp:inline distT="0" distB="0" distL="0" distR="0">'
    '<wp:extent cx="2743200" cy="1371600"/>'
    '<wp:docPr id="51" name="inline smartart"/>'
    '<wp:cNvGraphicFramePr><a:graphicFrameLocks noChangeAspect="1"/>'
    '</wp:cNvGraphicFramePr>'
    '<a:graphic><a:graphicData uri="http://schemas.openxmlformats.org/'
    'drawingml/2006/diagram">'
    '<dgm:relIds r:dm="rIdDgmData1" r:lo="rIdDgmLayout1" '
    'r:qs="rIdDgmQs1" r:cs="rIdDgmCs1"/>'
    '</a:graphicData></a:graphic>'
    '</wp:inline></w:drawing></w:r>'
    '<w:r><w:t>after inline</w:t></w:r></w:p>\n')

o12_anchor = (
    '<w:p><w:r><w:drawing>'
    '<wp:anchor distT="0" distB="0" distL="0" distR="0" simplePos="0" '
    'allowOverlap="0" layoutInCell="1" locked="0" behindDoc="0" '
    'relativeHeight="0">'
    '<wp:simplePos x="0" y="0"/>'
    '<wp:positionH relativeFrom="column"><wp:posOffset>914400</wp:posOffset>'
    '</wp:positionH>'
    '<wp:positionV relativeFrom="paragraph"><wp:posOffset>1828800</wp:posOffset>'
    '</wp:positionV>'
    '<wp:extent cx="2743200" cy="1371600"/>'
    '<wp:effectExtent l="0" t="0" r="0" b="0"/>'
    '<wp:wrapSquare wrapText="bothSides"/>'
    '<wp:docPr id="52" name="anchored smartart"/>'
    '<wp:cNvGraphicFramePr><a:graphicFrameLocks noChangeAspect="1"/>'
    '</wp:cNvGraphicFramePr>'
    '<a:graphic><a:graphicData uri="http://schemas.openxmlformats.org/'
    'drawingml/2006/diagram">'
    '<dgm:relIds r:dm="rIdDgmData2" r:lo="rIdDgmLayout2" '
    'r:qs="rIdDgmQs2" r:cs="rIdDgmCs2"/>'
    '</a:graphicData></a:graphic>'
    '</wp:anchor></w:drawing></w:r></w:p>\n'
    '<w:p><w:r><w:t>tail</w:t></w:r></w:p>\n<w:sectPr/>\n')

o12_data_rels_tmpl = (
    '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'
    '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/'
    'relationships"><Relationship Id="%s" Type="http://schemas.microsoft.com/'
    'office/2007/relationships/diagramDrawing" Target="%s"/></Relationships>\n')

make_docx(
    os.path.join(OUT, 'o12_smartart.docx'),
    o12_inline + o12_anchor,
    [('rIdDgmData1', REL + 'diagramData', 'diagrams/data1.xml'),
     ('rIdDgmLayout1', REL + 'diagramLayout', 'diagrams/layout1.xml'),
     ('rIdDgmQs1', REL + 'diagramQuickStyle', 'diagrams/qs1.xml'),
     ('rIdDgmCs1', REL + 'diagramColors', 'diagrams/cs1.xml'),
     ('rIdDgmData2', REL + 'diagramData', 'diagrams/data2.xml'),
     ('rIdDgmLayout2', REL + 'diagramLayout', 'diagrams/layout1.xml'),
     ('rIdDgmQs2', REL + 'diagramQuickStyle', 'diagrams/qs1.xml'),
     ('rIdDgmCs2', REL + 'diagramColors', 'diagrams/cs1.xml')],
    [('word/diagrams/data1.xml', o12_data('rIdDraw1', 'data-one-verbatim')),
     ('word/diagrams/data2.xml', o12_data('rIdDraw2', 'data-two-verbatim')),
     ('word/diagrams/layout1.xml', '<?xml version="1.0"?>\n<dgm:layoutDef '
      'xmlns:dgm="%s"><!--layout-verbatim--></dgm:layoutDef>\n' % DGM_NS),
     ('word/diagrams/qs1.xml', '<?xml version="1.0"?>\n<dgm:styleDef '
      'xmlns:dgm="%s"><!--style-verbatim--></dgm:styleDef>\n' % DGM_NS),
     ('word/diagrams/cs1.xml', '<?xml version="1.0"?>\n<dgm:colorsDef '
      'xmlns:dgm="%s"><!--colors-verbatim--></dgm:colorsDef>\n' % DGM_NS),
     ('word/diagrams/drawing1.xml', o12_drawing(o12_shapes1, 'drawing-one-verbatim')),
     ('word/diagrams/drawing2.xml', o12_drawing(o12_shapes2, 'drawing-two-verbatim')),
     ('word/diagrams/_rels/data1.xml.rels',
      o12_data_rels_tmpl % ('rIdDraw1', 'drawing1.xml')),
     ('word/diagrams/_rels/data2.xml.rels',
      o12_data_rels_tmpl % ('rIdDraw2', 'drawing2.xml'))],
    content_types=o12_ct)


# ==== o08_cs.docx ==========================================================

make_docx(
    os.path.join(OUT, 'o08_cs.docx'),
    '<w:p><w:r><w:rPr><w:cs/></w:rPr><w:t>abc/\u0e20\u0e32\u0e29\u0e32</w:t></w:r></w:p>\n'
    '<w:sectPr/>\n',
    [], [])


# ==== o06_revisions.docx ==================================================

def ins(rid, author, date, text):
    return ('<w:ins w:id="%d" w:author="%s" w:date="%s"><w:r><w:t xml:space='
            '"preserve">%s</w:t></w:r></w:ins>' % (rid, author, date, text))


def dele(rid, author, date, text):
    return ('<w:del w:id="%d" w:author="%s" w:date="%s"><w:r><w:delText '
            'xml:space="preserve">%s</w:delText></w:r></w:del>'
            % (rid, author, date, text))


rev_body = '<w:p>'
rev_body += ins(1, 'Alice', '2026-01-02T10:00:00Z', 'INSA')
rev_body += ins(2, 'Alice', '2026-01-02T10:00:00Z', 'INSB')
rev_body += '<w:r><w:t xml:space="preserve"> mid </w:t></w:r>'
rev_body += dele(3, 'Bob', '2026-01-03T11:00:00Z', 'DELONE')
rev_body += ins(4, 'Carol', '2026-01-04T12:00:00Z', 'INSC')
rev_body += '</w:p>\n'
rev_body += ('<w:p><w:moveFrom w:id="5" w:name="mv1" w:author="Dan" '
             'w:date="2026-01-05T13:00:00Z"><w:r><w:delText>MOVEDTEXT'
             '</w:delText></w:r></w:moveFrom></w:p>\n')
rev_body += ('<w:p><w:moveTo w:id="6" w:name="mv1" w:author="Dan" '
             'w:date="2026-01-05T13:00:00Z"><w:r><w:t>MOVEDTEXT</w:t>'
             '</w:r></w:moveTo></w:p>\n')
rev_body += ('<w:p><w:pPr><w:rPr><w:del w:id="7" w:author="Eve" '
             'w:date="2026-01-06T14:00:00Z"/></w:rPr></w:pPr>'
             '<w:r><w:t>aftermark</w:t></w:r></w:p>\n')
rev_body += '<w:p><w:r><w:t>tail</w:t></w:r></w:p>\n<w:sectPr/>\n'

make_docx(os.path.join(OUT, 'o06_revisions.docx'), rev_body,
          [('rIdSettings', REL + 'settings', 'settings.xml')],
          [('word/settings.xml', SETTINGS_TRACK)])


# ==== o07_struxmarks.docx =================================================

strux_body = (
    '<w:p><w:pPr><w:jc w:val="center"/>'
    '<w:pPrChange w:id="20" w:author="Alice" w:date="2026-02-01T09:00:00Z">'
    '<w:pPr><w:jc w:val="left"/></w:pPr></w:pPrChange></w:pPr>'
    '<w:r><w:rPr><w:b/>'
    '<w:rPrChange w:id="21" w:author="Alice" w:date="2026-02-01T09:00:00Z">'
    '<w:rPr/></w:rPrChange></w:rPr><w:t>changed para</w:t></w:r></w:p>\n'
    '<w:tbl><w:tblPr><w:tblW w:w="6000" w:type="dxa"/></w:tblPr>'
    '<w:tblGrid><w:gridCol w:w="3000"/><w:gridCol w:w="3000"/></w:tblGrid>'
    '<w:tr><w:tc>'
    '<w:tcPr><w:tcW w:w="3000" w:type="dxa"/>'
    '<w:cellIns w:id="22" w:author="Bob" w:date="2026-02-02T10:00:00Z"/>'
    '</w:tcPr><w:p><w:r><w:t>inserted cell</w:t></w:r></w:p></w:tc>'
    '<w:tc>'
    '<w:tcPr><w:tcW w:w="3000" w:type="dxa"/>'
    '<w:cellDel w:id="23" w:author="Bob" w:date="2026-02-02T10:00:00Z"/>'
    '</w:tcPr><w:p><w:r><w:t>deleted cell</w:t></w:r></w:p></w:tc>'
    '</w:tr></w:tbl>\n'
    '<w:p><w:r><w:t>tail</w:t></w:r></w:p>\n'
    '<w:sectPr><w:pgSz w:w="11906" w:h="16838"/>'
    '<w:sectPrChange w:id="24" w:author="Carol" w:date="2026-02-03T'
    '11:00:00Z"><w:sectPr><w:pgSz w:w="12240" w:h="15840"/></w:sectPr>'
    '</w:sectPrChange></w:sectPr>\n')

make_docx(os.path.join(OUT, 'o07_struxmarks.docx'), strux_body, [], [])


# ==== o01_objects.odt =====================================================

MATHML = (
    '<?xml version="1.0" encoding="UTF-8"?>\n'
    '<math:math xmlns:math="http://www.w3.org/1998/Math/MathML">'
    '<math:mrow><math:mi>x</math:mi><math:mo>+</math:mo><math:mn>1'
    '</math:mn></math:mrow></math:math>\n')
def odf_cell(value=None, text=''):
    if value is None:
        return ('<table:table-cell office:value-type="string"><text:p>'
                + text + '</text:p></table:table-cell>')
    return ('<table:table-cell office:value-type="float" office:value="'
            + str(value) + '"><text:p>' + str(value)
            + '</text:p></table:table-cell>')


def odf_row(*cells):
    return '<table:table-row>' + ''.join(cells) + '</table:table-row>'


CHART_DOC = (
    '<?xml version="1.0" encoding="UTF-8"?>\n'
    '<office:document-content '
    'xmlns:office="urn:oasis:names:tc:opendocument:xmlns:office:1.0" '
    'xmlns:chart="urn:oasis:names:tc:opendocument:xmlns:chart:1.0" '
    'xmlns:table="urn:oasis:names:tc:opendocument:xmlns:table:1.0" '
    'xmlns:text="urn:oasis:names:tc:opendocument:xmlns:text:1.0" '
    'xmlns:svg="urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0" '
    'xmlns:xlink="http://www.w3.org/1999/xlink" office:version="1.2">'
    '<office:body><office:chart>'
    '<chart:chart svg:width="3.2in" svg:height="2.0in" '
    'chart:class="chart:bar">'
    '<chart:title><text:p>Regional Sales</text:p></chart:title>'
    '<chart:legend chart:legend-position="end"/>'
    '<chart:plot-area chart:data-source-has-labels="both">'
    '<chart:axis chart:dimension="x" chart:name="primary-x">'
    '<chart:categories table:cell-range-address="local-table.$A$2:.$A$4"/>'
    '</chart:axis>'
    '<chart:axis chart:dimension="y" chart:name="primary-y"/>'
    '<chart:series chart:class="chart:bar" '
    'chart:values-cell-range-address="local-table.$B$2:.$B$4" '
    'chart:label-cell-address="local-table.$B$1"/>'
    '<chart:series chart:class="chart:bar" '
    'chart:values-cell-range-address="local-table.$C$2:.$C$4" '
    'chart:label-cell-address="local-table.$C$1"/>'
    '</chart:plot-area>'
    '<table:table table:name="local-table">'
    '<table:table-column table:number-columns-repeated="3"/>'
    + odf_row(odf_cell(None, ''), odf_cell(None, 'North'), odf_cell(None, 'South'))
    + odf_row(odf_cell(None, 'Q1'), odf_cell(10), odf_cell(14))
    + odf_row(odf_cell(None, 'Q2'), odf_cell(12), odf_cell(11))
    + odf_row(odf_cell(None, 'Q3'), odf_cell(16), odf_cell(18))
    + '</table:table>'
    '</chart:chart></office:chart></office:body>'
    '</office:document-content>\n')
ODT_CONTENT = (
    '<?xml version="1.0" encoding="UTF-8"?>\n'
    '<office:document-content '
    'xmlns:office="urn:oasis:names:tc:opendocument:xmlns:office:1.0" '
    'xmlns:text="urn:oasis:names:tc:opendocument:xmlns:text:1.0" '
    'xmlns:draw="urn:oasis:names:tc:opendocument:xmlns:drawing:1.0" '
    'xmlns:svg="urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0" '
    'xmlns:xlink="http://www.w3.org/1999/xlink" '
    'xmlns:style="urn:oasis:names:tc:opendocument:xmlns:style:1.0" '
    'office:version="1.2">\n'
    '<office:automatic-styles>'
    '<style:style style:name="fr1" style:family="graphic">'
    '<style:graphic-properties draw:fill="none" draw:stroke="none"/>'
    '</style:style>'
    '</office:automatic-styles>\n'
    '<office:body><office:text>\n'
    '<text:p text:style-name="Standard">Object: '
    '<draw:frame draw:style-name="fr1" text:anchor-type="as-char" '
    'svg:width="1.2in" svg:height="0.5in">'
    '<draw:object xlink:href="./Object1/"/>'
    '<draw:image xlink:href="ObjectReplacements/preview1.png"/>'
    '</draw:frame></text:p>\n'
    '<text:p text:style-name="Standard">Chart: '
    '<draw:frame draw:style-name="fr1" text:anchor-type="as-char" '
    'svg:width="3.2in" svg:height="2.0in">'
    '<draw:object xlink:href="./Object2/"/>'
    '<draw:image xlink:href="ObjectReplacements/preview2.png"/>'
    '</draw:frame></text:p>\n'
    '<text:p text:style-name="Standard">Positioned: '
    '<draw:frame draw:style-name="fr1" text:anchor-type="paragraph" '
    'svg:x="1.0in" svg:y="0.5in" svg:width="2.5in" svg:height="1.5in">'
    '<draw:object xlink:href="./Object3/"/>'
    '<draw:image xlink:href="ObjectReplacements/preview3.png"/>'
    '</draw:frame></text:p>\n'
    '<text:p text:style-name="Standard">Page: '
    '<draw:frame draw:style-name="fr1" text:anchor-type="page" '
    'svg:x="4.0in" svg:y="4.0in" svg:width="2.0in" svg:height="1.2in">'
    '<draw:object xlink:href="./Object4/"/>'
    '<draw:image xlink:href="ObjectReplacements/preview4.png"/>'
    '</draw:frame></text:p>\n'
    '</office:text></office:body></office:document-content>\n')
ODT_MANIFEST = (
    '<?xml version="1.0" encoding="UTF-8"?>\n'
    '<manifest:manifest xmlns:manifest="urn:oasis:names:tc:opendocument:'
    'xmlns:manifest:1.0" manifest:version="1.2">'
    '<manifest:file-entry manifest:full-path="/" '
    'manifest:media-type="application/vnd.oasis.opendocument.text"/>'
    '<manifest:file-entry manifest:full-path="content.xml" '
    'manifest:media-type="text/xml"/>'
    '<manifest:file-entry manifest:full-path="Object1/" '
    'manifest:media-type="application/vnd.oasis.opendocument.formula"/>'
    '<manifest:file-entry manifest:full-path="Object2/" '
    'manifest:media-type="application/vnd.oasis.opendocument.chart"/>'
    '<manifest:file-entry manifest:full-path="Object3/" '
    'manifest:media-type="application/vnd.oasis.opendocument.chart"/>'
    '<manifest:file-entry manifest:full-path="Object4/" '
    'manifest:media-type="application/vnd.oasis.opendocument.chart"/>'
    '<manifest:file-entry '
    'manifest:full-path="ObjectReplacements/preview1.png" '
    'manifest:media-type="image/png"/>'
    '<manifest:file-entry '
    'manifest:full-path="ObjectReplacements/preview2.png" '
    'manifest:media-type="image/png"/>'
    '<manifest:file-entry '
    'manifest:full-path="ObjectReplacements/preview3.png" '
    'manifest:media-type="image/png"/>'
    '<manifest:file-entry '
    'manifest:full-path="ObjectReplacements/preview4.png" '
    'manifest:media-type="image/png"/>'
    '</manifest:manifest>\n')

odt_path = os.path.join(OUT, 'o01_objects.odt')
with zipfile.ZipFile(odt_path, 'w') as z:
    z.writestr(zipfile.ZipInfo('mimetype'),
               'application/vnd.oasis.opendocument.text',
               compress_type=zipfile.ZIP_STORED)
    z.writestr('META-INF/manifest.xml', ODT_MANIFEST,
               compress_type=zipfile.ZIP_DEFLATED)
    z.writestr('content.xml', ODT_CONTENT,
               compress_type=zipfile.ZIP_DEFLATED)
    z.writestr('Object1/content.xml', MATHML,
               compress_type=zipfile.ZIP_DEFLATED)
    z.writestr('Object2/content.xml', CHART_DOC,
               compress_type=zipfile.ZIP_DEFLATED)
    object_styles = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<office:document-styles xmlns:office="urn:oasis:names:tc:'
        'opendocument:xmlns:office:1.0" office:version="1.2"/>\n')
    z.writestr('Object2/styles.xml', object_styles,
               compress_type=zipfile.ZIP_DEFLATED)
    z.writestr('Object3/content.xml', CHART_DOC,
               compress_type=zipfile.ZIP_DEFLATED)
    z.writestr('Object3/styles.xml', object_styles,
               compress_type=zipfile.ZIP_DEFLATED)
    z.writestr('Object4/content.xml', CHART_DOC,
               compress_type=zipfile.ZIP_DEFLATED)
    z.writestr('Object4/styles.xml', object_styles,
               compress_type=zipfile.ZIP_DEFLATED)
    z.writestr('ObjectReplacements/preview1.png', PNG_GREEN,
               compress_type=zipfile.ZIP_DEFLATED)
    z.writestr('ObjectReplacements/preview2.png', PNG_RED,
               compress_type=zipfile.ZIP_DEFLATED)
    z.writestr('ObjectReplacements/preview3.png', PNG_RED,
               compress_type=zipfile.ZIP_DEFLATED)
    z.writestr('ObjectReplacements/preview4.png', PNG_RED,
               compress_type=zipfile.ZIP_DEFLATED)
print('wrote', odt_path)


# ==== wpd02_hdrftr.wpd (WP6.1) ============================================

def wp6_group(gid, sub, nondele=b'', dele=b'', prefix_ids=()):
    """WP6 variable-length group, same wire layout as mkwpd04.py."""
    flags = 0x80 if prefix_ids else 0x00
    size = (1 + 1 + 2 + 1 + (1 + 2 * len(prefix_ids) if prefix_ids else 0)
            + 2 + len(nondele) + len(dele) + 2 + 1)
    g = bytes([gid, sub]) + struct.pack('<H', size) + bytes([flags])
    if prefix_ids:
        g += bytes([len(prefix_ids)])
        g += b''.join(struct.pack('<H', p) for p in prefix_ids)
    g += struct.pack('<H', len(nondele)) + nondele + dele
    g += struct.pack('<H', size) + bytes([gid])
    return g


def wp6_gen_text(stream):
    """GeneralTextPacket payload: one text block of a WP6 subdocument."""
    return (struct.pack('<H', 1) + b'\x00' * 4
            + struct.pack('<I', len(stream)) + stream)


# packet ids: 1 = header subdocument, 2 = footnote subdocument
#             (referenced from inside the header), 3 = footer subdocument
footnote_on = wp6_group(0xD7, 0x00, prefix_ids=[2])
footnote_off = wp6_group(0xD7, 0x01)
header_stream = (b'Header text.' + footnote_on + footnote_off + b'\xcc')

doc = bytearray()
doc += b'Body text.'
doc += wp6_group(0xD6, 0x00, nondele=b'\x03', prefix_ids=[1])   # header A all
doc += wp6_group(0xD6, 0x02, nondele=b'\x03', prefix_ids=[3])   # footer A all
doc += b'\xcc'

packets = [
    (0x00, 0x08, wp6_gen_text(header_stream)),                  # id 1
    (0x00, 0x08, wp6_gen_text(b'Note in header.\xcc')),         # id 2
    (0x00, 0x08, wp6_gen_text(b'Footer text.\xcc')),            # id 3
]

idx_hdr_off = 0x18
idx_hdr = struct.pack('<HH', 0, len(packets) + 1) + bytes(10)

data_off = idx_hdr_off + 14 + len(packets) * 14
indices = b''
payload = b''
for flags, typ, data in packets:
    indices += struct.pack('<BBHHII', flags, typ, 1, 0,
                           len(data), data_off + len(payload))
    payload += data
doc_off = data_off + len(payload)

hdr = bytearray(idx_hdr_off)
hdr[0] = 0xFF
hdr[1:4] = b'WPC'
struct.pack_into('<I', hdr, 4, doc_off)
hdr[8:12] = bytes([0x01, 0x0A, 0x02, 0x01])
struct.pack_into('<H', hdr, 12, 0)
struct.pack_into('<H', hdr, 14, idx_hdr_off)
total = doc_off + len(doc)
struct.pack_into('<H', hdr, 20, total)

blob = bytes(hdr) + idx_hdr + indices + payload + bytes(doc)
assert len(blob) == total
write('wpd02_hdrftr.wpd', blob)


# ==== math.md / math.tex ==================================================

write('math.md',
      '# Math test\n\n'
      'Inline $x^2 + y_i$ here.\n\n'
      'Display:\n\n'
      '$$e^{i\\pi} + 1 = 0$$\n')

write('math.tex',
      '\\documentclass{article}\n'
      '\\begin{document}\n'
      'Inline $a^2+b^2=c^2$ math.\n\n'
      '\\begin{equation}\n'
      '  \\frac{1}{2} + \\sqrt{x}\n'
      '\\end{equation}\n'
      '\\end{document}\n')
