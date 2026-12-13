# Abinova — A new way, built on AbiWord's fundamentals

**Abinova** is an experimental fork of the **AbiWord** word
processor (upstream base 3.1.90) taking its own direction: a
GTK4-only toolkit port, a LibreOffice NotebookBar-style ribbon UI,
all document formats compiled into the core library (no plugins),
and a repository-wide audit of historical Debian/Launchpad bug
reports. Current stable release: **4.2.0**; see `CHANGELOG.md`
for the categorized change list.

The native format keeps the AWML vocabulary but writes it under
the new `.abwn` extension with `<abinova>` as the root element,
the repository `abwn.dtd` doctype, and optional password
encryption — a distinct serialization, so `.abwn` files do **not**
open in AbiWord. Legacy `.abw`/`.awt` documents (and their
compressed variants) still open unchanged, and the `abiword.*`
metadata keys and `abiword:` ODF attributes are preserved for
interoperability.

The fork is focused on:

- **Built-in OpenDocument (ODT/ODF) support** — import, export, flat
  XML (`.fodt`), encryption, and RDF metadata implemented in the core
  library rather than as a plugin.
- **Built-in Office Open XML (DOCX) support** — the former `openxml`
  plugin now lives in `src/wp/impexp/openxml/` and is compiled into
  the core library: open, save, save-as and edit of `.docx`, including
  document properties (`docProps/core.xml` + `docProps/app.xml`)
  round-trip.
- **Built-in EPUB support** — the former `epub` plugin now lives in
  `src/wp/impexp/epub/` and is compiled into the core library:
  EPUB 3.3 import and export, plus the export-options dialog.
- **Built-in grammar checking** — the former `grammar` plugin now
  lives in `src/wp/ap/grammar/` (vendored hunspell 1.7.6 backend);
  sentence-level checking runs through the existing grammar-squiggle
  pipeline, gated by the `AutoGrammarCheck` preference.
- **MS Word (.doc) support** — bundled `wv-1.2.9` in `thirdparty/`,
  patched for the buffer overflows reported against libwv-1.2.
  Password-protected Word 97+ documents open via the password dialog
  (`ABINOVA_PASSWORD` for headless use); both XOR-obfuscated and RC4
  1.1 encryption are supported.
- **Bundled fonts** — a curated, redistributable font collection is
  installed with the application and registered with fontconfig at
  startup, so documents render consistently without relying on
  system-installed fonts.
- **Built-in Markdown support** — open, edit, save and save-as for
  `.md` files, implemented in the core import/export library (not a
  plugin).
- **Built-in LaTeX support** — open, edit, save and save-as for
  `.tex` files, implemented in the core import/export library (not a
  plugin).
- **Repository cleanup** — obsolete plugins and dead files removed;
  Debian-reported bugs fixed against the actual implementation.
- **Ribbon-only UI, English-only** — the classic menubar and the
  plugin module system are gone, and the UI ships in English only
  (the `.strings` translation catalog and `po/` files were removed
  because the ribbon is hard-coded English).

## Plugin cleanup

Two kinds of plugin removal were done: **integrated** plugins moved
into the core library (`src/wp/impexp/`, `src/wp/ap/`), and **removed**
plugins whose code was deleted outright.

### Integrated into the core library

These formats/features no longer ship as loadable plugins — they are
compiled into `libabinova` and are always available:

| Former plugin | Now | Notes |
|---------------|-----|-------|
| `opendocument` | `src/wp/impexp/odf/` | ODT/flat-ODT import+export, encryption, RDF |
| `openxml` | `src/wp/impexp/openxml/` | DOCX import+export, doc properties |
| `epub` | `src/wp/impexp/epub/` | EPUB 3.3/2 import+export + options dialog |
| `grammar` | `src/wp/ap/grammar/` | sentence checking via vendored Hunspell |
| `wordperfect` | `src/wp/impexp/wordperfect/` | `.wpd`/`.wp` + MS Works via vendored libwpd/libwps |
| `wpg` | `src/wp/impexp/wpg/` | `.wpg` images via vendored libwpg |
| `mht` | `src/wp/impexp/mht/` | `.mht`/`.mhtm`/`.mhtml`; optional libtidy |
| `wmf` | `src/wp/impexp/wmf/` | `.wmf`/`.apm` via system libwmf (`HAVE_LIBWMF`) |
| `emf` | `src/wp/impexp/emf/` | `.emf` via in-tree EMR-record renderer (no deps) |
| `latex` | `src/wp/impexp/xp/ie_*_LaTeX.cpp` | `.tex` import+export |
| — (new) | `src/wp/impexp/xp/ie_*_Markdown.cpp` | `.md` import+export, was never a plugin |

Legacy `.doc` import is likewise built in via bundled `wv-1.2.9`
(`thirdparty/`), and Hunspell grammar checking is compiled in — none
of these appear in the plugin list any more. The vendored libraries
are inventoried in `thirdparty/VENDORED.json` (per-file local deltas
vs upstream, verified by `tools/vendor-check.py`) with the upgrade
procedure in `thirdparty/UPGRADING.md`. The manifest also records a
per-library CVE review (`advisories` / `advisory_note`): every
vendored version is currently past all published CVEs — wv-1.2.9's
old ones are fixed before its version, and its unpatched-bug class is
covered by the in-tree hardening patch set.

### Removed plugins

Deleted because they were dead code, unmaintained, duplicated
built-in functionality, or depended on services/toolkits that no
longer exist:

- **Collaboration: `collab`, `ots`** — the real-time collaboration
  framework depended on abandoned telepathy/loudmouth-era backends
  (XMPP share, TCP tunnel, Sugar, service recordings) that no longer
  build or have servers to talk to. Removing it also closed the
  Launchpad crash reports filed against the collab accounts/dialogs
  (LP#1711244, LP#673045, LP#673052, LP#674721, LP#295596).
- **Web services: `google`, `wikipedia`, `urldict`, `gdict`** —
  talked to discontinued Google/Wikipedia/dict.org endpoints over
  GTK2-era networking.
- **Obsolete formats/importers**: `aiksaurus` (thesaurus plugin —
  thesaurus is core), `applix`, `bmp`, `clarisworks`, `docbook`,
  `eml`, `garble`, `gda` (GNOME-DB), `gimp`, `goffice` (Gnumeric
  component embedding — also closed LP#388971), `hancom`, `hrtext`,
  `iscii`, `kword`, `loadbindings`, `mathview` (GtkMathView widget —
  MathML is handled in-core), `mif`, `mswrite`, `openwriter`,
  `opml`, `paint`, `passepartout`, `pdb`, `pdf` (experimental PDF
  import — PDF remains an export target), `presentation`, `psion`,
  `s5`, `sdw`, `t602`, `testharness`, `wml`, `xslfo`.
- **Redundant graphics plugin**: `rsvg` — the core SVG importer and
  the GdkPixbuf loader already handle `.svg` natively.
- **Developer/misc**: `command` (remote-control pipe) and the
  GTK2-only `--enable-menubutton` code path.

### Remaining plugins

None — every importer/exporter is compiled into `libabinova` and
registered centrally in `src/wp/impexp/xp/ie_impexp_Register.cpp`.
The dynamic plugin machinery itself (module loader, module
manager, plugin-manager dialog, plugin preferences, `plugins/`
and `src/plugins/` build trees, and the generated `plugin-*` m4
files) has been removed entirely, so there is no plugin list at
all.

> **Disclaimer:** This is an experimental project. It is provided
> **as is, without any warranty** of any kind, express or implied.
> The author(s) accept **no responsibility or liability** for any
> damage, data loss, or other consequences arising from its use.
> Use at your own risk.

> **Version:** the current release is **4.2.0** — all major
> features below are shipped. See `CHANGELOG.md` for the
> per-release change list.

## Table of contents

- [Plugin cleanup](#plugin-cleanup)
- [Highlights of changes](#highlights-of-changes)
  - [Document formats](#document-formats)
  - [Ribbon UI (LibreOffice NotebookBar-style)](#ribbon-ui-libreoffice-notebookbar-style)
  - [GTK4 runtime fixes](#gtk4-runtime-fixes-this-round)
  - [Debian bug audit](#debian-bug-audit)
  - [Ubuntu Launchpad bug fixes](#ubuntu-launchpad-bug-fixes)
  - [Fonts](#fonts)
  - [Bug fixes (Debian-reported)](#bug-fixes-debian-reported)
- [The .abwn document format](#the-abwn-document-format)
- [Per-commit modification log](#per-commit-modification-log)
- [Repository layout](#repository-layout)
- [Building](#building)
- [Known issues](#known-issues)
- [Libraries and references](#libraries-and-references)
- [License](#license)

## Highlights of changes

### Document formats

- **Charts and SmartArt diagrams** (4.2.0): DOCX charts import as
  real embedded chart objects — bar/column, line, pie, scatter and
  area render through Cairo from the cached literals, inline or as
  positioned frames — and round-trip their original chart XML,
  workbook, style and colour parts byte-for-byte.  ODF charts get
  the same treatment through their embedded object directories.
  Charts can be created from the ribbon (Insert → Illustrations →
  Chart) and edited in-app as source text, with the edited values
  written back into a literal DrawingML chart part.  On ODT export
  DrawingML/native charts convert to real ODF chart objects rather
  than degrading to bitmaps, readable by LibreOffice.  DOCX SmartArt
  diagrams carrying the producer's pre-computed shape cache render
  as scalable posters while their data/layout/style parts
  round-trip verbatim.
- **Built-in ODF core** (`src/wp/impexp/odf/`): the old `opendocument`
  plugin was removed and its implementation migrated into the core
  import/export library.
  - Open / save / save-as for `.odt`.
  - Flat ODF (`.fodt`) import, including `office:binary-data` embedded
    images decoded via base64.
  - **Encrypted ODF**: decrypt on open with a GTK password dialog
    (`ABINOVA_PASSWORD` env var for headless use); encrypt on save via
    a "Encrypt with password" checkbox + password/confirm fields in
    the ODF Save As dialog. Crypto is self-contained: PBKDF2-SHA1 +
    Blowfish CFB64 (vendored from OpenSSL 4.0.2, Apache-2.0) — no
    libgcrypt dependency.
  - **Encrypted `.abwn`**: the same save-dialog password UI now also
    works for the native format (AES-256-GCM + PBKDF2-HMAC-SHA-256
    envelope) — see *Password-protected `.abwn` files*.
  - **RDF metadata**: built-in RDF/XML parser (`ODi_RDFParser`) and
    serializer (`toRDFXML`) — no libredland dependency. `manifest.rdf`
    round-trips through open/save.
  - **Tracked-changes import**: `text:tracked-changes` regions map to
    real document revisions with author/date from
    `office:change-info`. `text:change-start`/`text:change-end` ranges
    mark spans `+id`/`!id`; `text:change` marks replay the deleted
    content stored in the region's `text:deletion` as `-id` runs.
    Deleted paragraph marks become the `para-mark-rev` property.
  - **Tracked-changes export**: `.odt` saves emit a real
    `<text:tracked-changes>` table — insertion/format-change regions
    bracket the changed runs, deletions store their removed content in
    the region payload, and every region records author/date via
    `office:change-info`, so edits survive a round trip instead of
    being flattened.
- **OpenXML fixes**: listener-state fixes for footer tables and
  equations; shared XSLT data restored.
- No loadable plugins remain — every importer/exporter is
  compiled into `libabinova` (see *Plugin cleanup* above).
- **Built-in Markdown** (`src/wp/impexp/xp/ie_imp_Markdown.cpp` /
  `ie_exp_Markdown.cpp`): full read/write for `.md`, `.markdown`,
  `.mdown`, `.mkd`, `.mkdn` and the `text/markdown` MIME type.
  Syntax follows CommonMark plus the Zettlr Markdown Compendium
  (https://docs.zettlr.com/en/editor/markdown-compendium.html):
  - ATX (`#`) and setext (`===` / `---`) headings mapped to the
    `Heading 1`-`Heading 4` paragraph styles.
  - `**bold**`, `*italic*`, `***both***`, `~~strike~~`, inline
    `` `code` `` (Courier New) with backslash escapes.
  - `[text](url)` hyperlinks (real Abinova link objects),
    `<scheme://...>` autolinks, `![alt](path)` image embedding.
  - Bullet (`-`/`*`/`+`), ordered (`1.`) and task (`[ ]`/`[x]`)
    lists, nested by indentation, as real Abinova lists.
  - `>` blockquotes (`Block Text` style), fenced/indented code
    blocks (`Plain Text` style), `---`/`***` horizontal rules
    (paragraph bottom border), GFM pipe tables with column
    alignment, and hard line breaks (two trailing spaces or `\`).
  - YAML frontmatter (`---` at file start) is parsed into document
    metadata (`dc.title`, `dc.creator`, `dc.date`, `dc.subject`,
    `abiword.keywords`) instead of being shown as text.
  - Reference links/images (`[text][id]` + `[id]: url` definitions)
    resolve; definition lines are consumed rather than displayed.
  - Footnotes (`[^id]` refs + `[^id]: text` definitions) become real
    Abinova footnote objects.
  - Inline `$...$` and fenced `$$...$$`/`math` blocks are imported
    as real equation objects — the LaTeX source is converted to
    MathML by the built-in typesetter and rendered live; sources
    that fail conversion keep their TeX source as italic text
    (truncated with an ellipsis for pathologically large input).
    Export writes equation objects back as `$...$`/`$$...$$`.
  - Mermaid fenced blocks are rendered to a PNG diagram by the
    built-in renderer (`ut_mermaid`) and embedded as an image;
    documents without rendering support keep the source text.
  - Raw HTML blocks are reduced to their readable text content;
    `<!-- -->` comments are dropped.
  - Emoji shortcodes (`:smile:`, `:heart:`, …) convert to Unicode.
  - Export writes the same constructs back, so a document round-trips
    through Markdown without losing its formatting structure.
- **Built-in LaTeX** (`src/wp/impexp/xp/ie_imp_LaTeX.cpp` /
  `ie_exp_LaTeX.cpp`): full read/write for `.tex`, `.latex` and
  `.ltx` files — the old `latex` plugin was removed and its exporter
  migrated into the core import/export library, and a new importer
  was added. Syntax follows the LaTeX project
  (https://www.latex-project.org/):
  - `\documentclass` / `\usepackage` preamble parsing,
    `\title` / `\author` / `\date` with `\maketitle` mapped to the
    `Title` style.
  - `\part`, `\chapter`, `\section` … `\subparagraph` (starred forms
    included) mapped to `Heading 1`-`Heading 4`.
  - `\textbf`, `\textit`, `\emph`, `\texttt`, `\underline`,
    `\textsuperscript` / `\textsubscript` and the `{ \bf ... }`-style
    declarations mapped to real character formatting.
  - `itemize` / `enumerate` / `description` environments as real
    Abinova lists, including nesting.
  - `quote` / `quotation` / `verse` (`Block Text` style),
    `verbatim` / `lstlisting` (`Plain Text` + Courier New),
    `center` / `flushleft` / `flushright` alignment environments,
    `tabular` / `array` / `longtable` tables, `\includegraphics`
    image embedding, `\footnote` (real footnote objects),
    `\hrule` (paragraph bottom border) and `\newpage` /
    `\clearpage` / `\pagebreak` page breaks.
  - Comments (`%`), escaped specials (`\%` `\&` `\_` `\#` `\{`
    `\}` `\$`), `~` non-breaking spaces, quote and dash ligatures
    (` `` `, `''`, `---`, `--`), accent commands (`\'`, `\"`, `\^`,
    `\~`, ``\` ``, `\c`, …) and Latin-1 ligature commands
    (`\ae`, `\oe`, `\ss`, …).
  - Inline `$...$`, `$$...$$` and `\( ... \)` math plus
    `equation` / `align` / `displaymath` environments are imported
    as styled text; existing MathML equations are exported back to
    LaTeX through the built-in MathML→LaTeX converter
    (`ie_math_convert`, xsltml stylesheets).
  - Export writes `\documentclass` + preamble, sectioning commands,
    lists, tables and formatting commands, so a document round-trips
    through LaTeX without losing its formatting structure.
- **EPUB support modernized to EPUB 3.3** (now built-in): `version="3.0"` packages
  with the required `dcterms:modified` metadata, `properties="nav"`
  on the navigation document and `properties="mathml"` on MathML
  content (replacing the draft-era `mathml="true"` and `profile`
  attributes), `xmlns:epub` declared on content documents, BCP 47
  language tags (`en-US`, not `en_US`), and `urn:uuid:` identifiers.
  Chapter splitting is configurable by heading level (export dialog,
  or the `split-level` export property), the first document image is
  declared as the cover, and notes carry `epub:type` semantics.
  EPUB 3 is now the default export version; EPUB 2 remains available.
  Import keeps chapter images as data items with their media types,
  maps Dublin Core metadata to document properties, applies basic
  CSS (element/`.class`/`#id` selectors plus inline `style=`) for
  font size/weight/style, alignment and margins, and reconstructs
  real footnotes/endnotes from `epub:type` noteref/footnote markup.
- **WordPerfect plugin refreshed**: vendored `libwps` updated from
  0.4.11 to 0.4.14 (current upstream); `libwpd-0.10.3` already
  matches upstream.
- **DOCX importer audited against modern OOXML / LibreOffice
  behaviour**: `mc:AlternateContent` markup-compatibility blocks are
  now handled per the spec — the `mc:Choice` branch is consumed and
  the entire `mc:Fallback` subtree is suppressed. Previously both
  branches were parsed, duplicating textboxes/drawings produced by
  Word 2010+ and LibreOffice. `w:sdt`/`w:sdtContent` content
  controls and `w14`/`w15` extension namespaces were verified to
  parse correctly.  Charts (`c:chart`) and SmartArt diagrams
  (`dgm`) import as real rendered objects — see the chart/diagram
  highlight below.  OLE objects (`o:OLEObject`), which have no
  renderer, import their `mc:Fallback` VML/picture preview
  (and `w:object` previews), keep the backing part's relationship
  reference as a property for round-trips, and leave a visible
  `[kind]`/`[ProgID]` marker when no preview exists instead of
  dropping the object.  Tracked-changes containers (`w:ins`, `w:del`,
  `w:moveFrom`, `w:moveTo`) import as real document revisions —
  consecutive same-author/same-date runs collapse into one revision,
  moves degrade to deletion+insertion pairs that keep their pairing
  metadata, and tracked paragraph-mark changes are recorded as the
  `para-mark-rev` paragraph property (the break itself stays live).
  Insertions/deletions render under All Markup and respond to the
  review tools — rather than flattening into plain text.  Export
  writes them back out: `w:ins`/`w:del` (`w:delText` payload),
  `w:moveFrom`/`w:moveTo` pairs, `w:*Change` property-change records
  and `w:trackChanges` in `settings.xml`, so a `.docx` round-trip no
  longer silently accepts all revisions.  Legacy
  `.doc` continues through bundled `wv-1.2.9`.
- **DOCX layout fidelity — multi-page pagination fixes**: a real-world
  CV that rendered on ~3 pages instead of Word's 2 exposed a chain of
  importer bugs, all now fixed:
  - `w:docDefaults` no longer hijacks the `Normal` style: the
    document's real `Normal` style is imported as `_Normal` and
    unstyled paragraphs resolve to it, so stray
    `w:after`/`w:line`/`w:sz` docDefaults stop inflating every
    paragraph.
  - Theme fonts resolve correctly: `w:themeFontLang` maps font
    ranges to *languages* (e.g. `en-US` → `Latn`) but theme
    `<a:font>` entries are keyed by ISO-15924 script and the Latin
    typeface lives under `latin` — lookups now fall back to the
    range's default script, so `asciiTheme="minorHAnsi"` yields
    Calibri instead of silently degrading to Times New Roman.
  - `w:rFonts` resolution now only considers the Latin-range
    attributes (`ascii`/`asciiTheme`, `hAnsi`/`hAnsiTheme`); a style
    that sets only `w:eastAsia`/`w:cs` (e.g. Verdana for CJK) no
    longer leaks that face onto Latin text — it inherits instead.
  - `word/fontTable.xml` is parsed for declared font-substitution
    metadata: when a referenced family is not installed, the entry's
    `w:altName` is used if it resolves to an installed font (e.g.
    Droid Serif → Times New Roman).  Export writes a `fontTable.xml`
    listing the fonts the document uses.
  - Embedded DOCX fonts (`w:embedRegular`/`w:embedBold`/etc., the
    XOR-obfuscated `.odttf` parts) are deliberately *not* loaded —
    de-obfuscating them would feed attacker-controlled font binaries
    to FreeType.  Missing faces are substituted via `w:altName` and
    the bundled font collection instead, and re-exported documents
    do not carry the embedded payloads.
  - `w:contextualSpacing` is honoured: consecutive same-style
    paragraphs (e.g. list items) collapse their inter-paragraph
    margins instead of summing them.
  - `w:pgMar` is applied to the section whose `sectPr` carries it
    instead of globally overwriting every section with the last
    sectPr's margins.
  - Paragraph-mark run properties (`w:pPr/w:rPr`) no longer leak
    `w:highlight`/`w:shd` onto the whole paragraph (only `w:sz`,
    which controls empty-paragraph height, is taken), and the
    paragraph that carries a `w:sectPr` break no longer paints
    borders — matching Word's border merging. The `.abw` format
    gained a `section-break` paragraph property for this (see
    below).
  - `.abw` extension: paragraphs may carry `section-break:1` to mark
    the paragraph whose mark terminates a Word section; layout uses
    it to suppress borders on the empty break mark. Older Abinova
    versions ignore the unknown property safely.
  - `w:spacing` inside `w:rPr` (expanded/condensed tracking) imports
    as the `char-spacing` character property and is rendered by
    widening each glyph cluster's advance at shape time — tracked-out
    cover-page titles render like Word's.
  - `wps:style` theme references (`a:lnRef`/`a:effectRef`/`a:fontRef`)
    resolve against the theme's `a:lnStyleLst`/`a:effectStyleLst`/
    font scheme — theme outlines, effect-list drop shadows and the
    font/color defaults apply to shapes and textbox runs that don't
    specify their own.
  - `wps:bodyPr@vert` vertical text boxes render: `vert`/`eaVert`/
    `mongolianVert` stack rotated lines right-to-left, `vert270`
    left-to-right, and `wordArtVert*` approximate as a 90° rotation;
    wrapping, anchoring and `spAutoFit` growth follow the rotated
    axes, and the `frame-text-direction` property round-trips
    through `.abwn`.
- **Image insertion supports modern formats**: beyond the native PNG,
  JPEG and SVG importers, every raster format the system's
  gdk-pixbuf loaders provide can be inserted (or opened directly as
  a document). On a typical desktop that includes WebP
  (`libpixbufloader-webp`), HEIC/HEIF and AVIF from iPhone photos
  and modern cameras (`libpixbufloader-heif`, backed by libheif),
  BMP, GIF, ICO, TIFF, TGA, XPM, WMF and EMF; JPEG XL (`.jxl`) works once
  the libjxl gdk-pixbuf loader package is installed. The Insert
  Picture type list is generated from the loaders actually present
  — whatever the list shows can really be imported — and images are
  decoded to PNG/SVG at insert time, so saved documents stay
  portable.
- **Grammar checker switched to Hunspell** (now built-in): the checker no
  longer uses link-grammar. A vendored `hunspell-1.7.6` is built in
  `thirdparty/` and the sentence walker now flags each
  misspelled word with the existing grammar-squiggle path. The
  `link-grammar-5.12.5` third-party tree (~43 MB) was removed.
  English dictionaries are searched for in `$DICPATH` first, then
  the XDG locations (`$XDG_DATA_HOME/hunspell`, i.e.
  `~/.local/share/hunspell` by default, plus `hunspell` under each
  `$XDG_DATA_DIRS` entry), the legacy `/usr/share/myspell`,
  `/usr/share/myspell/dicts` and `/usr/local/share/myspell` dirs,
  `~/Library/Spelling` + `/Library/Spelling` on macOS, and
  `%APPDATA%\hunspell`, `%LOCALAPPDATA%\hunspell` and `hunspell`
  next to the install dir on Windows.  Relocatable bundles stage
  dictionaries at `<bundle-root>/hunspell`; the app appends the
  bundle root to `XDG_DATA_DIRS` at startup and probes
  `<AbiSuiteLibDir>/hunspell` directly, so the enchant backends,
  the grammar checker and the hyphenator all find them even with
  no system dictionary install.  User and system dictionaries keep
  precedence — the bundled ones are a guaranteed baseline.
- **LibreOffice-style status bar**: the bottom bar now shows, left
  to right, page `Page: n/m`, live `N words, N characters` (via
  `FV_View::countWords`), the current paragraph style, insert /
  overwrite and input-mode indicators, document language and the
  zoom slider with `-`/`+` buttons and a percentage that opens the
  Zoom dialog.
- **LibreOffice-style font selector**: each entry in the toolbar
  font-name dropdown is rendered in its own typeface (the closed
  combo shows the active font the same way). The widget was ported
  from `GtkComboBox` to `GtkDropDown` + `GtkSortListModel` with a
  lazy `GtkListItemFactory`, so only visible rows load a font —
  the old cell-renderer path measured every one of ~2000 fonts on
  popup open and froze the UI for seconds. Type-to-search is
  enabled on the dropdown.
- **LibreOffice NotebookBar-style ribbon UI**: a complete
  alternative interface — File / Home / Insert / Design / Draw /
  References / Layout / Review / View / Help tabs plus contextual
  **Table** and **Equation** tabs, Word-style galleries and split
  buttons.
  See the [Ribbon UI](#ribbon-ui-libreoffice-notebookbar-style)
  section below for the tab-by-tab details.
- **Word-compatible built-in styles**: the style set in
  `pt_PT_Styles.cpp` now matches Word — `Normal` at 1.15 line
  spacing, `No Spacing`, `Title` (26 pt bold centred), `Subtitle`,
  `Heading 1`-`9` respecified to Word's sizes and spacing (16 / 14 /
  13 / 12-italic / 11 / 11 / 10 / 10 / 10 pt, keep-with-next),
  `Quote` / `Intense Quote` (0.5″ indent, 1.5 pt gray left rule),
  `Book Title`, `List Paragraph`, and character styles `Emphasis`,
  `Strong`, `Subtle`/`Intense Emphasis`, `Subtle`/`Intense
  Reference`. Legacy Abinova-only styles (`Block Text`,
  `Plain Text`, `Chapter`/`Section`/`Numbered Heading`) stay defined
  but are hidden from the Recommended list, and the `* List`
  pseudo-styles are filtered out of the gallery and pane entirely.
  The .doc importer maps `Heading 5`-`9`, `Title`, `Subtitle`,
  `Strong` and `Emphasis` again. The ribbon gallery renders tiles in
  Word order (`Normal`, `No Spacing`, `Heading 1`-`3`, `Title`,
  `Subtitle`, emphasis styles, quotes, …) with `<`/`>` overflow
  arrows, and a **Styles Pane** button docks a live side pane
  (current style readout, New Style…, Recommended/All filter, styled
  rows, Clear Formatting). Ribbon groups are separated by a visible
  1 px line, the Help tab uses large icon buttons, and **Check for
  Updates** queries the GitHub releases/tags API in a background
  thread and reports the result in a symmetric in-app dialog with a
  download link when a newer version exists.
- **Same-application clipboard deadlock fixed**: pasting data that
  Abinova itself had copied wedged the UI forever — the async
  `gdk_clipboard_read_async` path called back into our own
  `AbiContentProvider` on the main thread and deadlocked on a GLib
  mutex. `XAP_UnixClipboard::getData`/`getTextData` now detect a
  locally-owned clipboard (`gdk_clipboard_is_local`) and read the
  internal clipboard synchronously; the async round-trip is only
  used for foreign clipboard owners. Fixes all paste paths (Paste,
  Keep Text Only, Paste Special) and makes same-app paste faster.

### Ribbon UI (LibreOffice NotebookBar-style)

The only interface — modelled on LibreOffice Writer's
NotebookBar (`sw/uiconfig/swriter/ui/notebookbar.ui`). A
`GtkNotebook` presents **File / Home / Insert / Design /
Draw / References / Layout / Review / View / Help** tabs — **Home is the
default** —
plus contextual **Table Design**, **Table Layout**,
**Picture Format**, **Shape Format** and **Equation** tabs that
appear only while the caret is inside a table, on an object or on
an equation. The ribbon
is the only interface — the classic menubar/toolbar UI and its
Help → Interface switch were removed along with the `RibbonUI`
preference.

Ribbon mechanics: groups mix compact three-row button grids with
Word-style large icon-over-caption buttons (Paste, Find, Replace,
Select All), split buttons and glyph-only tiles
(bold/italic/underline, alignment). Most dropdowns open drawn
gallery popovers. Items dispatch through `menu.*`
GActions and toolbar edit methods, so
enablement, toggle and combo state stay in sync. Ribbon groups
are separated by a visible 1 px rule.

#### File tab

- New / Open / Save / Print / Export as large icon buttons,
  plus a Word-style **Document Properties** dialog.
- **Inspect Document** opens a Word-style **Document Inspector**:
  a checkbox dialog reporting identifying/hidden content —
  document properties and personal information, comments and
  their authors, hidden text, and tracked-change marks — where
  Remove Selected strips the checked categories (also available
  as the `removePersonalInfo` edit method for automation).
- **Recent Files** dropdown in the Document group: the most
  recently used documents (persisted across sessions), each row
  reopening the file; a Clear Recent Files row empties the list.
- **Settings** group: **Preferences** (the full Options dialog)
  and **RDF Settings** (the RDF editor), relocated from the
  classic Tools/RDF menus.

Classic-menu features that had no ribbon home were pruned by
design: Web Preview, Mail Merge, the Tabs dialog, the Format
Frame/Image menu entries, the Direction submenu, the Stylist menu
entry, document History, Revisions → New, Scripts and
Text → Table conversion were removed.

#### Home tab

- **Font**: the live font-family and font-size combos, style
  combo, text/highlight color pickers, Change Case, clear
  formatting, format painter.
- **Paragraph**: bullet/numbering presets, indent and
  line-spacing controls, alignment tiles, paragraph sort.
- **Styles**: a horizontally-scrolling live gallery — each tile
  renders the style's name in the style's own formatting and
  applies it on click, with `<`/`>` overflow arrows; a **Styles
  Pane** button docks a live side pane (current style readout,
  New Style…, Recommended/All filter, styled rows, Clear
  Formatting).
- **Clipboard**: a Word-style **split Paste button** — the icon
  pastes with formatting, the arrow opens "Paste Options:"
  (**Keep Text Only**, **Paste Special…**). After a paste, a Word-style
  **"(Ctrl)" paste-options tag** floats at the end of the inserted
  text — press Ctrl or click it to swap between **Keep Source
  Formatting**, **Merge Formatting**, **Keep Text Only** and
  **Paste Special…** as one undo step; it vanishes on the next
  edit, caret move or scroll. Paste Special lists
  the real clipboard formats: all `image/*` types are grouped as
  one "Picture" entry (best format auto-selected: PNG > SVG >
  JPEG…) and alias duplicates (text/plain vs UTF8_STRING,
  text/rtf vs application/rtf, text/html vs xhtml) are collapsed.
  The group's **Clipboard** launcher (also View → Clipboard) docks
  a Word-style **Clipboard history pane**: the last 20 copied/cut
  text payloads are listed most-recent-first, and clicking an entry
  pastes it at the caret.
- **Editing**: Find / Replace / Select All large buttons.

#### Insert tab

Laid out as large icon-over-caption buttons with two-line
labels, like Word's ribbon.

- **Pages**: **Cover Page** opens a scrolling gallery of
  A4-portrait preview cards (Frame, Motion, Sideline, Yearly,
  plus the Word-style Austin, Badge, Banded, Crop, Facet,
  Feathered, Filgree, Headiness, Integral, Ion Dark/Light,
  Retrospect, Semaphore, Slice Dark/Light, Viewmaster and Whip
  designs built from positioned shapes) — all drawn in code
  with a few small programmatically generated artwork pieces
  bundled in the binary (`tools/mkcoverart.py`; the Word
  originals ship non-redistributable raster art, so ours are
  original equivalents), no third-party artwork.
  Cover pages pull title/author from document metadata
  (`dc.title`/`dc.creator`, placeholders as fallback), add the
  current month/year, and are wrapped in a `_cover-page` marker
  bookmark so **Remove Current Cover** also removes the page
  break and restores the body to page 1; inserting a new cover
  replaces the old one in place. Plus Blank Page and Page Break.
- **Tables**: insert-table grid.
- **Illustrations**: Pictures (device or online URL), **Shapes**
  (gallery of ~85 LibreOffice-style SVG shapes recolored to the
  document accent), **Icons** (searchable docked side panel of
  Lucide icons by category — ISC-licensed,
  `artwork/lucide-LICENSE.txt`), **3D Illustrations** (FluentUI 3D emoji
  PNGs, MIT-licensed — `artwork/fluentui-emoji-LICENSE.txt`),
  **Screenshot** (area capture via the XDG Screenshot portal, with
  `gnome-screenshot` as fallback; the button is hidden when neither
  is available).
- **Media**: video/audio embeds into the document as playable
  objects — poster frame with a play badge, played through GTK4
  `GtkMediaFile`/`GtkVideo`; double-click activates. Media is stored
  as document data items so it survives `.abwn` and `.docx`
  round-trips (`word/media/*` + `a:videoFile`/`a:audioFile`/
  `p14:media` markup, matching Word). Unsupported file types fall
  back to a `file://` link; the Object popover's "Embedded Object…"
  embeds any file with system-handler activation.
- **Links**: the hyperlink dialog always opens; with no
  selection its "Text to display" field creates the link text,
  matching Word. Clicking a link passes its target through a scheme
  allowlist — `http`/`https`/`ftp`/`mailto` and non-runnable local
  files open normally, while `javascript:`, `data:` and other
  executable-handler schemes are refused.
- **Comments**: insert comment (see the Review tab).
- **Header & Footer**: Word-style built-in galleries — 21 header
  designs and 20 footer designs (Blank, Austin, Badge, Banded,
  Crop, Facet Even/Odd, Feathered, Filigree, Headlines, Integral,
  Ion Dark/Light, Retrospect, Semaphore, Slice, ViewMaster,
  Whisp…) drawn as preview cards and generated in code with
  shaded bands, border rules, tab-stop columns and real
  page-number/page-count fields; Edit Header/Footer and Remove
  Header/Footer rows sit at the bottom of each gallery.
- **Text**: **WordArt** (a 15-preset gallery whose tiles are
  rendered with the real effects — gradient fills, outlines,
  drop shadows, reflections; presets apply `text-outline` /
  `text-gradient` / `text-shadow` / `text-reflection` character
  properties and reset the effects they do not specify), Draw
  Text Box / Draw Vertical Text Box (a real `frame-rotation:90`
  frame), Signature Line (a Word-style Signature Setup dialog that
  inserts a bordered signature-line object, exported to DOCX as an
  `o:signatureline`), Drop Cap and an Object popover.
- **Symbols**: **Equation** opens a gallery of fourteen preset
  formulas typeset live by the built-in math engine plus
  **Insert New Equation…** (LaTeX dialog); also the Symbol
  dialog. Alt+= inserts an equation (the selection becomes the
  equation's LaTeX source, or the editor opens).
- **Insert File…** handles RTF among other formats.

#### Design tab

Word's Design ribbon — coordinated document-wide look changes
and page-background controls. The tab splits into three groups:
**Themes** (its own group), **Document Formatting** and
**Page Background**.

- **Document Formatting**: a clickable tile gallery of built-in
  style sets (Default, Basic, Centered, Lines, Shaded) — each tile
  previews the set's Title/Heading/Body look, a click rewrites the
  Heading/Title/Body style definitions in one shot (heading
  colour, alignment, under-heading rules and shaded bands change
  across the whole document at once while keeping the
  document's body font); the chevron opens the full list.
  Beside it, stacked dropdowns: **Colors**/**Fonts** and
  **Paragraph Spacing**/**Effects**/**Set as Default**.
- **Themes**: named themes (Craft, Studio, Gallery, Atelier,
  Darkroom, Sketchbook) that apply a coordinated heading/body
  font pair and accent palette in one step.
- **Paragraph Spacing**: Word's document-wide spacing presets
  (No Paragraph Space, Compact, Tight, Open, Relaxed, Double)
  that rewrite the default space-before/space-after and line
  spacing on the Normal style in one step — based-on styles
  inherit the line-height change.
- **Colors**: theme palettes (Office, Grayscale, Blue, Green,
  Red) that re-tint the accent/subtitle/body colours of the
  named styles.
- **Fonts**: heading/body family pairs (Calibri Light/Calibri,
  Cambria/Calibri, Georgia, Arial, Garamond, Trebuchet MS)
  applied to the named styles.
- **Set as Default**: writes the document's current style table
  into the `normal.awt` template that new documents are created
  from — every new document then opens with the applied style
  set/theme. Only the template's `<styles>` section is replaced;
  page size, boilerplate content and other template data are
  preserved.
- **Watermark**: Word's built-in text stamps (CONFIDENTIAL,
  DO NOT COPY, DRAFT, SAMPLE, ASAP, URGENT) plus **Custom
  Watermark…** (a small dialog for free-form stamp text with
  optional font, colour and size), **Picture Watermark…** and
  **Remove Watermark** — painted as a washed-out diagonal stamp
  (or centred image) behind the content of every page, stored as
  `page-watermark-*` section properties so it survives `.abwn`
  round-trips.
- **Page Borders**: Box, Thick Box, Double, Dashed, Wave and
  Edge of Page presets plus **No Border** — rules around the
  text area or the paper edge, stored as the OOXML
  `w:pgBorders`-style `page-border-*` section properties shared
  with `.docx`/`.doc` import. **Page Color** is a Word-style
  dropdown — **No Color**, the 40-swatch palette applied
  document-wide, and **More Colors…** opening the full colour
  dialog — which rounds out the Page Background group.

All the galleries dispatch real edit methods — `designTheme`,
`styleSetApply`, `paraSpacing`, `themeColorsApply`,
`themeFontsApply`, `pageWatermark`, `pageColor` and
`pageBorders` — so the control channel can drive them for
automation.

#### References tab

- **Table of Contents**: gallery of Automatic, Classic,
  Contemporary, Formal, Modern, Simple and Manual presets
  (Carlito-based `Contents N`/`Contents Header` styles persisted
  in `.abw`), an Add Text dropdown with `toc-level:0`–`4`
  paragraph control, Update/Remove Table.
- **Footnotes**: Insert Footnote/Endnote (Word's
  **Ctrl+Alt+F** / **Ctrl+Alt+D** shortcuts), note navigation,
  Show Notes, and footnote↔endnote **conversion** — the Next
  Footnote dropdown offers Convert All Footnotes to Endnotes,
  Convert All Endnotes to Footnotes and Swap Footnotes and
  Endnotes, preserving note formatting through an RTF round-trip
  in a single undoable operation. Endnotes draw the same
  separator line above the first endnote that footnotes have.
- **Captions**: Insert Caption with per-label numbering
  (`Figure Caption` style, custom labels, above/below position),
  Insert Table of Figures (a TOC sourced from caption styles),
  Cross-reference (bookmark text as a `#bookmark` hyperlink, or
  a live `page_ref` page number).
- **Index**: Mark Entry plus Insert/Update Index (sorted
  entries, `main:sub` sub-entries, live page fields).
- **Citations**: Insert Citation, Manage Sources and Insert
  Bibliography (APA/MLA/Chicago/IEEE from document metadata);
  Mark Citation plus Insert/Update Table of Authorities grouped
  by category.
- Marked entries are real bookmarks (`_idx_N`, `_toa_<cat>_N`,
  `_bib_N`); generated sections are wrapped in marker bookmarks
  (`_genidx`/`_gentoa`/`_genbib`) so Update and Remove can locate
  them; all of it round-trips through the `.abw` exporter.

#### Layout tab

- **Page Setup** — large dropdown buttons: **Margins**
  (Normal / Narrow / Moderate / Wide / Mirrored gallery with
  page-glyph illustrations, the current preset checkmarked, plus
  Custom Margins…), **Orientation** (Portrait / Landscape),
  **Size** (the full `fp_PageSize` list including Executive and
  8.5×13, scrollable, plus More Paper Sizes…), **Columns**
  (One / Two / Three, Left / Right disabled, More Columns…),
  **Breaks** (page / column breaks and next-page / continuous /
  even / odd section breaks), **Line Numbers** and
  **Hyphenation** (option dialogs that store the document
  properties pending layout-engine support).
- **Paragraph**: Left/Right indent and Before/After spacing spin
  fields synced to the caret.
- **Arrange** (working): Position presets, Wrap modes and Align
  dropdowns, Bring Forward / Send Backward Z-ordering
  (persistent `frame-stack-order`), a docked **Selection Pane**
  (front-to-back object list with hide/reorder/rename via
  `frame-hidden` and `frame-name`), and Word-style **Group** and
  **Rotate** popovers: objects ticked in the Selection Pane
  combine into a persistent `frame-group` that drags, restacks
  and rotates as one unit; Rotate offers Right/Left 90°,
  horizontal/vertical flips and a custom angle
  (`frame-rotation`/`frame-flip-*` — all persisted in `.abw` and
  honoured by PDF export).
- Custom Margins… / More Paper Sizes… / Format → Document open a
  Word-style **Document dialog** (Margins + Layout tabs, Page
  Setup…, Default… → NORMAL template, Apply to whole document /
  section / point-forward).

#### Review tab

- **Proofing group**: **Spelling and Grammar** opens the spell
  check and offers a **Check Grammar** toggle (grammar-as-you-type
  via the integrated Hunspell grammar checker); **Word Count**
  shows the document statistics dialog; **Thesaurus** docks a
  Word-style side pane that looks up the word under the caret (or
  typed text) in offline MyThes data — system dictionaries under
  `/usr/share/mythes` etc. are preferred, the bundled reduced
  `thesaurus/th_en_US_v2` pair is the fallback — and **Replace**
  swaps it in case-matched (`happy`→`glad`, `Happy`→`Glad`,
  `HAPPY`→`GLAD`).
- **Language group**: **Set Language** applies the selected
  language to the selection/caret, can make it the document
  default (`lang` document property), supports **Detect language
  automatically** (samples the text and picks the best installed
  dictionary) and **Do not check spelling or grammar**
  (`-none-`).
- **Comments group**: **New comment** (**Ctrl+Alt+M**) anchors a
  comment to the selection or the word under the caret and drops
  the caret inside the comment body for immediate typing — no
  dialog. Anchored text is tinted in the author's colour (under
  the selection layer) and several comments may anchor the same
  text (nested anchors).
- The docked **Reviewing Pane** (opened automatically on
  insert) lists every comment as a card with author, date, an
  author-colour stripe and the text; clicking a card selects the
  anchored text. Each card offers **Reply** (appends a
  paragraph), **Resolve**/**Unresolve** (persisted via
  `annotation-resolved:1`, rendered dimmed with a "(Resolved)"
  badge) and **Delete** (anchored text is always preserved).
- The ribbon also has a Delete dropdown (Delete Comment /
  Delete All Comments), Resolve, **Reply to comment**
  (`replyAnnotation` — appends a reply paragraph at the caret's
  comment, matching the pane button), **Previous**/**Next**
  navigation (**Ctrl+Alt+P** / **Ctrl+Alt+N**) and a Show
  comments dropdown (Contextual / List in the reviewing pane);
  right-click offers New Comment too.
- Comments inside another comment's body are rejected (that
  nesting produced unloadable XML), while commenting over
  existing anchors is allowed.
- **Tracking group**: **Track Changes** toggles revision marking;
  **Auto Revision** starts a new revision on every save;
  **Display for Review** switches between **Simple Markup**
  (final text + a red change bar in the left margin on lines
  with revisions), **All Markup** (insertions/deletions shown
  inline), **No Markup** and **Original**; the button caption
  tracks the active mode. **Reviewing Pane** docks the
  revision/comment list, and **Purge Revisions…** removes all
  revision information — marks, recorded history and the undo
  stack — after a confirmation.
- **Changes group**: **Accept** and **Reject** are large
  Word-style dropdown buttons offering Accept/Reject and Move to
  Next, This Change, All Changes Shown (only the revisions
  currently displayed), All Changes, and All Changes and Stop
  Tracking. They enable whenever the document contains
  revisions.
- **Compare group**: a dropdown with **Compare Documents…** —
  diffs the current document against a second open document at
  word level, or **Compare with File…** to pick any importable
  document on disk; either way a NEW document (a legal blackline)
  opens where every difference — including paragraph boundaries —
  is marked as a revision, so it can be reviewed with the normal
  Accept/Reject tools; the sources are never modified — and
  **Combine Documents…**, which appends
  another open document's paragraphs to the current one as
  tracked insertions for review (deleted-revision spans in the
  source are skipped).
- **Protect group**: **Restrict Editing** enforces Word-style
  document protection — **Tracked changes** (every edit must be a
  marked revision; marking cannot be turned off) or **Read only**
  (the document is locked against all edits), optionally sealed
  with a password (SHA-256 AG_Password verifier, the same hash
  Word writes). The button stays pressed while protection is
  enforced; clicking it again prompts for the password and lifts
  the restriction. The state is stored in the document — `.abwn`
  keeps it as `document-protected`/`document-protection-*`
  properties, and `.docx` exports and re-imports
  `w:documentProtection` with its attributes intact.

#### View tab

- **Document Views**: large Print Layout / Web Layout / Draft
  buttons; the active mode stays pressed (radio state).
- **Immersive**: Focus (full-screen).
- **Show**: checkboxes for Ruler, Status Bar, Formatting Marks and
  the Selection Pane, plus the **Reveal Formatting** inspector
  (also Shift+F1) — a docked read-only pane reporting the style
  chain at the caret: paragraph style with its based-on chain and
  followed-by style, character style, direct-formatting deltas
  split by character/paragraph, resolved property values, and
  list/table/frame context. It refreshes live as the caret moves.
- **Zoom**: the Zoom button opens a popover with the presets
  (200 %/100 %/75 %/50 %, Page Width, One Page — the active preset
  is ticked) plus a Zoom… row for the classic dialog; Zoom to
  100 %, One Page and Page Width are large buttons.
- **Window**: New Window clones the frame onto the same document;
  Switch Windows is a dropdown listing every open window (current
  one ticked, "Switch Windows…" picker appears past nine).

#### Help tab

- Large icon buttons including **Check for Updates** — queries
  the GitHub releases/tags API in a background thread and
  reports in a symmetric in-app dialog with a download link when
  a newer version exists; on failure the dialog names the cause
  (no TLS backend, unreachable server, or HTTP error). Proxy
  handling is GLib's: the standard `https_proxy`/`http_proxy`/
  `no_proxy` environment variables are honored on every platform,
  and GNOME's system proxy settings apply where the
  glib-networking GNOME backend is installed — but there is no
  dedicated macOS System Settings or Windows WinHTTP/WinINET
  integration, so on those platforms behind a corporate proxy
  either set `https_proxy` or the check reports it cannot reach
  the server. An opt-in **"Check for updates automatically"**
  switch in Preferences runs the same query at most once a day in
  the background and shows a non-modal notice — with a "Skip This
  Version" choice — only when a newer release exists; it is off
  by default.

#### Contextual tabs

- **Table Design** — appears while the caret is inside a table,
  next to Table Layout. Groups: **Table Style Options** (Header
  Row, Total Row, Banded Rows, First/Last Column, Banded Columns
  toggles persisted per-table), a **Table Styles** gallery strip
  (Grid Table / List Table / Plain Table families — 99 styles
  carrying real OOXML ids — with hover live-preview, plus Modify,
  Clear and New Table Style… rows) and a **Borders** group
  (Shading picker, Border Styles, thickness combo, Pen Colour,
  Borders presets, Border Painter).
- **Table Layout** — appears only while the caret is inside a
  table and hands focus back to Home when the caret leaves,
  mirroring LibreOffice/Word contextual tabs. Groups:
  - **Table** — Select (Cell/Row/Column/Table popover), View
    Gridlines toggle, Properties (Format Table dialog), Draw
    Table, Eraser, and a Delete dropdown (Cells/Rows/Columns/
    Table).
  - **Rows & Columns** — Writer-style large buttons: Insert
    Above, Insert Below, Insert Left, Insert Right, Merge Cells
    and Split Cells as anchored popovers (directional options
    instead of the old floating dialogs), and Split Table.
  - **Cell Size** — Auto-fit dropdown (contents/window/fixed),
    Height and Width spin fields synced to the caret cell, and
    Distribute Rows/Columns.
  - **Alignment** — the nine-way cell-alignment tile grid plus
    Text Direction and Cell Margins popovers.
  - **Data** — Sort (ascending/descending, keep-header),
    Repeat Header Rows and Convert to Text (separator choice).
  The Word "Formula" control is intentionally omitted.
- **Picture Format** — appears while an inline image is selected or
  a positioned picture frame is active: Corrections, Color
  (grayscale/sepia/washout/bilevel), Compress, Crop (incl. crop to
  shape), Rotate and Alt Text.
- **Shape Format** — appears for text boxes and shape frames:
  Shape Fill and Shape Outline galleries (No Fill/No Outline,
  swatch palette, outline weights and a full colour picker), Shape
  Effects shadow presets, in-shape Text Direction and Align Text,
  and the shared Arrange menus (Position, Wrap Text, Align —
  including multi-object align and Distribute — Group and Rotate).
- **Equation** — visible while the caret is on an equation:
  symbol palettes (Greek letters, operators, relations, arrows,
  geometry — each appends a LaTeX snippet to the selected math
  object), structure palettes (fraction, scripts, radical,
  integral, sum, matrix), an Inline/Block **display toggle**
  (`display:inline|block` on the math object) and a
  **Conversions** group — built-up ↔ linear, where the linear
  form is the equation's LaTeX source as editable text
  (single equation or every equation in the document).

### Keyboard shortcuts (Word-compatible)

The default key binding map (`src/wp/ap/xp/ap_LB_Default.cpp`)
follows the MS Word keymap wherever an equivalent function exists.
Shortcuts whose function has no counterpart are intentionally
unbound. Emacs and vi binding sets still cycle via the input-mode
switcher.

- **File** — Ctrl+N new · Ctrl+O open · Ctrl+S save ·
  Ctrl+Shift+S / F12 Save As · Shift+F12 save · Ctrl+F12 open ·
  Ctrl+Shift+F12 / Ctrl+P print · Ctrl+F2 print preview ·
  Ctrl+W close document · Alt+F4 exit.
- **Editing** — Ctrl+Z undo · Ctrl+Y / F4 redo · Alt+Backspace undo ·
  Ctrl+X/C/V cut/copy/paste · Shift+Delete cut · Shift+Insert paste ·
  Ctrl+Insert copy · Ctrl+Alt+V
  Paste Special · Ctrl+Shift+V paste clipboard formatting onto the
  selection (format painter) · Ctrl+Shift+C copy formatting ·
  Ctrl+A select all · Ctrl+F find ·
  Ctrl+H replace · Ctrl+G / F5 Go To · F3 find again ·
  Ctrl+Backspace / Ctrl+Delete delete word left/right ·
  Alt+X toggle the character before the caret ↔ its hex code ·
  Ctrl+Alt+H toggle the last-used text highlight colour.
- **Formatting** — Ctrl+B/I/U bold/italic/underline · Ctrl+Shift+X
  strikethrough · Ctrl+= subscript · Ctrl+Shift+= superscript ·
  Shift+F3 rotate case · Ctrl+Shift+> / Ctrl+Shift+< and
  Ctrl+] / Ctrl+[ grow/shrink font · Ctrl+Shift+A all caps ·
  Ctrl+Shift+K small caps · Ctrl+Shift+H hidden text ·
  Ctrl+Space / Ctrl+Shift+Z remove character formatting ·
  Ctrl+D / Ctrl+Shift+F / Ctrl+Shift+P font dialog.
- **Paragraph** — Ctrl+L/E/R/J left/centre/right/justify ·
  Ctrl+1/5/2 single/1.5/double spacing · Ctrl+0 toggle 12 pt space
  before paragraph · Ctrl+M / Ctrl+Shift+M increase/decrease indent ·
  Ctrl+T / Ctrl+Shift+T increase/decrease hanging indent ·
  Ctrl+Shift+L bullets ·
  Ctrl+Q remove direct paragraph formatting (keeps the style) ·
  Ctrl+Shift+N Normal style ·
  Alt+Ctrl+1/2/3 Heading 1/2/3 ·
  Alt+Shift+Up/Down move the touched paragraphs up/down (also inside
  table cells; list items keep their list membership).
- **Fields & marks** — F9 update field · Ctrl+F9 insert field braces ·
  Ctrl+Shift+F5 insert bookmark · F7 spell check ·
  Ctrl+Shift+G word count.
- **Navigation & selection** — arrows, Ctrl+arrows (word/paragraph
  jumps), Home/End, Ctrl+Home/End (document bounds), all with Shift
  to extend the selection · PageUp/PageDown · Shift+F5 Go Back to
  the last edit point (repeat to cycle) · Ctrl+Tab or
  Ctrl+F6 / Ctrl+Shift+F6 cycle open documents.
- **Insertions** — Enter paragraph · Shift+Enter line break ·
  Ctrl+Enter page break · Ctrl+Shift+Enter column break ·
  Ctrl+Shift+Space non-breaking space · Ctrl+Shift+- non-breaking
  hyphen · Ctrl+- optional (soft) hyphen · Ctrl+Alt+- em dash ·
  Ctrl+Alt+Shift+- en dash · Ctrl+Alt+R/T/C ® / ™ / © ·
  Ctrl+Alt+F footnote · Ctrl+Alt+D endnote · Ctrl+Alt+M comment ·
  Ctrl+K hyperlink · Alt+Shift+P page numbers · Alt+Shift+D
  date & time.
- **Tables** — Tab / Shift+Tab next/previous cell (Tab in the last
  cell appends a row) · Ctrl+Tab inserts a tab character inside a
  cell · Alt+Shift+U insert column-sum field ·
  Ctrl+Alt+arrows resize columns/rows.
- **Review** — F7 spell check · Ctrl+Shift+E toggle track changes ·
  Alt+↑ / Alt+↓ previous/next comment · Alt+Shift+X mark index entry.
- **View & windows** — Ctrl+Alt+P print layout · Ctrl+Alt+N normal
  (draft) layout · Ctrl+Alt+S split window · Alt+Shift+C remove
  split · Shift+F1 Reveal Formatting pane · F11 fullscreen ·
  Ctrl+wheel zoom.
- **Misc** — F1 help · F10 context menu · Alt+F8 run script ·
  F11 fullscreen · Ctrl+Alt+F9 update styles from the attached
  template · Ctrl+Alt+F10 / Ctrl+Alt+F11 different-first-page /
  odd-even headers · Ctrl+Click a TOC entry jumps to its heading.

Notable moves away from the historical AbiWord map: Ctrl+K is now
hyperlink (strikethrough moved to Ctrl+Shift+X), Ctrl+L is align-left
(bullets moved to Ctrl+Shift+L), Ctrl+M indents (symbol dialog stays
in the menus), Ctrl+T / Ctrl+Shift+T apply hanging indents (outline
mode moved off the keys), Ctrl+Shift+C/V are the format painter,
Ctrl+Shift+Z clears character formatting (redo lives on Ctrl+Y/F4),
Ctrl+[ / Ctrl+] resize the font (header/footer editing stays in the
Insert menu), Alt+Backspace undoes, Ctrl+Shift+N applies Normal
(template-new moved off the key), Ctrl+Q clears paragraph formatting
(quit remains on Alt+F4), F12 is Save As,
and Ctrl+= / Ctrl+- mean subscript / optional hyphen — zoom lives on
Ctrl+mouse-wheel.

**macOS**: the GTK keyboard layer folds the Command (⌘) modifier —
delivered by GDK as Meta/Super — into the Control state, so every
Ctrl binding above works as its Cmd equivalent out of the box
(Cmd+S save, Cmd+P print, Cmd+B/I/U, Cmd+F find, Cmd+Home/End for
document bounds, Cmd+; spell check, Cmd+, Preferences, and so on).
Divergent Mac conventions are bound explicitly: Cmd+Q quits
(querySaveAndExit — GTK4 ships no native macOS menubar, so nothing
else would consume it; Cmd+Shift+Q keeps clearParaFormatting),
Cmd+Shift+Z is redo
(platform-conditional — Ctrl+Shift+Z is clearFormatting elsewhere),
Option+←/→ and Option+Shift+←/→ move/select by word, Option+Delete
deletes the word to the left (Alt+Backspace is undo elsewhere), and
Ctrl+/Cmd+; opens the spell
checker. ⌥ maps to Alt. Function keys may require Fn depending on
the "Use F1, F2…" system setting. Bindings whose command does
not exist remain unbound on all platforms.

### GTK4 runtime fixes (this round)

- **Keyboard input restored**: the document drawing area had
  `can-focus` but not `focusable`, so `grab_focus()` silently failed
  and keystrokes never reached the view.
- **Border & Shading crash**: a stale `<signal>` handler
  (`on_cbtBorderColorButton_color_set`) in the dialog `.ui` file had
  no matching callback in the binary; GTK4 Builder treats unresolved
  handlers as fatal. All `.ui` files were swept for dead handler
  names and GTK3-removed widget classes.
- **Dead `clicked` signals on `GtkCheckButton`**: GTK4 check buttons
  do not emit `clicked`; the Zoom dialog radios (all six), Page
  Numbers radios (all five), and similar controls in the New,
  Format Frame, Format Footnotes and Image dialogs were rewired to
  `toggled` (with active-state guards for radio groups).
- **Word Count dialog killed the app on close**: the Close response
  destroyed the widget tree but left the one-second auto-update timer
  firing on dead widgets; it now routes through `destroy()`.
- **Go To dialog spin buttons**: `GtkSpinButton`s were cast to
  `GtkEntry`, silently returning empty text; the helper now takes
  `GtkEditable`.
- **Toolbar overstretch**: `GtkComboBoxText` widgets propagate
  `hexpand` from their internal entry, letting the font-size combo
  swallow the whole toolbar; `hexpand` is now explicitly disabled and
  the entry width capped.
- **Internal help bundled**: `help/en-US/` ships a single-page
  manual (`index.html`) covering the shipped UI plus a
  `changelog.html` regenerated from `CHANGELOG.md` at build time
  (`tools/changelog2html.sh`) — English only; the upstream
  `abiword-docs` pages and the language selector are gone. Help
  buttons open a built-in help browser (`xap_UnixHelpWindow`) —
  a popup window with Back/Home navigation, clickable cross-page
  links and live search with titled results and match snippets.
  Dialog F1 help targets route there too.
- **Ruler redesign** (`ap_TopRuler.cpp`): full-height bar, bottom-
  anchored tick hierarchy, gray margin bands, and inch/half-inch
  numeric labels drawn with the GUI font so they stay a constant
  size at any zoom.
- **Status-bar zoom control**: `−` / slider / `+` / percentage at the
  right end of the bottom bar (LibreOffice style); the percentage
  opens the Zoom dialog, buttons use the `zoomIn`/`zoomOut` edit
  methods, and the control tracks external zoom changes.
- **Font-selector freeze**: opening the toolbar font dropdown froze
  the UI — the `GtkComboBox` cell renderer with a per-row `family`
  attribute measured every one of the ~2000 installed fonts on
  popup open (≈2.7 s blocked in `gtk_combo_box_popup` alone, more
  with the per-frame preview popover). The widget was rewritten on
  `GtkDropDown` + `GtkSortListModel` (`incremental`) with a lazy
  `GtkListItemFactory`, so only visible rows ever load a font;
  the prelight→popover preview machinery was removed entirely
  (each row is already rendered in its own typeface).
- **Styles dialog dead radios**: the three "style type" radio
  `GtkCheckButton`s were still connected to `clicked` — the filter
  never worked in GTK4. Rewired to `toggled` with an active-state
  guard.
- **Set Language dialog**: now has explicit Cancel/Apply buttons;
  the selection is committed only on Apply (previously any close —
  including the window X — silently applied whatever was selected).
- **`GtkCheckButton` cast as `GtkToggleButton`**: in GTK4 the two are
  siblings, so every `GTK_TOGGLE_BUTTON()` cast on a check button
  warned and `gtk_toggle_button_get_active()` always returned FALSE —
  breaking checkbox/radio state reads across the Lists, Options,
  Format TOC, Mark Revisions, Break, HTML Options and EPUB export
  dialogs (Columns' column-order toggle was fixed surgically; its
  real toggle buttons were left alone). All verified sites now use
  `gtk_check_button_get_active()`/`set_active()`.
- **Input-method context lifetime**: `gtk_im_context_focus_out` and
  friends asserted on a NULL context (visible in the runtime log);
  all `m_imContext` uses are now guarded, the destructor clears the
  pointer after unref, and the deprecated
  `gtk_im_context_set_surrounding()` was replaced by
  `gtk_im_context_set_surrounding_with_selection()`.
- **Clip Art dialog use-after-free**: `g_idle_add(fill_store, this)`
  could fire after the dialog object was destroyed; the idle source
  is now tracked and cancelled in the destructor.
- **Dialogs mapped without a transient parent**: the two-argument
  `abiRunModalDialog()` overload skipped `abiSetupModalDialog`, so
  dialogs run through it (Styles, About, Clip Art errors, …) mapped
  parentless; it now falls back to the last-focused frame's top-level
  window.
- **Duplicate `accessible-role` critical**: GTK4's accessible role is
  immutable once set; `abiRunModalDialog` only applies its role now
  when the widget has none.
- **`genImageFromRectangle` paintable/texture crash**: screenshots of
  the drawing area (visual text/frame drags, inline-image caching,
  ODF thumbnail generation) cast a `GtkRenderNodePaintable` to
  `GdkTexture` — the checked cast warned but returned non-NULL, so
  `gdk_texture_download` ran on a non-texture and could crash. The
  path now snapshots to a `GskRenderNode` and rasterizes through the
  native `GskRenderer` with a `GDK_IS_TEXTURE` guard.
- **Zoom reset + page centering**: the status-bar zoom cluster gained
  a `zoom-original` button that jumps straight to 100%, and
  `getPageViewLeftMargin()` now centers the page horizontally whenever
  the zoomed page is narrower than the window (LibreOffice behaviour)
  instead of pinning it to a fixed left margin — this also feeds the
  layout width, so no phantom scrollbar appears.
- **Ruler redrawn to LibreOffice proportions**: the top ruler was
  rebuilt slimmer (22px vs 32px) with a narrower tab-type strip;
  indent markers are now flat LO-style triangles (up-pointing left/
  right indents at the bottom band, down-pointing first-line indent at
  the top band, small square combined-drag handle under the left
  indent), scaled from the marker rects instead of hardcoded pixels;
  margin markers are clamped inside the bar.
- **LibreOffice-style font box**: `AbiFontCombo` is now an editable
  `GtkEntry` + dropdown arrow — type a font name and press Enter (or
  leave the field) to apply it, including fonts not installed on the
  system. The arrow opens the lazy `GtkDropDown` list: instant popup,
  every visible row in its own typeface, type-to-search, incremental
  sort. The collapsed entry shows plain GUI-font text like LO.
- **Insert-table grid selection painted**: GTK4 never applied
  `*:selected` styling to the picker's drawing area (the GTK3-era
  `gtk_style_context_set_state` trick is a no-op there), so hovered
  cells stayed invisible. Cells now render through `.view` style
  donors — a normal one plus a permanent `GTK_STATE_FLAG_SELECTED`
  one — giving a visible grid and a theme-accent selection highlight.
- **Accessibility baseline**: the app previously exported no AT-SPI
  markup at all. The document canvas now carries the `document` role
  and an accessible name; ribbon tabs/groups, rulers, scrollbars and
  the status bar get proper roles and names; every icon-only button
  is named from its menu label or tooltip (color glyphs, split
  arrows, combo entries included); and dialogs auto-name unlabelled
  controls when they map. Note that a GTK4 widget with the default
  `generic` role is name-prohibited — naming a custom drawing area
  also requires giving it a naming-capable `accessible-role` first.
  On top of roles and names, the canvas implements
  `GtkAccessibleText`: screen readers get the document text (block
  boundaries surface as newlines, embedded objects as U+FFFC), the
  caret offset, the selection range, and text slices at character/
  word/sentence/paragraph granularity, plus live caret/selection/
  contents notifications as you type and move around.

### Autosave and crash recovery

Autosave was rebuilt so that unsaved work survives an unclean exit:

- **Central recovery directory**: backup copies live in
  `autosave/` under the user config directory
  (`~/.config/abinova/autosave`), not beside the document —
  previously backups were written next to the file, which could not
  work for never-saved documents and left `.bak~` litter in user
  directories.
- **Unique names**: recovery files are named
  `<basename>-<hash-of-full-uri>.bak~` for saved documents and
  `Untitled-<n>.bak~` for new ones, so two documents sharing a
  basename in different folders can no longer collide.
- **Atomic writes**: each backup is written to a `.part` file and
  renamed into place; a crash mid-write cannot leave a half-written
  recovery file.
- **Validated replacement**: a new recovery copy is decode-validated
  (gzip-transparent open + XML parse) before the rename, and an
  identical decoded copy is left in place rather than rewritten — a
  corrupt serialize can never overwrite the last good copy.
- **Inter-instance locks**: writes hold an advisory `flock`/
  `LockFileEx` on `<backup>.lock` so two Abinova processes sharing
  the autosave directory cannot tear each other's recovery files;
  a busy lock defers to a later tick.
- **Abandoned temp cleanup**: stale `.part` files and orphaned
  `.info` sidecars left by a crash or kill are reclaimed at
  startup; `.lock` files are deliberately preserved so the lock
  domain survives cleanup.
- **`.info` sidecar**: next to every backup a small metadata file
  records the document's original URI and the write timestamp.
- **Startup recovery**: on launch, leftover recovery files are
  detected, opened in their own windows with the original filename
  restored and marked dirty — the user is told how many documents
  were recovered and only needs a normal Save to keep them.
- **Self-cleaning**: a successful regular Save drops the pending
  recovery copy at the next autosave tick, and a clean window close
  removes it immediately — recovery files only survive real crashes.
- **Crash-time recovery (Unix)**: on `SIGSEGV`/`SIGBUS`/`SIGILL`/
  `SIGQUIT`/`SIGFPE` the signal handler `fork()`s and writes the
  recovery copies in the child process — serialization is not
  async-signal-safe, so doing it in-process could deadlock when the
  crash was heap corruption. The parent then dies with the original
  signal, preserving the real core dump and exit status. The child is
  bounded by a watchdog alarm, so a wedge cannot block the crash exit.
- **Crash-time recovery (Windows)**: Windows has no `fork()`, so a
  child process cannot inherit a serializable copy of the open
  documents, and serializing in the dying process could deadlock on a
  heap lock the faulting thread still holds. Instead
  `SetUnhandledExceptionFilter` respawns `abinova.exe` in a hidden
  `--abinova-crash-recover` mode: the clean child promotes each
  periodic-autosave checkpoint in the recovery directory to the
  `.saved` name (moving the `.info` sidecar along, so startup
  recovery still restores the original filename) and writes a
  `abinova-crash-<pid>.dmp` minidump of the still-alive parent via a
  delay-loaded `dbghelp.dll`. The handler itself only builds a
  command line, spawns the helper, and waits a bounded 15 s before
  the process exits with the real exception code (WER still sees the
  crash). Recovery content is the last autosave checkpoint rather
  than a fresh snapshot — with autosave disabled only the minidump is
  written.
- **Autosave settings**: the interval and options remain on the
  Documents tab of Preferences; the enable/disable flag can also be
  flipped from the **AutoSave** toggle in the ribbon's top-left lane
  (next to Save/Undo/Redo), which reflects the stored setting and
  applies it live.

### Password-protected `.abwn` files

The native format supports password encryption, using the same
"Encrypt with password" UI the ODF save dialog already had:

- Save As → pick **Abinova (.abwn, .zabwn, .abwn.gz)** → the
  **Encrypt with password** checkbox + Password/Confirm fields appear
  (exactly like the ODF path). Save writes an encrypted envelope.
- Opening an encrypted `.abwn` pops the standard password dialog;
  wrong passwords are rejected and re-prompted (three tries), Cancel
  aborts the open. `ABINOVA_PASSWORD` supplies the password for
  headless conversions.
- A document opened from an encrypted file keeps its password:
  a later plain Ctrl+S **re-encrypts**. Saving As without ticking
  the checkbox (or to a non-encryptable format) writes plaintext.
- Password-protected documents are skipped by autosave entirely —
  no recovery copy (plaintext or encrypted) is written to
  `~/.config/abinova/autosave`, and any copy written before the
  password was set is removed. A password prompt on startup
  recovery could not be answered non-interactively anyway.

On-disk format (`src/wp/impexp/xp/ut_abwncrypt.{h,cpp}`): an
`ABWNCRP1` magic + versioned header (KDF id, iteration count, salt,
nonce, cipher id) bound into the authentication tag, then
AES-256-GCM ciphertext. The key is derived with PBKDF2-HMAC-SHA-256
(600,000 iterations); AES-256 still leaves ~128-bit security under
Grover's algorithm, so the format is post-quantum-safe for
password-based use. AES is used via the system `libcrypto` at
runtime (loaded dynamically, no build dependency — POSIX `dlopen`
searches the usual sonames plus Homebrew/MacPorts `.dylib` paths on
macOS; Windows `LoadLibrary` tries `libcrypto-3-x64.dll`,
`libcrypto-3-arm64.dll`, `libcrypto-3.dll`, `libcrypto-1_1*.dll` and
`libcrypto.dll`, exe directory first); PBKDF2/HMAC uses GLib
checksums; nothing else is vendored.

### Atomic save

All filename-based saves (`IE_Exp::writeFile`) now write to a
`<name>.part` sibling and `rename()` it into place (on Windows the
swap is `MoveFileEx(MOVEFILE_REPLACE_EXISTING)`, which MSVC `rename()`
cannot do):

- a crashed/failed/rejected export can never destroy the previous
  version on disk;
- existing file permissions are preserved; the file and its
  directory are `fsync`'d so the rename is durable;
- a failed save no longer switches `lastSavedAsType` or the stored
  password — the document keeps its previous format/encryption
  state;
- non-local targets (gvfs URIs) keep the direct-write behaviour.

### Automation — runtime control channel

Abinova can be driven externally over a JSON-lines TCP channel,
for automated tests and scripting:

```sh
abinova --control 7981            # or ABINOVA_CONTROL_PORT=7981
```

- Listens on `127.0.0.1` only. Every request is one JSON object per
  line and must carry the per-instance key written at startup to
  `~/.config/abinova/control-key.local-<port>` (mode `0600`,
  deleted on clean exit) — either as `"key"` on each request or
  once per connection via `{"method":"auth","key":"…"}`.
- Requests get `{"id":…,"result":…}` or
  `{"id":…,"error":{"message":…}}` replies. Non-JSON input,
  a bad key, and lines over 1 MiB each get an error reply and
  close the connection; unauthenticated connections are dropped
  after 30 s.
- Methods:
  - `ping` — liveness.
  - `engine.commands` — catalog of every edit method.
  - `engine.execute` — run an edit method by name, e.g.
    `{"command":"insertData","data":"Hello"}`.
  - `document.text` / `document.inspect` — document content and
    caret/selection/word/page stats without screenshots.
  - `document.thesaurus` — offline synonym lookup;
    `params.word` (default: the word at the caret), `params.lang`,
    `params.replace` (case-matched swap of the caret word).
  - `ui.sidepane` — which side-deck pane is showing
    (`comments`/`navigation`/`clipboard`/`formatting`/`thesaurus`,
    or `""`).
  - `ui.screenshot` / `ui.render` — PNG of the whole window or the
    document view.
  - `ui.focus`, `ui.resize` — window management.
  - `ui.text` — insert text at the caret.
  - `ui.key` / `ui.click` — real XTest input on X11, e.g.
    `{"key":"ctrl+b"}`, `{"x":320,"y":200,"button":1}`; shortcuts
    and clicks take the same path as physical input.
  - `file.close` — closes the front document; refuses while it has
    unsaved changes unless `"force":true`.
  - `app.quit` — closes every frame and exits; same dirty guard.
- Optional path confinement: `--automation-read-root=DIR` and
  `--automation-write-root=DIR` (repeatable) restrict which
  filesystem paths channel requests may read or write — covering
  screenshot/render output and file open/save command data. Paths
  resolve through symlinks and must stay inside a root; with no
  roots given, paths are unrestricted.

Example:

```sh
key=$(cat ~/.config/abinova/control-key.local-7981)
echo '{"id":1,"key":"'$key'","method":"engine.execute",
       "params":{"command":"insertData","data":"Hello"}}' | nc 127.0.0.1 7981
```

### Debian bug audit

- **#896745 font size by keyboard** — fixed: typed sizes not in the
  dropdown are now read from the combo's entry instead of
  `gtk_combo_box_text_get_active_text` (which returned NULL).
- **#1010880 stale zoom display** — fixed: the toolbar zoom combo
  appends unlisted percentages (e.g. dialog-set 125%) so it always
  shows the real zoom; the status-bar percentage likewise syncs on
  every view notification.
- **#704629 Finnish translations** — fixed the reported menu items
  (`Save`, `Tools`, `Table`, `View`, `Cut`, `Copy`, `Paste`, `Print`
  were copy-paste corrupted in `fi-FI.po`/`.strings`). Now moot —
  all UI translations were removed later (English-only UI).
- **#845137 crash opening files** — already resolved: upstream
  reverted svn r33154 (table-breaking change that caused the
  crashes); this tree carries the reverted code in
  `fb_ColumnBreaker.cpp`.
- **#740403 PDF save produced `.abw.saved`** — verified fixed: PDF
  export works (`--to=pdf` produces valid PDF 1.7); the `.saved`
  files were crash backups from a then-broken build.
- **#926419 typed text invisible on Wayland** — resolved by the
  GTK4 port: the old GTK3 expose-based draw path was replaced.
- **#740635 ruler disappears on tab-type cycling** — resolved by
  the GTK4 redraw path; the tab-toggle machinery is intact.
- **#572798 PDF export settings (wishlist)** — cairo PDF output is
  vector text with native-resolution embedded images, so the
  original quality complaint no longer applies; a settings dialog
  remains a possible future enhancement.

### Ubuntu Launchpad bug fixes

The 67 open abiword reports on Launchpad were audited; the following
were fixed in this tree:

- **LP#921756 / LP#1712097** — `GR_Graphics::tlu()/tluD()/tduD()`
  SIGABRT: guarded against zoom=0 and resolution=0 division producing
  inf→UB on float→int cast.
- **LP#1620709** — `std::string::assign` crash in the hyperlink
  dialog path: NULL-guarded `getHyperlink()`/`getHyperlinkTitle()`.
- **LP#1564143** — `pixbufForByteBuf` crash: no longer dereferences an
  unset `GError` when `gdk_pixbuf_loader_write()` fails.
- **LP#1577612** — `_imRetrieveSurrounding_cb`/`_imDeleteSurrounding_cb`
  crash: NULL view guard + clamped surrounding-text position.
- **LP#1204037** — `FV_UnixSelectionHandles` ctor SIGABRT: null
  view/frame impl guard in `_ensureTextHandle`.
- **LP#1628717** — `pf_Fragments`/`repairDoc` crash: fragments deleted
  during repair are tracked and skipped in subsequent passes;
  `_removeHdrFtr()` stops at body sections so a missing closing strux
  can't swallow the document.
- **LP#1248011** — ABW exporter emitted a duplicate `props` attribute
  producing invalid XML it could not reopen: merged into the existing
  attribute instead.
- **LP#234756** — `LC_PAPER`/`LC_MEASUREMENT` locale settings are now
  honored for the default page size via
  `nl_langinfo(_NL_PAPER_WIDTH/_NL_PAPER_HEIGHT)`.
- **LP#1386253** — `AP_TopRuler::mousePress` SIGABRT: audit-fixed
  signed-overflow UB in the ruler code (same code path).
- **LP#995887 / LP#1031137 / LP#941566 / LP#1094243** — black/too-bright
  rulers and dialogs: resolved by the GTK4 port (Cairo/CSS drawing
  replaced the old `GtkStyle` color lookups); ruler foreground is now
  explicitly black on the fixed light background.
- **LP#1629135** — `gdk_window_ref_cairo_surface`/`_beginPaint` crash:
  resolved by the GTK4 render model.
- **LP#1603245** — `g_type_check_instance_cast` in `motion_notify_event`:
  resolved (event controllers replaced motion-notify signals).
- **LP#1279020** — crash on theme change: styling is now CSS-based.
- **LP#1485796** — cogl/clutter `XRRGetScreenResources` crash: GTK4 no
  longer uses cogl/clutter.
- **LP#926419** — typed text invisible on Wayland: resolved by the
  GTK4 draw path.
- **LP#1141885** — `.docx` not associated with abiword: the format is
  now built-in; `abinova.keys` registers the DOCX/ODT/EPUB mimetypes.

Feature-removal closures (component deleted): LP#1711244, LP#673045,
LP#673052, LP#674721, LP#295596, LP#388971 (collab/goffice plugins).

### Fonts

- **Carlito is the default document font** (replacing Times New Roman):
  default property table, `Normal` style construction, the view's
  default font resolution, and all 64 `normal.awt-*` locale
  templates were updated.
- **99 bundled font files** under `fonts/`, installed to
  `<AbiSuiteLibDir>/fonts` and registered at startup via
  `FcConfigAppFontAddDir` (`src/af/xap/gtk/xap_UnixApp.cpp`). The set
  mirrors the LibreOffice/OpenOffice bundled font collection plus the
  Intos family:

  | Family | Metric-compatible with |
  |--------|------------------------|
  | Carlito | Calibri (default font) |
  | Caladea | Cambria |
  | Intos / Intos Display / Narrow / Serif | Aptos |
  | Liberation Sans / Serif / Mono / Sans Narrow | Arial / Times New Roman / Courier New / Arial Narrow |
  | DejaVu Sans / Serif / Mono / Condensed | — (wide coverage) |
  | OpenSymbol | Symbol fallback used by ODF suites |
  | Gentium, Gentium Book | document serif faces |
  | Noto Sans, Noto Serif | core text families |
  | Source Sans 3, Source Serif 4, Source Code Pro | Adobe open families |
  | Linux Libertine, Linux Biolinum | serif/sans text families |

- **Font substitution rules** (`fonts/abinova-fonts.conf`): loaded via
  `FcConfigParseAndLoad` at startup; maps common document font names
  (Calibri→Carlito, Cambria→Caladea, Aptos→Intos, Times New
  Roman→Liberation Serif, Arial→Liberation Sans, Courier
  New→Liberation Mono, etc.) so documents keep their layout when the
  original fonts are absent. See `fonts/README.md` for provenance and
  licenses.

### Bug fixes (Debian-reported)

- Keyboard table-cell resize (Ctrl+Alt+arrows) implemented.
- Table border rendering no longer exposes hidden margins.
- TOC round-trip on RTF export (`fldrslt` export + `PTX_SectionTOC`
  import).
- RTL field bidi direction + mirrored table columns.
- Down-arrow page-boundary navigation audited (boundary clamp already
  correct).

See `CHANGELOG.md` for the categorized changelog of all changes.

## The .abwn document format

`.abwn` is Abinova's native file extension; its serialization is
the AWNL vocabulary (derived from AWML, but declared as its own
format - root element `<abinova>`, doctype
`-//ABINOVA//DTD AWNL 1.0 Strict//EN`, namespaces on this
repository - see `abwn.dtd`). New documents save as `.abwn` by
default - `DefaultSaveFormat` is `.abwn`, the Save As type list
no longer offers the legacy `.abw` writer (the `.abwn` family is
the only native choice; other formats such as `.docx`, `.odt`
and `.rtf` are still offered), and `--to` conversions default to
it. **The old `.abw` serialization is read-only:**
`.abw` files (as well as `.awt` templates and the
`.zabw`/`.abw.gz`/`.bzabw`/`.abw.bz2` compressed variants, plus
their `.abwn` counterparts) open exactly as before - the importer
recognizes all of them and the content sniffer accepts both the
`<abiword>` and `<abinova>` roots - but nothing can be saved in
the old format; re-saving an `.abw` produces an `.abwn`.

The file itself is a single UTF-8 XML document with a `PUBLIC`
doctype pointing at `abwn.dtd` — unless it was saved with a
password, in which case the XML (possibly gzip-compressed) is
wrapped in the binary `ABWNCRP1` envelope described under
*Encrypted `.abwn` envelope* below. The plain serialization is
forward- and backward-compatible by design — the importer ignores
unknown elements, attributes and properties, so files written by
any older `.abw` version open here unchanged, and future features
degrade gracefully for any AWNL/AWML-aware consumer.

```xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE abinova PUBLIC "-//ABINOVA//DTD AWNL 1.0 Strict//EN" "https://raw.githubusercontent.com/janos-szenfner/Abinova/main/abwn.dtd">
<abinova xmlns="https://raw.githubusercontent.com/janos-szenfner/Abinova/main/abwn.dtd"
         xmlns:awml,dc,math,fo,svg,xlink,ct="…"
         version="4.0.0" fileformat="1.2" template="false"
         xid-max="N" props="document-level props" xml:space="preserve">
<!-- This file is an Abinova document.                                   -->
<!-- More information: https://github.com/janos-szenfner/Abinova         -->
<!-- You should not edit this file by hand.                              -->
  <metadata>  <m key="abiword.generator">Abinova</m> <m key="dc.title">…</m> </metadata>
  <rdf>…</rdf>
  <history version="…"> <version id="…"/> </history>
  <styles>    <s name="Normal" type="P" props="…"/> … </styles>
  <lists>     <l id="…" …/> … </lists>
  <pagesize pagetype="A4" orientation="portrait" …/>
  <section xid="…">
    <p xid="…" style="…" props="…">
      text <c props="…">styled text</c>
      <image dataid="image1" props="width:…in; height:…in"/>
      <field type="…" props="…"/>
      <a xlink:href="…">link text</a>
      <ann><annotate annotation-id="…" props="…"/>anchored</ann>
      <math dataid="…" latexid="…" props="display:inline;…">
        <image dataid="snapshot-svg-…" props="…"/>
      </math>
    </p>
    <table><cell>…</cell></table>
  </section>
  <data>
    <d name="image1" mime-type="image/png" base64="yes">…</d>
    <d name="MathLatexAAA" mime-type="application/mathml+xml" base64="no"><![CDATA[<math …>…</math>]]></d>
  </data>
</abinova>
```

### Document preamble

- `<abinova>` — root element. `fileformat` is informational
  (`1.2` in this fork; see *Extensions*), `props` carries
  document-level properties (footnote/endnote numbering and
  restart behaviour, `dom-dir`, `lang`, …), `xid-max` is the
  object-id high-water mark.
- `<metadata>` — Dublin Core + `abiword.*` keys as `<m key="…">`.
- `<history>` — editing-session bookkeeping (`version`, `uid`,
  `started`, `auto`).
- `<styles>` — named styles: `<s name type="P|C" basedon
  followedby props>`.
- `<lists>` — list definitions referenced by `listid`.
- `<pagesize>` — page type, orientation, physical size, `units`.
- `<data>` — named binary/text payloads (`<d name mime-type
  base64="yes|no">`): embedded images, MathML/LaTeX equation
  sources, SVG snapshots, RDF blobs. Content objects reference
  them by `dataid`.

### Content model

`<section>` is the flow root (document body, headers/footers,
footnotes, endnotes and annotations are all sections). Inside:

| Element | Meaning |
|---------|---------|
| `<p>` | paragraph; `style`, `props`, `xid` |
| `<c>` | character run with `props` |
| `<a xlink:href>` | hyperlink |
| `<image dataid>` | embedded image → `<data>` item |
| `<field>` | computed content (`time`, `page_number`, `page_ref`, `list_label`, `test`, `if`, …) |
| `<math>` | equation: `dataid` → MathML item, `latexid` → LaTeX source, `display:inline|block`, plus an `<image>` snapshot for renderers without math support |
| `<frame>` | positioned container (text boxes) |
| `<table>` / `<cell>` | table strux / cell strux |
| `<toc>` | table-of-contents region |
| `<foot>` / `<endnote>` | footnote / endnote sections |
| `<ann>` + `<annotate>` | comment anchor + comment content (see *Extensions* for nesting) |
| `<bookmark>` / `<mkr>` | named anchor / marker |
| `<embed>` | generic embedded object |
| `<textmeta>` / `<r>` / `<t>` | metadata markers, revisions, template fields |

### The `props` syntax

Everywhere, `props` is a semicolon-separated `name:value` list
(`props="font-weight:bold; text-align:center"`). An **empty
value** (`text-gradient:`) removes the property when styles merge.
Paragraph properties and character properties share the same
namespace on `<p>`/`<c>`.

### Format extensions in this fork

All extensions are ordinary elements/properties — old `.abw`-era
readers ignore them safely, and this build reads every older
`.abw` variant:

- **`fileformat="1.2"` — nested comment anchors.** The exporter
  now tracks open `<ann>` elements by depth instead of a single
  flag, so overlapping comments serialize as nested anchors
  (`<ann><annotate/><ann><annotate/>text</ann></ann>`). The
  importer already accepted nesting; `fileformat` only marks
  files that use it.
- **WordArt text effects** (character props): `text-outline`
  (`1` or `RRGGBB[,width]`), `text-gradient`
  (`RRGGBB-RRGGBB[,v|h]`), `text-shadow` (`RRGGBB[,dx[,dy]]`),
  `text-reflection` (`1`). Rendered by the Cairo text pipeline.
- **Equation display** (`display:inline|block` on `<math>`
  props) and `latexid` LaTeX-source companion data items.
- **Frame extensions**: `frame-rotation` (degrees),
  `frame-flip-horiz`/`frame-flip-vert`, `frame-group` (shared
  `gN` id), `frame-stack-order`, `frame-hidden`, `frame-name`,
  `frame-wrap` — Selection Pane / Arrange-tab state.
  `frame-font-scale`/`frame-linesp-reduction` carry OOXML
  `a:normAutofit` text-shrink factors and are applied when the
  frame's text is laid out.
- **`section-break` paragraph prop** — marks the paragraph mark
  that terminates a Word section (used to suppress border
  painting on the break mark).
- **`toc-level`** paragraph prop — TOC outline level set from
  the References ribbon.
- **`annotation-resolved`** — resolved/unresolved state for
  comments.
- **Reserved top-level sections** — `<changes>` (change-tracking
  metadata: `<change id author type target timestamp props>`),
  `<masterpages>` (page-layout templates: `<masterpage name props
  header footer>`) and `<notes>` (presentation notes: `<note id
  target author props>`). No feature consumes them yet; they are
  schema placeholders so the format is ready when change tracking,
  master pages and notes land. The importer stores each child
  element verbatim (name, attributes, text) and the exporter
  re-emits it, so the data survives a load/save round trip
  untouched.

### Encrypted `.abwn` envelope

When a password is set at save time, the file is **not XML** — the
serialized document (in whatever form it would otherwise take,
gzip-compressed when compression applies) is wrapped in a
versioned authenticated envelope
(`src/wp/impexp/xp/ut_abwncrypt.{h,cpp}`):

```
offset  size    field
0       8       magic "ABWNCRP1"
8       2       format version (1)
10      2       kdf id (1 = PBKDF2-HMAC-SHA-256)
12      4       kdf iterations (LE, currently 600000)
16      2       salt length N (LE)      + N bytes salt
.       2       nonce length M (LE)     + M bytes nonce
.       2       cipher id (1 = AES-256-GCM)
.       2       flags (0)
.       ..      ciphertext .. || 16-byte GCM tag (last 16 bytes)
```

- **KDF**: PBKDF2-HMAC-SHA-256, 600,000 iterations, 16-byte random
  salt → 256-bit key. The iteration count lives in the header so
  it can be raised in future versions.
- **Cipher**: AES-256-GCM with a 12-byte random nonce; the whole
  header is authenticated as AAD, so no parameter can be altered
  without failing the tag check. AES-256 keeps ~128-bit security
  under Grover's algorithm — post-quantum-safe for password use.
- **Detection**: the sniffer checks the magic before any XML
  sniffing, so encrypted files route to the Abinova importer with
  full confidence instead of being mis-detected.
- **Decryption flow**: password dialog (3 attempts, or
  `ABINOVA_PASSWORD` headless) → KDF → tag verify → the plaintext
  goes through the standard `gsf_input_uncompress` + XML path.
  Wrong passwords and malformed envelopes produce a clean "could
  not open" — nothing is partially parsed.
- **Compatibility note**: an encrypted `.abwn` is deliberately
  opaque — older AbiWord/Abinova builds and plain-text tools see
  binary data, not a document. There is no silent-fallback
  plaintext anywhere in the file.
- Implementation lives in `ut_abwncrypt.cpp`: AES via the system
  `libcrypto` (dlopen at runtime, no build dependency),
  PBKDF2/HMAC on GLib checksums, `getrandom()`/`/dev/urandom` for
  salt+nonce. See *Password-protected `.abwn` files* for the UI
  side.

### Comparison with ODF coverage

`.abwn` covers the ODF feature set Abinova can actually express:
styles, lists, tables, frames, fields, hyperlinks, images,
footnotes/endnotes, annotations, TOC/index regions, sections,
page geometry and document metadata.

Divergences to be aware of:

- `.abwn`-only features: nested annotation anchors (ODF
  `office:annotation` spans cannot overlap), the `frame-*`
  arrangement properties (group/z-order/hidden/name beyond what
  `draw:frame` attributes carry) and WordArt `text-*` effects
  (no `style:text-properties` equivalent). These are dropped or
  flattened on `.odt` export.
- Equation LaTeX source **does** round-trip through ODF: the
  exporter writes it (plus the `display:inline|block` mode) as
  foreign-namespaced `abiword:latex-source`/`abiword:display`
  attributes on `<draw:object>`, declared on the element itself
  (`xmlns:abiword="http://www.abisource.com/namespace/abiword/1.0"`).
  Conforming ODF consumers ignore foreign attributes; this build
  reads them back on import and restores the original source and
  mode instead of relying on MathML→LaTeX conversion alone.
- ODF-only features — change-tracking metadata, master-page
  layouts, presentation notes — now have reserved `.abwn` schema
  sections (`<changes>`, `<masterpages>`, `<notes>`) that are
  preserved verbatim on a load/save round trip even though no
  feature consumes them yet.

## Per-commit modification log

Per-commit log of the modifications made in this fork, newest first.
Older upstream history is not listed here.

### Layout tab: indent/spacing field alignment

- The four Paragraph spin rows used natural-width labels
  ("Left:"/"Right:"/"Before:"/"After:"), so the spin entries sat
  ragged; labels now share a fixed width and the spin columns line
  up within each group.
- Before/After gained drawn spacing glyphs (three text lines + a
  blue arrow on the padded edge) instead of reusing the indent
  icons.

### Object grouping and rotation (Word-style Group/Rotate)

- New persistent frame properties: `frame-rotation` (degrees,
  normalised to [0,360)), `frame-flip-horiz`, `frame-flip-vert` and
  `frame-group` (shared `gN` id per group).
- `fp_FrameContainer::draw`/`drawHandles` apply the transform with a
  cairo save/rotate/scale/restore around the frame centre;
  `getInkBounds`/`unrotatePoint` give rotated damage bounds and
  inverse hit-testing (`fp_Page::mapXYToPosition`); damage checks in
  `fp_Page` use the ink bounds so rotated frames repaint fully.
- `FV_View` gained `rotateFrame`/`setFrameRotation`/`flipFrame`,
  `groupFrames`/`ungroupFrames`, `shiftFrameGroup` (group drag delta)
  and `_groupTransform` (members orbit/mirror around the group
  bounding-box centre); multi-object ticks live in `m_vecGroupSel`
  (`getGroupSel`/`groupSelCount`/`clearGroupSel`/`isGroupSel`).
- `FV_FrameEdit::mouseRelease` shifts all group members by the drag
  delta inside the same undo glob (drags only, not resizes).
- `fp_Page::restackFrameContainer` is group-aware: the whole group
  block moves as one Z-order unit keeping member order.
- New edit methods: `frameRotateR90/L90/180`, `frameRotateTo`
  (custom angle via call data), `frameFlipHoriz/Vert`, `frameGroup`,
  `frameUngroup`; `ap_GetState_Groupable` gates Group on ≥2 ticked
  objects.
- Layout ribbon: Arrange group's Group and Rotate buttons are now
  real popover menus (Group/Ungroup; Rotate Right 90°/Left 90°/
  Flip Vertical/Flip Horizontal/custom angle + Set) with drawn
  glyphs; the disabled placeholder path was removed for them.
- Selection Pane: per-row tick checkboxes drive the multi-object
  selection, `[gN]` badges mark group members, and Group/Ungroup
  buttons sit in the bottom bar with live sensitivity.
- Fix: ungroup writes `PTC_RemoveFmt` — `PTC_AddFmt` with an empty
  value silently keeps the property.
- Fix: `getCairo()` outside a paint implicitly calls `beginPaint()`
  and unbalanced the canvas group stack (blank canvas when selecting
  a rotated frame); the transform is only applied when
  `getPaintCount() > 0`.
- Fix: `~FV_View` clears `m_pLayout->setView(nullptr)` —
  `~fl_FrameLayout` read `FV_FrameEdit::m_pFrameLayout` off the
  already-deleted view during teardown (valgrind UAF /
  `munmap_chunk` on `--to=` exit).
- Verified: build clean; on-screen group/ungroup badges and Z-order;
  `frame-group`/`frame-rotation`/`frame-flip-horiz`/`frame-hidden`
  all round-trip through `.abw` save/reload; 45° custom angle and
  flips render correctly in `--to=pdf` output.

### Selection Pane: docked object list with hide/reorder/rename

- New Selection pane docked on the right (sharing a `GtkStack` deck
  with the Styles pane) listing every frame object front-to-back;
  rows select the object in the document, an eye toggle hides/shows
  it, up/down buttons reorder the Z-layer, double-click renames it.
- Two new persistent frame properties: `frame-hidden` (skipped by
  `fp_Page` drawing and hit-testing) and `frame-name` (fallback
  `Text Box N`/`Picture N` labels); all writes go through
  `FV_View::setFrameProp` so they are undoable.
- Frame-targeted operations use explicit `fl_FrameLayout*` overloads
  (`restackFrame`, `selectFrameObject`, `getFrameLayouts`) instead of
  resolving through the caret.
- Toggled from the Arrange group's ribbon button
  (`sidebar-show-symbolic`) or `Alt+F10` (GNOME eats Alt+F10 as its
  toggle-maximized WM binding — the ribbon button is the reliable
  access); `EV_UnixMenu::ensureAction` creates `GSimpleAction`s for
  ribbon-only menu ids so the button works without a classic-menubar
  entry.

### Layout ribbon: working Z-ordering, Page Color/Image restyle, Columns preview

- Bring Forward / Send Backward popovers wire real Z-order ops onto a
  new persistent `frame-stack-order` property; `fp_Page` keeps frame
  layers sorted by rank and `FV_View::restackFrame` writes ranks
  through `setFrameFormat` so reordering is undoable and survives
  `.abw` round-trips. Bring/Send to Front/Back and In Front of /
  Behind Text included.
- Page Color / Page Image are now large buttons (drawn glyph over
  caption) matching the Margins control, with paint-drop / picture
  badge glyphs; Bring Forward / Send Backward get distinct staircase
  icons.
- Columns dialog preview draws again on GTK4: graphics + preview are
  created lazily in the draw callback, spin/toggle changes repaint
  live, and toggle-button pixmaps use `gtk_button_set_child` for
  clean teardown.
- New `ap_GetState_ObjSelected` menu state (frame edit active, image
  selected, or caret inside a frame); Layout indent/spacing spin
  buttons slimmed via `.ribbon-spin` CSS.

### Ribbon startup allocation warning + teardown crash fix

- Style-gallery nav buttons (go-previous/go-next) could be allocated
  below their CSS padding when the ribbon was squeezed during
  startup ("attempt to allocate GtkImage with width -19"); a
  `ribbon-nav` class with zero horizontal padding fixes it.
- `GtkNotebook` emits `switch-page` while being disposed during
  window teardown; `AP_UnixRibbon::refresh()` then called
  `getCurrentView()` on a frame whose view list was already gone —
  now guarded by `gtk_widget_in_destruction()`.

### Word-style Layout ribbon tab + Document dialog

- Page Setup group: large icon dropdown buttons for Margins
  (Normal/Narrow/Moderate/Wide/Mirrored gallery with page glyphs,
  current preset checked, Custom Margins…), Orientation
  (Portrait/Landscape), Size (full `fp_PageSize` list + new
  Executive and 8.5×13, More Paper Sizes…), Columns (1/2/3 + More
  Columns…), Breaks (page/column + next/continuous/even/odd section
  breaks), Line Numbers and Hyphenation (option dialogs storing
  document properties pending engine support). Paragraph
  indent/spacing spin fields synced to the caret.
- New `AP_DIALOG_ID_DOCUMENT` (XP + GTK) with Margins and Layout
  tabs, Page Setup…, Print… and Default… (NORMAL template) actions;
  reached via `docSettings` (Format → Document, ribbon).
- New edit methods: `pageMargins`, `pageOrientation`, `pageSize`,
  `pageColumns`, `insColumnBreak`, `insSectionBreak`, `paraProp`,
  `sectProps`, `docProps`, `docSettings`, `arrangePosition`,
  `wrapObject`; plus `FV_View::setDocWideSectionFormat()`.
- Fixes: `s_arrayEditMethods` requires strcmp order for its
  binary-search lookup — the new methods were inserted unsorted (and
  `doNumbers`/`doDashedList` were already swapped), silently dropping
  them from dispatch; `AP_UnixDialog_Document` hand-built
  `GtkStringList` models and unref'd them early (SIGSEGV in
  `g_list_model_get_n_items` on teardown) — dropdowns now use
  `gtk_drop_down_new_from_strings`.

### Audit fixes: dangling pointers, idle UAF, help search hygiene

- `cmdParaBorder` pushed `.c_str()` pointers from loop-scope
  `std::string`s into the property vector — dangling reads in
  `changeStruxFmt` (worked only via SSO luck); replaced with
  static-storage property names.
- The deferred `gtk_paned_set_position` idle held a raw `this` — UAF
  if the frame closed before the idle ran; now a heap cell + weak
  ref on the paned widget.
- Help-window `_runSearch` created a fresh anonymous tag per
  keystroke and never dropped old link tags (unbounded tag-table
  growth); named-tag reuse + shared `_clearLinkTags`, and
  search-changed is debounced ~200 ms instead of rescanning ~220
  files per keystroke.
- `bodyOnly()` now strips every head/script/style block, not just
  the first; deleted copy ops on `XAP_UnixHelpWindow` and
  `AP_UnixStylesPane`; `-Wenum-compare` fix on the FILE_CLOSE check.

### File tab polish: Document Properties, red Close, wrapped captions

- `FILE_PROPERTIES` renamed to "Document Properties" (it is the
  document's metadata, not app settings) and re-iconed to
  `dialog-information-symbolic`.
- `FILE_CLOSE` uses `window-close-symbolic` tinted red via a
  `.ribbon-close` class — applied to the icon only, so just the X
  glyph renders red like Word's destructive controls.
- Large icon buttons wrap captions onto two lines instead of
  ellipsizing ("Document Properties", "New using Template").

### File ribbon tab: large icon buttons, "Save a Copy" removed

- File tab groups (Document, Print) now use the Help-tab style —
  large icon-over-label buttons instead of the compact text list.
- Added icon mappings for "New using Template"
  (x-office-document-template) and "Page Setup"
  (document-page-setup).
- "Save a Copy" (AP_MENU_ID_FILE_EXPORT) dropped from the ribbon —
  duplicate of Save / Save As.

### Word-compatible styles, internal help window, visible group separators

- Built-in styles reworked to match Word: Normal gets 1.15 line
  spacing; new No Spacing, Title (26 pt bold centred), Subtitle
  (14 pt italic centred), List Paragraph, Quote / Intense Quote
  (italic / bold italic, 0.5" indent, 1.5 pt gray left border),
  Book Title; Heading 1-9 respecified to Word's sizes and spacing
  (16/14/13/12i/11/11/10/10/10, keep-with-next); new character
  styles Emphasis, Strong, Subtle/Intense Emphasis, Subtle/Intense
  Reference. Block Text, Plain Text, Chapter/Section/Numbered
  Heading kept but hidden from Recommended. .doc importer maps
  Heading 5-9, Title, Subtitle, Strong, Emphasis again.
- Gallery shows character styles too and orders tiles like Word
  (Normal, No Spacing, Heading 1-3, Title, Subtitle, emphasis
  styles, quotes, Book Title, List Paragraph); the Styles pane
  lists char styles as well.
- Internal help browser (`xap_UnixHelpWindow`, wired through
  `XAP_AppImpl::openHelpWindow`): Back/Home buttons, live search,
  HTML rendered into a GtkTextView with clickable links; Help
  Contents / Search for Help / Credits edit methods open it instead
  of a browser. The bundled manual is now a single page
  (`help/en-US/index.html`) rewritten for the current feature set;
  missing pages fall back to the index.
- The Help ribbon's **Changelog** button (and Help menu →
  Changelog) opens the same window at `changelog.html`, generated
  at build time from `CHANGELOG.md` by `tools/changelog2html.sh`
  so it never drifts out of sync.
- Ribbon group separators are drawn with an explicit 1 px border
  colour so the line is actually visible (Help ↔ Interface etc.).

### Borders dropdown and docked Styles pane

- Borders button becomes a single menu-button dropping the
  Word-style border menu: edge presets (Bottom/Top/Left/Right, No
  Border, All/Outside/Inside, Inside Horizontal), Horizontal Line,
  Draw Table, Borders and Shading…; rows carry cairo-drawn
  edge-diagram icons; unsupported entries (Inside Vertical,
  diagonals, View Gridlines) render disabled.
- New `paraBorder` edit method + `FV_View::cmdParaBorder`: applies
  0.5pt solid black edges per selected block via `changeStruxFmt`
  inside one undo glob; "none" removes all four edges; "inside"
  borders the bottom of every block but the last; "hline" breaks
  the paragraph and draws a bottom-edge rule.
- Styles gallery redesigned to the LibreOffice strip: two-line
  tiles (styled "AaBbCcDdEe" sample + localized name), edge scroll
  arrows on overflow, "Styles Pane" button.
- New docked Styles pane (`ap_UnixStylesPane`, GtkPaned end child
  on the document area): title + close, current-style readout,
  New Style…/Select All, apply-a-style list rendered in each
  style's own formatting incl. a Clear Formatting row,
  Recommended/All Styles filter, guides checkboxes (disabled).
- Styles group slimmed to gallery + pane button; the FMT_STYLE
  combo stays in the layout hidden so its toolbar state still
  drives the tile highlight and the pane's current-style readout.

### Paragraph group redesign, list libraries, paragraph sort

- Paragraph group rebuilt LibreOffice-style: bullet/numbering/
  multilevel split-buttons, indents, sort and pilcrow on row 1;
  alignment, spacing dropdowns, borders and the paragraph dialog on
  row 2; Lists group merged in.
- New library popovers behind each list arrow: Bullet Library (13
  glyph tiles), Numbering Library (10 format tiles, incl. Arabic
  alphabetical/abjad letters), List Library
  (current + multilevel presets); "Define New ..." entries open the
  Bullets and Numbering dialog.
- New `doListType` edit method + `FV_View::cmdApplyListType` /
  `cmdRemoveListFormat`: retypes an existing list through
  `fl_AutoNum::setListType` (no unlist), supports decimal/delim
  overrides (`%*%d`, `%L)`), numbered styles restart at 1 after a
  bulleted list, and "None" strips lists in a single pass.
- New paragraph sort (ascending/descending) —
  `FV_View::cmdSortParagraphs` + sort dropdown: case-folded UTF-8
  collation, one undo glob, paragraph properties preserved.
- Split-button drop arrows slimmed to ~12px.

### Font box with inline search, Change Case dropdown, colour pickers, eased scrolling

- `AbiFontCombo` rebuilt: the editable entry is now the search field —
  typing opens a custom `GtkPopover` anchored under the left edge of
  the field whose `GtkListView` + `GtkFilterListModel` list filters
  live on the typed text; the arrow button drops the full sorted list
  preselected at the current font; rows render in their own typeface
  via lazy factory binding. Keys captured by the popup's seat grab are
  forwarded to the entry (text, Backspace/Delete, Enter, Escape) so
  typing never dead-ends. The old `GtkDropDown` is gone.
- New Change Case "Aa" button on the Font group's top row: a single
  `GtkMenuButton` whose click drops a popover with Sentence case /
  lowercase / UPPERCASE / Capitalize Every Word / tOGGLE cASE — five
  new edit methods calling `FV_View::toggleCase` directly (no
  separate arrow widget); Clear Formatting moved next to the font
  colour button; Grow/Shrink/Aa share a homogeneous box
  (`AP_RIBBON_FLAG_EVEN`) so all three get the same width, and
  `AP_RIBBON_FLAG_SLIM` trims their padding to a moderate size.
- Ribbon colour pickers (Font Color, Highlight) replaced: a
  LibreOffice-style swatch grid with Automatic button + "Custom
  Color…" `GtkColorChooserDialog` (Select/Cancel). One swatch click
  applies immediately and closes; the previous embedded
  `GtkColorChooserWidget` had no way back and only applied on
  double-click. Font colour defaults to black.
- Vertical scrolling now eases: a `GdkFrameClock` tick glides the view
  offset toward the target (ease-out, retargets on each new notch),
  falling back to instant scroll when the canvas is unrealized.
- "Check for Updates" / "Report a Bug" now open the fork's GitHub
  repo; the About dialog lists Janos Szenfner and links the repo URL.

### Ribbon Font group redesign, selection-offset fix, finer scrolling, Mermaid rendering

- Ribbon Font group rebuilt as a LibreOffice-style two-row group: a
  new `AP_RIBBON_ITEM_ROWEND` layout kind switches a group to
  row-major packing (per-row `GtkBox`es, so narrow glyph buttons no
  longer share grid columns with the wide font combo). Row 1: font
  family + size combos, Grow/Shrink Font, Clear Formatting. Row 2:
  B/I/U/S/x²/x₂ text glyphs, highlight + font-colour glyph buttons,
  Font dialog launcher.
- New `AP_RIBBON_FLAG_GLYPH` draws Pango-markup glyphs on buttons
  (bold B, italic I, underlined U, struck S, x²/x₂, A⁺/A⁻); colour
  buttons got descriptive glyphs (bold "A" with red underline = font
  colour, "ab" on yellow = highlight); icon-only buttons fall back to
  their text label when the icon theme lacks the named icon.
- New menu items and wiring: Format → Text → Grow Font / Shrink Font
  / Clear Formatting (`clearFormatting` edit method →
  `FV_View::resetCharFormat`); Insert → Edit Equation; Help → Credits.
  Every ribbon button now resolves to a real `GAction` (the
  always-disabled Split Table entry was dropped from the ribbon).
  Note: the edit-method table is bsearch'd — new entries must be
  inserted in alphabetical order.
- Fixed the selection-offset bug: clicks and drag-selections landed
  ~7 rows below the pointer because `gdk_event_get_position()` yields
  surface-relative coordinates under GTK4 (~157 px off: header bar +
  ribbon + rulers). `EV_UnixMouse::{mouseClick,mouseUp,mouseMotion,
  mouseScroll}` now take the gesture callbacks' widget-relative x/y;
  the scroll controller translates its position via
  `gtk_widget_compute_point`.
- Finer vertical scrolling: discrete wheel steps reduced from 60 px
  to 36 px per notch; `GDK_SCROLL_SMOOTH` touchpad deltas scroll
  proportionally with fractional-notch accumulators instead of
  collapsing to a direction; `vScrollChanged` coalesces the pending
  scroll target instead of dropping intermediate positions.
- Mermaid fenced blocks in Markdown now render as embedded PNGs via a
  new built-in Cairo renderer (`ut_mermaid.cpp`): flowchart, sequence,
  Gantt, class and pie diagrams supported.

### Paste split button, DOCX layout fidelity, Markdown coverage

- Paste is now a split button on the ribbon Home tab: the main icon
  pastes immediately, the arrow opens a "Paste Options:" popover with
  "Keep Text Only" and "Paste Special…". Paste Special opens a dialog
  listing the real clipboard formats; clipboard aliases
  (`text/plain`/`UTF8_STRING`, `text/rtf`/`application/rtf`,
  `text/html`/`application/xhtml+xml`) are deduplicated and every
  `image/*` flavour collapses into a single "Picture" entry that
  pastes the best available format.
- Fixed a deadlock that froze every paste path: when Abinova owns the
  clipboard itself, `gdk_clipboard_read_async` wedges on a GLib mutex
  inside the local content provider. `XAP_UnixClipboard::getData` and
  `getTextData` now check `gdk_clipboard_is_local()` and read the
  synchronous fake clipboard instead.
- New format-targeted paste path: `FV_View::cmdPasteAs(mime)` →
  `XAP_App::pasteFromClipboardWithFormat` → `AP_UnixApp`, reusing the
  normal importer dispatch for the chosen clipboard format.
- DOCX pagination/fidelity fixes (canonical CV now renders on 2
  pages, matching the original):
  - `OXML_FontManager::getValidFont` falls back to the range's
    default theme script when the `w:themeFontLang`-mapped script has
    no `<a:font>` entry (`en-US`→`Latn` has none; the Latin typeface
    lives under `latin`), instead of hardcoding Times New Roman.
  - `w:rFonts` resolution now only uses the Latin-range attributes
    (`w:ascii`/`w:asciiTheme`, `w:hAnsi`/`w:hAnsiTheme`); `w:eastAsia`
    and `w:cs` no longer leak onto Latin text and font-family is left
    to inherit when no Latin font is set.
  - `w:pgMar` is applied to the section its `w:sectPr` terminates
    (per-section margins) instead of overwriting one document-global
    value; `OXML_Document::addToPT` keeps per-section margins.
  - New `contextual-spacing` block property implements OOXML
    `w:contextualSpacing`: no margin between adjacent paragraphs that
    share a style carrying the flag (`fp_Line` margin collapse).
  - Unstyled `w:p` paragraphs default to the document's real Normal
    style (`_Normal`) instead of the docDefaults-derived `Normal`.
  - Paragraph-mark `w:pPr/w:rPr/w:sz` sets empty-paragraph line
    height; paragraph-mark shading is ignored; `w:pBdr` paragraph
    borders import/export (`w:between`/`w:bar` ignored); section-break
    paragraphs don't paint paragraph borders.
- Markdown importer extended: YAML frontmatter → document metadata,
  `[id]: url` reference definitions and reference links/images,
  `[^id]` footnotes as real footnote objects, `<!-- -->` comments
  dropped, `---` rules as bottom-bordered paragraphs, inline `$…$`/
  fenced `$$…$$`/`math` as styled text, Mermaid blocks verbatim, raw
  HTML reduced to text, `:emoji:` shortcodes to Unicode. Fixed
  backslash handling inside code spans (`` `\` `` now renders
  literally, per CommonMark escapes don't apply in code).
- RTF exporter fixes: `ie_exp_RTF_MsWord97ListMulti` is stored by
  `unique_ptr` (vector reallocation no longer shallow-copies its owned
  `UT_Vector` levels into dangling pointers), `addLevel` no longer
  inserts the same level pointer twice (double-free on teardown),
  null `getNthList`/`getListAtLevel` results are guarded, and a
  `-Wlogical-op` dead condition was fixed. docx→rtf conversion of the
  canonical CV now exits 0 instead of aborting in teardown.

### Ribbon UI (LibreOffice-style) + interface switcher

- `src/wp/ap/gtk/ap_UnixRibbon.{h,cpp}` added: a GtkNotebook-based
  ribbon built from `ap_Ribbon_Layouts.h`. Tabs follow LibreOffice
  Writer (File / Home / Insert / Layout / Review / View / Help plus a
  contextual Table tab); groups render as compact three-row grids.
  Every button binds to the *same* `"menu.<action>"` GAction the
  classic menubar uses, so enable/check state, edit methods and
  dynamic labels (e.g. "About abiword") stay identical.
- Help > Interface submenu added (Classic Menus / Ribbon radio items,
  `viewClassicUI`/`viewRibbonUI` edit methods, `ap_GetState_UI` state
  function). The same pair also lives in the ribbon's Help tab, so the
  mode can be changed from either UI.
- `RibbonUI` preference persists the choice; switching is live and
  keeps the document open. The ribbon refreshes on every view notify
  (same pattern as the toolbar listener), which also drives the
  contextual Table tab (shown only while the caret is in a table).
- `XAP_FrameImpl::setRibbonMode()` is a no-op default so platforms
  without a ribbon are unaffected; `EV_UnixMenu::lookupAction()`
  exposes the per-item GAction for external widgets.

### Ribbon UI preparation

- `src/wp/ap/xp/ap_Ribbon_Layouts.h` added: a data table that maps the
  existing `AP_MENU_ID_*` actions into LibreOffice-Writer-style ribbon
  tabs and groups (Home / Insert / Layout / Review / View / Help plus a
  contextual Table tab). It consumes the same EV_Menu_ActionSet and
  EV_Menu_LabelSet as the menubar, so a future ribbon widget
  (e.g. a GtkNotebook of button groups) binds identical actions,
  labels and state functions. The classic menubar stays the default.

### GTK4 dialog migration (`d206c3e`)

- **All 43 `.ui` files converted to GTK4 builder syntax**: GTK3's
  `internal-child="vbox"`/`"action_area"` structure removed (GTK4's
  builder orphans the action-area widget entirely — buttons never
  attached to the dialog). Action buttons now live inside the content
  box with `action-widget` response wiring preserved.
- Grid `<packing>` converted to `<layout>` children; removed
  `can-default`/`has-default`/`border-width`/`inconsistent` and other
  GTK3-only properties; `GtkEventBox`/`GtkMenuBar`/`GtkImageMenuItem`
  replaced (RDF editor menu → `GMenu` + `GtkPopoverMenuBar`, localized
  via the menu model).
- 12px content margins added to all dialogs (GTK4 dropped the
  implicit dialog padding).
- **Checkbutton API split**: GTK4 `GtkCheckButton` is no longer a
  `GtkToggleButton`/`GtkButton` — fixed `GTK_TOGGLE_BUTTON`/
  `gtk_toggle_button_*`/`gtk_button_set_label` misuse on checkbuttons
  in 11+ dialog sources, the shared `localizeButton*` helpers, and
  callback signatures (`s_auto_save_toggled`,
  `s_auto_colsize_toggled`).
- **Ruler fix**: `XAP_UnixCustomWidget::_fe::draw` now wraps
  `drawImmediate` in `beginFrame`/`endFrame` so the ruler (and all
  custom-widget preview panes) composite to screen — committed as
  `f4a7f2b`.
- **Table popover**: grid cells now use the widget's own style
  context (detached contexts have no theme colors in GTK4).
- Resource regeneration: `abi-resources.c/.h` now depend on the
  referenced `.ui` files.

### Resolved: ODF export "double free or corruption" (environment)

- Root cause found via `LD_PRELOAD=libasan`: a stale `opendocument.so`
  in `~/.config/abiword/abiword/plugins/` and `libabinova-4.0.so` both
  exported `ODe_Style_Style::m_NCStyleMappings`. Symbol interposition
  unified the storage while both DSOs registered a static destructor →
  `~map()` ran twice on one object. Removing the stale plugin fixed
  it (37/37 clean runs; previously ~15–30% crash rate).

### Font collection + default font (`5e2e2ed`)

- **Carlito is the default document font**: `pp_Property.cpp` default
  `font-family`, `Normal` style construction in `pt_PT_Styles.cpp`,
  the view default in `fv_View.cpp`, and all 63 `normal.awt-*`
  templates switched from Times New Roman to Carlito.
- **Bundled fonts** under `fonts/` (99 files): Carlito, Caladea, the
  Intos family (Sans/Display/Narrow/Serif, from
  github.com/muglug/intos), Liberation (+ Sans Narrow), DejaVu,
  OpenSymbol, Gentium + Gentium Book, Noto Sans/Serif, Source Sans 3 /
  Serif 4 / Code Pro, Linux Libertine / Biolinum — mirroring the
  LibreOffice/OpenOffice bundled set. Installed to
  `<AbiSuiteLibDir>/fonts` via the new `fonts/Makefile.am`.
- **Runtime registration**: `XAP_UnixApp` calls
  `FcConfigAppFontAddDir` + `FcConfigParseAndLoad` on
  `fonts/abiword-fonts.conf`, which maps common document font names
  (Calibri→Carlito, Aptos→Intos, Times New Roman→Liberation Serif,
  Arial→Liberation Sans, Courier New→Liberation Mono, …) onto the
  bundled metric-compatible fonts.
- **Docs**: historical documentation removed; new
  `README.md` + `CHANGELOG.md`; `AM_INIT_AUTOMAKE` switched to
  `foreign` mode since GNU-required doc files were removed.

### `ed9979c` — ODF: encrypted export + save-dialog password UI

- "Encrypt with password" checkbox + password/confirm entries in the
  ODF Save/Save-As dialog (visible only for ODF formats).
- `ODc_Crypto::encrypt` + `_encryptPackage`: two-pass export — deflate
  + Blowfish CFB64 per stream, random salt/IV, PBKDF2-SHA1;
  `manifest:encryption-data` entries; `mimetype` stays plaintext.
- Password plumbing: dialog → `getEncryptionPassword()` → transient
  `PD_Document::setSavePassword()`; decrypted docs keep their password
  on re-save; `ABINOVA_PASSWORD` covers headless use.
- Cross-validated against libgcrypt as an independent implementation.
- Fix: unstyled `<text:p>` was closed as `</text:h>` in the ODF text
  listener (malformed content.xml).

### `349b528` — ODF: flat-XML import, built-in Blowfish, built-in RDF

- `.fodt` flat ODF import: sniffer + stream-rewind fix, multi-pass over
  the single XML, `office:binary-data` base64 images.
- Vendored Blowfish from OpenSSL 4.0.2 (Apache-2.0); removed the
  `#ifndef HAVE_GCRYPT` guard that blocked decryption;
  `ABINOVA_PASSWORD` env fallback.
- `ODi_RDFParser`: built-in SAX RDF/XML parser; built-in `toRDFXML`
  serializer — RDF works with no libredland. `manifest.rdf` now gets a
  manifest entry on export.

### `7ea3f4e` — ODF moved into the core library

- `opendocument` plugin removed; importer/exporter live in
  `src/wp/impexp/odf/`. Open/save/save-as for `.odt` without any plugin.

### `3deb954` — openxml fixes + xsltml restored

- Tables, images, and math inside headers/footers (listener-state
  fixes); shared MathML→LaTeX XSLT data restored for the core math path.

### `f2ec3d7` — table + RTL + RTF fixes

- Ctrl+Alt+arrow keyboard table-cell resize; drag redistribution keeps
  right cells on-page; borders no longer expose hidden margins.
- TOC survives RTF export (`fldrslt` + `PTX_SectionTOC` import).
- RTL field bidi direction + mirrored table columns.

### `6cc3ec4` — plugin/dead-code cleanup

- Removed obsolete plugins and unused source files. Remaining:
  `epub`, `grammar`, `mht`, `openxml`, `rsvg`, `wmf`, `wordperfect`,
  `wpg`.

### `bd5b115` — Debian bug fixes

- Vendored + patched libwv; surfaced open errors to the UI; default
  save format fix; dead-URL cleanup.

### Earlier commits (`105b780` … `dd113a2`)

- `UT_StringPtrMap` purge allocator mismatch + `void*` delete UB;
  launchpad crash fixes + `LC_PAPER` default page size; dead
  GTK3-bound plugins removed; `mht` made a self-contained MHTML
  importer; plugin dependencies vendored into `thirdparty/`; epub GTK3
  dialog and rsvg `unique_ptr`/array-delete fixes.

## Repository layout

| Path | Contents |
|------|----------|
| `src/` | Application and library source (GTK port) |
| `thirdparty/` | Vendored libraries (wv, libwpd/libwpg/libwps, librevenge, hunspell) |
| `fonts/` | Bundled fonts + licenses + substitution config |
| `user/` | Templates, clipart |
| `artwork/` | Shapes, icons and imagery used by the ribbon/insert galleries |
| `test/` | Document test corpus used by `make check` |
| `fuzz/` | libFuzzer harnesses, seed corpora and pinned reproducers |
| `dist/` | Bundle/installer scripts and packaging manifests |
| `docs/` | Format and design documentation (`ABWN-FORMAT.md`) |
| `tools/` | Development/test helpers |
| `help/` | Bundled English help pages (`en-US`: manual + generated changelog) |

The deleted `plugins/` and `src/plugins/` trees, the old `po/`
catalogs and the upstream `flatpak/` manifest are gone entirely —
see *Plugin cleanup* above.  A new flatpak-builder manifest lives at
`io.github.janos_szenfner.Abinova.yml` (see *Flatpak package*).

## Building

Standard autotools flow:

```bash
./autogen.sh          # or: autoreconf --install --force
./configure
make -C src           # builds libabinova + the abinova binary
sudo make install     # installs binary, data files, and fonts/
```

Running from the build tree without installing: set `ABINOVA_DATADIR`
to the repository root so the app picks up `<repo>/fonts`.

Headless conversions (also usable for smoke tests):

```bash
ABINOVA_DATADIR=$PWD src/.libs/abinova --to=odt input.abwn -o out.odt
ABINOVA_PASSWORD=secret src/.libs/abinova --to=abwn encrypted.odt -o out.abwn
```

### Building on Linux

On Linux the UI runs on GDK's Wayland or X11 backend with no extra
port work. `tools/build-linux.sh` installs the dependency set and
builds; it supports the apt (Debian/Ubuntu + derivatives) and zypper
(openSUSE/SLES) package maps, picked by `--distro` or autodetected
from `/etc/os-release` (`ID`, falling back to `ID_LIKE` so derivatives
like Zorin/Mint resolve to their upstream family's map):

```bash
tools/build-linux.sh                  # deps + configure + make
tools/build-linux.sh --distro suse    # force the openSUSE package map
tools/build-linux.sh --print-deps     # list the resolved packages only
tools/build-linux.sh --skip-deps -j8
```

`--print-deps` prints the package list without installing — useful on
a machine where you cannot sudo. Hunspell itself is vendored; the
distro package is installed only for the CLI and an `en_US`
dictionary for the grammar checker.

### Building on macOS

The UI is pure GTK4, so on macOS it runs on GTK's Quartz backend —
no Cocoa port and no X11 are needed. `tools/build-macos.sh`
installs the Homebrew dependencies (gtk4, libgsf, enchant,
hunspell, boost, …), configures and builds:

```bash
tools/build-macos.sh            # deps + configure + make
tools/build-macos.sh --skip-deps -j8
```

Add `--bundle` to also assemble a self-contained `Abinova.app`
(default `dist/Abinova.app`, override with `--bundle=DIR`; rebuild
just the bundle with `--bundle-only`).  It stages `make install`,
copies the Homebrew dylib closure into `Contents/Frameworks`,
rewrites every install name to `@executable_path/../Frameworks`,
bundles the gdk-pixbuf loaders + cache, the compiled GSettings
schemas and `abinova.icns`, plus the runtime-loaded module layer —
enchant spellcheck backends, the GIO modules (incl. the
libgiognutls TLS backend) and a CA bundle the update check needs,
GTK4 im/media/print modules and the GStreamer plugins — writes an
`Info.plist` registering `.abwn`/`.abw` UTIs plus
`.docx`/`.doc`/`.odt`/`.rtf` associations, verifies no non-system dep
is left dangling, and ad-hoc codesigns (arm64 binaries refuse to
launch unsigned).  `--sign-identity "Developer ID Application: …"`
(or `ABINOVA_CODESIGN_IDENTITY`) upgrades to a real Developer-ID
signature with hardened runtime + secure timestamp, and
`--notarize-profile <profile>` (`ABINOVA_NOTARY_PROFILE`) additionally
submits to Apple's notary service and staples the ticket — see
`dist/SIGNING.md`. The app is deliberately unsandboxed (direct
distribution; `dist/Abinova.entitlements` is an empty plist applied
by `sign-macos.sh`), and `Info.plist` registers the document types
so Finder double-click / dock-drop reaches the app through GTK's
`GApplication::open` — files opened that way replace the launch-time
untitled window instead of sitting next to it.
`Resources/hunspell` + `Resources/hyphen` carry whatever spell and
hyphenation dictionaries the build host provides, and
`Resources/fontconfig/` holds a private `fonts.conf` (+ resolved
`conf.d`) — macOS has no system-wide fontconfig setup, so the
launcher exports `FONTCONFIG_FILE` at it.  The launcher also exports
`ABINOVA_MODULE_ROOT=Contents/Frameworks` so the
app can point the toolkit module loaders at the bundled dirs.
`--universal` on Apple Silicon merges an x86_64 build via `lipo`
(needs Rosetta + a second brew at `/usr/local`),
`--no-sign`/`--no-verify` skip those gates.

Retina displays render at native resolution: the canvas and all
custom-drawn widgets (rulers, symbol map, ribbon previews) rasterize
their cairo backing surfaces at the toplevel's device scale factor,
so text and shapes stay crisp at 2x instead of upscaling a 1x image.

### Building on Windows

On Windows the build runs inside MSYS2 (MINGW64/UCRT64) on GDK's
native Win32 backend — no X11 there either (the remaining Xlib
calls are compiled only when `GDK_WINDOWING_X11` is set).
`tools/build-windows-msys2.sh` installs the pacman dependencies,
configures and builds:

```bash
# inside an MSYS2 UCRT64 shell
tools/build-windows-msys2.sh
```

`tools/build-windows-msys2.sh --bundle` (or `--bundle-only` after a
build) collects a self-contained folder
`dist/abinova-<ver>-windows-<arch>/`: `bin/abinova.exe` beside its
whole non-system DLL closure (resolved by an `objdump -p` fixpoint
walk), a side-by-side `abinova.exe.manifest` declaring Windows 10
compat, `longPathAware`, PerMonitorV2 DPI awareness (with a
`dpiAware` `true/pm` fallback for pre-1703 builds — no blurry
bitmap scaling on high-DPI displays) and a UTF-8 `activeCodePage`
(Windows 10 1903+, so any ANSI API a straggler calls still treats
document paths as UTF-8), the datadir contents at the root, compiled
glib schemas, gdk-pixbuf loaders+cache, the enchant backends, the GIO
modules (incl. the libgiognutls TLS backend), a CA-cert bundle for the
update check, GTK4 module dirs and the GStreamer plugins — plus
`hunspell/` + `hyphen/` dictionaries from the MSYS2 prefix and the
prefix's `etc/fonts/` fontconfig tree, which relocates via fontconfig's
Windows tokens (the app exports `FONTCONFIG_FILE` at the bundled
`fonts.conf` unless the user already set one).  The
process start also removes the current directory from the DLL search
path (`SetDllDirectory`/`SetDefaultDllDirectories`) so a stray DLL
next to a document cannot shadow a bundled dependency.

Windows note: the first time Help > Check for Updates runs, its
outbound TLS connection to GitHub may trigger a Windows Defender
Firewall prompt for `abinova.exe` — that is expected behavior for a
newly installed unsigned-by-default bundle; allowing or declining only
decides whether the update check can reach the network, and everything
else works offline either way.

CJK input methods work on Windows: GTK ships a built-in IMM32 `ime`
module (compiled into libgtk — the bundle needs nothing extra for
it) that the app's `GtkIMMulticontext` resolves to automatically
whenever the active keyboard layout is an IME, so composition and
the candidate window work and committed text lands in the document.
Two caveats of the IMM32 path: the app disables in-document preedit
(`use_preedit` off), so composing text lives in the IME's own
composition window until commit; and TSF-only text services plus
the touch OSK are outside IMM32's scope.

For CI without a Windows box, MXE (mxe.cc) is a documented
alternative — the collection stage is POSIX sh + objdump and also runs
under Linux: stage the install yourself and pass the MXE sysroot DLL
dirs via `--stage DIR --dll-dirs D1:D2`.

`dist/BUNDLED-DEPS.md` is the packaging manifest — it classifies the
whole `libabinova` link closure (vendored-in / bundle-as-shared /
safe-system) and lists the runtime-loaded modules `ldd` cannot see
(enchant backends, gdk-pixbuf loaders, GIO/GTK4 modules incl. the
gstreamer media backend, schemas, dictionaries, `artwork/`).

### Self-contained Linux bundle

`dist/linux-bundle.sh` assembles a relocatable
`dist/abinova-<ver>-linux-<arch>/` directory: it stages
`make install`, copies the manifest's `bundle` set into `lib/`, sets
`RUNPATH=$ORIGIN/../lib` on the binary and every bundled lib (needs
`patchelf`), and ships `gschemas.compiled` plus the gdk-pixbuf loaders
and cache.  The datadir contents land at the bundle root, which the
app's executable-path walk-up finds on its own — no wrapper or
`LD_LIBRARY_PATH` needed:

```bash
dist/linux-bundle.sh                 # build + bundle + self-verify
dist/linux-bundle.sh --print-libs    # show the resolved closure only
abinova-4.0.0-linux-x86_64/bin/abinova --version
```

It also bundles the runtime-loaded layer that `ldd` cannot see:
enchant-2 spellcheck backends, the GIO modules (incl. the
libgiognutls TLS backend) with a regenerated `giomodule.cache`, a
`certs/ca-certificates.crt` CA store for the update check, the GTK4
im/media/printbackends module dirs, and the GStreamer plugins.  The
binary discovers them itself: at startup the app exports
`GIO_EXTRA_MODULES`/`GTK_PATH`/`GST_PLUGIN_SYSTEM_PATH_1_0`/
`GSETTINGS_SCHEMA_DIR` pointing at the bundle dirs (user-set values
always win), rewrites the cache-relative `loaders.cache` to absolute
paths under `$XDG_CACHE_HOME`, loads the CA bundle into a
`GTlsFileDatabase` per TLS connection, and — because distro enchant
builds do not honour their compiled-in provider dir — self-loads the
bundled `enchant-2` backends through the `EnchantProvider` ABI when
the broker reports no providers.  Spellcheck's session/personal
wordlists degrade gracefully in that self-loaded mode (providers do
not expose them without the broker); plain check/suggest work.

Dictionaries are data, not modules: the build host's hunspell and
hyphen dictionaries are copied into `hunspell/` and `hyphen/` at the
bundle root (`hyph_*.dic` kept out of `hunspell/` so enchant never
advertises a pattern file as a language).  At startup the app appends
the bundle root to `XDG_DATA_DIRS`, so the enchant provider, the
grammar checker's path list and the hyphenator all resolve them —
a machine with no system hunspell still gets spellcheck.  The UI is
English-only, so there are no locale files to ship.  On fontconfig:
the Linux bundle deliberately relies on the host's fontconfig (unlike
the Windows/macOS bundles, which stage a private config) and only
registers the bundled `fonts/` collection via
`FcConfigAppFontAddDir` — the host keeps its font rules, aliases and
caches.

The script's verify step fails if `ldd` on the bundled binary — or on
any bundled module `.so` — resolves anything outside the bundle other
than the declared system set (libc/libm/ld.so).

Desktop integration is a separate, opt-in step so the bundle stays a
plain relocatable directory: `install-desktop.sh` inside the bundle
installs the `.desktop` launcher (its `Exec=` rewritten to wherever
the bundle actually sits), the hicolor icon set, an
`application/x-abinova` shared-mime-info package and the AppStream
metainfo into `${XDG_DATA_HOME:-~/.local/share}` — `--system` targets
`/usr/local/share`, and `uninstall-desktop.sh` removes the same set:

```bash
abinova-4.0.0-linux-x86_64/install-desktop.sh
```

`dist/make-deb.sh` wraps a staged bundle into a hand-rolled `.deb`
(`abinova_<ver>-<rel>_<arch>.deb`): the bundle lands under
`/opt/abinova-<ver>/`, `/usr/bin/abinova` symlinks to it, and the
desktop launcher, icons, MIME package and AppStream metainfo install
as tracked package files — `apt remove`/`dpkg -r` reverses it
cleanly.  The package declares no dependencies; the bundle already
carries its library closure:

```bash
dist/make-deb.sh                       # writes dist/abinova_4.0.0-1_amd64.deb
sudo dpkg -i dist/abinova_4.0.0-1_amd64.deb
```

`dist/bundle-verify.sh` is the per-OS smoke matrix for packed output.
Its Linux legs run the bundle inside real clean distro containers —
Debian stable-slim, Ubuntu 24.04 and openSUSE Leap 15.6 — asserting
that the binary starts, converts a test `.docx` to a valid PDF, and
that `ldd` resolves nothing outside the bundle except the libc family.
The legs use docker/podman when installed; otherwise the script
anonymously pulls the same Docker Hub image's rootfs through the OCI
registry API (curl+tar only, no daemon) and runs it under `bwrap`, so
the host's `/usr` can never mask a missing bundled library:

```bash
dist/bundle-verify.sh                 # debian + ubuntu + suse legs
dist/bundle-verify.sh --os all        # + macos/windows/freebsd steps
```

On a matching platform the `macos`/`windows`/`freebsd` legs run real
checks (an `otool -L` gate on the `.app`, an `objdump` DLL gate on the
Windows folder, a built-binary check on FreeBSD); elsewhere they print
their runner steps — note the macOS leg needs an **arm64** machine
(GitHub `macos-14` or later), because an x86_64 run cannot catch the
unsigned-char/alignment issues the port hardening targeted.

### Flatpak package

`io.github.janos_szenfner.Abinova.yml` at the repository root is a
flatpak-builder manifest on `org.gnome.Platform`//51 with a tight
permission set: Wayland + X11-fallback sockets, `home` filesystem
access for documents, and dconf persistence.  There is deliberately
no `--share=network` (nothing core needs it — Help > Check for
Updates just reports it could not check) and no CUPS socket (GTK4
printing goes through `org.freedesktop.portal.Print` inside a
sandbox, and Insert > Screenshot through the screenshot portal).
The runtime already ships gtk4, enchant-2 built with hunspell,
glib-networking + CA certs and the gstreamer stack, so the manifest
adds only two modules — libgsf (OLE2/zip structured storage, not in
the Platform) and boost headers — before building Abinova itself via
autotools:

```bash
tools/build-flatpak.sh              # build + abinova --version smoke
tools/build-flatpak.sh --install    # then: flatpak run io.github.janos_szenfner.Abinova
tools/build-flatpak.sh --bundle     # also write dist/*.flatpak
```

The wrapper needs `flatpak-builder` installed and a flathub remote
(added automatically if missing).  For a Flathub submission, swap the
manifest's in-tree `dir` source for a pinned git tag — see the comment
in the manifest.

### Signing and installers

Bundles are produced unsigned; release signing needs real
certificates and is layered on top (`dist/SIGNING.md` has the full
recipes):

- **macOS** — `dist/sign-macos.sh <Abinova.app>` ad-hoc-signs every
  Mach-O inside-out (the minimum Apple Silicon needs to launch at
  all); `--identity "Developer ID Application: …"` produces a
  hardened-runtime release signature and `--notarize-profile <prof>`
  submits to `notarytool` and staples the ticket.  The same options
  exist on `build-macos.sh`.
- **Windows** — `dist/sign-windows.sh <bundle>` Authenticode-signs
  every PE in the bundle via `signtool` (configure with
  `ABINOVA_SIGN_SHA1` or `ABINOVA_SIGN_PFX`; run automatically by the
  build script when set).  `dist/abinova-setup.nsi` compiles the
  one-folder bundle into a real installer under `makensis`: Start
  Menu/desktop shortcuts, Add/Remove Programs entry, owned
  `.abwn`/`.abw` associations plus "Open with" registration for
  `.docx`/`.doc`/`.odt` and friends, and a matching uninstaller.
- **Linux** — no signing step; the bundle's `install-desktop.sh`
  wires up launcher/icons/MIME info (above).

### Building on FreeBSD

ports/pkg provides the whole dependency set, so
`tools/build-freebsd.sh` mirrors the macOS script: it installs the
packages (gtk4, libgsf, enchant2, hunspell, boost, …), exports the
`/usr/local` include/lib/pkg-config paths the base toolchain doesn't
search by default, then configures and builds with `gmake` (FreeBSD's
own `make` is BSD make and cannot run automake output):

```bash
tools/build-freebsd.sh            # deps + configure + gmake
tools/build-freebsd.sh --skip-deps -j8
```

### Building against a newer GTK (sandboxed)

`tools/build-gtk-prefix.sh` builds a modern GTK4 — plus only the
dependencies your distro is too old for (pango, harfbuzz, libepoxy,
libdrm, glib if needed) — into a private prefix. Nothing is installed
system-wide and the system GTK is never touched:

```bash
tools/build-gtk-prefix.sh                 # GTK 4.20 -> ~/.local/abinova-gtk-dev
tools/build-gtk-prefix.sh --gtk-ref gtk-4-18   # an older stable branch
tools/build-gtk-prefix.sh --gtk-ref master     # development HEAD
```

It fetches a standalone meson/ninja toolchain into the prefix as
well, so no `apt`/`pip` packages are required. When it finishes,
source the generated environment and build in a scratch tree (a git
worktree is the easiest — the main tree stays on system GTK):

```bash
. ~/.local/abinova-gtk-dev/env.sh
git worktree add /tmp/abinova-gtkdev
cd /tmp/abinova-gtkdev && ./autogen.sh && ./configure && make -j$(nproc)
```

Sourcing `env.sh` puts the prefix first in `PKG_CONFIG_PATH`/
`LD_LIBRARY_PATH`, so `configure` picks up the new GTK while every
other dependency (libgsf, enchant, hunspell, boost, …) still comes
from the system. Delete `~/.local/abinova-gtk-dev` to remove the
sandbox entirely.

### Fuzz targets (clang/libFuzzer + ASan)

An optional, separate clang build exists for fuzzing the file
importers — the normal build stays on GCC:

```bash
tools/build-fuzz.sh                       # instrumented tree + all fuzz/fuzz_*.cpp
ASAN_OPTIONS=detect_leaks=0 fuzz-build/fuzz_abw fuzz/corpus/abw -runs=0
```

Each `fuzz/fuzz_<fmt>.cpp` harness feeds bytes through the
`IE_Imp::fileTypeForContents()` sniff plus a full
`PD_Document::readFromFile()` pinned to one importer: `fuzz_abw`
(native `.abw`/`.abwn`), `fuzz_doc` (legacy Word `.doc` via wv),
`fuzz_rtf` and `fuzz_wpd` (WordPerfect via libwpd), `fuzz_odt`,
`fuzz_docx` and `fuzz_epub` (zip+XML containers), `fuzz_mht` (MHTML),
`fuzz_xhtml` (XHTML/HTML), `fuzz_md` (Markdown), `fuzz_tex`
(LaTeX), `fuzz_wps` (MS Works through the libwps importer glue) and
`fuzz_wpg` (WordPerfect graphics — an image format, driven through
`IE_ImpGraphic::loadGraphic` rather than `readFromFile`). Seed corpora live
in `fuzz/corpus/<fmt>/`. A second trio — `fuzz_libwpd`, `fuzz_libwpg`
and `fuzz_libwps` — bypasses the importer glue entirely and feeds
bytes straight into the vendored parsers' public APIs
(`WPDocument::parse`, `WPGraphics::parse`, `WPSDocument::parse`) with
dummy librevenge sinks, so hostile `.wpd`/`.wpg`/`.wps` exercise the
libraries' own record parsers the way upstream's dropped
`src/fuzz/*fuzzer.cpp` drivers did; their corpora live in
`fuzz/corpus/libwpd|libwpg|libwps/` (regenerate with
`tools/mkvendseeds.py`). `tools/build-fuzz.sh` maintains an
instrumented copy of the tree under `fuzz-build/tree` (see its
header comment for bounded-run usage and why `detect_leaks=0` is
used for smoke runs). Crash reproducers land in the directory given
with `-artifact_prefix`.

`make check-fuzz` replays every built target over its seed corpus
plus the pinned reproducers in `fuzz/regress/<fmt>/` — a short,
non-failing smoke pass that skips cleanly when the instrumented
build is absent (`FUZZ_CHECK_STRICT=1` makes any crash or
reproduction fail instead). To pin a fuzzer finding as a permanent
regression input:

```bash
tools/fuzz-add-reproducer.sh doc fuzz-build/artifacts/crash-<sha>
```

which copies the artifact into `fuzz/regress/doc/` and immediately
replays it to report whether the crash still reproduces.

### Round-trip corpus (`make check`)

Besides the `Abinova-test` unit suite, `make check` also runs
`tools/rt-check.sh` (as `unix/rtwrap.sh`): every fixture in its
matrix — `.abw`/`.abwn`/`.zabw`, `.docx`, `.odt`, `.rtf`, `.doc`,
`.wpd`, `.epub`, `.mht`, `.xhtml`/`.html`, `.tex`, `.md`, `.txt`,
`.psitext`/`.psiword` — is exported through the docx/odt/rtf/doc/
abwn/xhtml/tex/mht/epub/md/txt/pdf writers, the output is
structurally validated (zip members + stored mimetype for containers,
XML well-formedness for `.abwn`/`.xhtml`, `{\rtf` magic, `%PDF`
header, …), re-imported, and the normalized text must survive the
round-trip; image fixtures additionally assert the image data-item
count. Formats with known text drift run export-only legs (structure
checked, no text compare), and whole-directory sweeps convert every
fixture in the test corpora (`test/wp/suite`, `bugs`, `odt`, `tst04`,
`tst07`, `cov07`) plus the fuzz seed corpus and crash regression
files to `.abwn`, tolerating only clean conversions or clean
rejects. A failed export, structural
defect, text difference, dropped image or crash fails the suite.
Run it standalone with `tools/rt-check.sh src/abinova $PWD`.

`make check` also runs three more wrappers:

- `unix/dlgswrap.sh` drives `dialog-smoke`, which opens every dialog
  registered in the dialog factory on a display — `xvfb-run` whenever
  it is installed so the suite never pops windows on the user's real
  session, otherwise the live `DISPLAY`/`WAYLAND_DISPLAY` (the test
  skips when neither exists) — and fails on GTK/GLib criticals,
  crashes or hangs. Each dialog runs in its own process under
  `timeout` so failures attribute to a single id; a small explicit
  expected-failure list documents known GTK-level defects.
- `unix/drvwrap.sh` drives `ui-drive`, which goes further than the
  smoke pass: it walks each dialog's widget tree and exercises it for
  real — notebook/stack pages, popovers, list selections, entries,
  buttons — then drives a main window (ribbon popovers, side panes)
  and the `AbiWidget` public API on a staged scratch document. A
  `--fmt` leg exercises the gtk half of the view layer — selection
  handles, the paste options tag, and text/image/frame drags —
  preferring `GDK_BACKEND=wayland` on a live Wayland session so the
  GDK Wayland drag and clipboard paths run for real. It needs a
  display and skips without one; per-widget fault/watchdog guards
  keep a single bad interaction from aborting the leg.
- `unix/portwrap.sh` runs `tools/portguard.sh`, which asserts no
  `/tmp` string literals in shipped code and no new Unix-only API
  calls in cross-platform `xp` sources beyond the checked-in
  `tools/portguard-baseline.txt`.

Both display wrappers prefer `xvfb-run` over a live display even when
one is set, so `make check` never opens windows on the user's
desktop. Set `ABINOVA_TEST_LIVE_DISPLAY=1` to force the real session
display for legs that genuinely need it (e.g. portal-mediated file
choosers, or the `--fmt` leg's Wayland-backend paths).

The unit suite also carries a DOCX fidelity corpus
(`core.wp.impexp.covercorpus`): each Microsoft-template-derived cover
`.docx` is imported and the re-exported markup is asserted for the
design elements it must retain (anchored shapes, header/footer
struxes, resolved fields, theme colors, custGeom paths). Those
fixtures are not committed for licensing reasons — point
`COVER_FIXTURES_DIR` at the directory holding them; when the variable
is unset or a file is missing the tests `SKIP` cleanly instead of
failing. The expectation table lives in `test/wp/tst05/FIXTURES.md`.

The unit suite also carries a golden-image render pass
(`core.text.fmt.goldencovers`): every cover preset, each imported
docx cover, a TOC page and a table page are painted headlessly onto a
Cairo image surface and diffed pixel-for-pixel against committed
reference PNGs in `test/wp/tst06/goldens/` (tolerances documented in
`test/wp/tst06/FIXTURES.md`). A wrong render fails the diff;
`ABINOVA_REGEN_GOLDENS=1` regenerates the references after an
intentional rendering change, and a missing golden fails rather than
auto-blessing the current output.

### Code coverage (gcov/lcov)

Configure the tree with `--enable-coverage` to compile `src/` with
gcov instrumentation, then exercise the code and capture the counters:

```bash
./autogen.sh --enable-coverage && make -j$(nproc)
make check
make coverage
```

`make coverage` runs `tools/coverage.sh`, which uses the lcov 1.16
copy vendored in `tools/lcov/` — the host only needs `perl` and
`gcov`, no distro lcov package. It writes the standard lcov tracefile
`coverage.info`, a filtered HTML report under `coverage-html/`, and a
console `coverage-summary.txt`. The report excludes system headers,
vendored `thirdparty/` code, the `fuzz-build/` scratch tree, test
drivers and generated sources (the exclusion globs live in
`tools/coverage-excludes.txt`). Line, function and branch coverage
are captured in a single pass. All coverage artifacts are gitignored;
reconfiguring without `--enable-coverage` returns to a normal build.

Every `make coverage`/`make check-coverage` run also refreshes the
committed baseline `.devin/COVERAGE.md` (`tools/coverage-report.sh`):
headline line/function/branch numbers, the countable-denominator
definition, a per-directory breakdown, and the worst-covered
directories and files ranked by uncovered lines.

`make check-coverage` is the ratchet: it runs the whole `make check`
suite, regenerates the report, and fails if total first-party line
coverage regresses below the 72% floor enforced by
`tools/coverage-gate.sh` (override the floor with
`COVERAGE_MIN_PCT`). `tools/coverage-dirs.sh` breaks the tracefile
down per directory for the COV* task targets.

### Sanitizer + valgrind gates (`make check-asan` / `check-ubsan` / `check-valgrind`)

`make check-asan` and `make check-ubsan` run the whole `make check`
suite (unit tests + the `rt-check` corpus) inside a separate
instrumented copy of the tree: `tools/check-san.sh` rsyncs the sources
into `san-build/tree/`, configures it `--with-sanitizer=address,undefined`,
builds with the normal compiler, and runs the suite with ASan/UBSan
errors made fatal. One combined build backs both targets — any memory
error, leak (unit suite) or UB report fails `make check`. This is the
permanent gate guarding the memory/UB hardening work; it is strictly
opt-in because the first run pays for a full instrumented rebuild
(subsequent runs are incremental). To instrument the main tree
directly instead, configure `--with-sanitizer=address,undefined` and
run `make check` as usual. Knobs: `SAN_JOBS`, `SAN_BUILDDIR`,
`SAN_SANITIZERS`, `SAN_DETECT_LEAKS`, `SAN_CHECK_CORPUS`,
`SAN_RECONFIGURE` — see the script header.

`make check-valgrind` (`tools/check-valgrind.sh`) converts a bounded
corpus — one representative fixture per importer — to PDF under
`valgrind --leak-check=full --errors-for-leak-kinds=definite` on the
normal build, so any memcheck error or definite leak fails. It skips
cleanly when valgrind or the built binary is absent.

## Known issues

- The GTK4 dialog migration is mechanically complete — every dialog
  opens under the `dialog-smoke` suite — but some dialogs may still
  have layout or widget-type quirks inherited from the mechanical
  GTK3→GTK4 `.ui` conversion.
- macOS (GTK/Quartz) and Windows (MSYS2/GTK4-win32) builds now have
  toolchain scripts and the source is guarded for the missing X11
  backend, but neither has been verified on real hardware yet.

### Resolved: ODF export teardown crash

The intermittent "double free or corruption" after `.odt` export was
**not** in the exporter. A stale `opendocument.so` plugin binary (from
before ODF moved into the core library) in
`~/.config/abiword/abiword/plugins/` exported the same
`ODe_Style_Style::m_NCStyleMappings` symbol as `libabinova`. The
dynamic linker unified the symbol but both DSOs registered a static
destructor, so `~map()` ran twice on one object. If you built from an
older tree, delete leftover `opendocument.so` files from the plugin
directory.

## Libraries and references

The project builds on, vendors, or took design cues from the
following projects:

**Design references**

- [LibreOffice](https://www.libreoffice.org/) — the ribbon UI is
  modelled on Writer's NotebookBar
  (`sw/uiconfig/swriter/ui/notebookbar.ui`), and the status bar,
  font selector, ruler and Paste split-button follow its behaviour.
- [CommonMark](https://commonmark.org/) and the
  [Zettlr Markdown Compendium](https://docs.zettlr.com/en/editor/markdown-compendium.html)
  — Markdown import/export syntax.
- [LaTeX project](https://www.latex-project.org/) — `.tex`
  import/export syntax.
- [EPUB 3.3 specification](https://www.w3.org/TR/epub-33/) — ebook
  import/export.

**Build dependencies** (system, via pkg-config — minimum versions
are enforced by `configure`)

- [GTK 4](https://gtk.org/) **≥ 4.20** + gtk4-unix-print — UI
  toolkit. Distros shipping an older GTK (Ubuntu 24.04 and
  derivatives) can build a private GTK dev prefix with
  `tools/build-gtk-prefix.sh` and build against its `env.sh`
- [GLib](https://docs.gtk.org/glib/) / GIO **≥ 2.84.0** — core
  platform library
- [Pango](https://pango.gnome.org/) **≥ 1.56.0** — text shaping
- [cairo](https://cairographics.org/) **≥ 1.18.0**
  (pdf/ps/fc/pangocairo) — rendering and PDF/PS export
- [libgsf](https://gitlab.gnome.org/GNOME/libgsf) **≥ 1.14.51** —
  OLE2/ZIP container I/O (`.doc`, `.docx`, `.epub`)
- [fontconfig](https://www.freedesktop.org/wiki/Software/fontconfig/)
  — bundled-font registration and substitution
- [FriBidi](https://github.com/fribidi/fribidi) **≥ 1.0.13** —
  bidirectional text
- [libxslt](https://gitlab.gnome.org/GNOME/libxslt) **≥ 1.1.39** —
  XSLT (MathML↔LaTeX stylesheets)
- [zlib](https://zlib.net/) **≥ 1.3**, [libpng](https://libpng.org/),
  [libjpeg](https://ijg.org/) — image/archive support
- [enchant-2](https://rrthomas.github.io/enchant/) **≥ 2.3.3** —
  spell-checker abstraction
- [librsvg](https://gitlab.gnome.org/GNOME/librsvg) **≥ 2.58.0** —
  SVG rendering
- [Boost](https://www.boost.org/) **≥ 1.83** — headers only
- X11 — needed only for GTK X11-backend builds (skipped on
  Quartz/Win32)

**Vendored in `thirdparty/` / `fonts/`**

- [Hunspell 1.7.6](https://hunspell.github.io/) — spell/grammar
  checking (`thirdparty/hunspell-*`)
- [wv 1.2.9](https://github.com/Abinova/wv) — MS Word `.doc` import,
  patched for the reported buffer overflows
- [libwpd](https://libwpd.sourceforge.io/) +
  [libwps](https://libwps.sourceforge.io/) — WordPerfect/MS Works
  import (formerly the `wordperfect` plugin)
- [libwpg](https://libwpg.sourceforge.io/) +
  [librevenge](https://sourceforge.net/projects/libwpd/) —
  WordPerfect Graphics import and the shared document-converter
  framework behind libwpd/libwps/libwpg
- Blowfish CFB64 — vendored from
  [OpenSSL](https://www.openssl.org/) (Apache-2.0) for encrypted ODF
- [xsltml](http://xsltml.sourceforge.net/) — MathML→LaTeX XSLT
  stylesheets
- Bundled fonts (`fonts/`): [Carlito](https://github.com/googlefonts/carlito)
  (Calibri-compatible), [Caladea](https://github.com/googlefonts/caladea)
  (Cambria-compatible), Intos (Aptos-compatible), Liberation
  (Arial/Times New Roman/Courier New), DejaVu, OpenSymbol, Gentium,
  Noto, Source Sans/Serif/Code, Linux Libertine/Biolinum — see
  `fonts/README.md` for provenance and licenses.

## License

Abinova itself remains under its original license — see `COPYING` and
`COPYRIGHT.TXT`. Third-party bundled fonts carry their own licenses
(mostly OFL 1.1) in `fonts/<family>/`; provenance is documented in
`fonts/README.md`. Vendored Blowfish code is Apache-2.0 (see
`src/wp/impexp/odf/common/xp/crypto/blowfish/`). The full audit of
bundled third-party components and their licenses is in
`dist/THIRD-PARTY-NOTICES.md`.
