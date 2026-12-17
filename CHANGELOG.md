# Changelog

All notable changes in this experimental Abinova GTK4 fork, grouped by
category. Based on upstream Abiword 3.1.90 (`5e3e1cc` import).

This project is experimental and supplied **without any warranty or
responsibility** — see `README.md`.

## [4.2.3] — 2026-12-17

Word parity mining release: thirteen behaviors mined from the
storytold/wordcraft parity specifications (layout-parity.md,
typing-parity.md, file-format-parity.md, odf-interpretation.md,
post-0.21). Word-observed behaviors, license-clean spec mining as
before.

### Typing and editing

- **Backspace carries the deleted character's formatting** (#6518):
  typing right after a single-character backward delete takes the
  deleted character's formatting — bold text backspaced away is typed
  back bold, a plain space backspaced out of bold text types plain.
  A paragraph join, object or break carries nothing, a word-delete
  drops an earlier carry, and any caret move drops it.
- **A page or column break gets a paragraph of its own** (#3403):
  Ctrl+Enter mid-paragraph splits as before | break | after, the caret
  continuing in the paragraph after the break, as in Word.
- **Typographic apostrophes are part of the word** (#6517): word
  selection treats apostrophes next to a letter as word characters at
  either end — `don't`, `dogs'`, `'tis` select whole.
- **Smart-quote-aware Replace** (#7307): a quote typed in "Replace
  with" curls by the typing rule when smart quotes are on, so stray
  straight quotes can be bulk-curled; matches already curled the same
  kind are left alone.
- **=rand()/=lorem() counts** accept 1–200, invalid input reverts to
  the 5/3 default, the caret landing in a following empty paragraph.

### Line breaking and pagination

- **Justified-line overrun is space-count-dependent** — the last word
  may overrun by at most 0.3337 + 0.215/n of its width (n the line's
  spaces), replacing the flat 0.355, as measured in Word for Mac
  16.114.4.
- **A hyphen before an opening guillemet is a break opportunity**
  («North Ural»-); the non-breaking hyphen stays unbreakable.
- **Keep-with-next never moves a break-holding paragraph** and such a
  paragraph ends a kept chain (#6919) — Google Docs exports put page
  breaks inside keep-with-next headings.
- **Inline objects glue to the following word**: a picture or object
  with room on the line and the word right after it stay on one line.

### File formats

- **DOCX cell margins round-trip** (#craft-libs 1278): tables from
  files with no default table style keep Word's zero cell margins as
  an explicit four-side `w:tblCellMar`; margins are now exported at
  all (they were silently dropped before).
- **ODT unstated page margins mean zero** — ODF refers them to XSL
  §7.10, initial value 0, not the application default page setup.
- **HTML `rowspan="0"`** spans to the end of its row group on import,
  per the HTML spec.
- **Unix atomic save skips the redundant chmod** when the staged file
  already carries the destination mode — some SMB shares refuse it
  (#10086).

### Not applicable to Abinova (documented during mining)

- Repeated table header rows moving on with kept rows (#6870) —
  Abinova has no repeated-header-row layout feature.
- Tagged-PDF line-number artifacts — Abinova has no tagged PDF output.
- In-front pictures in table-cell vertical alignment (#6939) and
  keep-with-next reserving a table's top margin (#8395) — Abinova has
  no cell vertical alignment or table space-before in its layout model.

## [4.2.2] — 2026-12-14

Interactive-drive release: every remaining drvwrap leg root-caused and
fixed — keys, ruler and the Tabs-dialog crash — including one real
production keyboard bug. drvwrap is green end-to-end for the first
time: keys ✓ ruler ✓ tabledesign ✓ and 80/80 dialogs clean with no
expected-failures.

### Fixed (production)

- **Paste-options popup no longer steals the keyboard mid-chord**
  (7408f20b): pressing Ctrl as part of *any* chord after a paste opened
  the paste-options popup, whose popover seat-grab swallowed the rest of
  the chord — every Ctrl+Shift/BackSpace/Delete/Tab sequence after a
  paste silently died. The popup now opens only on a bare Ctrl **tap**
  (press-release with no intervening key), matching Word. This was
  root-caused with an LD_PRELOAD XIGrabDevice shim: the missing keys
  were active keyboard grabs by `gtk_popover_show`.
- **The document canvas is now keyboard-focusable**: `GtkDrawingArea`
  is not focusable by default in GTK4, so the canvas could never hold
  focus and all typing depended on the window-level fallback path.

### Fixed (build system)

- **Dependency-tracking skew**: 381 of 714 `.deps/*.Plo` files were
  `# dummy` fossils, so header changes silently recompiled nothing.
  This caused the ruler-double-click crash: `AP_DIALOG_ID_CHART` was
  inserted mid-enum while the dialog-factory table object was never
  rebuilt, so `requestDialog` resolved the shifted id to a wrong-type
  object. The tree has been force-rebuilt (dummies now 6/714) and the
  hazard is documented in `AGENTS.md` — force-rebuild after touching
  widely-included headers.

### Fixed (test harness)

- **keys chord drive — green**: selection-anchor hygiene at chord sites
  (`cmdUnselectSelection`, never arrow-key collapse — it drifts the
  caret) plus the production Ctrl-tap fix above.
- **ruler drive — green**: the frame's page-width zoom was computed
  while the fresh window was tiny (~21%), making the text column ~130
  device px wide — the free-zone scan's 120px requirement was
  geometrically impossible. Zoom is now pinned to 100% (with the
  valgrind-verified lesson that `setZoomPercentage` replaces the
  `FV_View` — cached view pointers dangle). Tab-kind placements moved
  out of the margin/indent zone into the column interior.
- **Styles dialog teardown** (dialog 1018): use-after-free of the
  `GtkStringSorter` in the dialog dispose chain; dialog drive now
  reports 80/80 clean with zero xfails.

## [4.2.1] — 2026-12-13

Maintenance release: interactive drive-infrastructure fixes and honest
disposition of the remaining drvwrap legs. No production code changed.

### Fixed

- **tabledesign drive**: the six table-style-option checkbuttons are now
  discovered by label. The harness previously collected them by the
  `abi-opt-idx` gobject data, but idx 0 is stored as
  `GINT_TO_POINTER(0)` == NULL — indistinguishable from no-data — so an
  unrelated checkbutton claimed the Header Row slot and the toggle was
  never driven. The write-chain checks failed spuriously while
  production write-through (`cmdTableSetStyleOption`) was correct all
  along; the `UI_DRIVE_TBLNEG` negative control correctly goes red.
- **keys drive**: the main loop now pumps between injected key press
  and release, and chord failures carry diagnostics (counts, caret,
  selection state).

### Known issues (unchanged from 4.2.0, root-caused this cycle)

- **keys chord drive** still fails on Tab/BackSpace/Delete and
  modified-Return chords under the xvfb harness. Investigation
  established: the X server generates every keysym correctly under
  XTest, and a minimal GTK4 application built against the same toolkit
  receives all of them — yet inside the full application context those
  keysyms never reach even the first key controller, while letters,
  arrows and ctrl+letter chords arrive and act correctly. The failure
  is byte-identical at the pre-4.2.0 base commit; production keyboard
  input is unaffected.
- **ruler drag drive** fails its cell-mark grabs under xvfb pointer
  injection (identical at the base).
- **dialog 1018 (Styles)** teardown trips a GTK dispose-cascade crash
  in the GtkSortListModel/GtkSingleSelection teardown when the harness
  destroys the dialog — teardown-only, pre-existing.
- **stale version strings after a version bump**: dependency tracking
  itself is sound; the stale `--version` object seen during 4.2.0 prep
  was collateral of `config.status --recheck` failing without
  `PKG_CONFIG_PATH` for the GTK dev prefix (see `AGENTS.md`). After
  bumping the version, source `~/.local/abinova-gtk-dev/env.sh` before
  `make`, or touch the version-embedding sources.

## [4.2.0] — 2026-12-13

### New features

- **OOXML chart import, rendering, and verbatim round-trip** — DOCX
  `c:chart` payloads (inline drawings and `mc:AlternateContent` choices,
  with or without a fallback picture) now import as real embedded chart
  objects instead of degrading to `[chart]` text markers. The chart part
  XML is stored verbatim, and any fallback picture is kept as the poster
  snapshot. Rendering parses the cached literals
  (`c:numLit`/`c:strLit` and the `c:numCache`/`c:strCache` reference caches) — chart type, grouping, title, legend, series
  names/categories/values/colors — and draws bar/column, line, pie,
  scatter and area charts through Cairo (axes, gridlines, legends,
  data-driven colors); unsupported types (radar, stock, surface, 3-D)
  get a titled placeholder rather than silence. On export the embeds
  serialize as inline `c:chart` graphicFrames with the original chart
  XML written back byte-for-byte under `word/charts/` together with its
  content-type override and chart relationship, so a foreign chart never
  degrades by passing through Abinova; resized frames keep their new
  extent. The chart part's satellite package parts — the embedded Excel
  workbook, the chart style and color-style parts and the chart
  relationships part itself — are harvested on import and written back
  verbatim at their original package paths, with the chart `.rels`
  rebuilt under the output chart name and the needed content-type
  overrides. Charts also survive the native `.abw`/`.abwn` formats
  through the embed-object data items (including the satellite parts),
  so the full docx → abw → docx chain preserves them byte-for-byte.
  Literal-only charts (pure `c:numLit`/`c:strLit` without references)
  of every supported type — bar/column, line, pie, scatter, area —
  parse and render end to end, pinned by new fixtures.
- **Anchored OOXML charts import as positioned frames** — floating
  `wp:anchor` charts now become image frames backed by a vector poster
  rendered from the chart literals (or the package's fallback picture),
  while the frame strux carries the original chart XML and satellite
  manifest. Export writes a single `wp:anchor` chart graphicFrame rather
  than collapsing to inline or duplicating the chart: an unmoved frame
  round-trips its original `relativeFrom`/`posOffset` pair and extent,
  while moved or resized frames export their new page-relative geometry.
  The chart workbook/style/color satellites survive the full
  docx → abw → docx chain for anchored frames as well, and transient
  chart posters are no longer leaked as orphan `word/media` parts.
- **OOXML SmartArt display and verbatim round-trip** — DOCX diagrams
  whose data model carries the producer's pre-computed `dsp:drawing`
  shape cache now render as scalable image posters instead of `[diagram]`
  markers. Inline diagrams become inline image objects and floating
  diagrams become positioned frames; the renderer replays the cached
  DrawingML shapes (common preset geometry, connectors, fills/outlines,
  theme colors, text formatting/alignment, and `a:fontRef` color) rather
  than attempting SmartArt layout. The authoritative diagram payload is
  read-only: data, layout, quick-style, colors, cached drawing, and the
  data-part relationships are harvested into a manifest and exported
  byte-for-byte at their original package paths, with `dgm:relIds`
  graphicFrames and all four document relationships rebuilt. The full
  docx → abw → docx chain preserves those parts, unmoved anchored
  diagrams round-trip their original anchor geometry, and the temporary
  SVG posters are not leaked as orphan `word/media` parts. Diagrams
  without a usable drawing cache still use the explicit `[diagram]`
  fallback.
- **ODF chart display and verbatim object round-trip** — embedded
  `chart:chart` objects in text documents now import as read-only chart
  objects instead of object-replacement bitmaps. The chart parser reads
  the embedded local table and cell-range references for bar/column,
  line, pie/circle, scatter, and area charts, including title, legend,
  categories, series names, and values; unsupported chart classes retain
  the explicit placeholder renderer. Explicit frame extents are honored
  for chart embeds. Export writes the embedded object as a real
  `draw:object` again, preserves its complete object directory
  byte-for-byte (including `content.xml` and satellite files such as
  `styles.xml`), and restores the correct chart media-type entry in the
  ODF manifest. The complete ODT → ABWN → ODT chain preserves those
  bytes, and chart payload data items are not leaked as synthetic
  `Pictures/` entries. Positioned paragraph/page-style chart frames use
  scalable rendered posters in the layout but export the authoritative
  chart object directly rather than nesting a text-box or degrading to
  the poster. Paragraph-anchored and page-anchored chart frames keep
  their anchor type and x/y/width/height geometry through export and
  through the ODT → ABWN → ODT chain. ODF chart support currently uses
  the chart object's local cached table; external spreadsheet links are
  preserved verbatim but are not recalculated.

- **Native chart creation** — first Phase 2 slice: `insertChart`
  authors a chart in the document instead of only preserving foreign
  ones. The chart payload is written as pure DrawingML
  `c:strLit`/`c:numLit` literals (type, grouping, title, legend, series
  names/categories/values/colors, pie point colors, scatter x/y) — no
  embedded workbook — so it re-imports as a live editable model and
  exports to DOCX as a real `c:chart` part through the same verbatim
  path as foreign charts. `GR_Chart::serialize()` is the inverse of the
  cached-literal parser and round-trips the model exactly. The edit
  method accepts a scriptable payload
  (`type=bar|line|pie|scatter|area`, `horizontal`, `title=`,
  `grouping=`, `legend=off`, `legendpos=`, `categories=`,
  `series=Name:v1,v2,v3` with scatter x values after a pipe) and
  inserts a sample column chart when empty; the ribbon's Insert >
  Illustrations group gained a Chart dropdown offering the five
  supported kinds. The DOCX → ABWN → DOCX chain keeps native charts
  editable end to end.

- **In-app chart editing** — charts are editable after insertion or
  import. `GR_Chart` gained a line-based source form
  (`toSourceText()`/`parseSourceText()`) — the chart equivalent of
  editing an equation as its LaTeX source — covering type, orientation,
  title, grouping, legend, categories, series names/values/colors,
  scatter x values and pie point colors. The new Edit Chart dialog
  (XP `AP_Dialog_Chart` + GTK implementation, `AP_DIALOG_ID_CHART`)
  edits that source in a monospace text view with a format hint. The
  `chartEdit` edit method opens it for the chart at the last click or
  caret position, and `editEmbed` — which backs both the embed context
  menu and double-clicking an embed — branches chart objects into the
  same dialog instead of the embed-manager path. Writeback goes through
  `cmdUpdateEmbed`: the edited model is re-serialized to literal
  DrawingML into a fresh data item, the object's width/height/
  ascent/descent are re-supplied so the geometry survives, and the
  chart stays editable and exportable through DOCX and the DOCX →
  ABWN → DOCX chain.

- **Cross-format chart conversion to ODF** — DrawingML/native charts no
  longer degrade to poster images on ODT export: `GR_Chart::serializeODF()`
  synthesizes a real ODF chart subdocument from the live model — the
  inverse of the ODF parser — with `chart:chart`/`plot-area`/`axis`/
  `series` ranges over a cached `local-table` (shared category column
  for bar/line/pie/area, per-series x/y domain columns for scatter,
  numeric-category fallback for degenerate scatter sources, row-only
  label semantics for scatter). The synthesized object is written at
  `Object_obj-chart-N/content.xml` with the object directory and
  content stream in the manifest, and both inline and positioned
  frames emit `<draw:object>` references instead of the poster bitmap.
  The cached table uses the sectioned
  `table-header-columns`/`table-columns`/`table-header-rows`/
  `table-rows` structure LibreOffice's own charts use — required for
  LibreOffice's data provider to resolve series labels and to render
  single-series charts at all — and the import parser now reads both
  the sectioned and the legacy flat row layouts. LibreOffice 26.8
  renders the converted bar, line, pie and area charts with correct
  data; scatter data round-trips losslessly but LibreOffice does not
  plot converted scatter points (it equally declines to plot the
  original DOCX scatter natively — a consumer-side limitation).
### Bug fixes

- **Justified lines shrink their spaces like Word 2013+** — in
  compatibility mode 15 a word that barely misses a justified line now
  stays on it when compressing the line's spaces can absorb the
  overrun: at most a quarter of the spaces' width in all, and at most
  0.355 of the word's own width with the space before it, as measured
  in Word. A line with a tab counts only the spaces after its last
  tab. Spaces before a line's first character never stretch or
  shrink — space-indented text stays put in justified lines, as in
  Word. The compressed line ends at the right edge instead of the
  word wrapping early, overfull last lines compress too (they still
  never stretch), and legacy modes never shrink. Left-aligned text and
  legacy-justified text break exactly as before.

- **ODT thumbnails are real first-page renders** — export now builds a
  parallel print layout over a cairo image surface (the same path PDF
  export uses) and writes a downscaled PNG of the first page, so
  interactive saves *and* headless conversions produce a real
  `Thumbnails/thumbnail.png` instead of the zero-length member (or a
  screenshot of whatever the window happened to show) written before.

- **Left tab stops past the right indent pinned** — regression coverage
  for the rule that a tab whose stop lies beyond the right indent wraps
  to the next line together with its text even when the label before it
  is short, matching Word.

- **Hanging-indent first-line tabs stay on their line** — the
  break-before-tab rule no longer applies to the structural first tab
  of a hanging-indent paragraph: when the label before it overruns the
  tab stop, the tab and its text stay on the first line instead of
  moving wholesale to the next line and collapsing the hanging-indent
  layout, matching Word. Later tabs and tabs after a forced break
  follow the ordinary rule.

- **Kinsoku non-starters pinned** — regression coverage now verifies
  that no line starts with a small kana (including the katakana
  phonetic extensions U+31F0–U+31FF) or the prolonged sound mark, per
  JIS X 4051 line-breaking rules; the correct behavior was already
  inherited from the platform shaper and is now pinned against
  regression.

- **ODT manifest now lists the thumbnail member** — LibreOffice 26.8
  strictly requires every zip member to appear in
  `META-INF/manifest.xml` and refused to load any Abinova-exported ODT
  ("the source file could not be loaded") because
  `Thumbnails/thumbnail.png` was written to the package but never
  declared. The unconditional member is now matched by an unconditional
  manifest entry, and LibreOffice loads Abinova ODT exports again.
  (The thumbnail payload itself renders zero-length in headless builds
  — a separate pre-existing thumbnail-generation issue.)

- **Positioned ODF frame export no longer nests invalid paragraphs** —
  a floating frame encountered inside an open paragraph is now written
  as a child of that paragraph instead of being wrapped in a synthetic
  nested `text:p`, which produced markup LibreOffice could not re-read;
  frames outside text flow still get the paragraph wrapper they need.
- **Chart frames keep their document-specified extents** — assigning the
  chart-label font no longer makes embed layout treat the object as
  font-resized and discard its explicit width/height. This applies to both
  OOXML and ODF chart frames.
- **ODF formula re-export no longer corrupts prefixed MathML** — embedded
  formula streams that already use the standard `math:` prefix are no
  longer prefixed a second time, and their XML declaration is stripped
  before embedding the formula in `content.xml`, making the exported
  document re-importable.
- **Accept/reject of a tracked change advances to the next change** —
  the accept/reject commands now tail-call the revision navigation, so
  reviewing a long document no longer requires manually re-finding the
  next change after every decision.
- **Line breaking tailored to Word's punctuation rules** — the breaker
  now follows Word's behavior for punctuation-dependent break
  opportunities instead of the generic Unicode defaults.
- **Complex-script slash breaks match Word** — with `w:cs` formatting a
  slash after a complex-script character can break after the slash, and
  a slash between a Latin letter/digit and a complex-script character
  can break before it, across formatting and script-run boundaries;
  OOXML `w:cs` now imports and exports. Latin-script text is unaffected.
- **Modern right/centre tabs clamp at the right indent** like Word does
  in its modern compatibility mode, with the document compatibility mode
  itself round-tripping through DOCX; overlong left-tab text now moves
  with its tab instead of overflowing.

### Verification

- Chart work is pinned by new fixture tests (OXML04 import markers plus
  byte-for-byte round-trip tests, OXML09 satellite preservation, OXML10
  literal chart types and OXML11 anchored-frame geometry/native-format
  chains) and by `GR_Chart` parser/renderer and `GR_GtkChartManager`
  unit tests; SmartArt display/preservation is pinned by OXML12,
  including both inline and anchored diagrams, SVG poster content,
  verbatim satellite bytes, orphan-poster rejection, and the native
  format chain. ODF04 pins chart parsing, direct ODT round-trip, and
  the ODT → ABWN → ODT object-byte chain. End-to-end PDF rendering of
  cached-literal charts, both SmartArt fixture diagrams, and a real ODF
  bar chart was verified visually. Regression
  probes also confirmed the caret already skips wholly deleted
  paragraphs correctly in No Markup view.
- Cross-format conversion is pinned by ODF05 (inline and positioned
  conversion, manifest completeness, re-import of the synthesized
  chart) plus `GR_Chart` ODF serialize/parse unit tests, and was
  verified end-to-end in LibreOffice 26.8: converted bar, line, pie
  and area charts render with correct data, page-anchored charts at
  the right coordinates, single-series included.
- Justification space-shrinking is pinned by sweep invariants
  (legacy-justified, and left-aligned in either mode, break
  identically at every column width; modern-justified never fits
  fewer words; the shrink window engages), by compression-geometry
  assertions (a shrunk line ends within 30 twips of the available
  width), by the post-tab budget invariant, and by the leading-space
  counting pins. End-to-end rendering comparisons over a column-width
  sweep confirmed mode-15 documents fit fewer lines exactly in the
  shrink window and never more, and that the first word after leading
  spaces keeps its left-aligned x position under justification.
- Release validation: `make check` testwrap **19,693 tests, 0
  failures**; rtwrap, portwrap and dlgswrap wrappers all pass; the
  rebuilt 4.2.0 binary re-verified green on the justif (498), tab
  (203), OXML (335) and ODF (186) suites plus PDF/ODT conversion
  smoke tests.

### Known issues

- **Styles dialog teardown can crash after list interaction** —
  pre-existing in 4.1.x (the dialog, driver and GTK chain are
  byte-identical): closing the Styles dialog after interacting with
  its list can segfault inside GTK's widget-destruction recursion
  (caught by the drvwrap interaction driver; plain open/close only
  emits a teardown critical). No layout or document code is involved;
  the fix needs a dedicated widget-lifecycle investigation and is
  deliberately not rushed into this release.
- **Pre-existing interactive-drive harness failures** — verified
  byte-identical at the pre-release base commit, so none are 4.2.0
  regressions, but documented honestly: the drvwrap keyboard leg
  reports 10 chord-check failures involving clipboard cut/copy and
  break/tab insertion chords (delivery of plain typing, undo/redo,
  formatting and every dialog chord verifies fine — the failure
  cluster needs a focus/injection investigation); the Table Design
  drive reports the tbl-look write chain not persisting toggled
  style-option bits in its harness probes; the ruler drag drive
  cannot grab a cell mark under XTest injection. Whether these
  reflect harness/xvfb artifacts or real functional breakage is
  unresolved — all three predate this release (and 4.1.1 shipped
  the same state) and none was regressed by it; they are tracked
  for investigation rather than rushed into release week.

## [4.1.1] — 2026-12-07

### Bug fixes

- **Crash closing a document window — two teardown-ordering bugs
  found by the newly-run test suite**:
  - the input-method context was detached from the toplevel window
    only after `gtk_window_destroy`, but detaching makes GTK touch
    the previous client widget, which is already mid-destruction by
    then — the detach now happens first, while the widget is whole
    (`XAP_UnixFrameImpl::_close`).
  - the ribbon's Display-for-Review caption pointer dangled once
    widget-tree teardown finalized the label, and the re-entrant
    "switch-page" emission during notebook disposal dereferenced
    it — the member now uses the same weak-ref nulling pattern as
    the rest of the ribbon's widget pointers.

### Refactoring

- **libtidy MHT import backend compile-verified** — the optional
  libtidy HTML-cleanup path (`tidyReader`/`tidyImporter`) is never
  compiled on systems without the tidy headers, so the 4.1
  correctness-pass edits to it had never been compile-checked. Both
  translation units now verify clean against real libtidy 5.6
  headers, and the backend stays supported: it is small, carries
  the const-input copy fix from 4.1, and remains the better
  malformed-HTML importer where distributions ship libtidy.

### Verification

- **`make check` test suite executed for the first time** since the
  correctness pass began, and now fully green: **18,520 tests, 0
  failures**. Getting there fixed the two teardown crashes above, a
  mass-cast corruption artifact in `gr_Gtk.t.cpp` (test translation
  units had never been compile-checked), the image fx-cache
  initialisation, the dialog-factory id collision, and the two stale
  or timing-fragile tests described below — several of them latent
  since October and invisible only because the suite had never run.
- **Image-bearing documents no longer dirty themselves on open** —
  `fp_ImageRun`'s effects-cache (`m_sCachedFxProp`, added in the
  W53 picture-format work) was never initialised in the constructor,
  so the first layout evaluation always mismatched the computed
  signature and forced a spurious image regeneration plus a
  width/height write-back that reformatted the document's size
  props ("0.50in" became "0.5000in") on every open. The cache now
  initialises to the null-attr-prop signature the constructor image
  was actually generated under. Caught by `fv_ImageProps` once the
  suite could run.
- **Dynamic dialog ids no longer collide with static ones** —
  `XAP_DialogFactory::getNextId` trusted the registration table to be
  sorted by id, but `AP_DIALOG_ID_ZOTERO` had been appended after the
  higher-numbered `AP_DIALOG_ID_RESTRICT_EDITING`. The first
  dynamically registered dialog then received an already-taken id,
  and every lookup of it silently resolved to the wrong (static)
  entry — with a mismatched persistence class, so persistent
  behaviour silently degraded to fresh-instance-per-request. The
  next-id computation now scans for the true maximum. Caught by
  `xap_Dlgs` once the suite could run.
- **`dlgswrap` retries a timed-out dialog smoke once** — under
  machine load a dialog that enumerates external state (printers,
  fonts) can stall past the 40 s per-dialog timeout even though it
  finishes in a second or two on an idle machine; a timeout now
  triggers one retry, while genuine hangs and crashes still fail.
  The print dialog (id 8) is now a documented expected failure:
  investigation showed `gtk_print_operation_run` drives its own
  recursive main loop, and with a document loaded the operation
  outlives every harness dismissal (response cancel/delete-event,
  window close, backend pinning) — the interactive print path cannot
  be driven headless and needs live-session verification instead
  (noted as a FIXME in the wrapper). Without a document the dialog
  constructor bails out entirely, which is why the hang had never
  been reproducible outside the harness.
- **`fv_DragAutoScroll` hardened against suite-order timing** — the
  pump measured scroll stability in main-context iterations, but in
  the full-suite binary the shared context carries other tests'
  timers and idle sources, so iterations return instantly and the
  stability test concluded "settled" before the 100 ms autoscroll
  timer had fired even once. Stability is now measured in wall-clock
  time.
- **`fv_HdrFtrDblClick` updated for the W32 margin double-click** —
  the "no shadow region means no mode toggle" test predated the
  deliberate Word-parity feature (double-clicking the bottom margin
  creates and edits a missing footer) and contradicted it; the test
  now asserts the intended behaviour.

## [4.1] — 2026-12-06

### Bug fixes

- **Static-analysis correctness pass (SonarLint, 790 translation
  units)** — first batch:
  - `AP_Frame::getNewZoom` can no longer return without writing
    the caller's zoom type — the no-app failure path left it
    uninitialized and the value was consumed by `setZoomType`.
  - `UT_CRC32::Fill` no longer copies the input into a padded
    heap buffer before checksumming; the padding was never read,
    and the rewrite matches the streaming `UpdateByte` semantics.
  - `UT_splitPropsToArray` bounds its fill writes against the
    counted allocation, so a count/fill disagreement truncates
    instead of overrunning the heap.
  - GdkPixbuf image-format tables bound their fill pass against
    the dry-run allocation for the same reason.
  - `xap_UnixEncodingManager` widens the ISO-8859 encoding-name
    buffer — two hyphen insertions plus the terminator rode the
    exact edge of the allocation.
  - JPEG CMYK decode scratch memory is released with the matching
    allocator (`g_free` for `g_malloc`).
  - Removed dead stores across the tree (`cpp:S1854`) — values
    written and never read: overwritten results in the OpenXML
    import cascade and piece-table header/footer walks, pointless
    stores immediately before `break`/`return`, dead initializers,
    and radio-group bookkeeping assignments nothing consumed.
  - First `const_cast` audit fixes (`cpp:S859`): removed casts that
    were pure noise where the callee already takes `const char *`,
    and replaced a `strtok`-through-`c_str()` hack in the RTF field
    importer with C++17 mutable `data()` access.
  - Two more `const_cast`-removals in `ut_misc` by making the
    property-string walk mutable instead of casting constness away.
  - Implicit integer-precision-losing conversions are now explicit
    `static_cast`s (`cpp:S5276`) — first pass covers every file not
    otherwise touched in this cycle; the conversion already happened
    implicitly at exactly these sites, so behavior is unchanged and
    the intent is now documented in the code. A
    second pass completes the sweep across the remaining files
    after a fresh scan — a small number of conversions inside
    macro invocations or pre-existing casts stay as-is by design.
  - Destructors that free layout/importer object graphs are
    wrapped so a throwing operation can never escape and terminate
    the process mid-teardown (`cpp:S1048`, 8 destructors).
  - Removed nine pure-forwarding method overrides that only
    chained to the base implementation (`cpp:S1185`); explicit
    qualified callers now target the base implementation directly.
  - Static class members are now accessed through the class
    rather than an instance (`cpp:S2209`, 74 sites) — no behavior
    change, but the access no longer suggests per-instance state.
  - Removed unreachable code after `abort()` and collapsed eight
    if/else structures whose branches were identical (menu radio
    grouping, UUID temporal compares, column-order setup, top
    ruler cell status, ODF list style creation, OpenXML/RTF
    import tails).
  - `fb_ColumnBreaker` no longer reassigns `pFirstLayout` four
    times in the start-page branch without ever reading it; the
    type-discrimination chain keeps only its debug assertions.
  - Dead margin computation removed from math-run layout, dead
    chained assignment in the XML logger, dead initializer in the
    symbol-picker coordinate math.
  - `UT_UCS4_strstr`/`UT_UCS4_stristr` return const pointers into
    the haystack, matching the input type — no caller wrote through
    the result, and the const_casts inside are gone.
  - Legacy `const_cast`s removed where the called method or function
    has since become const-correct — compiler-verified noise across
    the view/layout code (`getBlocksInSelection`, `getSpanAP` query
    paths, `findSectionForHdrFtr`, fribidi input) (`cpp:S859`).
  - `XAP_StringSet` owns its language-name copy as mutable memory
    instead of casting constness away at destruction; the Unix
    encoding manager heap-allocates the fallback "C" locale string
    like every other list element so no cleanup path can ever free
    a string literal.
  - The precision-conversion sweep is now complete (`cpp:S5276`,
    all 908 sites): integer and floating-point conversions in the
    cairo graphics pipeline, spin-button margin reads, adjustment
    arithmetic, and menu layout indices are explicit `static_cast`s.
    Verified against a full-tree rescan — zero findings remain for
    this rule. `cpp:S836`, `cpp:S1763`, `cpp:S3923`, `cpp:S2209`,
    `cpp:S1185` and `cpp:S1048` are eliminated entirely; the four
    remaining `cpp:S3519` warnings are analyzer-provable false
    positives (sentinel-terminated tables and in-stride row math
    it cannot reason about), documented in the audit notes.
  - **Shared attribute storage no longer corrupted during ODF
    export** — `ODe_Style_Style` stripped a trailing '+' from the
    "line-height" property by writing a NUL into the attr-prop's
    owned string; any other consumer of the property would have
    seen the truncated value. The strip now happens in a local
    copy.
  - libtidy parsing no longer attaches the caller's const input
    buffer directly; tidy requires mutable input memory and may
    write through it, so the MHT importer parses a private copy.
  - `cpp:S859` fully resolved (171 sites): the piece-table
    attr-prop const cascade (`insertSpan`, `insertFmtMark`,
    `PP_Revision` accessors, `fv_InlineImage`) now propagates
    constness honestly — including a copy-on-write rewrite of
    `addAuthorAttributeIfBlank`, which previously mutated shared
    span attr-props in place. API adaptations that are correct by
    design (glib/zlib/iconv/pango never write through the cast
    pointers) carry `NOSONAR` annotations documenting exactly why;
    the same markup documents the genuinely non-const pango
    render-info iteration and font-cache reload. `UT_basename`,
    `UT_ByteBuf::getPointer` and the OXML font-manager snapshot
    gained const/non-const overload pairs where mutation is
    legitimate, and `utf8_str()` on `UT_UCS4String` is now const
    as it always could have been.
  - `cpp:S1854` fully resolved: removed dead stores whose value
    nothing ever consumed (RTF style-table cleanup, fd_Field
    position arithmetic, TOC container Y tracking, table-cell
    preview bookkeeping), fixed an OpenXML paragraph-export path
    that silently dropped `appendStrux` failure, and annotated
    the assert-only invariants and defensive initializers that
    remain by design.
  - `cpp:S3519` fully resolved: the four remaining findings were
    verified false positives (sentinel-terminated lookup table,
    in-stride CMYK row math, `strcspn`-bounded writes) and now
    carry annotations with the proof.
  - `cpp:S5813` fully resolved: all 259 `strlen` security-hotspot
    reviews were audited — every call operates on strings
    terminated by construction (the 16 highest-risk sites were
    manually verified; no defect class exists) — and the sites
    now carry the audit verdict as annotations.
  - Final full-tree rescan verification: `cpp:S5276`, `cpp:S5813`,
    `cpp:S859`, `cpp:S2209`, `cpp:S1854`, `cpp:S1185`, `cpp:S1048`,
    `cpp:S3519`, `cpp:S3923`, `cpp:S836` and `cpp:S1763` all report
    zero findings. The second pass additionally cleaned up the glib
    data roundtrips in the FormatTOC/Goto dialogs and style combo,
    read-only document-comparison references in `pd_Document`, the
    suspect-fragment bookkeeping, and made the MHT importer's
    conditionally-consumed buffer declarations match the feature
    macros that actually use them.

### Refactoring

- **Architectural const-correctness redesign** — the two documented
  const-debt items are now fixed at the design level instead of
  being worked around with `const_cast` at call sites:
  - `fp_Run::getSpanAP` is split into a const/non-const overload
    pair sharing a private `_querySpanAP` implementation: the const
    overloads are pure attribute queries that only refresh the
    revisions cache (now a `mutable` logical-constness detail),
    while the non-const overloads additionally synchronise the
    run's visibility with the revision display mode — the genuine
    layout-state mutation the measurement pipeline relies on.
    Query-only callers (image dialog attribute reads in
    `ap_EditMethods`) no longer cast away constness.
  - `PD_Document` piece-table lookups gain mutable overloads
    (`getStruxOfTypeFromPosition`, `getNextStruxOfType`,
    `getEndTableStruxFromTableStrux`, `getEndCellStruxFromCellStrux`)
    using the standard const-overload idiom — one justified cast
    inside the API, where a non-const document provably owns mutable
    fragments, replacing per-call-site casts in mutation flows. The
    table-style command's snapshot structs and preview state now
    hold mutable handles end-to-end, `pt_PieceTable`'s header/footer
    repair loop drops its redundant local const (the fragment list
    accessors always vended mutable handles), and the suspect-frag
    repair bookkeeping is retyped `std::vector<const pf_Frag *>`
    since nothing ever mutated through it — the honest direction.

## [4.0.18] — 2026-11-27

### Bug fixes

- **Line numbering in sections only activates when `countBy` is
  set** — a DOCX `lnNumType` carrying only restart/start/distance
  no longer switches numbering on where Word leaves it off.
- **No line break after `?` or between `/` and `_`** — matches
  Word's URL breaking, so query strings and paths no longer split
  mid-token.
- **Complex-script bold/italic import** — `w:bCs`/`w:iCs` now map
  to the bold/italic properties instead of being dropped.
- **Undecodable pictures show a labeled placeholder** — a picture
  whose data is corrupt or past the pixel limits now renders a
  grey box captioned "picture could not be displayed" instead of
  an unexplained empty rectangle.

### Features

- **Markdown source editing** — View ▸ Markdown Source reloads a
  Markdown document through the plain-text importer so the source
  can be edited verbatim; toggling again re-renders it.
- **Whole-document proofing language** — the language dialog's
  document-default choice now applies the language across the
  existing document text (one undo step), not just to future
  typing.
- **Scroll-speed preference** — the `ScrollSpeed` pref (percent,
  100 = native) scales both mouse-wheel notches and touchpad
  smooth scrolling.
- **Missing-font hints** — the missing-font status message now
  says where the fonts can be obtained: the Microsoft
  core/ClearType package for the well-known families, or generic
  install-and-restart advice otherwise.
- **Bounded font cache** — the graphics font cache stops growing
  past 1024 entries in pathological mixed-font documents;
  overflow fonts still render and are freed at teardown.

## [4.0.17] — 2026-11-13

### Bug fixes

- **Compare no longer gives up on large or very different
  documents** — when the whole-document word diff exceeds its
  limits, the comparison falls back to aligning paragraphs first
  and re-diffing only the changed paragraph pairs; oversized
  paragraphs degrade to whole-paragraph delete/insert instead of
  aborting.

### Features

- **`--strict` conversion flag** — `--to` conversion refuses to
  write the output when fontconfig had to substitute a font the
  document asks for, so batch conversions can fail loudly on
  missing fonts (`abinova --strict --to=pdf --to-name=out.pdf
  in.docx`).
- **Ribbon hover fades** — ribbon buttons fade their hover state
  in and out (120 ms) with a selected-colour background and
  inset ring.

## [4.0.16] — 2026-11-10

### Bug fixes

- **Markdown export escapes a trailing `#` in heading text** — a
  paragraph whose text ended in `#` exported a closing ATX marker
  instead of the literal character.
- **Find matches typographic quotes** — searching for `'` or `"`
  in regex and wildcard modes now also hits `'`/`'` and
  `"`/`"` in the document, as literal find already did.
- **DOCX: VML text boxes keep their text direction** — `layout-flow`
  and `writing-mode` style attributes now map to
  `frame-text-direction`, so `tb-rl`/`vertical` boxes import with
  vertical text.
- **DOCX: `w:shd` `val="nil"` paints no fill** — a shading element
  explicitly marked `nil` no longer applies its `fill` colour.
- **DOCX numbering: `numFmt="none"` levels show their literal label**
  — levels such as `lvlText="RESPONSE:"` now render the text
  verbatim (new `TEXT_LITERAL_LIST` type) instead of falling back
  to a bullet.

### Performance

- **EMF bitmap decode picks the bit depth once per bitmap** — the
  per-pixel `switch (bpp)` in the DIB decoder is now a
  compile-time-dispatched loop, speeding up embedded DIB playback
  several-fold on large metafiles.

### Features

- **Save As suggests the document's first words** — for an untitled
  document, the save dialog proposes a filename built from the
  first words of the text.
- **Missing fonts are flagged** — after a document loads, font
  families that fontconfig had to substitute are listed in the
  status bar.
- **Mini toolbar hover preview** — hovering a formatting button
  applies it to the selection as a preview; clicking commits the
  change, moving the pointer off rolls it back.

## [4.0.15] — 2026-11-06

### Bug fixes

- **Ribbon zoom presets work** — the edit-method table was no
  longer strictly sorted (`zotero*` ahead of `zoom*`, plus two
  single-entry inversions), so the binary search in
  `findEditMethodByName()` could not reach `zoom`, `zoom100`,
  `zoom200`, `zoom50`, `zoom75`, `zoomIn`, `zoomOut`,
  `zoomWhole`, `zoomWidth` — every ribbon/menu zoom preset was a
  silent no-op while the status bar and dialog still worked
  (issue #2). Also unreachable: `importStyles`, `viewFormat`,
  `zoteroRefresh`. The table is sorted again, and
  `findEditMethodByName()` now falls back to a linear scan when
  the binary search misses, so a future sort lapse cannot
  silently drop commands; a `DEBUG` build asserts the ordering
  at container construction.
- **Documents open at their saved zoom** — the OOXML `w:zoom`
  percent already imported as the `document-zoom` doc property is
  now applied when the file opens (clamped to the zoom dialog's
  range), like Word; files without it keep the inherited
  frame/preference zoom.
- **No more crash scrolling documents with pictures** —
  `FV_View::_draw` still dereferenced a NULL `fp_Page` in two
  more spots the 4.0.12 fix missed: a section that transiently
  owns no page while a reflow (e.g. a picture arriving during
  scroll) rebuilds the page list
  (`getFirstOwnedPage()->getHeight()`), and an empty page list in
  `calculateNumHorizPages`; a page deleted mid-draw is now also
  re-validated before the ink overlay and the next-page advance
  (issue #2). On top of the guards, `FL_DocLayout::deletePage()`
  now parks pages in a graveyard while a paint is in progress
  instead of freeing them outright — a reflow mid-draw can no
  longer free a page under the painter at all.

## [4.0.14] — 2026-11-03

### Bug fixes

- **LaTeX export keeps repeated spaces** — a run of two or more
  spaces exported as literal spaces and TeX collapsed them into
  one; the second and further space now exports as a `\ ` control
  space, so `a  b   c` round-trips intact.
- **Markdown export keeps lists inside block quotes** — a quoted
  list item (Block Text style with list properties) exported as a
  plain `- item`, silently moving it out of the quote; it now
  takes a `> ` prefix.
- **DOCX: pasted `<hr>` rules render again** — a web page's
  horizontal rule arrives as a VML `v:rect` flagged `o:hr`, often
  with `width:0`; it imported as an invisible floating box. It now
  becomes the paragraph's bottom border, spanning the text column
  with the shape's height and colour.
- **Column separator spans the section's text** — the line drawn
  between two columns used the left column's own height; it now
  runs from the row's top to its tallest column's bottom.

### Security

- **Zip packages declaring absurd entry counts are refused** —
  the end-of-central-directory record is attacker-controlled: a
  small `.docx`/`.odt`/`.epub` can declare millions of entries and
  make the zip reader parse them all. A pre-parse check of the end
  record (including ZIP64) now rejects packages declaring more
  than 20,000 entries in the OOXML, OpenDocument, EPUB, WPG and
  WordPerfect importers and their sniffers.

## [4.0.13] — 2026-11-02

### Bug fixes

- **DOCX: a paragraph naming an undefined style is formatted as
  Normal, as in Word** — a `w:pStyle` reference to a missing style
  now resolves to the document's Normal instead of nothing.
- **Go To page/line clamps instead of wrapping** — typing a page
  or line past the end goes to the last one rather than snapping
  back to 1.
- **Backstage keytips** — a bare letter key activates the matching
  nav row (I Info, N New, O Open, S Save, A Save As, P Print,
  H Share, T Options), as in Word's Alt,F accelerators.
- **Colour swatch tooltips show names, not hex** — the font/
  highlight palettes now label each swatch ("Yellow", "Dark Red")
  instead of the raw `ff0000`-style code.

## [4.0.12] — 2026-11-02

### Bug fixes

- **Ribbon radio commands work again** — zoom presets (200/100/75/
  50/Page Width/Whole Page) and every other radio action created
  on demand were dead: `ensureAction` connected only `change-state`
  on the stateful GAction while ribbon buttons emit `activate`.
  The shared handler now covers both, so radio buttons dispatch
  the selected item's command (issue #2).
- **No more crash scrolling documents with pictures** — a page can
  be deleted mid-draw when a picture triggers a reflow during
  scroll; the page-offset helpers now guard the null page instead
  of dereferencing it in `fp_Page::getHeight` (issue #2).

## [4.0.11] — 2026-11-01

### Bug fixes

- **Font size steps each run from its own size** — grow/shrink
  font on a mixed-size selection no longer flattens everything to
  one size; consecutive same-size spans step independently
  (wordcraft #4903).

## [4.0.10] — 2026-10-31

### Bug fixes

- **Hostile document titles can't corrupt the window title** —
  NUL bytes in `dc.title` metadata or filenames are stripped before
  they reach the X11 title path.
- **macOS double-click opens documents again** — Finder's injected
  `-psn_` launch argument is no longer mistaken for a file to open.
- **Update checks can be tested** — `ABINOVA_PRETEND_VERSION`
  poses as an older version for the update-available path.

## [4.0.9] — 2026-10-31

### Bug fixes

- **Caret blinks again, for real this time** — the per-draw
  disable/enable bracket reset the caret's opacity and blink phase
  on every frame, so the 0.1 s fade-in never completed and the
  caret stayed permanently invisible. Blink and fade state now
  survive across draws.

## [4.0.8] — 2026-10-30

### Bug fixes

- **File tab lands on Home, always** — closing the backstage (back
  arrow, or a cancelled Open/Save dialog) left the notebook on the
  empty launcher page; the snap-to-Home now runs after the tab
  switch completes.
- **Caret is drawn again** — the blink's offscreen guard fired
  before the first window-size update and locked the caret dark;
  the check now waits for a real window size, and input moves pin
  the logical on-state so it can't desync from the fade.

## [4.0.7] — 2026-10-30

### Changed

- **Drawn vector icons are now the default icon set** — the
  code-drawn glyph set (wordcraft-style cairo primitives, no icon
  theme dependency) covers the whole ribbon, toolbar and menu
  surface: every `tb_*` toolbar icon and every theme name the app
  references now has a drawn glyph, rendered identically on Linux,
  macOS, Windows and FreeBSD. `ABINOVA_GLYPH_ICONS=0` opts back out
  to theme icons.
- **File tab is a backstage launcher only** — the old File ribbon
  page duplicated the newer backstage view; it is removed, the File
  tab still opens the backstage, and leaving it now always lands on
  the Home tab instead of the previously visited tab.

### Bug fixes

- **macOS ribbon icons**: the Draw tab (pen, pencil, highlighter,
  eraser, lasso, select, lasso-delete, hide-ink), the Developer tab
  controls, View's Focus/Read/Format-pane/Fullscreen buttons and the
  File menu entries resolved to theme names bundled Adwaita does not
  ship — they rendered nothing. All now draw through the glyph set.
- **Caret blinking**: the blink phase toggled on every pending
  repaint, so the caret could land dark at the insertion point after
  a move — or strobe during rapid repaints. Only the half-period
  timer flips the phase now; a caret move turns it on and restarts
  the on-phase (wordcraft `caret_glide` semantics).

## [4.0.6] — 2026-10-30

### Added

- Equation surface parity: the built-in gallery grows to fourteen
  presets (adds Derivative, Trig Identity 2, Normal Distribution and
  Bayes, insertable by `builtin:<id>`), the Equation tab gains a
  **Conversions** group — Professional ↔ Linear, where the linear
  form is the equation's LaTeX source as editable text (one equation
  or the whole document in one undo step), and selected text now
  builds into an equation via `insertEquation` with no data; the
  symbols strip adds arrows, negated relations, geometry and
  letter-like sets, and Alt+= inserts an equation (replaces the old
  Alt+= zoom binding, matching Word).
- Review leftovers: a Word-style **Thesaurus** side pane
  (Review > Proofing > Thesaurus, `thesaurus` edit method) looks up
  the word under the caret in offline MyThes data and **Replace**s it
  case-matched; system dictionaries under `/usr/share/mythes` are
  preferred and a bundled reduced `th_en_US_v2` pair (~2 800 words,
  generated by `tools/mkthesaurus.py`, set
  `ABINOVA_THESAURUS_DIR` to override) is the fallback for systems
  without a mythes package. Comments group gains a **Reply to
  comment** ribbon button (`replyAnnotation` edit method, same
  behaviour as the reviewing-pane card button); the control channel
  gains `document.thesaurus` (lookup + `params.replace`) and
  `ui.sidepane` (which deck pane is showing).
- Review: **Track Changes Options** dialog (Track Changes popover)
  with Show Markup toggles for insertions/deletions and formatting
  changes, track-formatting and track-moves document gates (OOXML
  `doNotTrackFormatting`/`doNotTrackMoves` round-trip), and the
  ten author markup colour pickers. Next/Previous Change now also
  bound to Alt+PageDown/Alt+PageUp.
- Compare group gains **Compare with File…**: diff the current
  document against any importable file on disk (not just open
  documents) — the merged legal-blackline document now also marks
  paragraph boundaries as revisions, so accepting a deleted
  paragraph removes it whole and rejecting an inserted one merges it
  back; the result no longer gains a trailing empty paragraph.
- Outline view (View > Outline): draft-like outline of the document's headings — promote/demote levels (Alt+Shift+Left/Right, Tab/Shift+Tab), move paragraphs up/down with their collapsed content (Alt+Shift+Up/Down), expand/collapse headings, Show Level 1-9 filter, and Close Outline View back to Print Layout. Outline state is view-only and never saved in the document.
- **Shape Format ribbon tab** — a contextual Shape Tools tab appears
  for text boxes and shapes: Shape Fill / Shape Outline galleries
  (swatch palette, outline weights, full colour picker), Shape
  Effects shadow presets, Text Direction and Align Text for
  in-shape text, plus the shared Position/Wrap/Align/Group/Rotate
  Arrange menus. Insert ▸ Shapes now drops a floating positioned
  frame (Word-like) instead of an inline image, the Align menu
  gained real multi-object alignment plus Distribute
  Horizontally/Vertically, and a new `frameMultiSelect` edit
  method scripts Selection-pane picking
- **Word-style caret glide and fade** — the insertion point eases to
  its new position over ~0.1s when you move it with the keyboard
  (mid-flight moves re-aim from wherever it was heading), fades in
  on pointer clicks, and blinks as a soft fade instead of a hard
  toggle; moves driven by scripts or the control channel still jump
  instantly. Turn it off with the `CaretAnimation` preference, or
  freeze the timing for screenshots with `ABINOVA_CARET_GLIDE_MS=0`.
- **Soft drop shadow under the page paper** — a subtle darkened band
  offset ~2px down and expanded ~1.5px around each page in Print
  Layout, replacing the old hard 2px line edges; screen-only, so it
  never appears in print or PDF output.
- **Contrast-edged I-beam pointer on all platforms** — the text cursor
  over the document is now an explicitly drawn I-beam (black fill with
  a white 1px edge, pixel-snapped at every display scale) instead of
  the theme glyph, which could disappear on white or dark paper;
  previously this was Windows-only.
- **Word-parity top ruler** — dragging a tab stop now deletes it only
  once the pointer strays more than 18px past the ruler band (a drop
  just outside applies the move, like Word); double-clicking the
  horizontal ruler opens a real *Tabs* dialog — position entry, the
  paragraph's stop list, Left/Center/Right/Decimal/Bar alignment and
  None/Dots/Hyphens/Underline leader pickers, Set / Clear / Clear All
  and a default-interval field — also reachable as the `dlgTabs` edit
  method; the corner selector cycles all five tab kinds and table
  column-boundary marks on the ruler drag to resize cells.

### Bug fixes

- **Double-click in a page's top/bottom margin now opens in-place
  header/footer editing** (Word parity): creates the header/footer
  when the section lacks one, targets the clicked page's section,
  and scrolls it into view.
- **Side pane (Navigation, Styles, Comments, …) is restored at the
  next launch** — the open deck pane is saved to the profile and
  reopened when a window is created.
- **"Check spelling as you type" now persists across restarts** —
  the toggle previously wrote into the built-in prefs scheme, which
  is discarded on load, so it was session-only on fresh profiles.
- **Word count now includes generated list labels** — a numbered
  item's "1." counts as a word, matching Word's count; labels are
  left out when a selection starts inside the paragraph.
- **Mini toolbar shows paragraph alignment** — left/centre/right/
  justify buttons with the current paragraph's alignment marked
  when the strip opens.
- **Text typed right after a Zotero citation stays plain** — the
  citation field's `zotero-*` attributes no longer leak onto the
  following span in the saved document.
- **Justified paragraphs stretch lines ending in a manual line
  break (Shift+Enter) all the way to the margin**, like Word;
  lines ending in a page or column break keep normal spacing.
- **A non-breaking space is laid out exactly as wide as a regular
  space**, even in fonts whose own U+00A0 glyph is wider, and it
  still holds the line together.
- **Bookmarks no longer create phantom line-break points** — text
  can no longer wrap mid-word at a zero-width bookmark anchor.
- **"Keep with next" is now honored** — a paragraph marked to keep
  with the next one can no longer end a page alone; it moves to the
  next page with its follower, like Word (headings keep their body).
- **List numbers and bullets stay with their text when the paragraph
  is centred or right-aligned** — the label no longer collapses onto
  the text or stays behind at the margin; number, gap and text align
  as one unit.
- **Table rows share cell margins and keep their top inset when split
  across pages** — every cell in a row uses the row's largest top and
  bottom margins, and a row continued on the next page keeps its top
  inset above the carried-over text.
- **Window can be resized below the ribbon/status-bar width** — the
  status bar pinned every field's representative string as a hard
  size_request, summing to a ~1.5K px window-minimum-width floor.
  Fields now ellipsize (issue #1).
- **Crash opening documents (notably .abw with images)** —
  `_replaceView` freed the old document/layout/graphics before the
  replaced view's destructor ran; the view then detached from freed
  objects. Teardown order now keeps them alive until the view dies
  (issue #1).
- **Triple borders render as three lines** on screen and in PDF for
  paragraphs, table cell/table borders and page borders; DOCX
  `thinThickThin*` border styles now import as three-line borders
  instead of two (ECMA-376 ST_Border).
- **Dark theme readability** — the rulers now pick theme-aware
  colours (dark band, light ticks and numbers) instead of dark text
  on a dark strip, and comment cards and the comment hover preview
  pick readable colours under dark themes.
- **Windows: the text cursor is now a visible I-beam over the page**
  — a drawn black-with-white-edge cursor replaces the system I-beam
  that could vanish on white paper.
- **Symbol, Wingdings, Wingdings 2/3 and Webdings text now renders as
  the intended symbols** — Word stores those fonts' private codes as
  U+F000+code or bare bytes; they are now mapped to the real Unicode
  characters at shaping time (per the Unicode L2/12-368 tables) and
  drawn with any installed font instead of boxes, e.g. the classic
  Wingdings `F0A7` square and `F0FC` check bullets. List-level fonts
  (`w:lvl/w:rPr`) now style the label only and no longer leak onto
  the item text.
- **Image Properties gains a transparency slider** — a 0–100%
  "Transparency:" slider on the General tab writes an
  `image-transparency` property (inline and positioned pictures
  alike) that the renderer applies multiplicatively on top of any
  `a:alphaModFix` alpha the document itself declares; corrections
  are absolute from the original pixels, not cumulative.
- **Insert > Picture now accepts EMF metafiles** — `.emf` files
  (including `\emfblip` pictures in RTF and EMF parts inside OOXML
  documents) are replayed through an in-tree EMR-record renderer
  (pens, brushes, fills, polylines/polygons, paths, text, embedded
  DIB/PNG/JPEG blits, clips) and stored as raster images. `.wmf`
  support via libwmf was already registered; both now appear in the
  file-chooser filter automatically.
- **Fonts embedded in .docx documents are now used for layout and
  PDF export** — `w:embedRegular`/`w:embedBold`/`w:embedItalic`/
  `w:embedBoldItalic` payloads (`word/fonts/*.fntdata`) are
  de-obfuscated per the ECMA-376 `w:fontKey` scheme, vetted with
  FreeType, and registered with fontconfig for the session, so
  documents that carry their own fonts render with the intended
  faces instead of a substitute.
- **Convert Text to Table dialog + count-based Split Cells** —
  Text to Table now opens a Word-style dialog
  (separator: Tabs / Commas / Paragraphs / Other character, optional
  fixed column count; "Paragraphs" lays one paragraph per cell
  row-major). The Split Cells dialog gains a "Split into Counts"
  section (rows × columns spins) that subdivides the cell evenly —
  pieces distribute proportionally, inserting grid lines when the
  cell's span is too narrow, all as a single undo step. Both are
  also reachable via control-channel call data
  (`textToTable` `tabs`/`commas`/`paras:N`/`other:C[:N]` and
  `splitCellsInto` `rows,cols`).
- **Optional automatic update check** — Preferences gains a
  "Check for updates automatically" switch, off by default so the
  app never contacts the network unless asked. When enabled it
  queries the GitHub releases feed at most once a day on a
  background thread; a newer release pops a non-modal notice with a
  download link, a "Remind Me Later" button and a "Skip This
  Version" button that silences just that release. The last-check
  timestamp and the skipped version persist in the profile, and an
  offline or failed check stays silent.
- **Hostile-document hardening** — the DOCX reader now truncates
  elements carrying more than 10,000 attributes and bounds freeform
  (`a:custGeom` / `shape-path`) geometry at 10,000 path segments;
  ODT export drops the XML-illegal characters U+FFFE and U+FFFF so
  the result stays well-formed; revision/tracked-change dates with
  signed or non-numeric fields are rejected before parsing; and
  dimension values that overflow a double (or literal `inf`/`nan`)
  read as 0 instead of leaking non-finite numbers into layout.

### Maintenance

- **Faster text layout and rendering** — document text is now read
  in whole-fragment chunks instead of one character at a time, the
  line-fit scan measures all character widths in a single pass over
  the shaped glyphs, and shaping no longer duplicates a second
  Pango pass per text run (~20% faster PDF export on text-heavy
  documents; output is unchanged).
- **ABINOVA_DEBUG_LAYOUT=1** — diagnostic env var dumping each
  toplevel child's measured minimum width.
- **GTK requirement raised to 4.22** — `configure` now requires
  gtk4 ≥ 4.22 (Ubuntu 26.04, and the current Homebrew/MSYS2/FreeBSD
  ports GTK). On distros shipping an older GTK (Ubuntu 24.04 and
  derivatives) build a private GTK with `tools/build-gtk-prefix.sh`
  and source the `env.sh` it writes. The Linux release build moved
  to the `ubuntu-26.04` CI image for this.

## [4.0.5] — 2026-10-26

### Maintenance

- **Vendored hunspell updated to 1.7.6** — upstream bug-fix and
  oss-fuzz hardening release; identical vendored file set, no local
  patches.

## [4.0.4] — 2026-10-19

### User interface

- **Design ribbon tab restructured to the Word layout** — three
  groups: a standalone **Themes** group (font pair + palette in one
  step), **Document Formatting** with a live style-set thumbnail
  gallery (each card renders a mini Title / Heading 1 / body preview
  in that set's fonts and colours) plus stacked small controls for
  Theme Colors, Theme Fonts, Paragraph Spacing, Effects and Set as
  Default, and **Page Background** with Watermark, Page Color and
  Page Borders.
- **Page Color dropdown** — No Color, the theme colour palette and
  More Colours…; **Custom Watermark…** lets you type watermark text
  instead of picking a preset.

### Reliability

- **Vendored hunspell upgraded to 1.7.5**.
- **macOS idle freeze fixes** — the autosave path (which fires at
  the default 5-minute mark) had several stalls that could freeze
  the UI: `UT_AsyncWrite_waitForTarget` waited unboundedly on the
  main thread (now bounded with diagnostics), a failed worker-thread
  spawn left queued jobs stuck forever (now falls back to a
  synchronous write), the inter-instance recovery lock was retained
  for a whole autosave period after the write landed (now released
  on completion), and an encoding exception could wedge every later
  autosave tick (now contained). The app also holds an App Nap
  activity token on macOS so an occluded window is not throttled.
  `ABINOVA_DEBUG_AUTOSAVE=1` emits a timestamped stage trace.
- **Release-build fixes** — `libxtst-dev`/`libXtst-devel` added to
  the Linux dependency lists (the control channel's XTest input
  needs it), and Windows/MSYS2 portability fixes for `GPid`
  handling, `kill()`, `realpath()` and `O_NOFOLLOW`.

## [4.0.3] — 2026-10-18

### Automation

- **Control channel hardening** — the `--control PORT` listener now
  supports `{"method":"auth","key":"…"}` once per connection
  (subsequent requests may omit the key), rejects missing/wrong keys
  with `unauthorized` and closes the connection, replies `bad
  request` and closes on non-JSON input, caps request lines at
  1 MiB, disconnects unauthenticated clients after 30 s, and removes
  the `control-key.local-PORT` file on clean exit so a stale key
  can't be replayed into the next session.
- **Control channel methods** — the channel now also serves
  `engine.commands` (self-describing catalog of every edit method),
  `document.text` and `document.inspect` (extract document content,
  caret/selection, word/paragraph/page counts without screenshots),
  `ui.focus`, `ui.resize`, `ui.render` (PNG of the document view,
  not just the whole window), `ui.text` (insert at caret), `ui.key`
  and `ui.click` (real XTest input events on X11 — synthetic
  shortcuts and clicks go through the same path as the keyboard),
  `file.close` (refuses a dirty document unless `"force":true`), and
  `app.quit` (closes all frames; same dirty guard).
- **Automation path roots** — new repeatable
  `--automation-read-root=DIR` / `--automation-write-root=DIR`
  options confine every filesystem path a control-channel request
  may touch: screenshot/render output paths, `openRecent`'s file,
  and `fileSave*`/`fileExport` data paths. Paths are resolved
  through symlinks (deepest existing ancestor + remaining
  components, so `..` and links inside a root can't escape it) and
  must equal a root or sit under it at a path boundary; requests
  outside get an error reply. With no roots configured, paths are
  unconstrained as before.
- **Hostile-params fuzz driver** (`tools/hostile-params.py`) —
  exercises every registered edit method (644 of them) through
  `engine.execute` with 24 hostile `params.data` payloads each —
  absent, empty, 400 KB, non-UTF-8/NUL, format-string, traversal,
  absolute/URI paths, numeric edge cases, markup, RTF, control
  characters, astral/combining text and JSON injection — plus
  wire-level abuse (unauthenticated requests, non-JSON input,
  binary garbage, >1 MiB lines, hostile command names). It
  distinguishes real hangs from responsive modal dialogs, restarts
  and resumes around crashes, and writes a JSON report. The sweep
  surfaced and fixed several real defects: a static-buffer overrun
  in the font-size toolbar readout that corrupted adjacent state,
  a use-after-free when the menu rebuild tore the ribbon notebook
  down under its own `switch-page` handler, a whole-app freeze in
  the screenshot fallback's synchronous child wait, and an
  unbounded caption label that could wedge layout on a 400 KB
  single word, plus hardening in call-data widening, text
  itemization, character insertion, annotation editing, the spell
  dialog's teardown, TOC layout purging and autosave recovery.
- **Security audit of the parity stream** — the `--control`
  listener's request reader is now bounded chunk-wise, so a client
  that never sends a newline can no longer grow the receive buffer
  past the 1 MiB line cap (previously the whole unterminated line
  was assembled before the cap was checked). The per-instance auth
  key is generated from real OS entropy instead of a PRNG, the
  `control-key.local-PORT` file is created 0600 from the start and
  refuses symlink targets, and key comparison no longer early-exits
  byte-wise. `attachTemplate` paths now honour
  `--automation-read-root` (the stored path is later read by
  `updateStyles`), `insertShape`/`insertIcon`/`insert3DModel` reject
  `..` escapes out of the bundled artwork directory, the
  table-formula evaluator rejects deeply nested expressions instead
  of overflowing the stack, and Ctrl+Click on a TOC entry no longer
  follows a stale pointer when the source heading was deleted.
- **Typing-parity test matrix** — `tools/typing-parity.py` pins 20
  Word-parity typing behaviours against a live instance over the
  control channel (22 cases, 42 assertions, one fresh app launch per
  case): Enter/BackSpace/Delete/Tab at paragraph and document
  boundaries, real-XTest letter input, select-then-type replacement
  and its single-undo atomicity, keystroke-run undo coalescing,
  smart-quote promotion, list Enter continue/stop and Tab demote,
  `+---+---+` auto-table and `=rand()` expansion. Behaviours Word
  has that Abinova lacks (Shift+Tab list promote, auto-capitalise,
  autocorrect) are pinned as deliberate documented gaps. The matrix
  lives in `docs/typing-parity.md`.

### Documents

- **Clickable table of contents** — Ctrl+Click on a generated TOC
  entry now warps the caret to the heading it was generated from,
  Word-style. Each `TOCEntry` keeps its source paragraph strux; the
  click is resolved by on-screen line inside the TOC container (all
  generated content shares one document position), mapped to the
  entry's position in the entry list, and the caret is moved to the
  source heading and scrolled into view.
- **Header/footer commands** — `differentFirstPage` and
  `differentOddEven` are real edit methods: each toggles the
  matching `header-first`/`footer-first` or
  `header-even`/`footer-even` section attributes, creating or
  removing the header+footer pair for the caret's section. Both are
  reachable from the ribbon Header & Footer group and through the
  control channel.
- **Template attachment** — `attachTemplate <file>` records the
  template path in the document (exposed as `attachedTemplate` in
  `document.inspect`); `updateStyles <file>` merges template styles
  into the open document — new styles are appended, existing styles
  get the template's full property set while `name`, `type`,
  `basedon` and `followedby` are preserved. Template reads honour
  `--automation-read-root`.
- **Keyboard shortcuts for the new commands** — Ctrl+Alt+F9 updates
  styles from the attached template, Ctrl+Alt+F10 toggles the
  different-first-page header/footer, and Ctrl+Alt+F11 toggles the
  odd/even header/footer pair (Cmd+Option+Fn on macOS). The mouse
  layer now folds Command into Ctrl like the keyboard path, so
  Cmd+Click TOC navigation, Cmd+wheel zoom and the other Ctrl-click
  bindings work on macOS too.
- **Go Back (Shift+F5)** — pressing Shift+F5 returns the caret to the
  last place the document was edited; repeated presses cycle through
  the most recent edit points and back to where you started, Word
  style. Edit spots are tracked through later inserts and deletes,
  so they still land where the text actually is.
- **`=rand()` / `=lorem()` sample text** — typing `=rand()`,
  `=rand(p,s)` or `=lorem()`/`=lorem(p,s)` as the only content of a
  paragraph and pressing Enter expands it to *p* paragraphs of *s*
  sample sentences each (Word-style; defaults 3×3, clamped to 200
  paragraphs / 99 sentences, case-insensitive). `=rand()` fills with
  the quick-brown-fox pangram, `=lorem()` cycles lorem-ipsum
  sentences, and the whole expansion is a single undo step.
- **Table formulas** — table cells can now hold Word-style
  `=expression` fields: cell refs (`A1`) and ranges (`A1:B2`), the
  positional keywords `ABOVE`/`BELOW`/`LEFT`/`RIGHT` (contiguous
  numeric run, like Word), the Word function set (`SUM`, `AVERAGE`,
  `PRODUCT`, `MIN`, `MAX`, `COUNT`, `ABS`, `INT`, `ROUND`, `MOD`,
  `SIGN`, `IF`, `AND`, `OR`, `NOT`, `TRUE`, `FALSE`), the arithmetic
  and comparison operators, and `\#` numeric picture formats. Results
  recalculate on field update (F9 / redraw) and formulas referencing
  computed cells see the displayed values. `insertTableFormula`
  inserts `=SUM(ABOVE)` by default (formula text can be passed as
  call data) and is only active inside a table; `.docx` files
  round-trip the formulas via both `w:fldSimple` and complex
  `fldChar`/`instrText` fields so Word recalculates them on open.
- **Autosave/recovery hardening** — the recovery write path is safer
  in four ways: each new recovery copy is decode-validated
  (gzip-transparent open + XML parse) and compared against the
  existing copy before the rename, so a corrupt serialize can never
  clobber the last good copy and identical content is not rewritten;
  an advisory per-file lock (`flock` on POSIX, `LockFileEx` on
  Windows) stops two Abinova instances sharing the autosave
  directory from tearing each other's recovery files — a busy lock
  defers to the next tick; password-protected documents no longer
  get any recovery copy (and stale plaintext copies are removed),
  since startup recovery cannot answer a password prompt; and stale
  `.part`/orphaned `.info` temp files left by crashes or kills are
  reclaimed at startup while `.lock` files are preserved.
- **Asynchronous saves** — saving no longer blocks the UI on the disk
  write: the document is still serialized on the UI thread (the piece
  table is not thread-safe) into an in-memory payload, then a single
  background worker stages it through a sibling `.part` file and
  atomically renames it over the target, so crash-safety is unchanged.
  The Save and Save As commands, autosave recovery copies and
  application shutdown all go through the same writer; edits made
  while a write is in flight keep the document dirty, a failed
  background write raises the usual save-error dialog, and closing a
  window or quitting waits for outstanding writes to land.

### User interface

- **Design ribbon tab** — a new Word-style **Design** tab between
  Insert and References. The Document Formatting gallery applies
  coordinated style sets (Default, Basic, Centered, Lines,
  Shaded) that restyle the whole document at once; the Colors
  and Fonts dropdowns re-tint and re-font the named styles from
  theme palettes and heading/body family pairs; the Watermark
  gallery stamps Word's built-in diagonal texts (CONFIDENTIAL,
  DRAFT, …) or a washed-out picture behind every page; and Page
  Borders draws rules around the text area or the page edge,
  sharing the `page-border-*`/`page-watermark-*` section
  properties with `.docx` import so everything round-trips.
- **Themes gallery** — a Themes dropdown now leads the Design
  tab's Document Formatting group: six named themes (Craft,
  Studio, Gallery, Atelier, Darkroom, Sketchbook) each apply a
  coordinated heading/body font pair and accent palette to the
  named styles in one step — the same change the Colors and
  Fonts dropdowns make separately. Also scriptable as the
  `designTheme` edit method (`studio`, `darkroom`, …).
- **Paragraph Spacing gallery** — the Design tab's Document
  Formatting group gains Word's paragraph-spacing presets (No
  Paragraph Space, Compact, Tight, Open, Relaxed, Double) that
  rewrite the document's default space-before/space-after/line
  spacing on the Normal style in one step — also scriptable as
  the `paraSpacing` edit method (`open`, `double`, …).
- **Set as Default** — a new button at the foot of the Design
  tab's Document Formatting group (and the bottom of the style-set
  gallery, like Word) makes the current document's style table the
  default for new documents: the styles are spliced into the
  `normal.awt` template the new-document path loads, preserving
  the template's page size, boilerplate content and any other
  non-style data. Also scriptable as the `designSetDefault` edit
  method.
- **Design tab drawn icons** — every button on the Design ribbon
  tab now shows a distinct procedurally drawn icon (the shared
  20x20 pen-glyph set): Document Formatting gets an "A" set mark,
  Colors a three-dot palette, Fonts an "Aa", Watermark a page with
  a washed-out "W", and Page Borders a page with an accent frame —
  no icon-theme dependency.
- **Design tab structure parity** — the Design ribbon now follows
  Word's real layout: Themes sits in a group of its own; Document
  Formatting shows a clickable style-set tile gallery (mini
  Title/Heading/body previews — click applies the set, the chevron
  opens the full list) beside stacked Colors/Fonts and Paragraph
  Spacing/Effects/Set as Default dropdowns; Page Background orders
  Watermark → Page Color → Page Borders.
- **Page Color dropdown + Custom Watermark** — Page Color is now a
  real Word-style dropdown: a **No Color** row (clears the page
  background), the shared 40-swatch palette applied document-wide,
  and **More Colors…** which opens the existing Background dialog.
  The Watermark dropdown gains a **Custom Watermark…** row — a small
  dialog for free-form stamp text plus optional font family, colour
  and size, written as `page-watermark-text`/`-color`/`-font`/`-size`
  section properties. Picking a swatch also scriptable as the new
  `pageColor` edit method (`pageColor rrggbb`, `pageColor none`).
- **Developer ribbon tab with content controls** — a new
  Word-style **Developer** tab carrying a Controls group: Plain
  Text, Check Box, Combo Box, Drop-down List and Date Picker
  buttons insert a Word-like structured document control as a
  single inline field object. Each control carries a title, tag,
  value, placeholder prompt and (for lists) items; an empty value
  renders the placeholder text dimmed, and a Word-like bounding
  box marks the control on screen (it does not print). Controls
  are read-only in normal mode — clicks toggle checkboxes, but
  content edits and deletion are refused — while the tab's Design
  Mode toggle unlocks the Properties popover (title, tag, value,
  placeholder, items) and control removal. All metadata is stored
  on the object's `sdt-*` attributes and round-trips through the
  native `.abwn` format.
- **Zotero citations** — the References tab's Citation popover gains
  a **Zotero…** picker that talks to a running Zotero instance over
  its local connector API (127.0.0.1:23119, overridable with
  `ABINOVA_ZOTERO_HOST`/`ABINOVA_ZOTERO_PORT`): search the library,
  pick an item and a CSL style, and insert the formatted citation or
  bibliography entry as a single field object whose `zotero-key`,
  `zotero-style` and `zotero-mode` attributes make it re-fetchable.
  **Refresh Zotero Citations** re-renders every citation from the
  live service in one undo step; unreachable or missing items keep
  their last formatted text, and with no Zotero running the commands
  report a graceful error instead of failing. For scripts, the
  `zoteroInsert`/`zoteroRefresh` edit methods accept
  `key=`/`query=`/`style=`/`mode=`/`text=` callData (`dialog=`
  forces the picker).
- **Mini toolbar on selection** — finishing a text selection (mouse
  release, double-click, or Shift+arrows from the keyboard) floats a
  compact formatting strip just above the selection: font family,
  size, bold/italic/underline and a font-colour palette, all
  dispatching the same commands as the ribbon buttons. The strip
  never steals keyboard focus, follows the selection while
  scrolling, and disappears on click-away, selection collapse or
  Escape.
- **Wildcard and regex Find/Replace** — the Find and Replace dialogs
  gain a "Mode" dropdown: Literal text (default, unchanged),
  Wildcards (Word-style `?`, `*`, `[a-z]`, `[!a-z]`, `<word>`,
  `{n,m}`, `@`, groups and `^t`/`^n`/`^p` escapes) or full Regular
  expression. Match case and whole-word settings apply to all modes,
  and Replace expands capture-group references (`\1`, `\2`, …) from
  the found text.
- **Undo/Redo history dropdown** — the Quick Access Toolbar's Undo
  and Redo buttons are now split buttons, Word-style: the arrow drops
  a list of recent actions ("Typing", "Delete", "Insert Picture",
  "Table Formatting", …), newest first, and picking entry *N* undoes
  or redoes back through N steps in one go. The list is rebuilt from
  the live undo stack each time it opens, so whole multi-step
  operations (paste, replace-all) always appear as a single entry.
- **Clipboard history pane** — a Word-style Clipboard task pane,
  docked in the right-hand side deck (Home → Clipboard launcher or
  View → Clipboard). The last 20 copied/cut text payloads are kept
  most-recent-first — captured from both our own copies and other
  applications' clipboard claims — and clicking any entry pastes it
  at the caret as plain text. The pane offers a one-line preview per
  item plus Clear All, and re-copying an existing entry just bumps
  it back to the top.
- **Reveal Formatting pane** — a Word-style Styles Inspector
  (Shift+F1 or View → Reveal Formatting) docked in the right-hand
  side deck. It reports, at the caret: the paragraph style with its
  based-on chain and followed-by style, the character style, every
  direct-formatting delta split into character and paragraph props
  (so style-derived and hand-applied formatting stay distinct), the
  resolved/effective values for the properties people actually
  inspect, and layout context — list membership (listid/level),
  table cell coordinates, text frames, headers/footers, footnotes,
  comments, and TOC. The pane refreshes live as the caret moves.
- **Document Inspector** — a Word-style privacy inspector (File →
  Inspect Document, also on the File ribbon tab). It reports four
  categories — document properties and personal information (author,
  last-saved-by, company, title and the other Dublin Core/abiword
  properties), comments and their authors, hidden text
  (`display:none` runs), and tracked-change marks — each with a
  checkbox, and Remove Selected strips the checked categories in a
  single undoable step. The `removePersonalInfo` edit method does
  the same dialog-free (optional `data` = a comma-separated category
  subset), and the control channel serves the report as
  `document.privacyinspect`. Stripped values are gone from the
  saved file, not just hidden.

### Reliability

- **Static-analysis gate over the whole 4.0.3 stream** — every file
  touched this release was swept with clang's analyzer plus
  `gcc -fanalyzer` on the new and heavily-rewritten modules, and
  every compiler warning was classified against the 4.0.2 baseline.
  The only new defects found were fixed: table-formula fields no
  longer dereference a missing view, and `\#` numeric-picture
  formatting is bounded so a hostile field instruction can't
  truncate; the remaining findings were documented as analyzer
  artifacts or pre-existing baseline in `.devin/W19-static.md`.
- **Dead-code sweep over the 4.0.3 stream** — every symbol the
  release stream introduced was reference-checked; unused field-run
  members and getters, uncalled Document Inspector accessors, a dead
  minibar helper and leftover debug prints in the table-formula test
  were removed. No behaviour change; findings are in
  `.devin/W21-deadcode.md`.
- **Memory/lifetime gate over the 4.0.3 stream** — the test suite
  and a scripted open/edit/undo/save GUI session ran under Valgrind
  memcheck. Fixed the real defects it surfaced: the control
  channel's deferred frame-close now verifies each frame is still
  live before acting on it (a rapid close+quit could previously act
  on a freed frame), the minibar's custom-colour dialog can no
  longer outlive its frame, backwards pattern-search no longer
  leaks a `GMatchInfo` on every miss, the async-write done-queue no
  longer leaks its nodes on flush, and control replies now escape
  C0 control characters instead of emitting invalid JSON. Remaining
  reports were GTK/fontconfig-internal noise; findings are in
  `.devin/W22-memory.md`.
- **Vendored hunspell upgraded to 1.7.5** — the bundled
  spell-checking engine moved from 1.7.4 to the upstream 1.7.5
  release (`thirdparty/hunspell-1.7.5`); `thirdparty/VENDORED.json`
  records the new tarball URL and SHA-256.
- **Idle-freeze investigation + hardening (macOS report)** — the
  autosave path now has stage-by-stage diagnostics: launching with
  `ABINOVA_DEBUG_AUTOSAVE=1` prints a timestamped line on stderr for
  each stage (tick, instance lock, UI-thread encode, decode gate,
  worker enqueue, write completion, and the pending-writes wait), so
  a frozen session can be narrowed to the stage that never finishes.
  Alongside it, three real stalls were fixed: the inter-instance
  recovery lock is now released as soon as the background write
  lands instead of being held for up to a whole autosave period (a
  second instance — or an external locker — could previously block
  on it indefinitely); `UT_AsyncWrite_waitForTarget`, which autosave
  teardown calls on the UI thread, is bounded to 30 s and logs the
  stuck job instead of freezing forever; and a background-writer
  spawn failure now falls back to a synchronous write rather than
  leaving a permanently queued job that every later wait would hang
  on. On macOS the app additionally holds an `NSProcessInfo`
  activity token (`NSActivityUserInitiated | NSActivityLatencyCritical`)
  for its lifetime so App Nap can't throttle an occluded window into
  looking frozen. If a freeze still occurs, please capture
  `sample <pid> 10` (or `spindump <pid>`) while it is hung together
  with the `ABINOVA_DEBUG_AUTOSAVE` trace — that pinpoints the
  remaining stage.

## [4.0.2] — 2026-10-17

### Ribbon

- **Drawn vector icons** — a new procedural icon module
  (`ap_UnixGlyphIcons`) renders ~29 core action icons (undo/redo,
  find/replace, select-all, go-to, cut/copy/paste, formatting,
  alignment, indent, zoom, table, image…) as two-color Cairo vectors
  on a 20×20 grid. Used when the icon theme lacks the name (or with
  `ABINOVA_GLYPH_ICONS=1`), on ribbon buttons, classic-toolbar
  buttons and popup-menu items — so icons no longer depend on what a
  given distro/macOS theme happens to ship.
- **Unified action-icon catalog** (`ap_UnixActionIcons`) — one
  resolution path from menu id / edit-method / toolbar id to icon,
  shared by the ribbon, classic toolbar and menus; replaces five
  drifting per-caller mappings.
- **Tab overflow and collapse** — when the tab strip doesn't fit,
  trailing tabs move into a `»` menu (File and the active/contextual
  tabs stay pinned); double-click a tab to fold the ribbon to just
  the tab strip, single-click a tab to peek, double-click again to
  expand.
- **Keytips** — pressing and releasing Alt alone shows letter badges
  over the tabs (`F`, `H`, `N`, `S`, `P`, `R`, `W`, `Y`, `JD`/`JT`/`JE`
  for contextual tabs); typing a letter selects the tab and shows
  badges over its commands; a further letter activates the command.
  Digits `1`–`9` reach the Quick Access Toolbar. Esc, Alt or any
  click dismisses.
- **Focus return** — after a ribbon command completes (and no dialog
  or popover grabbed focus), keyboard focus returns to the document
  so typing continues without an extra click.
- **Customizable ribbon + Quick Access Toolbar** — right-click a
  ribbon command for "Add/Remove from Quick Access Toolbar";
  right-click a tab for "Hide tab" / "Reset ribbon layout". The
  layout persists to `~/.config/abinova/ribbon.json`.
- **AutoSave toggle in the QAT lane** — Word's top-left AutoSave
  switch now sits next to Save/Undo/Redo: a flat toggle that flips
  the autosave pref live (the frame's save timer starts/stops via
  the existing prefs listeners), reflects the stored setting at
  startup, and persists immediately. The interval and options stay
  adjustable in Preferences.

### Automation

- **Runtime control channel** — `--control PORT` (or
  `ABINOVA_CONTROL_PORT`) opens a JSON-lines TCP listener on
  `127.0.0.1` for tests and scripting. Requests authenticate with a
  per-instance key written to
  `~/.config/abinova/control-key.local-PORT`; methods include
  `ping`, `engine.execute` (dispatch any edit method by name) and
  `ui.screenshot` (render a live window to PNG).

## [4.0.1] — 2026-10-16

### User interface

- **Font size field is now a real combo box** — the Home tab (and the
  classic toolbar) previously showed the size as two adjacent boxes:
  a plain entry plus a separate `GtkDropDown` echoing the same value.
  It is now a single editable field with an attached drop-down arrow,
  the same widget style as the font name combo (`AbiSizeCombo`,
  `src/af/ev/gtk/ev_UnixSizeCombo.{h,cpp}`): type a size and press
  <enter>, or open the list and pick one. Typing filters the list,
  the arrow preselects/scrolls to the current size, and sizes that
  are not in the list (e.g. `10.5` or a stray `3pt` run) can be typed
  without leaking into the list. Digits and one decimal point are
  accepted; commit happens on <enter>, on a list pick, or when the
  field loses focus.

### Icons

- **macOS: missing action icons fixed** — the Editing group buttons
  (Search, Replace, Select All, Go To, Undo, Redo) and several menu
  items resolved to freedesktop names (`edit-find`, `edit-undo`,
  `go-jump`, `edit-select-all`, …) that modern Adwaita ships only as
  `*-symbolic`. On Linux these names come from the distro theme, but
  the macOS bundle's vanilla Adwaita has only the `-symbolic`
  variants, so the buttons degraded to plain text. Icon lookup now
  falls back to the `-symbolic` name when the plain name is absent
  (`abi_stock_pick_icon()` in `ap_UnixStockIcons`), applied to ribbon
  buttons, popup-menu icons and classic-toolbar icons alike.

### Packaging

- **Linux `.deb` registers with the desktop properly** — the CI-built
  package installed files owned by the build user, rewrote nothing in
  the `.desktop` file (`Exec=abinova` relied on `PATH`) and shipped
  no maintainer scripts, so `update-desktop-database`,
  `gtk-update-icon-cache` and `update-mime-database` never ran and
  the app could be invisible to menus and GUI installers (no Launch
  button). The release workflow now builds the package via
  `dist/make-deb.sh`: root-owned payload, `Exec=/usr/bin/abinova`,
  and `postinst`/`postrm` that refresh the desktop, icon and MIME
  caches. The RPM gains the same `%post`/`%postun` cache refreshes
  and the absolute `Exec` path.

## [4.0.0] — 2026-10-12

### Built-in file-format support (formerly plugins)

- **DOCX (Office Open XML) moved into the core** — the `openxml`
  plugin sources moved to `src/wp/impexp/openxml/` and compile into
  `libimpexp`; `.docx`/`.dotx`/`.docm` open, save, save-as and edit are
  native functionality, no plugin `.so` required.
- **EPUB moved into the core** — the `epub` plugin sources moved to
  `src/wp/impexp/epub/`; EPUB 3.3 import/export and the export-options
  dialog are built in.
- **Grammar checking moved into the core** — the `grammar` plugin
  sources moved to `src/wp/ap/grammar/`; the checker registers an
  `AV_ListenerExtra` app listener at startup (fired by the existing
  `AV_CHG_BLOCKCHECK` background-check path, gated by the
  `AutoGrammarCheck` preference) instead of loading as a module.
- **ODT (OpenDocument) moved into the core** — `src/wp/impexp/odf/`;
  `.odt`/`.ott` open, save and save-as natively with ODF 1.4
  declarations (`office:version="1.4"`, `manifest:version="1.4"`).
- **Built-in flat-XML ODF import** (`.fodt`), including
  `office:binary-data` embedded images.
- **Built-in `.abwn` password encryption** — the native format gains
  an `ABWNCRP1` versioned binary envelope: PBKDF2-HMAC-SHA-256
  (600k iterations) derives a key for AES-256-GCM with the full
  header bound as AAD (`src/wp/impexp/xp/ut_abwncrypt.cpp`). The
  same "Encrypt with password" save-dialog UI as ODF, the same
  password prompt on open (three attempts), `ABINOVA_PASSWORD`
  headless fallback, and a decrypted document keeps its password so
  plain Ctrl+S re-encrypts. AES comes from the system `libcrypto`
  via dlopen — no new build dependency. Autosave backups of
  protected documents are encrypted as well.
- **Built-in ODF encryption both ways** — decrypt on open (GTK
  password dialog / `ABINOVA_PASSWORD` env var); encrypt on save via
  "Encrypt with password" in the ODF save dialog. PBKDF2-SHA1 +
  Blowfish CFB64 (vendored from OpenSSL 4.0.2, Apache-2.0), no
  libgcrypt dependency.
- **Built-in RDF metadata** — SAX-based `pd_RDFXMLParser` importer and
  `toRDFXML` serializer; `manifest.rdf` round-trips, no libredland.
- **RDF semantic items work without libredland** — the RDF/semantic
  stack (contacts, events, locations, xml:id links, the ribbon's
  "RDF Link" preset, RDF Editor and RDF Query dialogs) was silently
  inert when Abinova was built without libredland: every SPARQL query
  returned empty and `manifest.rdf` re-import reported an error. A
  built-in SPARQL-subset evaluator now answers the queries the
  subsystem generates internally (SELECT [DISTINCT], triple patterns,
  OPTIONAL, FILTER str() comparisons with `||`/`&&`), the former ODF
  RDF/XML parser moved into the shared text layer and backs
  `loadRDFXML`, and the RDF Query dialog's Execute/Show All buttons
  are live again. The same change hardens the subsystem's custom
  length-prefixed stream format against corrupt/truncated input and
  escapes values interpolated into generated queries.
- **Equation LaTeX source round-trips through ODF** — the ODF
  exporter now writes each equation's LaTeX source and
  `display:inline|block` mode as foreign-namespaced
  `abiword:latex-source`/`abiword:display` attributes on
  `<draw:object>` (self-declared `xmlns:abiword`); the importer
  restores them verbatim, so the original source survives
  `.abw`→`.odt`→`.abw` instead of being re-derived from MathML.
- **ODF embedded objects no longer misread as equations** — the ODF
  importer used to claim every `draw:object` subdocument stream as
  MathML, so embedded charts, spreadsheets and other objects became
  broken math items. The stream is now verified to actually be a
  `<math>` subdocument before a math object is created; other object
  kinds fall back to their `ObjectReplacements` preview image (inline
  or positioned), and positioned formulas import into a real frame
  containing the equation.
- **ODF tracked changes now import as real revisions** —
  `text:tracked-changes` used to be dropped wholesale, leaking nothing
  but losing every edit. Changed regions now register author/date
  revisions (`office:change-info`), `text:change-start`/`text:change-end`
  brackets mark inserted and format-changed text `+id`/`!id`, and
  `text:change` marks replay the out-of-line `text:deletion` payload at
  the change position as `-id` content — whole deleted paragraphs,
  lists and runs restore struck-through, and deleted paragraph marks
  record the `para-mark-rev` property, mirroring the DOCX importer.
- **ODF export now writes real tracked changes** — piece-table
  revision marks used to be flattened on `.odt` save. The exporter
  now emits a `<text:tracked-changes>` table first in `<office:text>`:
  `<text:insertion>` and `<text:format-change>` regions bracket the
  changed runs with `text:change-start`/`text:change-end`, each
  deletion becomes a `<text:deletion>` region whose removed content is
  captured into the region payload behind a `text:change` point mark,
  and a tracked paragraph mark (`para-mark-rev`) emits its own region
  — all with author/date from `AD_Revision` via `office:change-info`.
  ODF → Abinova → ODF round-trips now preserve the full change table.
  The importer also stops silently dropping the remaining
  content-stream elements: non-TOC indexes (`text:alphabetical-index`,
  `illustration-index`, `user-index`, `table-index`, `object-index`,
  `text:bibliography`) import their generated bodies as plain text,
  `office:forms`/`form:*` controls are skipped with a debug message,
  inline marks (`bibliography-mark`, `reference-mark`, `sequence`,
  `page-ref`, `bookmark-ref`, …) keep their rendered text, insertion
  point marks map to `para-mark-rev`, and anything still unhandled
  logs a `UT_DEBUGMSG` instead of vanishing.
- **Reserved `.abw` schema sections** — `<changes>`
  (change-tracking metadata), `<masterpages>` (page-layout
  templates) and `<notes>` (presentation notes) are now part of the
  file format as placeholders for planned features: the importer
  stores each child element verbatim (name, attributes, text) and
  the exporter re-emits it, so the data survives a load/save round
  trip even before the features exist.
- **Built-in Markdown import/export** — `.md`/`.markdown`/`.mdown`/
  `.mkd`/`.mkdn`, CommonMark + Zettlr compendium: ATX/setext headings,
  emphasis/strong/strike/code, links, autolinks, images, nested
  bullet/ordered/task lists, blockquotes, fenced+indented code,
  horizontal rules, GFM pipe tables with alignment, hard breaks;
  documents round-trip through Markdown.
- **Markdown importer extended** — YAML frontmatter parses into
  document metadata (`dc.title`/`dc.creator`/`dc.date`/`dc.subject`/
  `abiword.keywords`); reference links/images resolve from `[id]: url`
  definitions; `[^id]` footnotes become real Abinova footnote objects;
  inline `$…$` and fenced `$$…$$`/`math` blocks import as real
  equation objects; `<!-- -->` comments are dropped; `:emoji:` shortcodes convert
  to Unicode.
- **Mermaid diagrams render inline** — fenced `mermaid` blocks are
  drawn to a PNG with a built-in Cairo renderer
  (`src/wp/impexp/xp/ut_mermaid.cpp`) and embedded as images: flowcharts,
  sequence diagrams, Gantt charts, class diagrams and pie charts are
  supported (subgraph/cluster labels, dashed/dotted edges, message
  arrows, inheritance, legend percentages). Unsupported diagram types
  keep their source as code text.
- **Markdown formatting test document** — `test/wp/markdown-formatting.md`
  exercises every supported construct (frontmatter, reference links,
  footnotes, tables, task lists, math, comments, emoji) and was used
  to verify the importer coverage above.
- **Built-in LaTeX import/export** — `.tex`/`.latex`/`.ltx`: the old
  `latex` plugin exporter moved to `src/wp/impexp/xp/ie_exp_LaTeX.cpp`
  (registered centrally, no module load), and a new importer
  (`ie_imp_LaTeX.cpp`) covers the common document subset —
  preamble, `\maketitle`, sectioning, `\text*`/`{\bf ...}`
  formatting, itemize/enumerate/description lists (with nesting),
  quote/verse, verbatim/lstlisting, center/flushleft/flushright,
  tabular/array/longtable tables, `\includegraphics`, `\footnote`
  (real footnote objects), inline and display math (real equation
  objects), comments, escapes, accents, ligatures, `\hrule` and page
  breaks.
- **Self-contained MHTML importer** — the `mht` plugin was rewritten
  around an internal `UT_MHTStream` MIME parser (folded headers,
  multipart boundary, quoted-printable/base64 parts, `cid:` images);
  `.mht`/`.mhtm`/`.mhtml` plus `application/x-mimearchive` and
  `message/rfc822` registered.
- **WordPerfect moved into the core** — the `wordperfect` plugin
  sources moved to `src/wp/impexp/wordperfect/`; `.wpd`/`.wp` and
  MS Works (`.wps`) import via the vendored `libwpd`/`libwps`/
  `librevenge` convenience libraries, no plugin `.so`.
- **WPG graphics moved into the core** — the `wpg` plugin sources
  moved to `src/wp/impexp/wpg/`; `.wpg` images import through the
  vendored `libwpg` renderer as core functionality.
- **MHT moved into the core** — the `mht` plugin sources moved to
  `src/wp/impexp/mht/`; optional libtidy HTML cleanup behind
  `-DXHTML_HTML_TIDY_SUPPORTED`, with the libxml2 HTML parser as the
  always-available fallback (`-DXHTML_HTML_XML2_SUPPORTED`); the
  importer's `s_strnstr` off-by-one on the final match position was
  fixed along the way.
- **WMF moved into the core** — the `wmf` plugin source moved to
  `src/wp/impexp/wmf/` behind a `HAVE_LIBWMF` configure check
  (`libwmf-config` ≥ 0.2.8); `.wmf`/`.apm` images import via
  system libwmf when present.
- **`rsvg` plugin removed** — redundant: the core SVG importer and
  the GdkPixbuf loader already cover `.svg` natively.
- **Modern image formats via gdk-pixbuf** — Insert ▸ Pictures (and
  opening an image file directly) supports every raster format the
  system's gdk-pixbuf loaders provide, including WebP, HEIC/HEIF and
  AVIF (`libpixbufloader-heif`, backed by libheif — covers iPhone
  photos), BMP, GIF, ICO, TIFF, TGA, XPM and WMF; JPEG XL (`.jxl`)
  works when the libjxl gdk-pixbuf loader is installed. The
  dialog's supported-types list now names the formats actually
  present instead of a generic label, and images are decoded to
  PNG/SVG at import so saved documents stay portable.
- **No loadable plugins remain** — every importer/exporter is
  registered centrally in `ie_impexp_Register.cpp`; the plugin
  configure list is empty.
- **abiword.keys** registers ODF, DOCX and EPUB mimetypes.

### MS Word compatibility

- **DOCX document properties round-trip** — `docProps/core.xml` and
  `docProps/app.xml` are parsed on import and written on export
  (dc/cp/dcterms namespaces, typed `W3CDTF` dates), plus their
  `[Content_Types].xml` overrides and `_rels/.rels` relationships.
- **New document metadata keys** — `category`, `last_modified_by`,
  `revision`, `last_printed`, `company`, `manager`, `template`,
  `editing_duration`, `content_status`.
- **DOC import metadata map fixed** — category, last-saved-by,
  revision, last-printed, template and editing duration now imported;
  Manager/Company stored under their own keys (was contributor/
  publisher).
- **Document Properties dialog extended** — editable Last saved by /
  Manager / Company / Template / Status fields and a read-only
  Statistics tab (created/modified/printed dates, revision, total
  editing time, live page/paragraph/line/word/character counts).
- **Category property fixed** — stored under its own key (was
  `dc.type`, which never round-tripped to `cp:category`); legacy
  `dc.type` values still read as fallback.
- **DOCX `mc:AlternateContent` handled per spec** — the `mc:Choice`
  branch is consumed and the whole `mc:Fallback` subtree suppressed;
  Word 2010+/LibreOffice drawings and textboxes no longer duplicate.
- **DOCX builtin style names mapped** — lowercase `w:name` values
  (`heading 1`, `list bullet`, …) resolve to Abinova builtins instead
  of duplicate custom styles.
- **DOCX headers/footers** — tables, images, math and textboxes inside
  header/footer parts now import (was Common+Field states only);
  math listener unwinds cleanly on conversion failure.
- **Vendored `wv-1.2.9`** for legacy `.doc`, patched for the buffer
  overflows Debian reported in libwv-1.2 (bounded sprm walks,
  page-bound memcpys, FKP record clamps, `vsnprintf`); verified with a
  600-case byte-mutation ASan fuzz run.
- **Legacy `.doc` headers/footers inherited across sections fixed** —
  a section that shares its previous section's header/footer (empty
  `Plcfhdd` story) now renders the inherited content instead of
  swallowing the source section's text; the copied header/footer no
  longer gets a duplicate strux that ate the following story's text.
- **Legacy `.doc` custom footnote/endnote marks** — manual reference
  marks no longer leak `footnote-id`/`endnote-id` attributes onto the
  following body text.
- **Legacy `.doc` fields, hyperlinks and bookmarks hardened** — stray
  field separator/end characters can no longer corrupt the field
  stack, oversized field instructions are truncated instead of
  overflowing, and `HYPERLINK` fields resolve their target from the
  instruction (`\l` bookmark links included) or from the document's
  `_PID_HLINKS` hyperlink table (MS-DOC 2.4.7) instead of emitting
  empty links; bookmarks anchored inside skipped field content are no
  longer dropped.
- **Legacy `.doc` comments/annotations imported** — Word comments
  (`PlcfandRef`/`PlcfandTxt` + `ATRD` records per MS-DOC 2.3.4) now
  arrive as real Abinova annotations: the anchored text range is
  resolved through the comment's `SttbfAtnBkmk` bookmark, comment
  bodies land in the annotation shadow, and author (from
  `GrpXstAtnOwners`), initials and date (Word 2000+ `AtrdExtra`
  DTTM) are preserved. Point comments and nested/overlapping
  comment ranges are handled.
- **Legacy `.doc` text boxes and anchored shapes imported** — Word 97+
  drawing objects (`FSPA` anchors + Escher/`OfficeArt` shape records)
  now arrive as positioned Abinova frames instead of being dropped:
  text-box story text (`PlcftxbxTxt`/`FTXBXS`) is routed into the
  frame matching its shape `spid`, FSPA geometry maps to
  margin/page/paragraph-relative frame positions and Word wrap modes
  (square, top/bottom, behind/in-front, tight), and shape properties
  (fill color/opacity, line color/width/dash, rotation, flips, text
  insets, vertical alignment, vertical text flow) are applied.
  Word-style defaults are honoured (white fill + 0.75 pt border on
  text boxes, no border on floating images); deleted and
  background-part shapes are skipped.
- **Legacy `.doc` sections/page setup audited against MS-DOC 2.6.6** —
  the SED/SEPX sprm table in vendored wv now covers the Word 2000+
  opcodes (`sprmSBrcTop/Left/Bottom/Right` BrcOperand page borders,
  `sprmSPgnStart`, `sprmSWall`, `sprmSRsid`, footnote/endnote
  numbering sprms) and decodes `sprmSDxaColWidth`/`ColSpacing`,
  `sprmSClm`, `sprmSFRTLGutter` and `sprmSPgbProp` bitfields;
  long-standing misparse bugs fixed (`sprmSDmBinOther` overwrote
  `dmBinFirst`, `sprmSVjc` overwrote `fLBetween`, `sprmSBOrientation`
  was inverted so landscape sections imported as portrait).
  The importer now emits per-section `section-y-align`,
  `section-text-direction`, `section-doc-grid*` (document grid),
  `section-ln-*` (line numbering), `section-paper-src-*`,
  `section-endnote-suppress`, `section-rtl-gutter`,
  `section-form-protected` and `page-border-*` properties matching
  the OOXML importer's vocabulary; `section-restart-value` is only
  emitted when page-number restart is enabled, and a "new column"
  break in a column-less section degrades to a page break like Word.
  Note: Abinova's layout model has a single page size per document,
  so per-section page sizes collapse to the first section's.
- **Password-protected legacy `.doc` files open** — the importer now
  detects `fEncrypted` in the FIB (the WordDocument stream's 68-byte
  cleartext prefix is parsed, the rest left as ciphertext until a
  password is supplied) and decrypts both Word 97+ schemes:
  XOR obfuscation (`fObfuscated`, MS-OFFCRYPTO 2.3.7) and the
  RC4 `EncryptionVersionInfo` 1.1 scheme with per-512-byte-block
  rekeying; the RC4 CryptoAPI/AES variants are rejected cleanly.
  Word 95 and earlier protected files, and unsupported cipher
  variants, report "The file is password-protected" instead of
  importing garbage.  Headless conversions take the password from
  `ABINOVA_PASSWORD` like the ODF/.abwn paths.  (Also fixes the
  vendored MD5 `UINT4` typedef being 64 bits on LP64, which had
  silently broken the RC4 password verifier.)
- **Legacy `.doc` importer memory-safety pass** — fixed a class of
  heap-corruption bugs in vendored wv where the `wvGet*_PLCF` table
  readers (`atrd`, `bte`, `pcd`, `fld`, `lst`, `ftxbxs`, `bkd`, `fdoa`,
  `frd`, `ffn`, `fspa`) freed the caller's stack pointer instead of the
  positions array on allocation failure (`wvFree(pos)` → `wvFree(*pos)`).
  The PAPX/CHPX formatted-disk-page caches now deep-copy their arrays
  (previously the cache aliased the caller's buffers, forcing
  `wvReleasePAPX_FKP`/`wvReleaseCHPX_FKP` into no-op stubs — every FKP
  page read leaked); both release functions now actually free, and the
  complex-decode path finally releases the bookmark string table
  (`Sttbfbkmk`).  The importer no longer strands a loaded footnote/
  endnote PLCF when its zero-length sibling loads as NULL, and a
  missing reference table leaves no stale note count.
- **Legacy `.doc` importer uninitialized-read fixes** — vendored wv
  now fully initializes the OfficeArt drawing structs: a `.doc` whose
  escher stream lacks a `DgContainer`/`FSP` record no longer leaves
  shape counts, pointers and geometry read from uninitialized memory
  (bogus frees / garbage anchors).  `wvStream_read` also zero-fills
  the unread tail on short reads at end-of-stream on both the GSF and
  `FILE*` paths instead of leaving caller buffers uninitialized —
  matching the memory-stream behaviour.
- **Legacy `.doc` importer arithmetic hardened** — a signed-overflow /
  shift audit of the vendored wv parser closed off remaining
  undefined behaviour on corrupt length and offset fields: BMP
  `biClrUsed` assembly no longer shifts a byte into the sign bit and
  corrupt palette sizes are clamped to `1<<bpp`, `sprmCHpsMul`
  font-size scaling uses 32-bit unsigned math instead of overflowing
  `int`, `sprmPChgTabs`/`sprmPChgTabsPapx` tab-stop merges can no
  longer write past the 64-entry `rgdxaTab`/`rgtbd` arrays, the
  `cch == 255` long-operand form of `sprmPChgTabs` now returns its
  real (int) length instead of a wrapped `U8`, grpprl sprm walkers
  in the complex-decode path (SEP/PAP/CHP and `sprmPHugePapx`)
  validate each operand against the declared grpprl length before
  applying it, TDefTable tail-eaters stop at the operand end instead
  of looping forever on overshot positions, FILETIME-to-`time_t`
  conversion computes in unsigned 64-bit so extreme dates can't
  shift into the sign bit, `PlcfandRef` rejects `lcb < 4`, and piece-
  table CP deltas clamp instead of wrapping on non-monotonic tables.
- **Legacy `.doc` importer out-of-bounds access fixed** — an index/
  length audit of the vendored wv parser closed the remaining
  file-controlled overruns: PAPX/CHPX FKP pages no longer read BX+PHE
  records past the 512-byte page when `crun` leaves a truncated tail,
  `sprmPIstdPermute`/`sprmCIstdPermute` bound the `rgistd` index to the
  styles actually supplied (and no longer dereference a NULL table),
  corrupt ANLD `cxchTextBefore/After` lengths and `nLvlAnm` levels are
  clamped to the real `rgxch`/`lvl[]` capacities, password handling
  reserves room for the terminator instead of writing past
  `password[15]` and no longer loops on failed multibyte conversion,
  `expandpw` bounds its scan, `FFN`/`ATRD`/`xstDispFldRMark` strings
  are force-terminated so `wvWideStrToMB` can't scan off fixed arrays,
  field instruction/argument writes stop at the 40000-entry arrays,
  `msofbtClientTextbox` records shorter than a `U32` no longer
  under-allocate, and font-table indexing validates `ftc`/`ftcSym`
  against `nostrings`.  The RTF, HTML and GdkPixbuf importers no
  longer index `len-1` on empty strings, and an overlapping `strcpy`
  in the GTK dialog helper became `memmove`.  Verified with an ASan
  harness replaying each malformed-input path (all reports on the old
  code, clean after the fix) plus PDF conversions of the `.doc` test
  corpus.
- **Container-invalidation audit (iterators/references across
  mutation)** — swept erase-while-iterate loops, element references
  held across `push_back`/`erase`, and stale index/iterator reuse
  across `UT_Vector`, `std::vector`, maps and stacks throughout the
  importers, layout engine and piece table.  Fixed the one real bug
  found: the "previous reference to semantic item" command
  (`rdfAnchorSelectPrevReferenceToSemanticItem`) incremented the
  `begin()`/`end()` iterator of an empty `std::set` after a resync —
  undefined behaviour and a potential crash; it now returns early when
  the set is empty.
- **Expression-sequencing audit** — swept the tree for unsequenced
  read+modify of the same object (`x = x++`, `f(i++, i)`,
  `*p++ = *p` forms), side effects inside function-call arguments that
  depend on evaluation order, and side effects hidden inside
  assert/debug macros that vanish in release builds.  No undefined
  behaviour found; the one fragile construct — the tab-type cycler in
  the top ruler assigning and pre-incrementing the same variable in a
  single ternary — was rewritten as explicit branches.
- **Legacy `.doc` exporter removed** (`ie_exp_MsWord_97` was dead code);
  DOC export continues via the RTF-as-DOC hack sniffer.
- **Column balancing for short multi-column sections** — the last
  column row of a section now redistributes its content evenly across
  the configured columns instead of letting the first column fill to
  the full page height.  This matches Word/LibreOffice "continuous"
  section behaviour, so e.g. a two-column header block renders its
  left/right content side by side.  Balancing is skipped when a
  forced column or page break is present, and multi-page sections
  only rebalance their final row.
- **DOCX pagination fidelity** — fixed a chain of importer bugs that
  made a real-world CV occupy ~3 pages instead of Word's 2:
  - `w:docDefaults` no longer hijacks `Normal`: the document's real
    `Normal` imports as `_Normal` and unstyled paragraphs resolve to
    it, so stray docDefault spacing (`w:after`/`w:line`/`w:sz`) stops
    inflating every paragraph.
  - Theme fonts resolve correctly: `w:themeFontLang` maps ranges to
    languages (`en-US` → `Latn`), but theme `<a:font>` entries are
    keyed by ISO-15924 script and the Latin face lives under
    `latin` — `OXML_FontManager` now falls back to the range's
    default script, so `asciiTheme="minorHAnsi"` yields Calibri
    instead of silently degrading to Times New Roman.
  - `w:rFonts` Latin resolution only considers `ascii`/`asciiTheme`/
    `hAnsi`/`hAnsiTheme`; a style setting only `w:eastAsia`/`w:cs`
    (e.g. Verdana for CJK) no longer leaks that face onto Latin text.
  - `w:contextualSpacing` is honoured via a new
    `contextual-spacing` block property — consecutive same-style
    paragraphs (e.g. list items) collapse their inter-paragraph
    margins.
  - `w:pgMar` applies to the section whose `w:sectPr` carries it,
    instead of globally overwriting every section with the last
    sectPr's margins.
  - Paragraph-mark run properties (`w:pPr/w:rPr`) only contribute
    `w:sz` (empty-paragraph height) — `w:highlight`/`w:shd` no longer
    paint the whole paragraph.
  - Paragraphs carrying a `w:sectPr` break mark get a
    `section-break` paragraph property in `.abw`; layout suppresses
    their borders, matching Word's paragraph-border merging.
- **DOCX schema coverage broadened** — `w:lvlOverride`/`startOverride`
  (per-numbering-instance list clones), `w:altChunk` (subdocument
  content grafted, `altchunk-path`/`altchunk-format` kept as
  round-trip props), `w:comment*` imported
  as real annotations (comment range anchors + comment bodies with
  author/date/initials), `v:group` coordinate-space transforms for
  VML groups, `a:arrowhead`, `a:effectRef`, `a:prstTxWarp`, `a:srcRect`
  and `a:gradFill` captured into frame properties.
- **DOCX export no longer drops comments, TOCs and margin notes** —
  annotations now serialize as real Word comments: a `word/comments.xml`
  part (with content-type override and document relationship) holding
  the comment bodies plus `w:author`/`w:date`/`w:initials`, and
  `w:commentRangeStart`/`w:commentRangeEnd`/`w:commentReference`
  anchors in `document.xml` (nested anchors supported, non-numeric
  source ids remapped to decimal ids).  Margin notes export as
  point-anchored comments — the closest OOXML construct.  A TOC strux
  now wraps its generated entries in a real `TOC` complex field
  (`w:fldChar` + `w:instrText`, `\t` built from the
  `toc-source-styleN` props, `\o "1-3"` fallback) so Word recognises
  and can update it.  The importer reconstructs the TOC strux from
  the field and maps `\t`/`\o` instructions back to
  `toc-source-styleN`/`toc-dest-styleN`, so comments and TOCs
  round-trip through `.docx` and `.abwn`.
- **DOCX `w:altChunk` subdocuments actually imported** — an
  `altChunk` reference (HTML, MHT, RTF, nested DOCX or plain-text
  parts embedded in the package, common in generated documents)
  previously became an empty paragraph holding a dead
  `altchunk-path`/`altchunk-format` link.  The importer now opens the
  referenced part through the package manager, runs the matching
  internal importer on it, and grafts the resulting paragraphs — with
  character/paragraph formatting and package-resolved images — into
  the document at the reference point.  The link properties still
  ride along on the merged paragraph for `.abwn` round-tripping, and
  unresolvable or unknown chunk types keep the previous placeholder.
- **DOCX tracked changes imported as real revisions** — `w:ins`,
  `w:del`, `w:moveFrom` and `w:moveTo` run-level containers were
  schema-validated but had no handlers, so insertions flattened to
  plain text and deleted `w:delText` content was dropped silently.
  They now map onto the piece-table revision model: each container
  registers an `AD_Revision` record (author from `w:author`, timestamp
  from `w:date`) and marks its runs/fields/images with `+id`/`-id`
  revision attributes, so tracked insertions and deletions show in
  All Markup, disappear correctly in No Markup/Original, and survive
  `.abwn` round-trips.  Moves degrade to deletion+insertion pairs and
  keep their `w:name` in a `revision-move` attribute so the pairing is
  recoverable.  Empty paragraph-mark/row revision marks inside
  `w:rPr`/`w:trPr` are skipped deliberately.
- **DOCX tracked-changes edge cases handled** — consecutive
  same-author/same-date `w:ins`/`w:del`/`w:moveFrom`/`w:moveTo`
  siblings now collapse into one revision record (Word's `w:id` is
  per-run, so a single editing burst no longer shatters into many
  revisions); move pairs additionally keep their `w:id` in a
  `revision-move-id` attribute; and tracked paragraph-mark changes
  (`w:pPr`/`w:rPr`/`w:ins`|`w:del`) register a real revision whose
  `+id`/`-id` token is stored as the `para-mark-rev` paragraph
  property — the break stays live (no strux-level revision mark
  exists) but the metadata survives `.abwn` round-trips.
- **DOCX strux-level tracked changes imported** — `w:cellIns`,
  `w:cellDel`, tracked row `w:ins`/`w:del`, and the `w:*Change`
  property-change records (`w:pPrChange`, `w:rPrChange`,
  `w:numberingChange`, `w:sectPrChange`, `w:tblPrChange`,
  `w:tblGridChange`, `w:trPrChange`, `w:tblPrExChange`,
  `w:tcPrChange`, `w:cellMerge`) were schema-valid but dropped, so
  tracked table restructuring leaked deleted cells/rows as live
  content.  Cell and row insertions/deletions now register real
  `AD_Revision` records and land as `revision="+id"`/`"-id"` on the
  cell strux (row marks fan out to cells — there is no row strux),
  and a deleted cell's content is wrapped in the deletion revision
  so no deleted structure leaks live.  Property-change records
  keep the pre-change property set as an inert
  `"name"="!id{old-props}{old-attrs}"` attribute on the section,
  block, table or cell strux — the new formatting stays live (the
  change displays as accepted) and the old snapshot survives
  `.abwn` round-trips for a future exporter.  `w:cellMerge` has no
  merge-history representation, so it degrades to the same inert
  record while the current merge geometry stays live.
- **DOCX export now writes tracked changes** — saving a document
  with marked revisions previously flattened everything to its
  final state (only the `cp:revision` counter in `core.xml`
  survived).  The exporter now wraps `+id`/`-id` runs in `w:ins` /
  `w:del` — `w:moveFrom`/`w:moveTo` when an imported `revision-move`
  name is still attached — resolving `w:author` and `w:date` from
  the document revision table, and emits `w:delText` inside
  deletion scopes so deleted text stays recoverable.  Recorded
  format and structure changes round-trip as `w:rPrChange`,
  `w:pPrChange`, `w:numberingChange`, `w:sectPrChange`,
  `w:tblPrChange`, `w:tblGridChange`, `w:trPrChange`,
  `w:tblPrExChange` and `w:tcPrChange`, replaying the captured
  pre-change property snapshot, alongside the self-closing
  `w:cellIns`/`w:cellDel`/`w:cellMerge`/paragraph-mark marks, and
  `w:trackChanges` is written to `settings.xml` when revision
  marking is enabled (or was enabled on the imported file).
- **DOCX unsupported drawings no longer vanish** — charts
  (`c:chart`), SmartArt/diagrams (`dgm`), OLE objects
  (`o:OLEObject`) and other `a:graphicData` payloads the importer has
  no renderer for were silently dropped.  The importer now prefers
  the `mc:Fallback` VML/picture representation producers embed, keeps
  the object's relationship references (`altcontent-rels` /
  `altcontent-part` / `altcontent-uri`, plus `ole-prog-id` /
  `ole-type` for OLE) on the imported image so `.abwn` round-trips
  preserve the part link, and — when no preview image exists at all —
  inserts a visible `[chart]`/`[diagram]`/`[ProgID]` marker (inline,
  or a bordered frame at the drawing's anchor) instead of nothing.
- **DOCX positioned objects rendered properly** —
  - `behindDoc` anchors no longer lose `wrap-mode:below-text` when a
    `wp:wrap*` child follows, so background shapes paint behind text.
  - `frame-valign` (top/center/bottom) implemented in
    `fp_FrameContainer::layout()`.
  - `fill-gradient` renders multi-stop linear gradients; gradient
    stop colors are serialized after `lumMod`/`lumOff`/`tint`/`shade`/
    `satMod` transforms and round-trip through `.abwn`.
  - `shape-path` (`a:custGeom`) is drawn as a real cairo path
    (M/L/C/Q/Z over a 1000x1000 box) instead of a bounding rectangle.
  - `image-src-rect` crops picture frames to the declared source
    rectangle.
  - `fill-alpha` applies fill transparency on screen and PDF.
  - Frame rotation/flip transforms now also apply on the PDF/export
    path, not just on screen.
  - Text-box insets map to per-side `xpad-left`/`xpad-right`/
    `ypad-top`/`ypad-bottom` frame properties instead of collapsing
    to `max()` — asymmetric `bodyPr` insets no longer squeeze text.
  - `a:headEnd`/`a:tailEnd` line-end decorations now paint on
    `prstGeom="line"` shapes (imported as `bar-w`/`bar-h` bars) —
    triangle, stealth, diamond, oval and open arrow heads sized
    sm/med/lg relative to the stroke width, colored with the line.
  - Vertical line shapes no longer collapse into invisible slivers:
    the importer never captured a top-level shape's `a:xfrm` extent
    (only group children were read), so `prstGeom="line"` bars were
    always treated as horizontal.  The Headline cover page's accent
    bar renders again.
  - `a:outerShdw` drop shadows now paint — the shape silhouette
    (custom `shape-path` when present, else the frame box) is
    rasterized, box-blurred by `blurRad` and masked in the shadow
    color at the `dist`/`dir` offset; `rotWithShape="0"` keeps the
    offset fixed in page space.  Shadow color and `a:alpha` opacity
    are imported too (`frame-shadow-*` properties, round-tripping
    through `.abwn`).
  - `wps:style` theme style references resolve per ECMA-376:
    `a:lnRef` supplies a default outline from the theme's
    `a:lnStyleLst` (width, dash and the ref's color child in place of
    `phClr`), `a:effectRef` applies the referenced `a:effectStyleLst`
    drop shadow, and `a:fontRef` provides the default theme font and
    text color for shape runs that set neither directly nor through
    their paragraph style.  Explicit `a:ln`/`a:effectLst` in `spPr`
    (even empty ones) still take precedence.
  - Vertical text boxes render — `wps:bodyPr@vert` imports as
    `frame-text-direction`; `vert`/`eaVert`/`mongolianVert` run lines
    top-to-bottom stacking right-to-left and `vert270` runs them
    bottom-to-top stacking left-to-right.  Text is laid out in a
    swapped logical space (line width is the box height) and rotated
    into the box with a cairo transform at paint time, so wrapping,
    alignment, `frame-valign` anchoring and `spAutoFit` growth all
    follow the rotated axes.  `wordArtVert*` modes approximate with
    the same 90° rotation (upright stacked glyphs are not yet
    supported).  Round-trips through `.abwn`.
  - `a:ln` outline details render — `a:ln@cmpd` compound strokes
    (`dbl`/`thickThin`/`thinThick`/`tri`) paint as parallel strands,
    the join children (`a:round`/`a:bevel`/`a:miter` with `@lim`),
    `a:ln@cap` end caps and `a:custDash`/`a:ds` custom dash patterns
    map onto the cairo stroke, `a:ln/a:gradFill` paints the outline
    as a linear gradient, and `a:ln@algn="in"` draws the stroke fully
    inside the shape edge.  Applies to uniform box borders (stroked
    as one closed rect so joins show), non-uniform edges, freeform
    `custGeom` paths (whose stroke previously never painted) and
    `prstGeom="line"` bars.  Frame borders also gained the
    double/triple/wave styles `fp_ContainerObject` already had.
  - `a:blipFill` image fills now honor `a:tile` — the blip repeats
    across the shape at its natural size scaled by `sx`/`sy`, with
    the tile grid anchored by `algn`, shifted by `tx`/`ty` and
    mirroring alternate tiles per `flip` — and `a:stretch` now
    respects its `a:fillRect` destination subrectangle (negative
    insets expand past the box and clip at the shape).  `a:srcRect`
    crops apply once and the cropped remainder re-stretches into the
    tile cell or fill rect on screen and PDF, where the generic
    image fill used to blit it unscaled or drop it for positioned
    frames.  Imported as the `image-tile`/`image-fill-rect`
    frame/image properties.
- **DOCX letter-spacing rendered** — `w:spacing` inside `w:rPr`
  (expanded/condensed character pitch in twentieths of a point) now
  imports as the `char-spacing` character property and renders by
  widening each glyph cluster's advance in the Pango shaper, so
  tracked-out titles (e.g. cover pages at 8 pt) match Word.  The
  importer previously dropped it: the element name is shared with
  paragraph spacing (`w:pPr/w:spacing`) whose handler consumed it
  unconditionally.  Round-trips through `.abwn`.
- **DOCX picture effects rendered** — `a:blip` children
  `a:duotone` (two-color luminance remap), `a:grayscl`, `a:lum`
  (brightness/contrast) and `a:alphaModFix` are imported as
  `image-duotone`/`image-grayscale`/`image-lum`/`image-alpha-mod`
  properties and applied to the raster pixels when the image is
  generated, covering both inline pictures and positioned picture
  fills.  Duotone colors resolve `a:schemeClr` theme slots,
  `a:srgbClr`, `a:prstClr`, `a:sysClr`, `a:scrgbClr` and `a:hslClr`,
  with the full DrawingML transform set (`shade`/`tint`/`lumMod`/
  `lumOff`/`satMod`/`satOff`/`hueMod`/`hueOff`) applied in HSL space
  — e.g. the Filigree cover's flowers render tinted toward the
  `accent1` theme color instead of staying flat gray.
- **DOCX text-box autofit shrink rendered** — `a:normAutofit` inside
  `wps:bodyPr` now imports `fontScale`/`lnSpcReduction` as
  `frame-font-scale`/`frame-linesp-reduction` frame properties.
  Runs inside such a frame render at the scaled size (the resolved
  size is pinned on a cloned attribute set, so sizes inherited from
  styles scale too) and the line spacing reduction squeezes each
  line box, matching the shrink Word already computed and stored.
  Round-trips through `.abwn`.
- **`.abwn` round-trip verified for all new drawing properties** —
  the DrawingML properties added above (`char-spacing`,
  `frame-shadow-*`, `image-*` effects/tiling, `frame-font-scale`,
  `frame-text-direction`, `line-*`/`outline-gradient` stroke extras)
  serialize and re-import loss-free; a `docx → .abwn → .abwn`
  property diff over the whole cover-page corpus plus the synthetic
  feature docs shows zero dropped properties.  The `a:ln` extras
  (`line-compound`, `line-join`, `line-miter-limit`, `line-cap`,
  `line-align`, `line-dash`, `line-custom-dash`, `outline-gradient`)
  were missing from the property registry — now registered in
  `pp_Property.cpp`, documented in `docs/ABWN-FORMAT.md` (new §4.4,
  refreshed §6 defaults table) and listed in `abwn.dtd`.
- **Locale decimal-separator corruption fixed** — the OOXML
  importer serialized lengths with locale-sensitive `snprintf`
  (`xpos:3,7620in` under comma-decimal locales) while the abwn
  reader parses C-locale, so positions truncated to whole inches and
  `1,25pt` became a 72pt border.  Import now pins
  `LC_NUMERIC` to C for the whole load, and the unit parser accepts
  a single decimal comma for backward compatibility with existing
  files.
- **Font substitution extended** (`fonts/abinova-fonts.conf`) —
  Calibri Light, Segoe UI/Light/Semibold, Georgia (Gelasio),
  Tahoma, Arial Black, Impact, Consolas, Candara, Corbel,
  Constantia, Palatino Linotype/Book Antiqua, Franklin Gothic and
  Comic Sans MS now resolve to bundled metric-compatible or
  stylistically closest fonts instead of arbitrary fallbacks.
- **DOCX `word/fontTable.xml` parsed on import** — the part declares
  each referenced font's substitution metadata (`w:altName`,
  `w:panose1`, `w:charset`, `w:family`, `w:pitch`); when a run's font
  is not installed and the document declares an `w:altName` that is,
  the run now uses the declared substitute instead of whatever
  fontconfig happens to pick.  Unknown fonts without a usable
  `altName` keep their declared name so the bundled
  `abinova-fonts.conf` aliases still apply.  The exporter also writes
  a minimal `fontTable.xml` listing the families actually used.
- **Embedded DOCX fonts (`.odttf`) are deliberately not loaded** —
  audited the `w:embedRegular`/`w:embedBold`/`w:embedItalic`/
  `w:embedBoldItalic` path: the fontTable listener consumes the
  elements but never resolves their `r:id`, so no attacker-controlled
  font binary ever reaches FreeType.  Embedded payloads stay ignored
  by design — missing faces substitute via `w:altName` and the
  bundled font collection instead.
- **White strip over dark textboxes fixed** — every paragraph was
  treated as shaded because `shading-background-color` has a registry
  default of `white` and `PP_evalProperty()` returns table defaults;
  `fl_BlockLayout` now marks shading set only when the property is
  explicitly present, so lines stop painting opaque white bands over
  frame backgrounds.
- **ABWN format documented** — `abwn.dtd` expanded to the full
  element/attribute content model and `docs/ABWN-FORMAT.md` added:
  serialization conventions (props grammar, units, decimal commas,
  colors, OOXML angle/position units), element semantics, frame
  placement/paint/layout properties, `fill-gradient` and
  `shape-path` sub-grammars, AWML extension list, and the complete
  generated property reference.
- **`.doc` piece-table decoding hardened** — the bundled `wv` text
  retriever no longer reads out of bounds on corrupt files: the CLX
  `grpprl`/`PlcfPcd` block lengths are clamped to the declared CLX
  size, `wvConvertCPToFC` handles an empty piece table, out-of-range
  piece and `igrpprl` indices are rejected instead of dereferenced,
  empty `PlcBte` bin tables report failure instead of reading
  `bte[-1]`, and a failed iconv codepage conversion now yields a
  deterministic `?` instead of uninitialized memory. Verified with
  synthetic fast-saved-style documents mixing compressed
  (8-bit ANSI) and uncompressed UTF-16 pieces, including a
  CP1251 (Russian-lid) document — all pieces import in order with
  the correct characters.
- **`.doc` FIB validation and hardening** — the bundled `wv` parser
  now validates the File Information Block per MS-DOC 2.5 before
  trusting it: truncated or non-Word FIBs (`wIdent`, `csw`, `clw`,
  `cfclcb`, `fcMin > fcMac`) are rejected cleanly, every `fc`/`lcb`
  pair of `FibRgFcLcb` is clamped to the actual table-stream size so
  corrupt offsets can no longer drive wild seeks or giant
  allocations, memory-stream seeks/reads/writes are bounds-checked,
  and the `wvGetFIB*` readers report failure to their callers.
  Importer and parser crash sites found by fuzzing are fixed:
  annotation-owner strings (`wvGetGrpXst`), missing style slots
  (`grupe` NULL), bookmark `bkf`/`bkl` mismatches and out-of-range
  `ibkf` indices, and footnote/endnote/header counts derived from
  `lcb` values that could underflow. A 200-case FIB fuzz battery
  (mutated fields, truncations, garbage blobs) now yields only clean
  conversions or clean rejections — no crashes.
- **`.doc` paragraph formatting audit** — the bundled `wv` parser now
  understands the full MS-DOC paragraph-sprm table, including the
  Word 2000+ opcodes: full-COLORREF paragraph borders and shading
  (`sprmPBrc*`/`sprmPShd` BrcOperand/SHDOperand, alongside the legacy
  `*80` indexed-color forms), character-unit and line-unit indents and
  spacing (`sprmPDxc*`/`sprmPDyl*`, resolved against the document's
  Normal font), `sprmPDtap`/`sprmPIpgp`/`sprmPItap` table depth
  bookkeeping, contextual spacing, mirrored indents and the East-Asian
  typography toggles. Paragraph borders now import as real block
  borders (style, color, thickness, spacing, shadow) and paragraph
  shading as real block shading instead of text highlight colors;
  exact and at-least line heights, tab-stop leader characters and
  Word's extended justification values are mapped too. A latent bug
  that made every tab stop in `sprmPChgTabs`/`sprmPChgTabsPapx`
  decode with the first stop's type and leader is fixed. Verified
  with a synthetic document driving both PAPX decode paths — tabs
  with leaders, all four paragraph borders, spacing and shading
  import with the correct properties, and the `.doc` corpus still
  converts cleanly.
- **`.doc` character formatting audit** — the bundled `wv` parser now
  understands the full MS-DOC character-sprm table, including the
  Word 2000+ opcodes: full-COLORREF text color (`sprmCCv`), character
  shading (`sprmCShd` SHDOperand) and border (`sprmCBrc` BrcOperand)
  alongside the legacy `*80` indexed forms, modern language IDs
  (`sprmCRgLid0/1`), underline color (`sprmCCvUl`), `sprmCFNoProof`,
  `sprmCFWebHidden`, `sprmCFSpecVanish`/`sprmCFSdtVanish` style-
  separator visibility, `sprmCFitText`, `sprmCFELayout`,
  `sprmCCharScale`, revision-mark and East-Asian operands — all with
  spec-correct operand lengths so grpprls no longer desynchronise.
  Previously truncated operands (`sprmCPlain`, `sprmCIcoBi`,
  `sprmCHpsInc`, `sprmCFDiacColor`, `sprmCPropRMark90`,
  `sprmCDispFldRMark`, `sprmCHpsNew50`) now consume their full operand.
  Imported documents map these to character properties: COLORREF text
  color and character shading, double-strikethrough, raised/lowered
  runs (`sprmCHpsPos`), letter spacing (`sprmCDxaSpace` →
  `char-spacing`), kerning threshold (`sprmCHpsKern` → `char-kern`),
  horizontal scaling (`sprmCCharScale` → `char-width`), all-caps and
  small-caps (`text-transform`/`font-variant`), East-Asian emphasis
  marks (`sprmCKcd` → `char-emphasis`) and `sprmCFtcDefault` style font
  restoration. Verified with a synthetic document exercising both
  CHPX decode paths — all properties import and render correctly, and
  the `.doc` corpus still converts cleanly.
- **`.doc` list/numbering audit** — legacy Word list handling is now
  complete per MS-DOC: `LVLF` fields follow the spec layout
  (`fIndentSav`/`fConverted`/`fTentative`/`dxaIndentSav`/
  `ilvlRestartLim`/`grfhic`), `PlcfLst`/`PlfLfo` reads are bounded to
  their declared regions, and list resolution (`wvAssembleListPAP`)
  honours `LFOLVL` start-at and whole-`LVL` formatting overrides,
  clamps corrupt `ilfo`/`ilvl` indexes, applies `LSTF.rgistd`
  level-to-style links (a level linked to "Heading 1" now produces
  Heading-1 paragraphs), and re-resolves when complex-decode grpprls
  move a paragraph between lists. The importer now splits multi-level
  number text into `list-delim`/`list-decimal` so "1.a.i." labels
  compose correctly, maps bullet glyphs (including Symbol/Wingdings
  private-use codepoints) onto the matching Abi bullet type, takes
  the label font from the number's own character properties, and keys
  list instances by a collision-free composite (lsid+ilfo+level+
  format+restart) — fixed a real collision where a lower-roman level
  could merge into a lower-letter list. Verified with a synthetic
  multilevel `.doc`: numbered 1./1.a./1.a.i. levels, an embedded
  square-bullet level, a `•` bullet list and an LFOLVL restart at 5
  all import and render correctly on both decode paths, and the
  `.doc` corpus still converts cleanly.
- **`.doc` table import rework** — legacy Word tables now import
  structurally correct per MS-DOC 2.4.3-2.4.5: the bundled `wv`
  parser tracks table state per nesting depth (`itap`), detects
  inner-table row/cell marks on both decode paths, and decodes the
  spec layouts for vertical-merge, cell-TCGRF, padding, spacing,
  width and table-positioning sprms (including the `ftsDxa` and
  TVertMerge operand fixes). The importer keeps a per-depth table
  context so nested tables open inside their parent cell, vertical
  and horizontal merges produce proper row/column spans with
  merge-covered cells emitted as nothing, and cell borders, shading
  (indexed and full-color), margins, vertical alignment, row heights
  (exact/at-least), header rows and floating-table position all map
  to table/cell properties. Tables at document start and inside
  frames no longer drop their struxes, and merge-covered cells no
  longer leak orphan paragraphs into the table.
- **`.doc` parser bounds hardening (AddressSanitizer batch)** — a
  libFuzzer/ASan-instrumented run over a 1000+-file mutated `.doc`
  corpus found and fixed a further layer of corrupt-input defects in
  the bundled `wv` parser: sprm operand measurement can no longer
  read past its buffer (`wvEatSprm` is now buffer-bounded and the
  `sprmPChgTabs` count fields are clamped to the operand payload),
  PLC readers reject `lcb` lengths under 4 that previously wrapped
  into bogus counts, Escher/OfficeArt record lengths are clamped to
  what the stream actually holds (killing a ~4GB `malloc` and
  container-walk spins), FKP property pages located past the end of
  the document stream are rejected instead of looping on zeroed
  reads, string tables and style sheets bound their element counts
  and force NUL termination, and the Word 2.0 text walk and the
  piece-table character walks are bounded by the bytes that exist —
  a corrupt `fcMac`/piece table can no longer drive gigabytes of
  appends. All ten fuzz-found reproducer files now import in
  milliseconds, and the `.doc` corpus converts cleanly.
- **Per-revision author and timestamp metadata** — the document-level
  revision table (`AD_Revision`) now carries a dedicated author field
  alongside its start time instead of overloading the description.
  Turning on revision marking stamps the current revision id with the
  `UserName` preference (falling back to the OS account name) and the
  clock; the List Revisions dialog gains an Author column and a new
  status-bar field shows "Revision N: author, date" when the caret
  sits inside revised text. `.abwn` serializes authors as an
  `author` attribute on each `<r>` element (documented in
  `abwn.dtd`/`docs/ABWN-FORMAT.md`); DOCX `w:author`/`w:date` and RTF
  `\revtbl` names now import into real author records, and RTF export
  writes the actual author names back instead of synthetic
  `rev <id> (<comment>)` entries.

### Keyboard shortcuts (Word-compatible default map)

- **Default keymap aligned to MS Word** — the stock `default`
  binding set (`src/wp/ap/xp/ap_LB_Default.cpp`) now mirrors the
  Word shortcut table; shortcuts with no equivalent function are
  intentionally left unbound. The map is covered by a new unit test
  (`src/wp/ap/xp/t/ap_KeyBindings.t.cpp`) that resolves every
  documented shortcut against the live `EV_EditBindingMap`.
- **File** — Ctrl+Shift+S / F12 Save As, Shift+F12 Save,
  Ctrl+F12 Open, Ctrl+Shift+F12 Print, Ctrl+F2 print preview.
- **Editing** — Ctrl+Alt+V Paste Special, Ctrl+Shift+V paste
  formatting (format painter), F5 Go To.
- **Select All (Ctrl+A) always spans the whole document** —
  previously the command warped the caret to canvas coordinate (0,0)
  first; when that point (or an active header/footer edit session)
  mapped into a header/footer region, the selection was silently
  clamped to that story instead of the document. Ctrl+A now selects
  the entire main text directly — including from inside a
  header/footer edit session, which it exits (Word parity). As part
  of the same fix, Ctrl+Space now clears direct character
  formatting (Word parity) instead of triggering Select All —
  the space key got its own binding-table row so the old
  space-remapped-to-'a' hack is gone; in vi command mode Space now
  moves the cursor right instead of wrongly entering append mode.
- **Formatting** — Ctrl+Shift+X strikethrough, Ctrl+= subscript,
  Ctrl+Shift+= superscript, Ctrl+D / Ctrl+Shift+F / Ctrl+Shift+P font
  dialog, Ctrl+Shift+A all caps (new `toggleAllCaps` method),
  Ctrl+Shift+K small caps (new `toggleSmallCaps` method),
  Ctrl+Shift+H hidden text, Ctrl+Shift+C / Ctrl+Shift+V copy/paste
  formatting (format painter), Ctrl+[ / Ctrl+] shrink/grow font,
  Ctrl+Shift+Z clear character formatting (Word ResetChar; Ctrl+Y and
  F4 are the redo chords).
- **Paragraph** — Ctrl+L align left, Ctrl+M / Ctrl+Shift+M
  indent/un-indent, Ctrl+T / Ctrl+Shift+T hanging indent (new
  `hangingIndent`/`unHangingIndent` methods, ½-inch steps like Word),
  Ctrl+Shift+L bullets, Ctrl+0 toggle space-before-paragraph (new
  `toggleParaBefore` method), Ctrl+Q clear direct paragraph
  formatting (new `FV_View::resetBlockFormat()` — clears the block
  `props` attribute while keeping the paragraph style; the audit
  also fixed the piece-table merge short-circuit in
  `PP_AttrProp::areAlreadyPresent` that made the clear a silent
  no-op), Ctrl+Shift+N Normal style (new `setStyleNormal` method).
- **Fields & marks** — F9 update field, Ctrl+F9 insert field,
  Ctrl+Shift+F5 insert bookmark, F4 redo.
- **Insertions** — new char-insert edit methods for Word's symbol
  keys: Ctrl+- optional hyphen (U+00AD), Ctrl+Shift+-
  non-breaking hyphen (U+2011), Ctrl+Alt+- em dash,
  Ctrl+Alt+Shift+- en dash, Ctrl+Alt+C/R/T ©/®/™;
  Alt+Shift+P page numbers, Alt+Shift+D date & time,
  Alt+Shift+U column-sum field, Alt+Shift+X mark index entry.
- **Review** — Ctrl+Shift+E toggles track changes, Alt+↑/Alt+↓
  previous/next comment.
- **View & windows** — Ctrl+Alt+P print layout, Ctrl+Alt+N normal
  layout, Ctrl+Alt+S split window, Alt+Shift+C remove split,
  Ctrl+F6 / Ctrl+Shift+F6 cycle documents, Alt+F8 run script.
- **macOS Command-key parity** — `ev_UnixKeyboard.cpp` folds
  GDK_META_MASK/GDK_SUPER_MASK (⌘ under Quartz/XQuartz) into
  EV_EMS_CONTROL, so every Ctrl binding resolves as its Cmd
  equivalent; Cmd+Shift+Z resolves to `redo` via a platform-conditional
  binding (Ctrl+Shift+Z is `clearFormatting` — Word's ResetChar —
  elsewhere), Cmd+Q quits (`querySaveAndExit`; Cmd+Shift+Q keeps
  `clearParaFormatting` on macOS; elsewhere Ctrl+Q itself is
  `clearParaFormatting`), Option+←/→ move by
  word (`warpInsPtBOW`/`warpInsPtEOW`), Option+Delete deletes a word
  left (`delBOW` — Alt+Backspace is `undo` on other platforms, per
  Word), Cmd+; spell check, Cmd+, Preferences.
- **Reassigned (Word takes precedence)** — Ctrl+K hyperlink
  (strikethrough moved to Ctrl+Shift+X), Ctrl+L align-left (was
  bullets), Ctrl+M indent (was symbol dialog), Ctrl+N fileNew on
  the unshifted key with Ctrl+Shift+N applying Normal (was
  new-from-template), Ctrl+Q clear paragraph formatting (was quit;
  quit stays on Alt+F4 — except on macOS, where ⌘Q still quits and
  clear-format moves to ⌘⇧Q), Ctrl+Shift+V paste formatting (was a
  second paste), F12 Save As (was input-mode cycling —
  `cycleInputMode` remains available programmatically), Ctrl+=
  subscript and Ctrl+- optional hyphen (zoom remains on
  Ctrl+mouse-wheel), Ctrl+Shift+C format-painter (was plain copy),
  Ctrl+Shift+F/G/H/K/L/P font dialog/word-count/hidden/small-caps/
  bullets/font dialog (were find/go/replace/hyperlink/align-left/
  print — the unshifted chords keep those functions), Ctrl+T and
  Ctrl+Shift+T hanging-indent (was outline-mode toggle), Ctrl+[ /
  Ctrl+] font size (was header/footer editing — still reachable from
  the Insert menu), Alt+Backspace undo (was word-delete, which stays
  on Ctrl+Backspace; macOS Option+Delete keeps word-delete).
- **Skipped (no function exists)** — double underline, word-only
  underline, Styles-pane shortcut, thesaurus, Shift+F5
  go-back, F8 extend-selection, vertical-block selection, the field
  lock/unlink/toggle shortcuts (Alt+F9/Ctrl+F11 family),
  mark-citation (requires call data), and table AutoSum variants.
  (Small caps, all caps, hanging indent and format-painter previously
  sat on this list — `toggleSmallCaps`, `toggleAllCaps`,
  `hangingIndent`/`unHangingIndent` and the `formatPainter` binding
  now exist.)
- **Dead keybinding entries removed** — every active binding string in
  `ap_LB_*.cpp` is now verified against the registered edit-method
  table: the image double-click binding dropped `dlgFmtImage`
  (method deleted with the old image-format dialog) for
  `selectObject`, the vi `r`-prefix Ctrl+N/N bindings dropped
  `toolbarNew` (method deleted) for `fileNew`/`setStyleNormal`, and
  all commented-out rows referencing deleted mouse-context methods
  were removed.
- **Duplicate and contradictory mouse bindings fixed** — the default
  map carried a duplicated `_CF _B1` row and duplicated `_CTO`
  wheel-up/wheel-down rows; the spare copies are gone. The
  table-cell/TOC/frame/misspelling Ctrl+wheel-down rows had `zoomIn`
  left in the dead double-click slot — normalized to `zoomOut` to
  match every other wheel-down binding.

### User interface

- **Application renamed to Abinova** — all user-facing branding
  moved from AbiWord to Abinova: window title/WM_CLASS
  (`abinova`), executable (`abinova`), `PACKAGE`/`PACKAGE_NAME`
  in `configure.ac`, desktop file, AppStream metainfo, man page,
  `abiword.keys`, user config directory (`~/.config/abinova`,
  with automatic migration from `~/.config/abiword`), About
  dialog and help/documentation text. File-format identifiers
  (`abiword.*` metadata keys, `abiword:` ODF attributes, the
  AWML doctype) are intentionally unchanged for compatibility.
- **New native extension `.abwn`** — new documents save as
  `.abwn` by default (`DefaultSaveFormat`, first entry in the
  export filter list and `preferredSuffixForFileType`, so
  `--to=`/Save As all pick it); `.abw`, `.awt`, `.zabw`,
  `.abw.gz`, `.bzabw`, `.abw.bz2` remain fully readable, as do
  the `.abwn` compressed variants, and content sniffing still
  keys on the `<abiword>` root so the format is unchanged.
  `application/x-abinova` added as an importer mime alias.
- **Copyright attribution follows file provenance** — files
  created in this fork carry an Abinova-only copyright; files
  modified from upstream carry both AbiSource and Abinova;
  untouched files and vendored third-party code (wv, hunspell,
  wpd/wps/wpg sources) keep their original headers unchanged.
- **`.abwn` is now a distinct serialization** — saved files
  declare `<abinova>` as the root element with the doctype
  `<!DOCTYPE abinova PUBLIC "-//ABINOVA//DTD AWNL 1.0 Strict//EN">`
  and namespaces on this repository (`abwn.dtd` ships at the repo
  root); documents loaded from old `.abw` get their namespace
  attributes rewritten on export. The importer accepts both the
  `<abinova>` and `<abiword>` roots so every legacy file still
  opens. **The `.abw` serialization is write-only-off** — the
  exporter no longer registers `.abw`/`.zabw`/`.abw.gz` suffixes,
  the Save As filter offers only `.abwn` variants, `--to=abw`
  fails, and saving an opened `.abw` falls back to Save As →
  `.abwn`. Document metadata now declares
  `application/x-abinova` (which the exporter also accepts).
- **Native importer/exporter renamed to `Abinova_1`** —
  `ie_exp_AbiWord_1`, `ie_imp_AbiWord_1` and the shared
  `ie_impexp_AbiWord_1.h` are now `ie_exp_Abinova_1`,
  `ie_imp_Abinova_1` and `ie_impexp_Abinova_1.h`; the classes are
  `IE_Exp_Abinova_1`, `IE_Imp_Abinova_1`, their sniffers and the
  `s_Abinova_1_Listener`, with every reference
  (`pd_Document`, `ie_exp`, `ie_imp`, `ie_exp_AWT`,
  `ie_impexp_Register`, `ap_EditMethods`, `Makefile.am`) updated.
  The AbiSource copyright stays (the code is still a derivative
  work); `AbiWord`/`AbiSource` in comments, include guards and
  header banners were renamed. Wire-level identifiers
  (`<abiword>` root, `application/abiword` MIME aliases,
  `abiword.date_created`) are deliberately kept for
  compatibility.
- **XML serializer hardened** — `IE_Exp_XML` now keeps a
  start/end-element stack: `endElement()` on an empty stack is a
  logged no-op instead of corrupting output, and `closeHandle()`
  drains any elements a listener left open, so malformed `.abwn`
  output is structurally impossible.
- **Two latent exporter bugs fixed** — `_openTag` no longer emits
  span attributes/properties into the parent element when a `<c>`
  run is suppressed for having nothing to save (the #13708 case),
  and the `math`/`embed` export branches no longer dereference a
  null `pAP` when the strux's attr-prop index resolves to nothing.
- **`.abwn` content sniffer rewritten** — `recognizeContents` is a
  bounded first-six-lines scan over a magic table instead of
  per-magic length checks with manual byte arithmetic; same
  detection semantics.
- **Save As dialog bottom row** — the file-name field now sits in a
  shared grid directly above the "Save file as type" selector so
  both fields share one column (the name entry is exactly as wide as
  the type combo), the "Name:" and type labels are right-aligned,
  and the stray "_" mnemonic marker no longer renders in the
  type label (`gtk_label_new_with_mnemonic`).
- **Contextual Table Layout ribbon tab** — appears only while the
  caret is inside a table and returns focus to Home when it
  leaves. Groups: Table (Select/View Gridlines/Properties/Draw
  Table/Eraser/Delete), Rows & Columns (Insert Above, Insert
  Below, Insert Left, Insert Right, Merge Cells, Split Cells and
  Split Table as Writer-style large buttons), Cell Size (Auto-fit,
  Height/Width spin fields
  synced to the caret cell, Distribute Rows/Columns), Alignment
  (nine-way cell alignment grid, Text Direction, Cell Margins)
  and Data (Sort, Repeat Header Rows, Convert to Text).
  The Word Formula control is intentionally omitted.
- **Merge Cells / Split Cells are anchored popovers** — the old
  floating modeless dialogs opened at the top-left corner under
  GTK4 (no `gtk_window_move`); both are now real `GtkPopover`s
  anchored under their ribbon buttons, offering directional
  merge (left/right/above/below via the new `mergeCellsDir` edit
  method and `FV_View::cmdMergeCellsDir`) and six directional
  split options (`splitCellsDir` → `AP_CellSplitType`). Every
  Table Layout popover is verified anchored beneath its button.
- **Contextual Table Design ribbon tab** — a Word-style "Table
  Design" page appears next to Table Layout while the caret is in
  a table. Groups: Table Style Options (Header Row, Total Row,
  Banded Rows, First Column, Last Column, Banded Columns toggles
  persisted per-table and reflected live), a Table Styles
  thumbnail gallery strip with an always-visible scrollbar and a
  ▼ popover that shows the same tiles grouped into Plain Tables /
  Grid Tables / List Tables sections plus Modify Table Style…,
  Clear and New Table Style… action rows, and a Borders group
  (Shading colour picker, Border Styles popover, a ½ pt-style
  thickness combo, Pen Colour, a Borders preset menu and a Border
  Painter toggle). Tiles live-preview the style on hover and
  commit on click; the engine underneath is a pure recipe table
  (`fl_TableStyles.{h,cpp}` + a generator producing
  `fl_TableStylesBuiltin.cpp` from the real Word `styles.xml`
  built-in definitions, so the 99 styles carry authentic OOXML
  ids) with theme-colour (`theme:accentN[:tNN]`) resolution,
  inside-horizontal/inside-vertical border translation, and the
  six table-look flags. Applying a style balances
  `_changeCellParams`/`_restoreCellParams`, writes cell struxes
  at `pos + 1`, and skips cells belonging to nested tables.
- **Dialog centering restored on X11** — `XAP_UnixDialogHelper::
  centerDialog` now also positions non-modal dialogs over the
  centre of their transient parent via `gdk_x11_surface_move_to_`
  `rect` after map (Wayland relies on the transient-parent hint,
  which is set for all dialogs including About).
- **Ribbon entry/spin fields no longer lose keystrokes** — the
  window-level key controller fed typed characters to the
  document even when a ribbon editable (spin field, search
  entry) had focus; it now defers to the focused widget.
- **Cell-size spin fields hardened** — typing in the Height/Width
  fields applies the value on text-changed debounce/focus-out
  instead of GTK's `value-changed` commit (which raced the
  view-notification refresh and produced a write→readback
  feedback loop); the pending value is captured at change time,
  dimensions are formatted in the C locale, applies dedupe by
  last-applied value, and the caret's table position is captured
  on focus-in so applying after the caret moved still targets
  the right cell.
- **LibreOffice NotebookBar-style ribbon UI** — `GtkNotebook` ribbon
  built from `ap_Ribbon_Layouts.h`, modelled on LibreOffice Writer's
  `sw/uiconfig/swriter/ui/notebookbar.ui`: File / Home / Insert /
  References / Layout / Review / View / Help tabs plus a contextual
  Table tab (shown only while the caret is in a table); compact
  three-row group grids.
- **Rich ribbon controls** — items may reference either menu ids or
  toolbar ids (`AP_RibbonItem`); the Home tab carries the font-family
  and font-size combos (live `AbiFontCombo`, numeric-entry size
  combo), style combo, text/highlight color picker buttons, format
  painter, list preset buttons, indent/unindent, line-spacing and
  paragraph-spacing buttons; the Layout tab has 1/2/3-column preset
  buttons; the View tab has the zoom combo. Toolbar items dispatch
  through the same edit methods as the classic toolbar and their
  toggle/gray/string state refreshes from the same
  `EV_Toolbar_Action` state functions, so ribbon, menubar and
  toolbars stay in sync.
- **New ribbon groups** — Home: Editing (Find/Replace/Select All/Go
  To); Insert split into Pages/Tables/Illustrations/Links/Text/
  Symbols/Fields; new References tab (Table of Contents, Footnotes);
  Layout: Page Setup/Page Columns/Page Background.
- **Recent Files on the File tab** — the File ribbon's Document
  group now has a "Recent Files" dropdown listing the most recently
  used documents (basename as the row label, full path as the
  tooltip), backed by the existing MRU preferences so entries
  persist across sessions. Picking an entry opens it through the
  normal open path (existing windows are reused, an empty untitled
  window is replaced); a "Clear Recent Files" row empties the list,
  and a disabled "No recent documents" row is shown when empty.
- **References tab redesigned to match Word** — primary commands now
  render as large icon-over-caption buttons (Table of Contents,
  Footnote, Endnote, Insert Citation, Insert Caption, Insert Table of
  Figures, Cross-reference, Mark Entry, Insert Index, Mark Citation),
  secondary commands as small labelled dropdowns (Add Text, Update
  Table, Next Footnote/Show Notes, Manage Sources/Bibliography); all
  icons are drawn Cairo glyphs so no icon theme is required. The TOC
  gallery shows Word-style preview cards (heading + four indented
  levels with leaders and page numbers, per-preset styling) and the
  Manual Table inserts `Type chapter title (level N)` placeholders
  with right-aligned dot-leader page-number tabs.
- **Word-style References tab** — the References ribbon is fully
  functional: Table of Contents gallery with Word presets (Automatic/
  Classic/Contemporary/Formal/Modern/Simple plus Manual Table), Add
  Text levels 0–4, Update/Remove Table; Insert Footnote/Endnote,
  Next/Previous note navigation and Show Notes; Insert Caption with
  per-label numbering (Figure/Table/Equation + custom labels,
  above/below); Insert Table of Figures (a TOC driven by the caption
  style); Cross-reference (bookmark-text hyperlink or live page
  number); Mark Entry + Insert/Update Index (sorted entries, `:`
  sub-entries, live `page_ref` fields); Insert Citation, Manage
  Sources and Insert Bibliography (APA/MLA/Chicago/IEEE); Mark
  Citation + Insert/Update Table of Authorities grouped by category.
  Marked entries/citations are real document bookmarks, generated
  sections are wrapped in marker bookmarks for update/remove, and
  everything persists in `.abw`.
- **TOC gallery now offers the five built-in types under both
  sections** — Automatic (field-built, updates from headings) and
  Manual (static placeholder table) each list Classic, Contemporary,
  Modern, Formal and Simple preview cards; manual cards reuse the
  preset's look (`manual-<preset>` dispatch) and the inserted
  placeholder table inherits the preset's Contents/Header styles and
  tab-leader.
- **TOC engine fixes** — `fl_TOCLayout::fillTOC()` now formats the
  container after adding entries so a runtime-inserted TOC renders
  immediately instead of leaving a zero-height broken fragment that
  drew blank; `FL_DocLayout::fillLayouts()` refills every complete
  TOC (`isEndTOCIn()`) after load rather than relying on
  `isTOCEmpty()`, which could not detect TOCs partially filled by
  incremental `addBlock` calls during populate — mid-document TOCs
  previously showed only headings that followed the TOC.
- **References ribbon sizing** — all-large groups (Footnotes: five
  buttons, Index and Table of Authorities: three each) use
  homogeneous grid columns so every button is the same size; small
  icon+label buttons and dropdown captions wrap onto two lines
  instead of ellipsizing; button captions render slightly smaller so
  the wide tab fits without squeezing labels; Footnote/Endnote use a
  slimmer variant to leave room for Update Table.
- **Citations & Bibliography icons redesigned** — Insert Citation
  shows a page with a large quotation mark, Manage Sources is a
  standalone bookshelf of three coloured spines, and Bibliography is
  a standalone bulleted list; the two latter drop the cramped
  page-glyph + corner-badge composition that read as a muddy blob at
  16 px.
- **Citations group relaid out to fit** — the group no longer
  overflows into Captions: Insert Citation and Bibliography stack
  as small icon+label rows in the left column while Manage Sources
  becomes the group's tall button (24 px bookshelf glyph over a
  two-line "Manage / Sources" caption, vertically centred).
- **Footnote/endnote parity with Word** — `Ctrl+Alt+F` inserts a
  footnote and `Ctrl+Alt+D` inserts an endnote (`ap_LB_Default`
  binding table); endnotes now draw the same separator line above
  the first endnote container that footnotes have
  (`fp_EndnoteContainer::draw`, first-fragment only); null-page
  guards added to the endnote draw path and to footnote container
  page lookup.
- **Convert footnotes ↔ endnotes** — the Next Footnote dropdown on
  the References ribbon offers "Convert All Footnotes to Endnotes",
  "Convert All Endnotes to Footnotes" and "Swap Footnotes and
  Endnotes" (`footnoteToEndnote` / `endnoteToFootnote` / `noteSwap`
  edit methods). Conversion preserves note formatting by round-
  tripping each note's content through the RTF buffer, deletes the
  original note section, re-inserts the opposite note type at the
  body reference position, and wraps the whole operation in an
  atomic undo group. Also fixed a latent edit-method table
  misordering (`footnote*` entries were sorted after `format*`),
  which broke `bsearch` lookup for several existing commands.
- **Insert tab redesigned to match Word** — Pages (Cover Page, Blank
  Page, Page Break), Tables (Table), Illustrations (Pictures, Shapes,
  Icons, 3D Models, Screenshot), Media, Links (Hyperlink, Bookmark,
  Cross-reference), Comments (New comment), Header & Footer (Header,
  Footer, Page Numbers), Text (Text Box, WordArt, Drop Cap, Signature
  Line, Date and Time, Field, Object, LRM/RLM) and Symbols (Edit
  Equation, Symbol), all laid out as Word-style large
  icon-over-caption buttons with two-line labels. **Cover Page**
  opens a scrolling gallery of A4-portrait preview cards for eight
  designs generated entirely in code — Frame, Motion, Sideline,
  Yearly plus the Word-style Austin, Badge, Banded and Crop
  designs, which are built from positioned textbox/rect shapes
  (gradient fills, borders, Badge's scalloped seal path) rather
  than flat paragraphs — so no third-party artwork or licensing is
  involved.
  Covers pull the title/author from document metadata with
  placeholder fallbacks and are wrapped in a `_cover-page` marker
  bookmark; **Remove Current Cover** deletes the page break and
  restores the body. **Blank Page** inserts an empty page at the
  caret (new `insertBlankPage` edit method).
- **Cover-page fidelity pass** — the divergent presets now match
  their Word originals much more closely: Feathered gained the
  full-page gray feather line-art background, Filgree uses real
  flourish ornaments instead of gray diamonds, Integral shows a
  cypress-road landscape instead of a flat gradient (and drops
  the title the original doesn't show on page 1), Facet renders
  the real pentagon silhouette under a translucent facet texture
  instead of three flat triangles, and Whip's swoosh uses the
  measured custGeom stroke geometry instead of simplified
  slivers. The artwork is generated in code
  (`tools/mkcoverart.py`) and embedded in the binary — the Word
  originals ship non-redistributable raster art, so these are
  original license-clean equivalents — and each cover stores its
  art as a document data item so it travels with saved `.abwn`
  files.
- **Transparent frames no longer paint an opaque box** — a
  no-fill textbox or shape frame used to stamp the page's white
  fallback over its whole bounding rectangle on screen, so any
  artwork drawn underneath (another frame, an image, the page
  background) was blanked out — most visibly the Badge cover,
  where the title textbox hid the middle of the scalloped seal.
  Transparent frame fills now leave the underlying pixels alone,
  matching how the same documents already printed.
- **Picture frames composite onto the frames beneath them** — a
  positioned image used to repaint opaque white underneath its
  artwork before drawing, so an image stacked over another frame or
  shape hid it: the Facet cover's translucent white line-work overlay
  blanked the blue band base it should sit on.  Picture frames now
  paint only a declared background color under the image — matching
  the `a:solidFill`-under-`a:blipFill` order in OOXML, which also
  makes imported `.docx` pictures keep their shape fill — and
  otherwise let the image composite onto whatever is stacked below.
- **DOCX fields keep their run's character formatting** — a field
  carried by a formatted run (most visibly the page number inside
  the Badge footer's scalloped seal) imported with no character
  properties of its own, so it rendered in the document default
  style — dark text sitting invisibly on the seal's dark fill.
  The run's character properties now ride on the imported field
  object, so field results render with their intended font, size,
  weight, color and spacing, and the properties round-trip through
  `.abwn`.
- **Header and Footer built-in galleries** — the Header and Footer
  ribbon buttons open Word-style dropdown galleries of preview cards:
  21 header designs (Blank, Blank (Three Columns), Austin, Badge,
  Banded, Crop, Facet Even/Odd, Feathered, Feathered 2, Filigree,
  Headlines, Integral, Ion Dark/Light, Retrospect, Semaphore,
  Slice 1/2, ViewMaster, Whisp) and 20 footer designs (the matching
  set including Slice, ViewMaster Horizontal/Vertical and Semaphore's
  "Page 1 of 1"). Presets are generated in code like the cover pages —
  shaded bands, border rules, tab-stop columns, small-caps
  placeholders and real `page_number`/`page_count` fields — applied
  by `FV_View::cmdInsertHeaderPreset`, which removes any existing
  header/footer, fills the new shadow and returns the caret to the
  body. Each gallery ends with Edit Header/Footer and Remove
  Header/Footer rows.
- **Insert illustrations dropdowns** — Pictures opens a popover with
  "This Device…" (normal image insert) and "Online Pictures…"
  (URL download + insert); Shapes opens a gallery of ~85
  LibreOffice-style SVG shapes (Basic, Arrows, Symbols, Stars,
  Callouts, Flowchart) recolored to the document accent at insert;
  Icons opens a searchable docked side panel of Lucide icons grouped
  by category; 3D Illustrations opens a gallery of FluentUI 3D emoji
  PNGs (the gallery inserts flat artwork — the heading no longer
  claims 3D-model support);
  Screenshot captures a screen area via the XDG desktop portal
  (`gnome-screenshot` fallback) and inserts it; Media embeds
  video/audio files as playable media objects.
- **Text group additions** — WordArt inserts styled placeholder text
  (Georgia, bold/italic, accent colors) via a preset popover; Draw
  Text Box / Draw Vertical Text Box (vertical uses the frame
  engine's `frame-rotation:90` property); Signature Line opens a
  Word-style Signature Setup dialog (signer name/title/e-mail,
  signing instructions, allow-comments and show-sign-date options)
  and inserts a bordered, identifiable signature-line object —
  an `X___` sign rule over the signer name/title and a Date rule —
  whose metadata round-trips through `.abwn` and exports to DOCX
  as an OOXML `o:signatureline` element; Object opens a
  popover (Embedded Object / Text from File / RDF Link).
- **Hyperlink dialog always available** — Insert > Link no longer
  greys out without a selection; the dialog gained Word's "Text to
  display" field (prefilled from the selection) and with no
  selection the typed text is inserted and linked.
- **Insert tab artwork attribution** — Lucide icons (ISC licence),
  FluentUI 3D emoji (MIT) and LibreOffice/Yaru shape SVGs
  (MPL-2.0/GPL-3) ship under `artwork/`; all other previews, cover
  pages and header/footer presets are generated in code.
- **RTF insert through Insert File** — the dedicated RTF button was
  removed; the file chooser handles `.rtf` (and the GTK4 open dialog
  now honours an explicit default file type instead of always
  forcing "Automatically Detected"). The Mail Merge Field ribbon
  button was removed from the ribbon (the feature is unchanged).
- **Explicit `toc-level` paragraph property** — `toc-level:0`
  excludes a paragraph from generated tables and `toc-level:1`–`4`
  include any paragraph at that level without a heading style; the
  TOC offer/fill logic honours it independently of style matching.
- **Word-style comments** — the old modal annotation dialog is gone.
  `Ctrl+Alt+M` (or Review → New comment, the Insert → Comments button,
  or the right-click New Comment item) anchors a comment to the
  selection or caret and drops the caret inside the comment body so
  typing starts immediately. A **Reviewing Pane** docks beside the
  document (Review → Show comments → Reviewing Pane) listing every
  comment as a card with author, date, an author-colour stripe and
  the comment text; clicking a card selects the anchored text, and
  each card offers Reply, Resolve/Unresolve and Delete plus a New
  Comment button below the list. Replies append extra paragraphs to
  the comment shadow and render on separate lines. Resolved comments
  persist through `annotation-resolved:1` and display dimmed with a
  "(Resolved)" badge. Review → Delete drops a menu (Delete Comment /
  Delete All Comments), Resolve toggles the comment at the caret,
  Previous/Next step through comments (`Ctrl+Alt+N` / `Ctrl+Alt+P`),
  and deleting a comment always preserves its anchored text. The pane
  auto-opens when a comment is inserted and refreshes on document
  changes (debounced so typing inside a comment is uninterrupted).
- **Comment anchors are visibly highlighted** — the text a comment is
  attached to is tinted with a pale shade of that comment's colour
  (like Word's comment-range highlight), drawn under the selection
  layer so selection still wins, and a bare-caret comment anchors to
  the word under the caret instead of an invisible zero-width point.
  Opening the Reviewing Pane also enables the annotation display
  preference automatically so anchors are always visible when
  comments are being browsed.
- **Multiple comments on the same text** — overlapping and same-range
  comment anchors are now representable in the `.abw` format: the
  Abinova-1 exporter tracks open `<ann>` elements as a nesting depth
  instead of a single flag, so anchors nest properly instead of one
  silently truncating the other into an empty anchor. Anonymous end
  objects pop the innermost open anchor, and section-boundary closes
  flush all open anchors. The importer already accepted nested
  `<ann>` elements, so old documents load unchanged and nested files
  still parse on older versions (they read the same object order).
- **Annotation robustness fixes** — `insertAnnotation` now reads the
  view-level selection anchor (the raw stored anchor could point
  elsewhere and fail with "blocks differ" when inserting at a bare
  caret); comments may no longer be inserted inside another comment's
  shadow (that produced nested `<annotate>` XML that could not be
  reloaded — span-level nesting over existing anchors stays legal);
  `changeStruxFmt` calls on embedded annotation struxes now pass
  `pos+1` like the rest of the code, fixing resolve/title/author
  updates that silently no-oped; comment anchors are no longer
  mistaken for real hyperlinks by the anti-nesting check.
- **Word-style Review ribbon tab** — the Review tab is rebuilt as
  Proofing / Language / Comments / Tracking / Changes groups. The
  Spelling & Grammar button opens a popover with spell and grammar
  toggles; Set Language opens a reworked dialog with "(no proofing)",
  a "Do not check spelling or grammar" checkbox (applies the `-none-`
  proofing code and desensitises the list) and a "Detect language
  automatically" checkbox that scores the text around the caret
  against every installed dictionary and selects the best match.
  Show Comments splits into Contextual (in-document annotations via
  the `DisplayAnnotations` preference) and List (the docked Reviewing
  Pane). The Tracking group holds a Track Changes checkable popover
  (Track Changes, Auto Revision, Start New Revision, Purge) and a
  Display-for-Review dropdown offering Word's four modes — Simple
  Markup draws a red change bar in the left margin on lines with
  revisions (`FV_View::setShowRevBars` + `fp_Line::draw`), All Markup
  shows inline markup, No Markup and Original hide it — and the
  button caption tracks the active mode. All icons are drawn Cairo
  glyphs.
- **Word-style Accept/Reject and Compare controls** — Accept and
  Reject are large ribbon buttons (same size as Reviewing Pane) with
  Word's full dropdown menus: Accept/Reject and Move to Next
  (`revisionAcceptNext`/`revisionRejectNext`), This Change, All
  Changes Shown (`PD_Document::acceptAllRevisionsUpTo` /
  `rejectAllRevisionsUpTo` — only revisions at or below the view's
  revision level, i.e. the ones currently displayed), All Changes,
  and All Changes and Stop Tracking. The buttons now enable whenever
  the document has revisions rather than only when the caret sits on
  one. The Compare group is a dropdown offering "Compare Documents…"
  and "Combine Documents…" (`revisionCombineDocuments`) which appends
  another open document's paragraphs to the current one as tracked
  insertions — skipping spans that are revision-deleted in the
  source — so the merge can be reviewed and accepted/rejected like
  any other change; both source documents are left unmodified.
  Untitled documents now show a real entry in the pick-list instead
  of a blank row.
- **Compare produces a legal blackline** — "Compare Documents…" now
  diffs the current document against a second open document at word
  level (a Myers O(ND) diff over paragraph/word tokens) and opens a
  NEW document containing the merged text where every difference is
  a real revision: words only in the original appear as deletion
  marks, words only in the revised version as insertion marks. The
  result is reviewed with the standard Accept/Reject tools — e.g.
  Accept All yields exactly the revised document — and the two
  source documents are never modified. Identical documents and
  inputs that are too large or too different for a bounded diff
  show a message instead. This replaces the old statistics-only
  comparison report.
- **Set Language dialog applies again** — the apply path in
  `s_doLangDlg` was dead code (a stale `k > 0` gate), so OK never
  changed anything; the selected language now applies to the
  selection/caret and the "Make default for document" checkbox
  writes the document-level `lang` property.
- **Review-tab engine fixes** — `rejectAllHigherRevisions(0)` now
  backs Reject All (the earlier `cmdFindRevision` loop silently did
  nothing in Simple/No Markup because hidden revision runs are
  skipped); `EnchantChecker::doesDictionaryExist` probes
  `enchant_broker_dict_exists` so language detection works under the
  enchant backend (`getMapping()` was always empty there); a
  use-after-free in `detectLanguage` (winning code pointed into the
  freed dictionary list) and inverted `getEditableBounds` flags in
  the sample-text feeder are fixed.
- **Review ribbon uniform sizing and popover alignment** — every
  Review control is now a large icon-over-caption button (Spelling
  and Grammar, Track Changes, Display for Review, Accept, Reject,
  Compare etc. match Set Language), and the dead "Hide Ink" button
  and empty Ink group are removed. Popover rows share a fixed-width
  leading icon slot so icon and check-mark rows align in one column;
  the check indicator is a drawn 16px glyph that swaps in place of
  the row icon, and every row in the Spelling/Track Changes/Display/
  Accept/Reject/Compare/Comments menus now has a drawn icon
  (including new auto-revision, new-revision and purge glyphs).
- **Status-bar word-count leak fixed** — `ap_sbf_WordCount`
  `g_strdup`'d its printf format but never freed it (24 bytes per
  frame, definitely lost under valgrind); a destructor now frees it,
  matching `ap_sbf_PageInfo`.
- **Word-style View ribbon tab** — the View tab is rebuilt as
  Document Views / Immersive / Show / Zoom / Window groups. Print
  Layout, Web Layout and Draft (Normal) are large radio buttons with
  drawn page glyphs; Focus (full screen) sits alone in the Immersive
  group; the Show group holds Ruler / Status Bar / Formatting Marks /
  Selection Pane checkboxes. The Zoom button opens a popover of
  presets (200 %/100 %/75 %/50 %, Page Width, One Page — active
  preset ticked, plus a Zoom… dialog row); Zoom to 100 %, One Page
  and Page Width are large buttons. The Window group offers New
  Window (`newWindow` frame clone) and a Switch Windows dropdown
  listing every open frame (current ticked, "Switch Windows…"
  picker past nine entries). Ribbon-only caption overrides rename
  classic labels for the ribbon (Draft, Focus, One Page, Ruler,
  Status Bar, Formatting Marks); the classic menubar is unchanged.
- **Word-style Home ribbon** — layout items now carry flags
  (`AP_RIBBON_FLAG_LARGE`, `AP_RIBBON_FLAG_ICONONLY`,
  `AP_RIBBON_FLAG_SPLIT`): Paste, Find, Replace and Select All render
  as large icon-over-caption buttons, bold/italic/underline/overline/
  super/subscript and the alignment buttons are compact glyph-only
  tiles, the Editing group's buttons fill the group height with
  centred wrapped captions, and group titles sit centred at the
  bottom of each group. Paste and the list buttons render as split
  buttons (icon click = action, arrow = dropdown); ribbon buttons
  fall back to the menu item's stock icon when no toolbar icon is
  registered (`abi_stock_from_menu_id`).
- **Live Styles gallery** — the Home Styles group embeds a
  horizontally-scrolling strip of preview tiles, one per displayed
  paragraph style in the document; each tile's caption is the
  localized style name rendered in the style's own resolved font
  family, weight, slant, underline, size (clamped) and color via
  `PD_Style::getPropertyExpand`. Clicking a tile applies the style
  through the same `AP_TOOLBAR_ID_FMT_STYLE` edit method as the style
  combo, and the tile matching the caret's current style is
  highlighted with an accent border (`abiword-style-active`). Tiles
  are populated lazily because the ribbon is constructed before the
  frame's view/document exist.
- **Interface switcher** — Help → Interface submenu (Classic Menus /
  Ribbon radio items) in both UIs; `RibbonUI` preference persists the
  choice; switching is live.
- **Home tab is the default ribbon tab** — the ribbon notebook
  explicitly selects the `home` page after building the tabs.
- **LibreOffice-style two-row Font group** — the Home ribbon Font
  group packs row-major via a new `AP_RIBBON_ITEM_ROWEND` layout item:
  row 1 holds the font family + size combos and Grow/Shrink/Clear
  Formatting, row 2 the glyph strip B/I/U/S/x²/x₂/highlight/font
  colour + Font dialog launcher. `AP_RIBBON_FLAG_GLYPH` buttons draw
  Pango-markup glyphs (bold **B**, italic *I*, underlined U, x², A⁺)
  instead of theme icons; font colour is a bold "A" with a red
  underline, highlight an "ab" on a yellow swatch. Ribbon buttons fall
  back to their text label when the theme lacks the icon.
  `AP_RIBBON_FLAG_EVEN` packs adjacent items into a homogeneous box so
  the Grow/Shrink/Change-Case buttons all get the same moderate width
  (`AP_RIBBON_FLAG_SLIM` trims their padding).
- **New formatting menu items** — Format → Text gains Grow Font /
  Shrink Font / Clear Formatting (`AP_MENU_ID_FMT_GROWFONT`,
  `FMT_SHRINKFONT`, `FMT_CLEARFMT` → `fontSizeIncrease`,
  `fontSizeDecrease`, new `clearFormatting` edit method wrapping
  `FV_View::resetCharFormat`). Insert gains Edit Equation
  (`editLatexAtPos`) and Help gains Credits (`helpCredits`) so the
  ribbon buttons that reference them resolve to real `GAction`s; the
  permanently-disabled Split Table entry was removed from the ribbon.
- **Word-style split Paste button** — the ribbon Paste control is a
  split button: the icon pastes immediately with formatting, the
  arrow opens a dropdown with "Paste Options:", "Keep Text Only"
  and "Paste Special…".
- **Paste Special dialog** — lists the clipboard's real formats and
  pastes the chosen one through the normal importer dispatch
  (`FV_View::cmdPasteAs` → `XAP_App::pasteFromClipboardWithFormat` →
  `AP_UnixApp::pasteDataToDocRange`). All `image/*` types group into
  a single "Picture" entry (best available format chosen:
  PNG > SVG > JPEG > …) and alias duplicates collapse into one row —
  `text/plain`/`UTF8_STRING`/`TEXT`/`STRING` → "Unformatted Text",
  `text/rtf`/`application/rtf` → RTF, `text/html`/`application/xhtml+xml`
  → HTML. The paste runs from an idle callback after the dialog
  closes, avoiding re-entrant clipboard access during modal response
  handling.
- **Word-style paste-options smart tag** — after a normal formatted
  paste a small "(Ctrl)" clipboard button floats in the document
  overlay at the end of the inserted range. Its dropdown offers
  "Keep Source Formatting", "Merge Formatting" (re-pastes the
  semantic HTML flavour), "Keep Text Only" and "Paste Special…";
  choosing an option swaps the pasted range inside a single undo
  atom. Pressing Ctrl while it is visible opens the dropdown without
  a click, and it dismisses itself on any edit, caret move, scroll or
  new paste. It never appears after Paste Special, a selection paste,
  or inside tables/headers/footers.
- **LibreOffice-style status bar** — `Page: n/m`, live
  `N words, N characters`, current paragraph style, insert/overwrite
  and input-mode indicators, document language, and a zoom cluster
  (`−` / slider / `+` / `NNN%` / 100% reset).
- **LibreOffice-style font box** — editable `GtkEntry` for the
  current font doubles as the search field: typing opens a popover
  directly below the field (flush with its left edge) whose
  `GtkListView`/`GtkFilterListModel` list filters live on the typed
  text, and clicking a row applies the font immediately. The arrow
  button drops the full list, preselecting and scrolling to the
  current font; keystrokes captured by the popup's seat grab are
  forwarded back to the entry so typing never dead-ends. Rows are
  bound lazily and render in their own typeface (only visible rows
  load fonts — the old cell renderer measured ~2000 fonts on popup
  open and froze the UI).
- **Change Case "Aa" dropdown** — single menu button on the Font
  group's top row (next to Grow/Shrink Font): clicking it drops a
  popover with five direct conversions (Sentence case, lowercase,
  UPPERCASE, Capitalize Every Word, tOGGLE cASE) wired to new
  `caseSentence`/`caseLower`/`caseUpper`/`caseTitle`/`caseToggle`
  edit methods over `FV_View::toggleCase`; no separate arrow widget.
- **Ribbon colour pickers rebuilt** — Font Color and Highlight now
  open a LibreOffice-style swatch grid (Automatic button, 40-colour
  standard palette, "Custom Color…" button). One click on a swatch
  applies the colour and closes; Custom Color opens a real
  `GtkColorChooserDialog` with Select/Cancel so the built-in picker
  is always reachable again — the embedded `GtkColorChooserWidget`
  it replaces had no reliable way back and only applied on
  double-click. Font colour defaults to black.
- **Page centering** — pages center horizontally when narrower than
  the window (LibreOffice behaviour); no phantom scrollbar.
- **Ruler redesign** — full-height bar, gray margin bands, white text
  band, bottom-anchored long/short tick hierarchy, zoom-exempt GUI-font
  numeric labels, flat triangle indent markers, black foreground text.
- **Column-gap ruler marker restyled** — the multi-column gap handle
  was a large dark hexagon drawn over the tick labels; it is now a
  small flat triangle on the bottom edge of the bar, matching the
  indent markers and keeping the numbers readable.
- **Dedicated dash-list toolbar button** — `doDashedList` edit method,
  toggle state, labels/tooltip, `tb_lists_dashed` icon.
- **Distinct list icons** — redrawn bullet/numbered/dash icons
  (LibreOffice-like bold style) plus pixel-perfect 16×16 variants so
  the markers stay legible at toolbar size.
- **Style dropdown cleaned** — list styles no longer clutter the
  paragraph-style combo (applied via the list buttons); the current
  list style still displays transiently.
- **Fixed About dialog** — logo via compiled-in icon name, proper
  program name, GPL-2.0 license, fork note.
- **Print preview / PDF export** — PDF restricted to 1.7 (ISO
  32000-1), Title metadata written, teardown order corrected.
- **Internal help bundled** — the `abiword-docs` manual converted to
  HTML (`help/`, 220 pages); Help buttons open the local copy.
- **Set Language dialog** — explicit Cancel/Apply; selection commits
  only on Apply.
- **Default file format preference** — Preferences → Documents can
  pick the save format from registered exporters (Debian #424037).
- **Paragraph group redesigned (LibreOffice-style)** — the Home
  Paragraph group now mirrors Writer: row 1 = bullet/numbering/
  multilevel split-buttons, indent-less/more, paragraph sort,
  show formatting marks; row 2 = alignment, line-spacing and
  paragraph-spacing dropdowns, borders, paragraph dialog launcher;
  the separate Lists group was merged in.
- **Bullet/Numbering/List libraries** — each list split-button drops
  a LibreOffice-style library popover: Bullet Library (13 glyph
  tiles incl. None), Numbering Library (1. / 1) / I. / A. / a) / a. /
  i. tiles), List Library (Current List + multi-level presets).
  Tiles invoke a new `doListType` edit method which retypes an
  existing list in place via `fl_AutoNum::setListType` (bullet
  styles switch without unlisting) and supports decimal/delimiter
  overrides (`%*%d`, `%L)`); "Define New ..." entries open the
  Bullets and Numbering dialog.
- **Paragraph sorting** — new sort control drops Ascending (A-Z) /
  Descending (Z-A); `FV_View::cmdSortParagraphs` orders the selected
  paragraphs (or current paragraph block) by case-folded UTF-8
  collation inside a single undo glob, moving only text so paragraph
  properties stay in place.
- **Slimmer split-button arrows** — the drop-arrow wedge on ribbon
  split-buttons is now ~12px with zero padding.
- **Word-style Borders dropdown** — the Paragraph group's borders
  button is now a single menu-button that drops the classic border
  menu: Bottom/Top/Left/Right Border, No Border, All/Outside/Inside
  Borders, Inside Horizontal Border (Inside Vertical, diagonal
  borders and View Gridlines are shown but disabled — no paragraph
  equivalent), Horizontal Line (breaks the paragraph and draws a
  bottom-edge rule), Draw Table (Insert Table dialog) and "Borders
  and Shading…" which opens the existing dialog. Each row shows a
  cairo-drawn edge-diagram icon; presets apply 0.5pt solid black
  borders through a new `paraBorder` edit method +
  `FV_View::cmdParaBorder` (per-block `changeStruxFmt`, single undo
  glob, "inside" = bottom edge on every selected block but the
  last).
- **LibreOffice-style Styles group + docked Styles pane** — gallery
  tiles now render two lines (styled "AaBbCcDdEe" sample over the
  localized style name), `<`/`>` scroll arrows appear at the strip
  edges when tiles overflow, and a new "Styles Pane" button opens a
  docked pane (`GtkPaned` end child on the document area): current
  style readout, "New Style…" (Styles dialog), "Apply a style" list
  with a "Clear Formatting" row and every displayed paragraph style
  rendered in its own formatting, a "List: Recommended/All Styles"
  filter and the guides checkboxes (disabled — no guides backend).
  The old in-group style combo and Stylist/Create items were
  removed; the hidden `FMT_STYLE` toolbar item still feeds its state
  to the tile highlight and the pane's current-style readout.
- **Word-compatible built-in style set** — the built-in styles
  (`pt_PT_Styles.cpp`) now match Microsoft Word's gallery: Normal
  (12 pt, 1.15 line spacing), No Spacing, Heading 1–9 (16/14/13/12/
  11/11/10/10/10 pt bold with Word's spacing-before/after, Heading 4
  also italic), Title (26 pt bold centred), Subtitle (14 pt italic
  centred), Quote and Intense Quote (italic / bold italic, 0.5"
  indent, 1.5 pt gray left border), Book Title, List Paragraph, and
  the character styles Emphasis, Strong, Subtle Emphasis, Intense
  Emphasis, Subtle Reference and Intense Reference. Character styles
  are now shown in the gallery and the Styles pane too (applying
  them sets the run-level style on the selection via the existing
  `changeSpanFmt` path), and the gallery tiles order like Word's.
  Old Abinova-only styles (Block Text, Plain Text, Chapter/Section/
  Numbered Heading) remain defined for document compatibility but
  are hidden from the Recommended list; the .doc importer's
  `s_translateStyleId` now maps Heading 5–9, Title, Subtitle, Strong
  and Emphasis to real built-ins.
- **Internal help window** — Help Contents / Search for Help /
  Credits no longer launch an external browser; they open an in-app
  "Abinova Help" window (`xap_UnixHelpWindow`, behind a new
  `XAP_AppImpl::openHelpWindow` virtual so other toolkits keep the
  old URL behaviour): a toolbar with Back/Home, a language selector
  (English / Français / Polski switching between the bundled
  `help/en-US`, `help/fr-FR` and `help/pl-PL` trees) and a live
  search field that scans every page of the current language and
  lists results as linked titles with context snippets. Pages are
  rendered from the bundled HTML into a `GtkTextView` (headings,
  bold/italic/mono/underline, list bullets, clickable links —
  external `http(s)`/`mailto:` links still open in the browser) with
  a page history for Back.
- **Visible ribbon group separators** — the separators between
  ribbon groups are now drawn as a real 1 px line
  (`separator.ribbon-group-sep` with an explicit border colour);
  the theme default was invisible, leaving e.g. the Help tab's Help
  and Interface groups visually merged.
- **Polish help converted to real UTF-8** — the 25 `help/pl-PL`
  pages declared `charset=UTF-8` but stored text in mixed
  UTF-8/Windows-1250, producing mojibake ("znalazÅ‚eÅ›"); each file
  was re-encoded keeping valid UTF-8 sequences and decoding the
  stray legacy bytes as CP1250, so Polish diacritics now render
  correctly.
- **File tab redesigned like the Help tab** — all items are large
  icon-over-label buttons (New, New using Template, Open, Save,
  Save As, Revert, Properties, Close | Page Setup, Print Preview,
  Print) with new icon mappings for the template and page-setup
  entries; the redundant "Save a Copy" item was removed from the
  ribbon (Save / Save As cover it). "Properties" is now captioned
  "Document Properties" with an information icon, and the Close
  button's X icon is tinted red.
- **Word-style Layout ribbon tab** — Page Setup group of large
  icon dropdown buttons: Margins (Normal/Narrow/Moderate/Wide/
  Mirrored preset gallery with page-glyph illustrations, current
  preset checkmarked, Custom Margins…), Orientation (Portrait/
  Landscape), Size (all `fp_PageSize` presets incl. newly added
  Executive and 8.5×13, scrollable extras, More Paper Sizes…),
  Columns (One/Two/Three with column glyphs, Left/Right disabled,
  More Columns… → Columns dialog), Breaks (Page/Column/Text
  Wrapping + Next Page/Continuous/Even/Odd section breaks),
  Line Numbers and Hyphenation (options dialogs that store the
  document properties even though the layout engine does not
  render them yet). Paragraph group gains Left/Right indent and
  Before/After spacing spin fields synced from the cursor's
  paragraph. Arrange group is fully functional: Position presets
  (top-left/center/right with square wrapping, More Layout
  Options… → the frame dialog), Wrap modes (Square / Top and
  Bottom / Behind Text / In Front of Text via `wrapObject`),
  Align (left/center/right via `frame-horiz-align`), Bring
  Forward / Send Backward Z-ordering, the Selection Pane toggle,
  and Group / Rotate popovers (below). Only Wrap's "In Line with
  Text" row stays disabled — the engine has no inline-frame mode.
- **Word-style Document dialog** — new `AP_DIALOG_ID_DOCUMENT`
  (`ap_Dialog_Document` + `ap_UnixDialog_Document`) with Margins
  (top/bottom/left/right, gutter + gutter position, multiple
  pages, live preview, Apply to: whole document/this section/
  this point forward) and Layout (section start, different
  odd/even and first-page headers/footers, header/footer from
  edge, vertical alignment, Line Numbers…/Borders… launchers)
  tabs, plus Page Setup… (opens the regular page-setup dialog)
  and Default… (writes the current page setup to the NORMAL
  template after confirmation). Invoked via `docSettings` from
  Format → Document and the Layout ribbon.
- **New layout edit methods** — `pageMargins`, `pageOrientation`,
  `pageSize`, `pageColumns`, `insColumnBreak`, `insSectionBreak`,
  `paraProp`, `sectProps`, `docProps`, `docSettings`,
  `arrangePosition`, `wrapObject`; plus
  `FV_View::setDocWideSectionFormat()` to apply section
  properties to every section in the document.
- **Edit-method table ordering fixed** — `s_arrayEditMethods`
  requires strcmp ordering for its binary-search lookup; the new
  methods were inserted unsorted (and the pre-existing
  `doNumbers`/`doDashedList` pair was swapped), which silently
  dropped them from dispatch — the layout popover actions did
  nothing until the array was re-sorted.
- **Dialog teardown crash fixed** — `AP_UnixDialog_Document`
  hand-built `GtkStringList` models for its `GtkDropDown`s and
  unref'd them immediately, leaving the dropdowns pointing at
  freed models (`g_list_model_get_n_items` SIGSEGV on destroy);
  the dropdowns now use `gtk_drop_down_new_from_strings`, and
  widget values are read in the `response` handler before the
  helper destroys the window.
- **Object Z-ordering (Bring Forward / Send Backward)** — the
  Arrange group's Bring Forward and Send Backward are now real
  popover menus matching Word: Bring Forward, Bring to Front,
  Bring in Front of Text / Send Backward, Send to Back, Send
  Behind Text. Frame stacking is driven by the new persistent
  `frame-stack-order` frame property (`pp_Property`,
  `fp_FrameContainer::getStackOrder`); `fp_Page` keeps each
  above/below-text layer sorted by rank and
  `restackFrameContainer` moves a frame one step or to the edge,
  while `FV_View::restackFrame` writes the new rank through
  `setFrameFormat` so reordering is undoable and survives
  save/reload in `.abw`. `frameSetTextLayer` switches
  `wrap-mode` between `above-text`/`below-text` for the
  text-layer commands. Sensitivity uses the new
  `ap_GetState_ObjSelected` (frame edit active, image selected
  or caret inside a frame).
- **Page Color / Page Image restyled as large ribbon buttons** —
  they now match Margins: a 24px drawn page glyph (paint-drop
  badge / picture badge) stacked over the caption, instead of a
  small icon beside the label.
- **Distinct Z-order icons** — Bring Forward and Send Backward
  use dedicated bare glyphs (a staircase of squares with a blue
  front square plus a bold up/down arrow) instead of page
  glyphs, so they are no longer confusable with the page-setup
  icons.
- **Columns dialog preview fixed for GTK4** — the preview
  graphics/preview are now created lazily inside the draw
  callback (`event_previewDraw(cr, width, height)`), because the
  drawing area has no usable allocation in `runModal()`; column
  count and "line between" update the preview live. Toggle
  buttons use `gtk_button_set_child` so the images unparent
  cleanly at teardown.
- **Slimmer spin-button +/- controls** — the Layout tab's
  indent/spacing `GtkSpinButton`s get a `ribbon-spin` class with
  zero-minimum, low-padding buttons.
- **Indent/Spacing fields aligned** — the spin labels ("Left:" vs
  "Right:", "Before:" vs "After:") had different widths, so the
  entry columns sat ragged; labels now share a fixed width so the
  spin boxes line up. Before/After also got proper drawn spacing
  glyphs (text lines + an arrow on the padded edge) instead of
  reusing the indent icons.
- **Selection Pane (Word-style object list)** — a docked right-side
  pane lists every frame object in the document front-to-back
  (text boxes, positioned images, table/embed wrappers) with a
  per-type icon and name. Rows select the object in the document
  (`FV_View::selectFrameObject` puts the frame into edit mode and
  moves the caret inside), an eye button toggles visibility, the
  bottom up/down buttons reorder the Z-layer, and a double-click on
  the name renames it. Two new persistent frame properties carry the
  state in `.abw`: `frame-hidden` (hidden frames are skipped by
  `fp_Page` drawing and hit-testing but keep their layout slot) and
  `frame-name` (falling back to `Text Box N`/`Picture N` defaults).
  All writes go through `FV_View::setFrameProp` so they are undoable.
  The pane shares the deck with the Styles pane (a `GtkStack` in the
  `GtkPaned` end child), toggles from the Arrange group's ribbon
  button (`sidebar-show-symbolic`) or `Alt+F10`, and refreshes when
  the document's frame set changes (`ap_UnixViewListener` →
  `refreshSelPane`, gated on an identity check so caret motion does
  not rebuild the list). Note: on GNOME, `Alt+F10` is the WM's
  toggle-maximized shortcut and never reaches the app — use the
  ribbon button there. `EV_UnixMenu::ensureAction` creates
  `GSimpleAction`s for ribbon-only menu ids so the button works
  without a classic-menubar entry.
- **Object grouping (Word-style Group/Ungroup)** — two or more
  objects ticked in the Selection Pane (or selected in frame edit)
  can be combined into one logical unit via the new persistent
  `frame-group` property (`FV_View::groupFrames` assigns the next
  free `gN` id and compacts the members into one contiguous Z-order
  block). Grouped objects move together — a whole-frame drag shifts
  every member by the same delta inside the same undo glob
  (`FV_FrameEdit::mouseRelease` → `FV_View::shiftFrameGroup`) —
  restack together (`fp_Page::restackFrameContainer` moves the whole
  group block while preserving member order), and rotate/flip
  together around the group's bounding-box centre
  (`FV_View::_groupTransform` orbits/mirrors each member's centre
  and updates its own rotation/flip props). Ungroup removes the id
  via `PTC_RemoveFmt` (an empty-value `PTC_AddFmt` write is a no-op,
  which initially left the property in place). The Selection Pane
  shows a `[gN]` badge per member and offers Group/Ungroup buttons —
  Group is insensitive until two objects are ticked
  (`ap_GetState_Groupable`).
- **Object rotation and flipping** — `frame-rotation`,
  `frame-flip-horiz` and `frame-flip-vert` are new persistent frame
  properties applied in `fp_FrameContainer::draw` as a cairo
  transform around the frame centre (rotation normalised to
  [0,360), flips as negative scales). The Layout ribbon's Rotate
  button opens a Word-style popover: Rotate Right 90° / Rotate Left
  90° / Flip Vertical / Flip Horizontal plus a custom-angle field
  (`frameRotateTo`). Selection handles follow the transform in
  `drawHandles`, hit-testing un-rotates the point back into frame
  space (`fp_FrameContainer::unrotatePoint` used by
  `fp_Page::mapXYToPosition`), and damage tracking uses the rotated
  ink bounding box (`getInkBounds`/`s_rotatedBounds`) so rotated
  content is not clipped or left undrawn. Rotation and flips survive
  `.abw` save/reload and also render in the PDF export path.
- **Built-in equation engine (mathview replacement)** — `PTO_Math`
  objects render natively again without the removed `mathview`/
  `lasem` plugin: a new `GR_GtkMathManager` embed manager
  (`src/af/gr/gtk/`) is registered by `XAP_App::initialize()` and
  drives a self-contained LaTeX-subset + MathML typesetter
  (`src/af/gr/xp/gr_MathTypesetter.*`, box-model layout drawn
  straight to Cairo — no external math library). Fractions, roots,
  scripts, sums/products/integrals with limits, big operators,
  matrices, delimiters, accents, `\text{}` and styled groups are
  supported in both inline and display style. The existing LaTeX
  dialog (`editLatexAtPos`), `fp_MathRun` layout and `.abw`
  serialization (LaTeX + MathML data items, SVG snapshots for
  persisted resources) all work through the manager.
- **Insert → Equation gallery** — Word-style Built-In gallery in
  the Symbols group: ten preset equations (Quadratic Formula,
  Pythagorean Theorem, Euler's Identity, Binomial Theorem, Fourier
  Series, Taylor Expansion, Gaussian Integral, Trig Identity,
  Expansion of a Sum, Area of Circle) shown as live typeset preview
  tiles plus an "Insert New Equation" row that opens the LaTeX
  dialog. Presets insert a `display:` or `inline:` equation via the
  new `insertEquation` edit method.
- **Contextual Equation ribbon tab** — appears whenever the caret
  or selection touches a math object (`FV_View::isInMath` checks the
  frag before the point and scans the selected range; contextual
  pages now carry a per-tab context key so table and equation tabs
  are tracked independently). The tab holds an Equation group
  (gallery + Display/inline toggle via `toggleEquationDisplay`), a
  41-glyph symbol palette and a 19-item structure palette
  (fractions, roots, integrals, sums, matrices, delimiters,
  accents). Palette buttons append their LaTeX snippet to the
  equation at the caret — re-rendering it in place through the new
  `equationInsertSymbol` edit method — or insert a new inline
  equation when no math object is under the caret.
- **Math render-loop fixed** — `fp_MathRun::_lookupProperties` used
  to `markAsDirty()` + `setNeedsRedraw()` on every layout pass,
  which rescheduled layout forever (~90% CPU on a document with
  equations); it now only dirties the run when width/ascent/descent
  actually change. The manager also renders inside the active paint
  context instead of nesting `beginPaint`/`endPaint` (which
  invalidated the draw surface mid-paint), and `makeSnapShot` skips
  rewriting an unchanged SVG data item so saves do not ping-pong.
- **Edit-method table ordering fixed** — the static
  `ap_EditMethods` table is searched with `bsearch`, so entries must
  stay alphabetically sorted; `insertEquation`,
  `insertLatexEquation`, `equationInsertSymbol` and
  `toggleEquationDisplay` were registered out of order and silently
  failed to dispatch (button clicks invoked the method name but the
  lookup returned NULL). All four are now in sorted position.
- **Real WordArt text effects** — new character-level properties
  `text-outline`, `text-gradient`, `text-shadow` and
  `text-reflection` are rendered by the Cairo text pipeline: a
  `GR_TextEffects` state on `GR_Graphics` (scoped per run from
  `fp_TextRun::_draw`) makes `GR_CairoGraphics` paint glyph
  *outlines* instead of plain `pango_cairo_show_glyph_string` —
  stroked outline under the fill, two-stop linear gradient fills,
  offset drop shadows and a vertically-mirrored reflection masked
  with an alpha fade. Effects apply on screen and in the
  print/PDF path, ride in `.abw` character props (unknown-prop
  tolerant on reload), and text stays fully editable —
  reformatting or re-styling just changes the props.
- **Word-style WordArt gallery** — the Insert → WordArt dropdown is
  now a 15-tile preset gallery (flat fills, outlines, gradient
  fills, shadows, reflections and combos) whose tiles are rendered
  live with the same effect pipeline (Pango glyph paths + Cairo
  fills). `insertWordArt` takes a `key=value;…` spec
  (`font/size/weight/italic/color/outline/gradient/shadow/reflect`)
  and applies the preset exactly — effect properties the spec does
  not mention are explicitly cleared so a re-styled WordArt does not
  inherit stale effects; legacy `fill-RRGGBB`/`outline-RRGGBB` specs
  still work.
- **File tab Settings group** — **Preferences** (Options dialog) and
  **RDF Settings** (RDF editor) are now reachable from the ribbon,
  replacing the classic Tools/RDF menu access; both carry themed
  icons via new `stock_mapping` entries.
- **Classic-menu leftovers pruned** — the remaining features with no
  ribbon home were removed entirely rather than left dangling:
  Web Preview, Mail Merge, the Tabs dialog (including the Paragraph
  dialog's Tabs button), the Format Frame/Image menu entries, the
  Direction submenu, the Stylist menu entry, document History,
  Revisions → New/Purge, Scripts, Text → Table conversion and the
  Recent Files list — along with their menu ids, action bindings,
  edit methods and dialog files. Internal code other subsystems
  still use (the Stylist picker inside Format TOC, the image dialog
  used by positioned images, mail-merge field machinery) stays.
- **Stock icon identifiers renamed** — the ~50 internal
  `abiword-*` action-icon lookup keys (`ABIWORD_STOCK_PREFIX` and
  the `stock_mapping` table) are now `abinova-*`; ribbon CSS classes
  and the online-picture temporary name renamed to match.
- **Preferences dialog slimmed down** — the empty "Application
  Startup" section and the whole "Spell Checking" tab (spell/grammar
  options are controlled elsewhere) were removed, along with the
  dialog's Help button; unused spell-option control ids, widget
  plumbing and strings were dropped.
- **Library renamed to `libabinova`** — the shared library builds as
  `libabinova-4.0.so` (was `libabiword-4.0.so`); the public API files
  moved to `wp/main/gtk/libabinova.{h,cpp}` with `libabinova_init`/
  `libabinova_init_noargs`/`libabinova_shutdown` entry points, the
  test library is `libabinova-4.0-test`, and pkg-config now ships
  `libabinova.pc`/`abinova-4.0.pc` (generated `.pc` artifacts dropped
  from the tree — they were stale and are gitignored).
- **Application id renamed to `io.github.janos_szenfner.Abinova`** —
  GApplication id, gresource prefix
  (`/io/github/janos_szenfner/Abinova`), desktop/metainfo filenames
  and the installed icon theme name (`abinova`) now follow the
  reverse-DNS scheme derived from the repository URL, so the running
  app, its icons and its resources share one identity.
- **Bundled manual replaced with a single page** — the 108-file
  inherited HTML manual (howto/info/interface/problems/tutorial/
  plugins trees, stale AbiWord content) was deleted; the internal
  help browser now ships one page, `help/en-US/index.html`, written
  for the current feature set, and missing pages (e.g. stale
  per-dialog help URLs) fall back to the index.
- **Changelog button on the Help ribbon** — `AP_MENU_ID_HELP_CHANGELOG`
  + `helpChangelog` edit method open the help window at
  `changelog.html`, generated at build time from `CHANGELOG.md` by
  `tools/changelog2html.sh` (awk, no extra deps); a drawn clock-badge
  page glyph serves as the icon, and the classic Help menu gained the
  same entry.
- **Find/Replace dialog rewritten from scratch** —
  `ap_UnixDialog_Replace` replaces the partially-ported GTK3-era
  implementation: `GtkEntry` + `GtkMenuButton` history popovers
  replace deprecated `GtkComboBox` for both find and replace text,
  action buttons enable/disable live on input state, replace-all
  reports a proper result message, the window title is applied
  separately so a `%` in a document name can no longer reach a
  printf-style format string, and popovers are cleaned up on close.
- **Spell Check dialog rewritten from scratch** —
  `ap_UnixDialog_Spell`: suggestions use a `GtkListBox` (first
  suggestion pre-selected and mirrored into "Change to"), response
  ids travel as connect data instead of a mutable pending-response
  member (no stale-callback state), and Change / Ignore / Ignore
  All / Add / Close all verified live.
- **Bullets and Numbering (Lists) dialog rewritten from scratch** —
  `ap_UnixDialog_Lists` (~1300 lines): Type/Style/Font use
  `GtkDropDown`s, the customize grid (format, delimiter, decimal,
  start-at, text/label align) syncs through `XAP_GtkSignalBlocker`
  guards without recursive update loops, the preview is a
  `GtkDrawingArea` sized via `gtk_widget_compute_bounds` with a
  size-request fallback, the three apply-mode radios and the Text
  Folding page are preserved, and modeless+modal lifecycles are
  explicit (`destroy()` clears `m_windowMain` before
  `gtk_window_destroy` so focus notifications can't re-enter a
  dying dialog). The old `Current_Dialog` global-callback hack is
  gone (`connectFocusModelessOther` takes a null optional hook).
- **GTK 4.14 `GtkDropDown` model-swap crash worked around** —
  swapping a drop-down's `GListModel` segfaulted inside
  `gtk_drop_down_set_model` (verified against a minimal
  reproducer): a model installed via `gtk_drop_down_new()` gets
  fewer internal references than one installed via `set_model`, so
  the first swap over-unrefs and corrupts the next model — and
  re-setting any previously-attached instance trips stale
  selection/factory state. All drop-downs are now created with a
  NULL model and every model (a fresh `GtkStringList` per swap)
  goes through `set_model` with consistent ref accounting.
- **Preferences dialog modernized to `GtkStackSidebar` + `GtkStack`** —
  the old fixed `GtkNotebook` tabs are replaced by a sidebar with
  four named pages: Interface, Documents, Smart Quotes, and a new
  Spelling page that finally exposes the AutoSpellCheck /
  SpellCheckCaps / SpellCheckNumbers / SpellCheckInternet
  preferences (the spell-preferences entry point used to jump to a
  hardcoded "tab 2" that held Smart Quotes). Pages are now
  addressed by stable ids instead of indexes, the stored
  `OptionsTabNumber` preference records the page name (legacy
  numeric values still resolve), and on/off controls are
  `GtkSwitch`es. The dead plugin-era `XAP_NotebookDialog` /
  `registerNotebookPage` / `addPage` machinery and the
  `DeclareDialog` tabbed flag were removed — nothing ever
  registered an extra page.
- **Double-click enters/leaves header-footer editing (Word parity)** —
  in Page view, double-clicking inside a page's header or footer
  margin area now opens that region for editing directly, and
  double-clicking back in the body returns to normal editing; a
  double-click inside the region already being edited keeps its
  usual word-select meaning. A plain click inside an inactive
  header/footer area no longer enters edit mode — it warps the
  caret to the nearest body text instead, matching Word.
- **Top-ruler drag crash fixes** — dragging a page margin or a table
  cell marker on the horizontal ruler could crash or misbehave when
  the ruler's cached layout info was stale (e.g. while the document
  was still reformatting): the margin drag divided by a column count
  of zero, the right-margin clamp loop could spin forever, and cell
  markers indexed the table-cell arrays without bounds checks. Drag
  math now clamps the column divisor, bails cleanly on a stale
  info cache, bounds the convergence loop, and every table-cell
  lookup is bounds-checked including the right-edge marker.
- **Ruler drags track outside the ruler band** — ruler drags are now
  driven by `GtkGestureDrag` on both the top and left rulers, so a
  claimed drag keeps receiving updates after the pointer drifts
  vertically out of the thin ruler strip (GTK4 dropped GTK3's
  implicit press grab, which previously froze the preview and could
  cancel the whole drag at release). Dragging a tab stop off the
  band deletes it — matching Word — instead of silently cancelling,
  and double-clicking the ruler opens the Paragraph dialog.
- **Residual ruler-drag release loss fixed** — the intermittent
  "drag ends without applying" failure on both rulers is fixed
  (`.devin/RUL01-diagnosis.md`): GTK/GDK synthesizes a motion event to
  refresh pointer focus after layout changes
  (`gdk_surface_request_motion`), and if it is generated in the tiny
  window between the server-side button release and the client's
  processing of the release event it arrives with no buttons held —
  which resets `GtkGestureSingle` mid-drag so the release was lost.
  The ruler now caches the drag start point and last tracked position
  at `drag-begin`/`drag-update` and always delivers the release —
  at `start + offset` on a real button release, or at the last tracked
  position when the gesture was cancelled — so margin, indent, and
  tab-stop drags apply where the pointer actually was.
- **Line numbers are now rendered in the margin** — Layout >
  Line Numbers used to store the settings on the section without
  drawing anything. The layout engine now draws running line
  numbers beside each column: Continuous, Restart-each-page, and
  Restart-each-section modes are honored, paragraphs marked
  Suppress are skipped without renumbering, and the Start at /
  Count by / From text settings apply. Line numbering imported
  from `.doc`/`.docx` files renders too, and the "not rendered
  yet" notes are gone from the UI.
- **Automatic hyphenation now works** — Layout > Hyphenation >
  Automatic used to only store the setting without hyphenating
  anything. The line-breaker now hyphenates words at line ends
  using the system's TeX-style hyphenation dictionaries
  (`hyph_*.dic` files, e.g. `en_US` shipped by the `hyphen`
  package; the search honors `$ABINOVA_HYPHEN_PATH` and the usual
  XDG data dirs). A discretionary hyphen is rendered at each
  automatic break, the hyphenation-zone and consecutive-hyphen
  limits from imported `.docx` settings are honored, per-paragraph
  suppression applies, right-to-left text is never hyphenated, and
  a document whose language has no dictionary simply wraps as
  before. The stale "stored but not rendered" tooltip is gone,
  and switching the mode in the popover now reflows the document
  immediately.
- **Accessibility baseline (AT-SPI)** — the app finally exports an
  accessible tree. The document canvas is exposed with the
  `document` role and a real name; ribbon tabs and groups, both
  rulers, the scrollbars and the status bar carry proper roles and
  accessible names; every icon-only ribbon/toolbar button — including
  the "A"/"ab" color glyphs, split-button drop arrows, style-gallery
  controls and the font/size entries — is named from its menu label
  or tooltip; and every modal and modeless dialog auto-names its
  unlabelled controls on map, as do popovers when they attach their
  children. Screen readers and other AT-SPI clients can now announce
  the UI.
- **Document canvas exposes real text to screen readers** — the
  drawing area used to be a named but silent `document` node. It now
  implements GTK4's `GtkAccessibleText`, so AT-SPI clients can read
  the document text (paragraph breaks appear as newlines, embedded
  objects as U+FFFC), query the caret offset and the selection range,
  and get character/word/sentence/paragraph slices around an offset.
  Caret moves, selection changes and edits are pushed to the AT-SPI
  bus as they happen, so typing and cursor movement are announced
  live. The split-view's second canvas is covered the same way.
- **RDF Editor dialog fixes** — the "Edit document RDF" menubar no
  longer shows literal `&File`/`&Triple` labels: the string table's
  `&` mnemonic markers are converted to GMenu's `_` form, so the
  menus read File/Triple with working mnemonics. The dynamically
  added Help button now sits in the same action row as Update and
  Close instead of stacking alone in a second row below; the helper
  reparents it into the dialog's own declared action row at the
  conventional secondary-action slot.
- **Page Numbers dialog opens again** — its `runModal` checked for a
  native surface on the preview drawing area before the dialog window
  had ever been shown, so it bailed out every time and the dialog
  never appeared. The modal run is now split so the window is
  presented first (as other preview dialogs already do). The dialog
  smoke test now also asserts that every dialog advertising a help
  page shows its Help button inside an existing action row, and the
  Print dialog no longer advertises a help anchor that GTK's native
  print dialog cannot host.
- **Display for Review selector no longer sticks on Simple Markup** —
  picking any entry in the Review tab's markup-mode popover always
  applied Simple Markup (the mode payload was decoded with the wrong
  string type, so every choice collapsed into the same branch), the
  button caption could disagree with the ticked row, and markup
  vanished with no way back. All four modes — Simple, All Markup, No
  Markup and Original — now round-trip freely, the caption and check
  mark track the active mode, and switching modes only hides or shows
  markup; tracked changes are never dropped.
- **Display for Review modes render correctly while Track Changes is
  on** — with change tracking active, All Markup collapsed to the
  same clean final text as No Markup (the revision level was set to
  "all accepted" instead of the tracking model's "reveal all" level),
  and Original showed a union of deleted and inserted text instead of
  the pre-edit document. All four modes now show the right text in
  either tracking state, and Accept/Reject still acts on every shown
  revision in All Markup view.
- **Track-changes surface audited end to end; Purge Revisions wired
  and Find Next/Prev fixed** — the Review tab's Track Changes popover
  gains a working **Purge Revisions…** row: the action existed only
  as orphaned strings with no menu id, action registration or edit
  method behind it. It now prompts once, then accepts every mark and
  drops the recorded revision history and undo stack. **Find
  Next/Previous Revision** no longer stalls inside the paragraph the
  caret sits in — the block walk never restarted the run chain per
  block, so only the starting block was ever searched — and now
  wraps once at the document boundary like Find Again. Accepting or
  rejecting a revision while Track Changes is on no longer records
  the mark's removal as yet another revision, which could make
  Accept All appear to do nothing. Every other entry point —
  tracking toggles, the four display modes, Show Revisions, Compare
  Revisions, the full accept/reject matrix and the Reviewing Pane —
  is exercised by a new `ui-drive --revisions` leg and a 205-assert
  headless `fv_Revisions` suite against rendered content, not just
  flags.
- **Track-changes tests now assert what is on screen** — the suites
  that let the display-mode bug ship green only checked internal
  flags and document data, never the rendered text, and their
  fixtures never entered the tracking-on state where the bug lived.
  The regression layer now drives real insertion *and* deletion
  marks (in-app and imported `.docx`) through every
  Display-for-Review transition — the full 4×4 matrix under both
  tracking states plus random-order cycles — asserting the visible
  text of each mode, the Simple Markup margin bar as actual pixels,
  and that the real popover row clicks and the underlying edit
  method land identically. Accept/reject/purge paths assert their
  rendered results too, and a pinned pre-fix state plus a replayed
  code revert prove the new checks fail when the bug is present.

- **Ribbon buttons no longer look pressed while idle** — plain
  `GtkButton` ribbon controls (Hyperlink, Bookmark, Word Count,
  Set Language, style tiles, and friends) used to keep the toolkit's
  raised frame while the `GtkMenuButton`s beside them were
  deliberately frameless, so the raised tiles read as pressed
  against their flat neighbours on every tab. All ribbon-surface
  buttons now share one flat idle face — menu buttons, toolbar
  push/toggle buttons, dead buttons, the Styles-pane button, style
  gallery tiles, and the Table Design pen combos included — while
  genuine toggles (bold, alignment, rulers, print layout, zoom mode)
  still draw their checked state only when the underlying document
  or view state is really on.

### Tables (Word-style creation and context menus)

- **Word-style table grid picker** — the ribbon's Table button now
  opens a popover with a hoverable 10×8 cell grid: hovering paints
  the selected rectangle and a live `N × M` caption, clicking
  inserts a default table instantly (`insertTableGrid` edit method,
  `rows,cols` call data), no dialog round-trip. Under it sit
  "Insert Table…" (full dialog) and "Convert Text to Table". The
  ribbon button itself is unchanged — only its behavior.
- **Modernized Insert Table dialog** — Word's three AutoFit modes
  (AutoFit to contents / AutoFit to window / Fixed column width), a
  live miniature preview that redraws as the spins change, and
  remembered geometry: the last-used rows/columns/mode/width persist
  in the profile (`InsertTableLast*` pref keys) and preload on the
  next open. Reachable from the grid popover, the classic Table menu
  and the right-click menus.
- **Contextual right-click menus** — a new `ContextTable` layout
  (`EV_EMC_TABLE`, `ap_ML_ContextTable.h`) appears when the click
  position is inside a table: Cut/Copy/Paste, Insert Table…, Insert
  rows/columns, Delete rows/columns/table, Select cell/row/column/
  table, Merge/Split cells, Split table, all three AutoFit variants,
  Distribute rows/columns, Convert Table to Text, Format Table and
  View Gridlines — matching Word's structure. Right-click in plain
  text still gets `ContextText`, which gained a Table submenu with
  Insert Table, Convert Text to Table, insert/delete rows & columns,
  merge/split and Format Table. `_getMouseContext` now reports
  `EV_EMC_TABLE` for clicks in cells (also covers the cell-border
  hit-contexts) and `contextText` re-checks the position so stale
  context can't misroute the menu.
- **TOC context menu parity** — right-clicking a table of contents
  now offers "Update Table" (regenerates the TOC from the current
  headings) alongside "Table of Contents…" (Format dialog), matching
  Word's Update Field / Edit TOC pair. Right-click also selects the
  TOC under the pointer first, so both entries act on the clicked
  TOC even when the caret sits elsewhere in the document.
- **Field context menu** — right-clicking a field (page number,
  date/time, mail-merge, etc.) now opens a dedicated `ContextField`
  menu with "Update Field" (re-evaluates the field's value in place,
  like Word's F9), "Edit Field…" (reopens the Insert Field dialog
  and replaces the field with the chosen one) and the standard
  Cut/Copy/Paste block, instead of falling through to the plain text
  menu. A click anywhere on the field's rendered value is treated as
  a field hit — previously only the left half of the value resolved
  to `EV_EMC_FIELD`.
- **Text box context menu parity** — right-clicking a text box now
  offers "Format Text Box…" at the top of the menu (Word's Format
  Shape/Text Box entry) above Cut/Copy/Select/Delete. The
  positioned-object dialog accepts text boxes: invoked on a frame it
  presents a "Frame Properties" variant — the inapplicable "in line"
  wrap mode is hidden and the image-specific captions are relabelled —
  and writes the chosen size, wrap mode, position-to and title/alt
  text back to the frame strux, which round-trips through `.abwn`.
- **Image Properties dialog** — the image right-click menu now opens
  with "Image P&roperties…" (Word's Format Picture entry). For inline
  images it presents the shared image dialog in a new inline mode that
  collapses the wrapping/placement tab down to width/height with
  aspect-ratio lock, title and alternative text — so accessibility
  metadata can finally be edited, not just stored. The apply path
  selects the image object and writes size plus `title`/`alt`
  attributes through the normal span-format channel, which
  round-trips through `.abwn` save/load. Invoked while a positioned
  object is active it hands off to the existing full
  position/wrap/size dialog.
- **Positioned-object context menu parity** — right-clicking a
  floating/positioned image now selects the object under the pointer
  first, so the menu's entries resolve the clicked frame instead of a
  stale caret position (Save Image previously failed silently unless
  the object was already selected). The menu gains an "Image
  Properties…" entry next to the existing format entry — on a
  positioned object it opens the same full position/wrap/size/title/
  alt dialog — and the Cut/Copy/Delete Image items now state-gate on
  an active object instead of being unconditionally enabled.
- **Word-style popup menu icons** — `EV_UnixMenu::_createMenuItem`
  resolves each popup item's toolbar icon
  (`AP_CreateToolbarLabelSet` + `abi_stock_from_toolbar_id`) and sets
  it as the `GMenuItem` icon attribute, so `GtkPopoverMenu` renders
  an icon+text column.
- **Convert Text to Table** (`textToTable`) — splits the selection
  into rows at paragraph breaks and cells at the delimiter passed as
  call data (`tabs`/`commas`/`spaces`/`all`); with no call data it
  auto-detects (tabs, then commas, then spaces). The selection is
  replaced by a populated table inside a single user-atomic glob, so
  it is one undo step.
- **Markdown-style table autoformat** — typing a `+---+---`-style
  ruler line and pressing Enter replaces it with a real one-row
  table whose column widths are proportional to the dash runs
  (`FV_View::_autoFormatTableOnEnter`, hooked into
  `insertParagraphBreak`; capped at 64 columns / 512 chars, inactive
  during selection, frame or header/footer editing, and inside
  tables).
- **GTK4 context-menu parenting fix** — `runModalContextMenu` no
  longer re-parents an already-parented `GtkPopover` (silences a
  `gtk_widget_set_parent` CRITICAL).
- **Draw Table pencil mode** — a real Word-style pencil: Draw Table
  (Table Layout tab or the Insert ▸ Table popover row) toggles a
  crosshair mode where press+drag shows a live dashed blue
  rubber-band preview, and release either inserts a table sized to
  the dragged rectangle (roughly a column per inch, a row per half
  inch) or — when the stroke starts inside an existing cell — splits
  that cell along the dominant axis (drag mostly sideways → vertical
  split, mostly down → horizontal split). Escape exits the mode.
  Fixes along the way: the preview was painted in layout units as if
  they were device pixels (drawn thousands of pixels off-screen,
  `AP_UnixFrameImpl::_postDocDrawTableRect` now converts via
  `tduD`), the created table's dimensions mixed layout units with
  device DPI (now converted), in-table drags inserted nested tables
  instead of splitting (hit-test now uses `mapXYToPosition` +
  `getTableAtPos` at the drag origin instead of trusting the warped
  insertion point), and the menu item was greyed out when the caret
  was not in a table.
- **Popover menu rows are real click targets** — popover action rows
  (`_popoverEmButton`, `_popoverTbButton`, border-row helpers) now
  have padding and full-width expanding labels instead of shrinking
  to the ~15 px label text, so e.g. the popover's Draw Table row
  clicks reliably across the whole row.
- **Popover restack flood** — `xap_gtk_popover_new`'s delayed raise
  is now a one-shot instead of a repeating `XRaiseWindow` every
  120 ms; under a compositor the flood kept cancelling the surface's
  pending frame and the popover could stay invisible.
- **Window wider than the screen / maximize** — ribbon tab pages now
  live in horizontally-scrolling containers so the window's minimum
  width (~2043 px, driven by the Home tab) no longer exceeds a
  1920 px screen; the window maximizes correctly.
- **Slimmer ribbon buttons on small screens** — large ribbon buttons
  get two width tiers: a ~2/3-width tier (8-char wrapping captions)
  on the Review, Layout, View, References, File, Equation and Help
  tabs plus Home's Paste, and an extra-slim tier (20 px icons,
  7-char captions that can break inside long words) on the Insert
  and Table Layout tabs. The `ribbon-xslim` style now trims button
  padding on all sides and also matches `GtkMenuButton`, which the
  plain `button` selector never reached.
- **About dialog credits trimmed** — the generated "Documented by"
  section is gone; the dialog keeps authors, translators and the
  license tabs only.
- **Default measurement unit is centimetres** — new installs and
  fresh profiles now open with cm rulers and dialog fields instead
  of inches, matching the metric default most word processors ship.
  Users can still switch units per-document or globally in
  Preferences.

### Ubuntu Launchpad bug fixes

- **LP#921756 / LP#1712097** — `GR_Graphics::tlu()`/`tluD()`/`tduD()`
  SIGABRT: zoom=0 / resolution=0 division guarded (inf→UB on
  float→int cast).
- **LP#1620709** — `std::string::assign` crash in the hyperlink
  dialog: NULL `getHyperlink()`/`getHyperlinkTitle()` guarded.
- **LP#1564143** — `pixbufForByteBuf` crash: unset `GError` no longer
  dereferenced on `gdk_pixbuf_loader_write()` failure.
- **LP#1577612** — IM `retrieve`/`delete` surrounding callbacks: null
  view guard + clamped position.
- **LP#1204037** — `FV_UnixSelectionHandles` ctor SIGABRT: null
  view/frame impl guarded in `_ensureTextHandle`.
- **LP#1628717** — `pf_Fragments`/`repairDoc` crash: deleted fragments
  tracked and skipped; `_removeHdrFtr()` stops at body sections.
- **LP#1248011** — ABW serializer emitted a duplicate `props`
  attribute (unopenable files): merged into the existing attribute.
- **LP#234756** — `LC_PAPER`/`LC_MEASUREMENT` now selects the default
  page size (`nl_langinfo` paper metrics on glibc).
- **LP#1386253** — `AP_TopRuler::mousePress` SIGABRT: signed-overflow
  UB in the ruler code path fixed by audit.
- **LP#995887 / LP#1031137 / LP#941566 / LP#1094243** — black /
  too-bright rulers and dialogs: resolved by the GTK4 Cairo/CSS draw
  path; ruler foreground is explicitly black.
- **LP#1629135** — `gdk_window_ref_cairo_surface`/`_beginPaint` crash:
  resolved by the GTK4 render model.
- **LP#1603245** — `motion_notify_event` cast crash: event
  controllers replaced the signal.
- **LP#1279020** — theme-change crash: styling is CSS-based now.
- **LP#1485796** — cogl/clutter crash: GTK4 does not use cogl/clutter.
- **LP#926419** — invisible typed text on Wayland: resolved by the
  GTK4 draw path.
- **LP#1141885** — `.docx` file association: DOCX is built-in and the
  mimetype is registered.
- **Closed with feature removals** — LP#1711244, LP#673045, LP#673052,
  LP#674721, LP#295596, LP#388971 (collab/goffice components deleted).

### Debian bug fixes

- **#1008160** — libwv-1.2 buffer overflows: vendored `wv-1.2.9`
  carries the bounded-copy patches (see MS Word section).
- **#1018988** — DOCX header/footer tables/images/math dropped or
  flattened: full listener-state stack now used in those parts.
- **#1019109** — math listener swallowed content after failed
  OMML→MathML conversion: unwinds cleanly.
- **#896745** — font size by keyboard: unlisted sizes read from the
  combo entry.
- **#1010880** — stale zoom display: unlisted percentages appended so
  the combo always shows the real zoom.
- **#704629** — corrupted Finnish menu strings fixed
  (Save/Tools/Table/View/Cut/Copy/Paste/Print).
- **#845137** — crash opening files: upstream r33154 revert carried.
- **#740403** — PDF save producing `.abw.saved`: export verified.
- **#485090** — keyboard table-cell resize (Ctrl+Alt+arrows).
- **#568670** — cell-border drag no longer pushes cells off-page.
- **#672151** — side margins only where a border style exists.
- **#363656** — RTF TOC round-trip (`fldrslt` + `PTX_SectionTOC`).
- **#620769 / #620768** — bidi field direction + RTL-mirrored table
  columns.
- **#528679** — permission-denied open errors surface a message
  instead of a silent empty page.
- **#1062453** — dead abisource.com URLs → gitlab.gnome.org.
- **#740635** — ruler disappearance: resolved by the GTK4 redraw path.
- **#572798** — vector-text PDF output with native-resolution images.

### Crash, memory-safety and correctness fixes

- **Aligned text can no longer escape the text column** —
  right-aligning a paragraph whose laid-out width exceeds the column
  (for example a line still carrying the expansion a justify pass had
  given it) pushed the surplus off the left edge into the margin and
  pasteboard. The right/center anchors now measure from the actual
  text-area edge — which fixes right-aligned text sitting a border's
  thickness short of the right edge in bordered paragraphs — and a
  too-wide line clamps at the left boundary so the overflow extends
  right like Word instead of shifting the whole line off-page.
  Re-laying out a line under a non-justify alignment also now drops
  any leftover justification, and the last line of a justified
  paragraph no longer keeps the stretched spacing it was given while
  it was still a middle line.
- **Right-aligned paragraphs with tab stops no longer overflow the
  right margin** — two long-standing line-breaker defects could put
  far too much text on one line or inflate a tab into a multi-inch
  gap: while re-wrapping a right-aligned paragraph the tab-width
  calculation was applied to the wrong run (driving the width
  accumulator negative), and a backward layout pass could snap a tab
  to a stop on the wrong side of the text, blowing it up instead of
  collapsing it. List labels followed by a tab (numbered/bulleted
  items) hit the same overflow.
- **Uninitialised-memory fixes from the pre-release valgrind sweep** —
  the caret blink timer read an uninitialised duration when GTK
  settings are unavailable (headless), text measurement left trailing
  glyph-width entries uninitialised on its failure path, and the
  tab-leader renderer could read one width slot past the measured
  range. All three are fixed; the full unit suite now passes under
  valgrind with zero memory errors and zero definite leaks.
- **XPM image import hardened** — the XPM text loader dereferenced the
  buffer before checking its length (out-of-bounds read on malformed
  files) and leaked the parsed line strings on both failure and
  success paths; both are fixed, and `.xpm`/PNG/GIF/BMP/JPEG import now
  has regression coverage.
- **Annotation title/author edits refresh immediately** — changing an
  annotation's title or author updated the document but the layout kept
  its cached copies, so readers saw stale values until the next relayout.
  The layout cache is now refreshed as part of the edit.
- **Section-break crash after page-geometry changes fixed** — the
  column breaker kept a bare cached page pointer as its re-break
  restart anchor; once that page was deleted (a paper-size or
  orientation change, or any reflow that reaps empty pages), the next
  section operation dereferenced freed memory and crashed. Deleting a
  page now drops the anchor and the owning-section back-reference on
  every affected section — including ones the layout's section chain
  cannot reach — by notifying the owning section from the page's
  destructor. Caught by the popover-lifecycle drive clicking
  "Insert section break" after the margins/orientation/page-size
  popovers had re-broken the document.
- **"Borders and Shading" popover no longer collapses on small
  windows** — the border-style list is taller than the space below its
  button on short windows, and GTK retracts a popover whose presented
  surface comes in under its minimum height; the list now sits in a
  scrolled window with a capped height like the other long dropdowns.
- **Embeddable `AbiWidget` API audited and kept** — the `abi_widget_*`
  C API in `libabinova-4.0` that lets host applications embed an
  Abinova canvas now actually honours `abi_widget_new_with_file()`
  (the file argument was silently dropped), no longer leaks the
  frame/view listeners or a pre-loaded document when the widget is
  destroyed before being shown, and stops dereferencing a missing
  frame/view/document in a dozen entry points (`shadow_type`
  property, `get_mouse_pos`, `render_page_to_image`, `insert_table`,
  `get_selection`/`get_content` out-parameters, find/save helpers).
  The zoom signal also now reports the embedding widget's own frame
  rather than whichever window was last focussed.
- **EPUB import no longer leaks its temp directory** — every `.epub`
  import (and every EPUB clipboard paste) extracted all manifest items
  into a per-document folder under the system temp dir that was never
  deleted, accumulating files on disk forever; the importer now removes
  the whole tree when it finishes. EPUB export's "clear stale staging
  dir" step now actually removes stale trees left by interrupted
  exports instead of silently failing on the non-empty directory.
- **EPUB import no longer touches the disk at all** — chapters are
  parsed straight from the zip stream and images/stylesheets resolve
  to archive members on demand instead of the whole book being
  extracted to a temp directory first.
- **EPUB export no longer touches the disk either** — the exporter
  used to write all content documents, images and stylesheets to a
  temp directory and re-read them into the zip; they now stream
  straight into the package entries, so an export creates no staging
  files at all.
- **Paste path hardened** — pasting at the very end of a document or
  into an empty document could crash when no block layout existed yet
  at the insertion point; the cell-size adjustment is now guarded.
  The paste listener also no longer advances its insertion point when
  the document rejects an insert, so a failed insert no longer makes
  all following content land at the wrong offset, and unsupported
  structure types (e.g. margin notes, which the piece table cannot
  create) are skipped instead of being inserted blindly — their text
  still pastes as normal body text. Copying an image-only selection
  now uses the view that actually holds the selection rather than
  whichever window was last focussed, so image copies work correctly
  with multiple windows open.
- **Header/footer layout dispatch hardened** — piece-table
  notifications can reach a listener whose fmt handle for the
  changed strux is a section-level layout rather than a block
  (e.g. a fmt-mark inserted on a `SectionHdrFtr` strux while
  pasting header/footer content); `fl_DocListener::change` and the
  header/footer mirror functions now check the layout type instead
  of asserting and blindly casting, fixing a crash that aborted the
  whole edit.
- **Headless operation hardened** — the clipboard now serves
  same-process pastes from its fake clipboard when no display
  clipboard exists (previously headless copies silently produced
  nothing), frame-less views no longer dereference a missing frame
  while drawing, and the RTF importer no longer assumes a focussed
  frame exists when applying its no-lists-in-header/footer rule.
- **Page list bookkeeping unified** — the layout engine used to keep
  every page in two structures that had to be updated by hand in
  lockstep (a vector and a prev/next linked list); a missed update
  could desync page order.  Pages now keep no separate links at all —
  neighbours are derived from the vector — and new pages can be
  inserted in the middle of the document instead of only at the end.
- **New-page placement fixes** — the section-layout code that decides
  where a new column/page begins had three defects: the page-fit check
  ignored the incoming container's height (the fit term was computed
  before the height was known), the "does this page already have our
  columns" scan could run past the end of the page's column-leader
  list and crash, and the fallback that reformats the previous section
  could spin forever if it never produced a container — it now gives
  up after a bounded number of attempts and continues on the last
  available page.
- **Column-bump TOC handling** — the loop that pushes content down the
  columns while paginating tracked whether the container being laid
  out was "a table or a table of contents", but a copy-paste slip
  tested for a table twice. A TOC sitting at the top of a column
  could therefore be left as a stale pointer after the bump, risking
  duplicated or misplaced contents; the check now covers both.
- **Footnote/annotation page anchoring deduplicated** — the
  page-breaking code kept footnotes and comments on the same page as
  the text that references them via two near-identical ~70-line
  copies (one for text lines, one for tables that break across
  pages). Both now share a single helper, so the behavior can no
  longer drift between the two paths.
- **Forced page/column break detection hardened** — a line reported a
  forced break only when the break run happened to be its last or
  second-to-last run, so a break left deeper in the line (after run
  edits) was silently dropped, and a break ending the *previous* line
  could be misread as this line's. Break detection now scans every run
  on the line.
- **Section re-break loop instrumented and bounded** — when a section's
  tail can't be placed inside its column (oversized unbreakable
  content, footnote containers taller than the page, or a mid-pass
  restart request), the page-breaker retries with a now-documented
  escalation ladder: retry the failing page, then retry from the page
  before it, then evict footnote containers off over-full pages so
  body text can flow — and after a bounded number of attempts it gives
  up with a diagnostic message instead of risking a hang. Documents
  that paginated correctly before are unaffected.
- **Re-break stall detector kills the residual 99%-CPU spin** — the
  bounded loop above could still burn its full retry budget when a
  mid-pass restart request kept redirecting to the same overflowing
  page (reproduced by paragraph-border edits on multi-column documents
  with frames, where a single UI click could peg a core for tens of
  seconds). The breaker now fingerprints each overflow report and
  bails once the identical report recurs inside a short window, and
  `ABINOVA_BREAK_DEBUG=1` turns the previously debug-build-only
  re-break diagnostics on in production builds.
- **Crash fixes in paragraph-border drawing and document fill** —
  `fp_Line::canDrawBotBorder()` blindly downcast the next in-section
  container to a line and crashed when it was a table (and
  `canDrawTopBorder()`/`canDrawBotBorder()` could dereference a null
  block); both are now type- and null-guarded. Separately, the
  load-progress pump in `fl_DocListener::populateStrux()` iterated the
  GTK main context against the *focussed* frame even when the listener
  was filling a different frame's document — the nested event dispatch
  corrupted the new frame's statusbar and crashed a toolbar "New
  Document" click; the pump is now restricted to the frame that owns
  the layout being filled.
- **Empty-stack access hardening** — a C++ Core Guidelines
  bounds/lifetime audit found parser and piece-table paths that call
  `std::stack::top()`/`vector::back()` without checking the container
  is non-empty. The RTF paste-table handlers (`\abiendtable`,
  `\abiendcell`, `\abicellprops` in clipboard/paste streams without a
  matching `\abitableprops`), the `.abw` RDF-anchor end tag, the
  XHTML `</ol>`/`</ul>`/`</dl>` list-close handler, and the
  delete-span machinery's delayed-strux loops (unbalanced
  table/footnote/frame structures) all now bail out cleanly instead
  of invoking undefined behaviour.
- **MHTML import works again** — the rewritten `UT_MHTStream` parser
  was never opened, so every `.mht` file failed to import. The
  importer now opens the stream (rewinding the input and reading it
  defensively), so multipart archives import their HTML body and
  embedded images.
- **MHTML body decoding fixed** — part bodies are now decoded per
  their `Content-Transfer-Encoding` over the raw body bytes instead of
  being re-wrapped line-by-line: raw (`7bit`/`8bit`/`binary`) parts no
  longer lose their `\r\n` line endings (which corrupted embedded
  binaries), quoted-printable no longer reads past the buffer on a
  truncated `=X` escape at end-of-input, and base64 runs to end-of-body
  rather than per line. Parts ending at a delimiter without a blank
  line are handled too.
- **MHTML export produces valid multipart files** — saved `.mht`
  archives now use standard `Name: value` header syntax, put every
  part's `--boundary` delimiter on its own line, end with a proper
  `--boundary--` closing delimiter, and write an English RFC 2822
  `Date` with the real timezone offset. Exported `.mht` files are
  recognized as MHTML again on reimport (previously the Markdown
  sniffer claimed them), and `cid:` image references now match
  `Content-ID` regardless of `<>` brackets, whitespace or %-encoding,
  with a `Content-Location` fallback that accepts absolute-vs-relative
  URLs — so a save/reimport round-trip keeps embedded images.
- **MHTML import uses far less memory** — the importer no longer loads
  the whole archive into memory: it streams the input with a small
  read-ahead window, locates part bodies by scanning for delimiter
  lines, and records each body as a byte range into the input. The
  HTML part and images are then read and transfer-decoded lazily, only
  when actually referenced — embedded resources the document never
  uses are never decoded at all. Peak memory use on a 20 MB archive
  dropped by about a quarter.
- **MHTML import understands nested multiparts** — real-world `.mht`
  files produced by Outlook and Word nest `multipart/alternative`
  (and other `multipart/*` containers) inside the outer
  `multipart/related` wrapper; the importer used to treat such a
  container's whole body as one opaque blob, so the HTML document
  part inside it was never found and the file failed to import at
  all. The part walk now descends into nested containers, so these
  archives import their document and images correctly.
- **EPUB import hardened** — the importer now percent-decodes and
  normalizes rootfile paths and manifest hrefs (so OPF files at the
  archive root, `%20`-style names and `..`-relative chapters resolve),
  handles namespace-prefixed `container`/`package` documents and
  OPF 2.0/3.0 manifests, prefers the rootfile declared with the
  OEBPS media type, and skips missing manifest ids/files instead of
  aborting or crashing on them. Fixed crashes on missing rootfiles,
  absent manifest attributes and the shared zip-stream read position,
  plus several GsfInput/GsfOutput leaks.
- **EPUB import fidelity** — chapters now keep their images (imported
  as Abi data items with their declared media types), Dublin Core
  metadata (`dc:title`/`creator`/`language`/`date`/`subject`/etc.)
  lands in document properties, and the XHTML importer applies basic
  CSS: `<style>` blocks and `<link rel="stylesheet">` files are parsed
  for element/`.class`/`#id` selectors and combined with inline
  `style=` attributes in specificity order. Splicing chapters into the
  document no longer leaks the previous paragraph's formatting into
  the next one, and a chapter's opening paragraph keeps its own
  style/properties.
- **EPUB export correctness** — exported `.epub` files now pass
  `epubcheck` 5.2.1 cleanly: the OPF 3.0 package document carries
  `xml:lang`, `dcterms:modified` and a `urn:uuid:` identifier that the
  NCX `dtb:uid` matches verbatim, the navigation document is emitted as
  `nav.xhtml` with `properties="nav"` (unique nav ids), and the NCX
  reports the real TOC depth. Split-export filenames no longer derive
  from the internal `.part` scratch file, the first split chapter
  correctly maps to `index.xhtml`, stylesheets ship inside the package,
  and EPUB output emits XHTML5-legal markup (no `img@align`,
  `cellpadding`, or empty `rowspan`/`colspan`) with locale-independent
  CSS dimension formatting.
- **EPUB export fidelity** — chapter splitting is now configurable by
  heading level in the EPUB export options dialog (and via the
  `split-level` export property), the first document image is declared
  as the cover (`properties="cover-image"`, plus the EPUB 2
  `meta name="cover"` convention), and footnote/endnote references
  carry `epub:type="noteref"` links to `epub:type="footnote"` /
  `rearnote` aside sections. Note output in split chapters is no
  longer malformed: inline footnote/endnote sections used to close the
  containing paragraph early, which pushed note markup (and sometimes
  `</body>`) past the end of the document body; multi-paragraph notes
  now export in full.
- **EPUB/XHTML export emits strictly well-formed XML** — preserved
  space runs used to be written as the named entity `&nbsp;`, which is
  undefined in XML and made exported chapters containing them malformed
  for conforming parsers; XML-mode output now uses `&#160;` while
  HTML4 export keeps `&nbsp;`.
- **HTML/XHTML/EPUB export no longer drops computed field values** —
  fields whose results were never laid out (e.g. `.doc`-imported
  documents exported headlessly) used to serialize as empty spans.
  The exporter now runs the same null-graphics field-population pass
  the plain-text exporter already used, so dates, page/word/char
  counts, filenames and cross-reference results appear in the output.
- **EPUB import reconstructs real footnotes/endnotes** — an
  `<a epub:type="noteref">` pointing at an `epub:type="footnote"` /
  `rearnote` body (as written by Abinova's own export) is imported as a
  real note again instead of a dead "1" hyperlink plus a loose
  paragraph at the end of the chapter. A capture pass indexes each
  note body by id before the main XHTML parse, and the body is then
  replayed inside a real footnote/endnote strux at the reference.
- **Atomic file save** — `IE_Exp::writeFile` now exports to a
  `<name>.part` sibling and `rename()`s it over the target: a
  failed export, encryption failure or mid-write crash can no
  longer destroy the previous version on disk. Existing file
  permissions are preserved, file + directory `fsync`'d, temp
  files cleaned on every failure path; non-local (gvfs) targets
  keep direct writes.
- **Failed save no longer mutates document state** —
  `m_lastSavedAsType` is restored when `writeFile` fails (a
  rejected Save As used to silently switch the format of the next
  plain Save), and the save-dialog password is rolled back so a
  failed save can't change the document's encryption state.
- **Dialogs actually centre on their parent on X11** — the manual
  GTK4 centering ran on "realize" before the window had a size and
  never re-ran, so dialogs landed parent-centre-top-left (right and
  below centre). It now centres on "map" and once more from an idle
  after the size settles; the frame-less `abiRunModalDialog` path
  gets the same hook.
- **Password env var renamed** — `ABIWORD_PASSWORD` is now
  `ABINOVA_PASSWORD` for headless encrypted conversions (both ODF
  and `.abwn`).
- **Split Table crash fixed** — the command deleted the original
  table rows and re-inserted them as a new table, but tracked
  positions via `getPoint()` values that went stale mid-edit; it
  now tracks strux handles so the new table gets a valid layout.
- **Undo after word count no longer crashes** — `countWords`
  iterated page pointers that could belong to a torn-down layout.
- **`isInTable` handles strux-boundary caret positions** —
  whole-cell selections land the caret on table/cell strux
  boundaries; the check now resolves those positions so the
  Table Layout tab (and Merge Cells) stays reachable mid-selection.
- **Cell property writes go through `setCellFormat`** — calling
  `changeStruxFmt` with a properties vector on a cell strux could
  crash relayout; cell props now use the dedicated path.
- **Repeat-header/split-table state balanced** — `table-wait-index`
  was left bumped after the operation; `_restoreCellParams`
  restores it so subsequent table commands behave.
- **Crash diagnostics** — `catchSignals` now dumps a backtrace to
  stderr on fatal signals.
- **Canvas blanking fixed when selecting a transformed object** —
  `GR_CairoGraphics::getCairo()` implicitly calls `beginPaint()` when
  no paint is running; calling it from `draw()`/`drawHandles()`
  during the frame-edit redraw path (which runs outside a paint
  cycle) left the paint/group stack unbalanced and blanked the whole
  canvas on the next paint. Both call sites now only take the cairo
  context when `getPaintCount() > 0`.
- **Frame-layout teardown use-after-free fixed** —
  `~fl_FrameLayout` queries `getDocLayout()->getView()
  ->getFrameEdit()`, but `IE_Exp_Cairo::_writeDocument` (and similar
  teardowns) delete the `FV_View` before the layout — reading
  `FV_FrameEdit::m_pFrameLayout` off the freed view (caught by
  valgrind, surfaced as `munmap_chunk` on exit). `~FV_View` now
  calls `m_pLayout->setView(nullptr)` first, which also clears the
  stale `fp_Page::m_pView` pointers used by `expandDamageRect`.
- **Ribbon startup/teardown fixes** — the style-gallery nav buttons
  could be allocated below their CSS padding when the ribbon was
  squeezed at startup ("attempt to allocate GtkImage with width
  -19"); a `ribbon-nav` class with zero horizontal padding keeps
  the icon's allocation non-negative. `GtkNotebook` also emits
  `switch-page` while being disposed during window teardown —
  `AP_UnixRibbon::refresh()` then ran `getCurrentView()` on a
  frame whose view list was already gone; it is now guarded by
  `gtk_widget_in_destruction()`.
- **Ribbon/help audit fixes** — `cmdParaBorder` pushed `.c_str()`
  pointers of loop-scope `std::string`s into the property vector
  (dangling reads in `changeStruxFmt`, worked only via SSO luck);
  the deferred `gtk_paned_set_position` idle callback held a raw
  `this` (UAF if the frame closed before the idle ran — now a heap
  cell + weak ref on the paned widget); the help window's
  `_runSearch` leaked an anonymous tag per keystroke and rescanned
  ~220 files live (named-tag reuse + ~200 ms debounce); `bodyOnly()`
  now strips every head/script/style block instead of the first;
  copy operations deleted on `XAP_UnixHelpWindow` and
  `AP_UnixStylesPane` (both own resources and connect `this` to
  signals — a copy would double-free).
- **Click/drag selection offset** — clicks and drag-selections landed
  ~7 text rows below the pointer: `gdk_event_get_position()` returns
  *surface*-relative coordinates under GTK4, offset from the drawing
  area by the header bar + ribbon + rulers (~157 px). `EV_UnixMouse`
  now takes the gesture callbacks' widget-relative `x,y` for press,
  release and motion; the scroll controller's position is translated
  with `gtk_widget_compute_point`. `warpInsPtToXY` also refreshes the
  caret coords immediately after `_setPoint`.
- **Vertical scroll jumps at page changes** — the wheel step shrank
  from a fixed 60 px to 36 px per notch; `GDK_SCROLL_SMOOTH` deltas
  (touchpads) now scroll proportionally with fractional-notch
  accumulation instead of collapsing each event to a full step; and
  `vScrollChanged` coalesces pending scroll targets instead of
  dropping them, so rapid fine-grained scrolling no longer loses
  distance or snaps late. Wheel and smooth-scroll moves now also
  **glide**: a `GdkFrameClock` tick eases the view offset toward the
  target (~18 %/frame ease-out) and retargets a running animation on
  each new notch, with an instant fallback when the canvas is not
  realized — no more visible jumps at page transitions.
- **Quicker mouse-wheel scrolling** — one wheel notch now scrolls
  ~4 text lines (Word's default is ~3), roughly double the old fixed
  36 px. The step is derived from the height of the line at the
  caret, so it tracks the current font size and zoom, and the
  smooth-scroll delta path and the discrete wheel-button path share
  it so a notch means the same distance on wheel, touchpad and
  Shift-modified scrolling. Fractional touchpad deltas still
  accumulate sub-notch and page boundaries still clamp; the eased
  glide quickened from 18 % to 30 % of the remaining distance per
  frame so the longer jumps settle without lag or overshoot.
- **Project URLs and About** — "Check for Updates" and "Report a
  Bug" point at `github.com/janos-szenfner/Abinova` instead of the
  old GNOME GitLab project; the About dialog lists Janos Szenfner
  and links the fork's repository.
- **Screenshot via the XDG portal** — Insert ▸ Screenshot now uses
  the `org.freedesktop.portal.Screenshot` interface (GNOME/KDE,
  Wayland and X11), keeps `gnome-screenshot` as fallback, and hides
  the button when no capture mechanism exists.
- **Check for Updates robustness** — the GitHub request moved to
  HTTP/1.0 (a chunked 1.1 response could split `tag_name` across
  chunk boundaries), version-tag digits saturate instead of
  overflowing, a missing GLib TLS backend (glib-networking) is
  detected up front, and the failure dialog now names the cause.
- **Same-application clipboard deadlock** — `gdk_clipboard_read_async`
  deadlocked when Abinova itself owned the clipboard (the async read
  calls back into our own `AbiContentProvider` on the main thread and
  wedges on a GLib mutex). `XAP_UnixClipboard::getData`/`getTextData`
  now detect a locally-owned clipboard (`gdk_clipboard_is_local`) and
  read the internal fake clipboard synchronously; the async path is
  only used for foreign owners. Fixed every paste path (Paste, Keep
  Text Only, Paste Special) and made same-app paste faster.
- **Insert → Symbol SIGFPE** — division by a 0×0 drawing-area
  allocation guarded; natural size used before realization.
- **Menubar/toolbar activation crash** — `GMenu` rebuild deferred to
  an idle instead of mutating the live model under an open popover.
- **Menu pointer-motion crash** — models rebuilt and swapped
  atomically instead of mutated under `GtkPopoverMenu`.
- **Replace dialog** — GTK3 stock id rendered literally; real label
  driven from the string set.
- **Stylist dialog** — literal `gtk-ok`/`gtk-apply` → localized
  labels.
- **Border & Shading crash** — stale `.ui` signal handler removed
  (unresolvable handlers are fatal in GTK4).
- **Word Count close killed the app** — auto-update timer stopped via
  `destroy()`.
- **Go To / Page Setup spin crashes** — spin buttons treated as
  `GtkEditable`, not `GtkEntry`.
- **Insert Table / table picker** — popover unparented at dispose.
- **Clip Art use-after-free** — `fill_store` idle cancelled on
  destruction.
- **Key-binding table out-of-bounds** — `EV_EVK_ToNumber` yields up
  to 0xffff but `m_pebChar->m_peb[256][4]` was indexed by it guarded
  only by a `UT_ASSERT` (compiled out in release); any keysym ≥ 256
  was an out-of-bounds read/write. `setBinding`/`removeBinding` now
  apply the same 65280-offset quick fix as `getBinding` and bail on
  out-of-range values.
- **Menu-layout table out-of-bounds** — `EV_Menu_Layout::
  setLayoutItem`/`getLayoutItem` indexed `m_layoutTable` guarded only
  by `UT_ASSERT`; now return `false`/`nullptr` out of range.
- **Table column/row access out-of-bounds** —
  `fp_TableContainer::getNthCol`/`getNthRow` indexed member vectors
  guarded only by `UT_ASSERT`; now return `nullptr` out of range.
- **`GR_Graphics::endDoubleBuffering`/`resumeDrawing` UB** — called
  `std::stack::top()` on a possibly empty stack; now bail early.
- **Tab-position buffer overflow** — `fl_BlockLayout` copied a tab
  position string into `char[32]` guarded only by `UT_ASSERT`; now
  clamped.
- **Signed-shift UB** — `1 << bitdex` for bitdex up to 31 shifted a
  signed int into the sign bit; now `1U << bitdex`.
- **`getLastItem` on empty vector** — `UT_GenericVector::getLastItem`
  indexed `m_pEntries[-1]` when empty (assert-only guard); now
  returns `T()` like `getFirstItem`.
- **`.abw` mime-type misclassification** — `strcmp(*attr,"image/svg")`
  without `== 0` made the SVG branch true for every other mime type,
  so `application/mathml+xml` and the generic embed fallback were
  unreachable.
- **Null `pAP` dereference in ODF export** —
  `ODe_AbiDocListener::_openAnnotation`/`_endAnnotation` and
  `ODe_Main_Listener` dereferenced a `nullptr` `pAP`/`pValue` after
  a failed `getAttrProp`/`getAttribute` when assertions compiled out.
- **Null `pAP` dereference in HTML export** —
  `ie_exp_HTML_Listener` TOC heading-style lookup.
- **Uninitialized members** — `s_LaTeX_Listener` (~20 members),
  `XAP_Dialog_Insert_Symbol`, `SpellChecker`, `XAP_Prefs`,
  `XAP_EncodingManager`, `XAP_UnixDialog_PluginManager` now
  initialize all members in their constructors.
- **`FV_View::m_pParentData` shadowed `AV_View::m_pParentData`** —
  two storage slots initialized to the same value; the duplicate is
  removed and the inherited member used.
- **`genImageFromRectangle` texture cast crash** — `GskRenderer`
  rasterization path with `GDK_IS_TEXTURE` guard (drags, image cache,
  ODF thumbnails).
- **`fillRect` null style-context** — `GTK_IS_STYLE_CONTEXT` critical
  guarded.
- **Ruler startup paint** — repaint queued on `map`/`resize`;
  `m_xScrollOffset` synced from the view at draw time; bands repaint
  on `AV_CHG_WINDOWSIZE`.
- **Invisible rulers (custom-widget draw)** — `drawImmediate` wrapped
  in `beginFrame`/`endFrame` so the backing surface blits to screen.
- **`abi_widget` dispose** — now chains to parent so child widgets
  unparent.
- **GTK3 remnant properties removed from dialogs** — `border-width`
  on `GtkGrid` (Lists ×2, Columns, Font Chooser) and `xpad`/`ypad` on
  `GtkLabel` (Paragraph, Styles, HTML Options) replaced with GTK4
  margin properties.
- **`clicked` on `GtkCheckButton`** — Columns "line between" now
  connects `toggled`; `GTK_BUTTON()` casts on radio check-buttons in
  Lists replaced with `gtk_check_button_*` API.
- **Dialog windows no longer map before parenting** — toplevel
  `visible` removed from 25 `.ui` files (builder mapped the window
  during construction); early `gtk_widget_show`/`set_visible` calls
  removed or moved after `gtk_window_set_transient_for` (Find/Replace,
  Word Count, Spell, Insert Hyperlink, Lists, Font Chooser, Columns,
  Paragraph, Go To, Insert Symbol). The "GtkDialog mapped without a
  transient parent" warnings are gone.
- **`accessible-role` guarded** — `abiSetupModelessDialog` only sets
  the role when none was assigned yet, matching `abiRunModalDialog`.
- **Menu model swap made safe** — a deferred rebuild now replaces the
  bound `GtkPopoverMenuBar`/`GtkPopoverMenu` widget instead of
  mutating its live model while a popover is realized; GTK4's stale
  internal `opened_submenu` pointer no longer emits
  `gtk_widget_get_mapped`/`unset_state_flags` criticals on activation.
- **Preview Cairo double-free** — preview draw callbacks reset the
  graphics object's Cairo to `nullptr` after drawing and the
  destructor no longer destroys a borrowed GTK draw-callback context
  (fixes the `cairo_destroy` assertion when closing dialogs such as
  Bullets & Numbering).
- **Go To teardown criticals** — spin-button pointers cleared before
  window destruction and `updatePosition` guards them; the notebook's
  `switch-page` during teardown no longer signals dead widgets.
- **Keyboard accelerators restored window-wide** — a toplevel
  `GtkEventControllerKey` feeds unhandled keys to the EV keyboard
  layer when focus is on a non-canvas widget, so Ctrl+F/Ctrl+G/etc.
  work regardless of focus (canvas focus still wins, no double
  handling).
- **Fontconfig noise silenced for dev runs** — the bundled font
  directory/config are only registered when they exist on disk.
- **Ruler font color** — detached donor style contexts return white in
  GTK4; `init3dColors` queries the real widget and the ruler forces
  black on its fixed light background.
- **Symbol table sort order** — `viewClassicUI`/`viewRibbonUI` kept in
  alphabetical order in the binary-searched edit-method table (a
  mis-sort crashed startup and broke neighbour lookups).
- **Missing-null guards** — `EV_UnixMenu::_buildItems` skips items
  with no action/label instead of dereferencing null.
- **`UT_StringPtrMap` purge allocator mismatch** — `freeData()`
  (`g_free`) for `g_strdup`'d values; `static_assert` blocks `void*`
  misuse at compile time.
- **vScroll/ZoomUpdate idle-source UAFs** — per-instance flags +
  tracked sources with destroy-notify cleanup.
- **Selection handles** — `FvTextHandle` reimplemented for GTK4 as
  overlay teardrop widgets driven by `GtkGestureDrag`, weak-ref'd.
- **Dialog close handling** — all modeless dialogs migrated to
  `close-request` (`destroy`/`delete-event` removed in GTK4) so
  cleanup runs on X-button close.
- **IM context lifetime** — all `m_imContext` uses guarded;
  `gtk_im_context_set_surrounding_with_selection` replaces the
  deprecated call.
- **`GtkCheckButton` API split** — all `GTK_TOGGLE_BUTTON` casts and
  `clicked` handlers on check buttons/radios converted
  (`toggled` + active-state guards) across ~20 dialogs.
- **`.ui` files** — all 43 converted to GTK4 builder syntax; dead
  properties, removed widget classes, and unresolvable signal
  handlers stripped; buttons restored (orphaned `action_area`
  children); `use-underline` mnemonics added.
- **Transient parents** — `abiRunModalDialog` falls back to the
  last-focused frame so dialogs no longer map parentless.
- **Accessible role** — only applied when unset (immutable in GTK4).
- **Keyboard focus** — document area `focusable` + grab on
  button-press (GTK4 doesn't auto-focus).
- **File dialogs** — double-click/Enter accept via gesture + key
  controllers (`file-activated` removed in GTK4).
- **Combo parent walk** — `gtk_widget_get_ancestor` replaces
  `get_parent` for GTK4's internal layout.
- **`gtk_widget_translate_coordinates` NULL-native** — startup crash
  guarded.
- **Drag-out temp-file symlink risk** — `g_file_open_tmp()` with
  O_EXCL/0600 replaces predictable `/tmp` names.
- **`m_szTmpFile` free** — `g_free` unconditionally (was `delete[]`
  and existence-gated).
- **`restoreRectangle`** — NULL check moved before dereference +
  save-vector bounds checks.
- **Memory-leak sweep** — `gtk_tree_model_get` strings, `GDir`,
  `GtkTreeModel`/`ListStore` refs, `GsfOutputMemory`, builder refs and
  preview resources freed on all paths repo-wide.
- **Bounds/UB sweep** — OOB keyval index, unremapped list-format
  index, `propBuffer[-1]`/`Rtbl[revId-1]` reads, post-scope `pMarker`
  deref, `pBMax`/`pAP`/`pBL` null derefs, past-end `pf_Frag` iterator,
  `end()` deref, unchecked second file open, `throw;` with no active
  exception, unterminated `strncpy`, `||`-for-`&&` dead branches,
  `unsigned*-1` tricks — all fixed repo-wide.
- **Zero definite leaks, zero errors** under valgrind memcheck on the
  DOCX import/export and EPUB import/export conversion paths.
- **Performance** — 7.8 MB / 40 000-paragraph document ↔ DOCX
  round-trips in ~5 s.
- **Insert → Bookmark / modeless-dialog crash** — response and close
  handlers in 8 dialogs (Lists, Replace, Stylist, Mail Merge,
  Merge/Split Cells, Format TOC, Insert Symbol) called
  `abiDestroyWidget` directly, bypassing `destroy()`/`modeless_cleanup()`;
  the dialog stayed registered with a dangling `m_windowMain` and the
  next focus notification cast freed memory. Close paths now run full
  `destroy()` cleanup for registered (modeless) dialogs.
- **`.ui` dialogs had no action buttons** — a plain `<child>` on a
  `GtkDialog` in GTK4 replaces the internal vbox holding the content
  AND action areas, so `gtk_dialog_add_button()` appended to an
  orphaned widget. A central fixup in `newDialogBuilder`/
  `newDialogBuilderFromResource` reparents the `.ui` child into the
  content area and rebuilds the vbox → buttons render again on every
  `.ui`-built dialog (Page Setup, Lists, Format TOC, …).
- **Ribbon mode** — buttons now carry the classic toolbar icons
  (method-name → icon map); the classic menubar and toolbars are
  hidden while the ribbon is active; the menubar's deferred model
  swap preserves widget visibility so it no longer reappears.
- **`GtkAboutDialog` invalid cast** — it is a `GtkWindow`, not a
  `GtkDialog`, in GTK4; presented directly instead of through
  `abiRunModalDialog`.
- **Preferences markup** — `localizeButtonMarkup` now locates the
  label recursively; `<b>Auto Save</b>` no longer renders literally.
- **Print "selected printer (null) could not be found"** — the code
  passed `GTK_PRINT_SETTINGS_PRINTER` (the literal string `"printer"`)
  as a printer name; GTK now picks the default printer when none is
  chosen.
- **Font combo `GtkExpression` use-after-free** —
  `gtk_drop_down_new`/`gtk_string_sorter_new` take ownership
  (`transfer-ownership="full"`); the explicit `gtk_expression_unref`
  left a dangling pointer (assertions + wrong filtering).
- **Open File dialog layout** — a stray `vexpand` inflated the
  file-type row into an ~85 px empty band; folder seeding moved after
  the modal setup so `set_current_folder` no longer cancels an
  in-flight enumeration ("Operation was cancelled" banner).
- **DOCX `w:lang` precedence** — `w:bidi` (complex-script) no longer
  overrides `w:val`; English docs declared with `bidi="ar-SA"` no
  longer import as Arabic.
- **DOCX `w:type` section-break off-by-one** — OOXML `w:type`
  describes how the section the `sectPr` *ends* relates to the
  previous section, but the importer applied it to the *next*
  section. `continuous` sections now flow on the same page — the
  2-page CV that opened as 4 pages now opens correctly.
- **Clip Art** — falls back to the source-tree `user/wp/clipart` when
  the installed `<libdir>/clipart` doesn't exist, so it works from
  the build tree.
- **Insert Symbol showed an empty grid** — the drawing-area draw
  callbacks never ran `drawImmediate` inside a `beginFrame`/`endFrame`
  pair, so painting landed on the backing surface but was never
  composited to screen; symbol clicks also painted without
  invalidating either drawing area. Both callbacks now wrap the paint
  in a frame and a `_queueDraws()` helper invalidates both areas after
  click/key/font/scroll updates.
- **Frame-close use-after-free fixed** — `EV_UnixMenu::_wd::s_onActivate`
  (and `s_onChangeState`) called `refreshMenu()` on the menu after
  `menuEvent()` returned, but actions like File → Close delete the
  frame — and with it the menu object itself. The handlers now check
  `XAP_App::findFrame()` before touching the menu again.
- **`abi_font_combo_dispose` double-free fixed** — `self->filter` was
  handed to `gtk_filter_list_model_new()` and `self->sel` to
  `gtk_list_view_new()`, both `(transfer full)`: the model/listview
  own them, so the extra `g_clear_object` calls unref'd objects that
  had already been finalized by widget teardown. The dispose path now
  silences callbacks via `updating`, disconnects the selection-model
  notify handler first, and only releases the objects the combo
  actually owns.
- **Ribbon teardown hardening** — toolbar-item `ctx->widget` pointers
  are now weak references (auto-null on widget finalize), the ribbon
  destructor detaches ctx-bound signal handlers on still-live widgets,
  and `AP_UnixRibbon::refresh()` bails once the frame is unregistered
  (which happens before the widget tree comes down) — previously a
  `switch-page` emitted mid-teardown walked dead widget pointers.
- **Ribbon group-container leak fixed** — `AP_UnixRibbon::createWidget()`
  created every group's `frame`/`grid` (and `rowBox` for row-major
  groups) up front, but groups whose items all failed to materialize
  were never packed and row-major groups never used their `grid`; the
  floating widgets leaked (found by the LSan-instrumented suite). The
  unused containers are now released on both paths.
- **`.abwn` export heap-buffer-overflow fixed** — the data-item writer
  passed a raw `UT_ByteBuf` payload to an unchecked C-string write,
  but the buffer is not NUL-terminated: a base64 blob that exactly
  fills a 1024-byte chunk (e.g. a 766-byte embedded PNG) read one byte
  past the allocation, and an empty data item passed `nullptr` to
  `strlen`. The payload is now terminated before the write (found by
  the ASan-instrumented suite).
- **Builtin-styles dangling pointer fixed** —
  `pt_PieceTable::_loadBuiltinStyles` saved the `const char*` from
  `findNearestFont()` and then called `findNearestFont()` again; the
  API returns a pointer into a shared static buffer, so the saved
  family name was overwritten/freed before use (valgrind: 108 invalid
  reads). The family is now copied before the second lookup.
- **ODF exporter uninitialized state fixed** —
  `ODe_Text_Listener`'s second constructor never initialized
  `m_bAfter`, and the delayed master-page/page-break/column-break
  flags were only conditionally assigned yet unconditionally read in
  `_openParagraphDelayed()` (valgrind: conditional jumps on
  uninitialized values). Both constructors fully initialize and each
  paragraph now resets the delayed state.
- **Autosave rewritten end-to-end** — recovery copies are written to
  a central `autosave/` directory under the user config dir instead
  of beside the document (which could never work for unsaved
  documents and left `.bak~` files in user folders); file names are
  `<basename>-<uri-hash>.bak~` / `Untitled-<n>.bak~` so same-named
  documents in different folders no longer collide; writes go through
  a `.part` file renamed into place so a crash mid-write cannot leave
  a truncated backup; a `.info` sidecar records the original URI and
  timestamp; startup scans the directory and opens each leftover
  copy in its own window with the original filename restored and the
  document marked dirty; a summary message box reports how many
  documents were recovered.
- **Stale backups clean themselves up** — a successful regular save
  drops the pending recovery copy at the next autosave tick and a
  clean window close removes it immediately, so the recovery
  directory only ever holds files that represent actual unsaved work.
- **Autosave timer lifecycle fixed** — `setAutoSaveFile` /
  `setAutoSaveFilePeriod` now manage one persistent periodic timer
  (stale timer ids are reaped, disabling stops it, period changes
  restart it) instead of the previous ad-hoc create/cancel code
  (Bug 9329 still honoured).
- **Autosave no longer exports mid-mutation** — the old timer
  callback logged "no backup made" when the piece table was changing
  and then exported anyway; the tick now defers to the next period.
- **Backup filetype pinned to `.abwn`** — the recovery copy no longer
  relies on a hardcoded integer filetype index.
- **Crash recovery now survives heap-corruption crashes** — the Unix
  signal handler used to serialize recovery files in the crashing
  process, which deadlocked on the malloc lock exactly when the crash
  was heap corruption. On `SIGSEGV`/`SIGBUS`/`SIGILL`/`SIGQUIT`/`SIGFPE`
  the handler now `fork()`s and serializes `.saved` files in the child
  (bounded by a watchdog alarm); the parent waits briefly, then dies
  with the original signal so core dumps and the reported exit status
  still reflect the real fault. A recovery file is now written even
  when the fault happens inside `malloc` itself. A crash mid-autosave
  no longer suppresses the recovery write, and a document caught
  mid-edit keeps its last consistent backup instead of writing a
  corrupt snapshot.
- **Crash-time recovery on Windows** — the MinGW build previously
  tried to serialize recovery files inside the crashing process,
  which can deadlock on a heap lock held by the faulting thread, and
  hardware faults bypass the CRT `signal()` hooks entirely once a
  top-level filter exists. Windows now installs a
  `SetUnhandledExceptionFilter` handler that respawns `abinova.exe`
  in a hidden `--abinova-crash-recover` mode: the clean child
  promotes each periodic-autosave checkpoint in the recovery
  directory to the `.saved` name (carrying the `.info` sidecar along
  so startup recovery restores the original filename) and writes an
  `abinova-crash-<pid>.dmp` minidump of the still-alive parent via a
  delay-loaded `dbghelp.dll`. The crashed process itself only builds
  a command line, spawns the helper, and waits a bounded 15 s before
  exiting with the real exception code, so WER still records the
  crash. Windows has no `fork()`, so recovery content is the last
  autosave checkpoint rather than a fresh in-memory snapshot.
- **Recovery-directory scan hardened** — startup recovery now only
  auto-opens entries carrying a suffix the autosave machinery writes
  (`.saved`, `.abw.saved`, or the configured autosave extension);
  unrelated files dropped into the autosave directory are ignored.
  Candidates must be regular files, so a planted FIFO or device can no
  longer block startup on `open()`. A recovery `.info` sidecar's stored
  filename is only adopted when it names a local file, so a crafted
  sidecar cannot redirect the recovered document's next Save to a
  remote share. Malformed recovery files are still left in place for
  inspection instead of being deleted.
- **`LANG` no longer mutated during startup** — the Unix encoding
  manager used to temporarily rewrite the process-wide `LANG`
  environment variable while deriving the legacy non-Unicode encoding
  name. The probe that needed the mutation is long gone, so the
  setenv/restore pair has been removed; `LANG` is never touched.
- **Static-analysis sweep (GCC `-fanalyzer`, full tree)** — the whole
  codebase was rebuilt under the GCC static analyzer and every
  high-signal finding triaged and fixed:
  - `XAP_Dialog_Modeless::BuildWindowName` wrote `name[width]` one byte
    past its 100-byte stack buffer when the window title filled the
    buffer (CWE-121 out-of-bounds write).
  - `EV_Toolbar_Label`'s bidi conversion path could leak one buffer on
    a partial allocation failure and read `fbdStr[0]` uninitialized;
    the pair is now `std::unique_ptr`-managed and guarded.
  - `EV_UnixToolbar::refreshToolbar`/`repopulateStyles` dereferenced
    `getNthItem()` results behind `UT_ASSERT` (a no-op in release
    builds) — now real NULL guards.
  - `UT_CRC32::Fill` dead-code cleanup — the `q &&` NULL check implied
    `new` could return NULL and the two word-at-a-time loops could
    never run (n was always 0); removed.
  - `XAP_Log` crashed on startup when the log `fopen` failed —
    `fprintf(NULL)`; constructor and `log()` now guard.
  - `XAP_FakeClipboard::addData` leaked the new `_ClipboardItem` when
    `addItem` failed.
  - `fl_HdrFtrSectionLayout::~` freed each `_PageHdrFtrShadowPair`'s
    shadow but never the pair itself — one heap leak per attached
    page on teardown.
  - `FV_View::insertHeaderFooter` dereferenced `getCurrentPage()`,
    `pDocL` and `pBL` unguarded (pre-layout NULLs).
  - `UT_GenericStringMap::insert` dereferenced `find_slot`'s NULL
    return on an empty table (m_nSlots == 0) — now grows and retries.
  - `px_ChangeHistory` dereferenced `getNthItem` results on three undo
    adjustment paths (out-of-range → NULL).
  - `AP_UnixRuler` gesture handlers dereferenced `dynamic_cast` results
    behind `UT_ASSERT` (three sites).
  - `IE_Exp` dereferenced `getNthItem`/`snifferForFileType` results on
    two paths; `IE_ImpGraphic` and `IE_Imp_TableHelper` on three more.
  - `fp_ShadowContainer`, `fp_AnnotationRun`, `fp_RDFAnchorRun`,
    `fp_EmbedRun` draw paths now early-return when `_getView()` /
    `getView()` is NULL instead of dereferencing it.
  - `fp_VerticalContainer` offset walks now NULL-check
    `getCorrectBrokenTOC`/`getMasterTable` and stop on a NULL container
    instead of calling `pCon->getContainer()` on NULL.
  - `AP_UnixDialog_Styles` guarded `enumStyles` output and per-item
    NULLs; `OXMLi_ListenerState_Image::charData` moved its NULL check
    ahead of the first dereference; `ODe_Table_Listener`,
    `ODi_ElementStack`, `UT_Timer::findTimer`, `XAP_Frame` message-box
    creation, `XAP_ResourceManager::write_xml`, `EV_UnixToolbar`
    widget-vector lookups, `XAP_UnixFrameImpl::_rebuildToolbar`,
    `FV_Selection` cell ranges and `fl_DocLayout` page numbering all
    gained real NULL guards in place of assert-only checks.
  - Verified: 1129 unit tests pass, `make check` green, Valgrind
    reports **0 errors and 0 definite leaks** on the full suite.
- **Piece-table fragment/undo corruption audit** — the fragment
  red-black tree (`pf_Fragments`) and the undo path got a targeted
  hardening pass against the "mystery corruption" bug class:
  - `pf_Fragments::erase()` never cleared `pf_Frag::m_pMyNode` — an
    unlinked fragment kept pointing at a node that was either freed
    or reassigned to the successor's fragment, so `getPos()`
    reported another fragment's position and a second
    `unlinkFrag()` could erase an innocent neighbour's node. The
    back-pointer is now invalidated on erase.
  - `appendFrag()` computed `find(sizeDocument()-1)`, which
    underflows to `find(UINT_MAX)` when the tree holds only
    zero-length fragments — an invalid iterator feeding
    `insertRight` could install a new fragment as the tree root.
    The in-order tail is now used directly.
  - `getFirst()`/`getLast()` used `find(0)`/`find(sizeDocument()-1)`
    — position-based lookups that silently skip zero-length
    fragments. Both now use the true in-order head/tail, with
    `getLast()` stepping back over a trailing EndOfDoc marker so
    callers keep their original "last content fragment" contract.
  - `findFirstFragBeforePos` guards the empty-tree / zero-size
    document cases instead of underflowing position math.
  - The undo span loop cached a `pf_Frag*` across `_deleteSpan()`
    calls that can free it or coalesce its neighbours — a
    use-after-free on the next iteration; positions/iterators are
    now recomputed after each mutation.
  - Undo format-mark paths dereferenced `getPrev()` without a NULL
    check; neighbour-traversal sites in `pt_PT_Append`,
    `pt_PT_DeleteSpan`, `pt_PT_DeleteStrux`, `pt_PT_InsertSpan`
    (including an `else if` reachable when `getPrev()` is NULL) and
    `pt_PT_InsertStrux` (section-frame position math) all gained
    guards.
  - New regression tests in `pf_Fragments.t.cpp` (44 assertions —
    the file previously held only `#if 0`-disabled stubs) cover
    empty-tree invariants, ordering/positions, the zero-length
    underflow, node invalidation on unlink, double unlink no-ops,
    head/tail unlinks and the PTS_Editing EOD transition; all pass
    with zero valgrind errors/leaks.
  - `m_embeddedStrux` paired begin/end note strux pointers but the
    deletion side only erased entries matching `beginNote` — deleting
    an `EndFootnote`/`EndEndnote`/`EndAnnotation` strux (or any note
    strux via `deleteStruxNoUpdate`/`deleteFragNoUpdate`) left a
    dangling pointer later dereferenced by `isInsideFootnote()` and
    `_checkSkipFootnote()`. A new `_removeFromEmbeddedStruxList()`
    helper drops every pair referencing the frag and is called from
    all three deletion paths before unlink+free.
  - Unchecked position lookups fixed: `deleteFmtMark()` dereferenced
    the result of `getMutFragFromPosition()` unconditionally;
    `_checkSkipFootnote()` and three `_realDeleteSpan()`/revision
    sites dereferenced `getFragFromPosition()` results that can be
    NULL; `fl_BlockLayout::getLength()` did the same for the
    preceding fragment; `getBounds()` no longer dereferences a NULL
    tail on an empty fragment tree.
  - `PP_AttrProp::_computeCheckSum()` now copies the bounded 8-byte
    prefix explicitly (`memcpy` + NUL) instead of `strncpy` relying
    on `hashcodeBytesAP`'s internal length clamp.
  - New `pt_PieceTable_embeddedStrux` test builds real footnote and
    endnote regions, deletes each side of the pair via
    `deleteStruxNoUpdate()` and asserts `isInsideFootnote()` reports
    correctly — a UAF regression guard under the suite's valgrind
    checks.
  - `UT_GenericVector` hardening — `getNthItem` rejected only
    over-range indices; a negative index read before the buffer.
    `setNthItem` and `insertItemAt` accepted negative indices into
    `m_pEntries[ndx]` (heap underflow **write**), and
    `deleteNthItem` passed unchecked `n` to `memmove` where
    `n > count` produced a huge byte count. All four now reject
    out-of-range indices in release builds.
  - `fp_Line::getLastVisRun()` read `s_pMapOfRunsV2L[count-1]` with
    `count` only asserted positive — a `count==0` release build
    read before the run map. Now guarded.
  - `FL_DocLayout::AnchoredObjectHelper()` dereferenced a `getNthPage`
    result without checking — out-of-range page index crashed the
    drag/image anchor path. Now returns false.
  - `UT_GrowBuf` (backs every block's text buffer): `del()` trusted
    `position+amount <= size` as an assert — a bad range underflowed
    the `memmove` length into a heap smash. `del()` and `truncate()`
    assigned the unchecked result of `g_try_realloc`, losing the
    buffer on shrink failure; `getPointer()` returned out-of-bounds
    pointers in release builds. All now validated.
  - Removed the dead `pDoc` fetch left in
    `fp_FieldMailMergeRun::calculateValue` by the mail-merge
    removal.
  - Verified: full suite 1186 tests / 0 failures with
    `ABINOVA_TEST_SRC_DIR` set (the earlier 5 `ie_abinova` fixture
    failures were a test-data path issue, not a code regression),
    `-fanalyzer` clean on all touched files and the ten largest
    fmt-layer files.
- **Memory-leak sweep** — fixed several real leaks found by auditing
  allocator/release pairing and running headless conversions under
  valgrind:
  - EPUB import no longer double-initializes documents: the importer
    called `createRawDocument()` on the main document (already set up
    by the file loader) and on each per-chapter scratch document before
    `importFile()` — orphaning a whole piece table with all its
    built-in styles (~100 KB per call) every time an `.epub` was
    opened or pasted.
  - The registered embeddable-manager prototypes (the built-in
    MathML/LaTeX manager) were never deleted; they are now released
    when the application shuts down.
  - `UT_UCS2_mbtowc`/`UT_UCS4_mbtowc` leaked a `GError` per failed
    iconv conversion — one per undecodable byte on bad input.
  - HTML copy-to-buffer leaked `GError`s and could leak the temp
    file on exporter-construction failure; DOCX export leaked a
    `GError` when the zip sink could not be created.
  - The text-rendering font-substitution path dropped a `PangoFont`
    reference for every substituted item.
- **Use-after-free sweep** — fixed several places where the app could
  use a pointer to already-freed objects:
  - Closing a document window while it is still loading no longer
    leaves the one-second "building document" timer firing on a dead
    frame (both the normal app and the embedded AbiWidget).
  - Closing a window mid-drag (text drag, inline-image drag or frame
    drag) now also stops the pending autoscroll timers instead of
    letting them run on the dead view.
  - Deferred dispatches — the ribbon's paste-special insertion, the
    key-repeat coalescing timer, and the style-strip arrow update —
    now verify the view/object is still alive before running.
  - The Insert Table popover's deferred insert no longer touches its
    freed pick state if the popover is destroyed first.
  - Restoring an older document version could read freed history data.
  - Semantic (RDF) metadata refreshes no longer read freed strings,
    and single-xmlid models now apply their computed properties
    instead of discarding and recomputing them forever.
- **Double-free / stale-pointer sweep** — fixed several places where
  released memory could still be touched:
  - Table-of-contents and table layout no longer inspect a just-deleted
    broken-page container when deciding which fragment to delete next.
  - The RTF importer's parser-state stack could attempt to `delete` an
    object that was never heap-allocated (the pending footnote-reference
    state is a member, not a `new`), which would corrupt the heap if a
    malformed document ever left it on the stack; the stack now
    recognizes and skips it.
  - Importing legacy `.doc` documents whose embedded images fail to
    decompress no longer leaks the image buffer; EPUB export no longer
    leaks file handles when a packaged file cannot be opened.
  - Error paths no longer leak file descriptors, `FILE*` handles, or
    GSF stream objects: DOCX export previously leaked ~20 archive
    stream objects per save (and the ODT/HTML copy-to-clipboard paths
    leaked the temporary file descriptor); EPUB export now cleans up
    its staging directory on failure; decompression of embedded
    archives no longer double-closes output files on write errors.
- **Smart-pointer / ownership sweep** — tightened a few places where
  heap allocation or shared ownership was gratuitous:
  - List-numbering objects (`fl_AutoNum`) no longer keep a removed
    parent list alive — the child→parent link is now a `weak_ptr`
    (the document and layout blocks own lists), so a deleted list
    stops being consulted by its children instead of surviving as a
    zombie.
  - The spell-check suggestion API returns a plain `std::vector`
    instead of a heap-allocated `unique_ptr<vector>`, and the
    colour-picker dialog returns `std::optional<UT_RGBColor>` rather
    than a heap-allocated colour.
  - The graphics clip rectangle and the image-run saved clip are
    `std::optional<UT_Rect>` values instead of heap-allocated
    `unique_ptr`s.
- **Null-dereference hardening on file-fed paths** — an audit of the
  `.doc`, RTF and ODF importers closed a set of crashes a corrupt
  document could trigger: `wvWideStrToMB` NULL/short results were
  dereferenced in TOC field parsing (`command + 5`, unchecked
  `strchr`/`strstr` on `\b`/`\\t` switches), bookmark-name lookup
  indexed the STTBF string table without a bounds check, and missing
  ODF attributes (`style:name`, `style:family`, `text:name`,
  `xlink:href`, `meta:name`, `text:note-class`, `text:display`) were
  assigned into `std::string`/`std::map` keys or `strcmp`'d unchecked.
  The ODF element stack gained NULL-safe `getStartTagName()` /
  `getStartTagAttribute()` accessors used at ~35 sites so elements
  nested shallower than expected no longer crash, and
  `ODi_ElementStack` itself no longer dereferences a NULL vector on
  destruction. RTF paste-table strux lookups now check
  `getStruxOfTypeFromPosition` before `getStruxPosition`, missing
  cell props no longer feed `atoi(NULL)`, and several
  `std::optional::value()` sites in layout code check `has_value()`
  first. Malformed `.fodt`/`.odt`/`.rtf`/`.doc` fixtures now convert
  or fail cleanly.
- **Strict-aliasing violations removed** — a sweep for object storage
  accessed through unrelated pointer types closed the remaining real
  cases: clipboard out-parameters no longer write a `void *` through a
  `const unsigned char **`/`const void **` pun (paste path and the
  fake-clipboard wrappers now use properly typed temporaries), widget
  weak pointers in the dialog helper, canvas graphics, ribbon and
  text-handle overlay now use `g_object_weak_ref` with a typed notify
  slot instead of `g_object_add_weak_pointer`'s `gpointer *` pun, the
  `.abwn` crypto `dlsym` table stores function pointers via `memcpy`,
  and the `.doc` parser/importer no longer reads `U8`/`U32` buffers
  through `U16` lvalues (footnote/endnote type codes are decoded
  little-endian portably, which also fixes a latent big-endian bug).
- **Narrowing/truncation audit (TS01)** — a `-Wconversion`/manual sweep
  of importer, layout and crypto code fixed the real narrowing bugs:
  the ODF decrypt path no longer truncates `gsf_off_t` stream sizes to
  `UT_sint32` (and now grows the inflate buffer instead of failing when
  `manifest:size` is absent or wrong), manifest-declared sizes outside
  `UT_uint32` range map to the "unknown" sentinel instead of wrapping,
  DOCX theme `scrgbClr` channels are rounded and clamped so >100% or
  negative values can't wrap to a wrong color, DOCX numbering clones no
  longer truncate list start values above 65535 to 16 bits, RTF font
  indexes outside 0–65535 reject the font-table entry instead of
  wrapping, ODF heading outline levels are clamped to `UT_uint8`, the
  caret blink timestamp moved from `long` to `gint64`, and a column
  distance calculation now squares its operands in `double` so large
  coordinates can't overflow 32-bit multiplication before `sqrt`.
- **Signed/unsigned-mixing audit (TS02)** — a `-Wsign-conversion`/
  manual sweep of importers, layout and the vendored wv parser closed
  the real wrap-to-huge and empty-container cases:
  - **Malformed `.docx` crash class fixed** — OOXML listener code
    dereferenced the element/section/context stacks without checking
    they were non-empty; a crafted part placing a handled tag at (or
    under) the wrong parent — e.g. `<w:pBdr><w:top/></w:pBdr>` with no
    paragraph, or property elements at shallow depth — crashed on
    `vector::back()`/`at(size()-2)` underflow and `stack::top()` on an
    empty stack.  New `OXMLi_contextBack`/`OXMLi_contextParent`/
    `OXMLi_elemTop`/`OXMLi_sectTop` accessors return safe defaults, and
    the orphan `w:pBdr` edge is skipped instead of aborting the import.
  - **`gsf_input_size` error sentinel wrapped huge** — the signed
    `gsf_off_t` result (`-1` on error) was assigned or clamped into
    `size_t`/`UT_uint32` at several sites; in the importer/graphic
    sniffers and the file-dialog preview a `-1` became ~4 GB and would
    have been used as the read count into a 4097-byte stack buffer.
    All sites now clamp through `gsf_off_t` first (XML, XHTML, EPUB
    sniffer, ODF RDF loader, `UT_ByteBuf::insertFromInput`, the legacy
    `.doc` summary-info stream, HTML clipboard read-back, and the three
    `UT_MIN(4096, gsf_input_size())` sniffers).
  - **`.doc` PICF offset check hardened** — `fcPic` (`S32`) is
    explicitly rejected when negative before comparing against the
    unsigned stream size, and the `wvEatOldGraphicHeader` "not found"
    sentinel is now an explicit `(U32)-1`.
  - **Revision color fix** — `fp_Run` never actually read the
    revision's id (`iId` stayed 0), so `iId-1` silently wrapped and
    the per-revision color never applied; the id is now read and the
    subtraction guarded.
  - Mixed-sign comparisons in `fp_FrameContainer`/`fp_MathRun`/
    `ie_imp_MsWord_97` now use consistent `UT_sint32`/`UT_uint32`
    types.  Verified: full build clean, malformed-`.docx` battery
    imports or rejects gracefully (previously crashed), valgrind
    quiet, `src/wp/test` suite PASS, `.doc`/`.rtf`/`.odt`/`.docx`
    corpus converts to PDF.
- **C-style casts modernized tree-wide (TS03)** — ~2,800 C-style
  casts across the `src/` tree were replaced with the correct
  `static_cast`/`reinterpret_cast`/`const_cast` forms, so conversions
  that used to silently accept anything are now checked by the
  compiler (pointer puns, pointer↔integer and byte-buffer aliasing are
  explicit `reinterpret_cast`; numeric/enum/class-hierarchy
  conversions are `static_cast`; `const` is only dropped where the
  code genuinely needs it).  The sweep exposed 13 places where a
  `(gpointer)` cast silently discarded pointee `const` on string
  literals and hash keys (TOC dialog widget data, style-combo names,
  ribbon tab keys, `ut_hash` value cleanup) — those now spell out the
  `const` drop as `const_cast<gpointer>(static_cast<const void
  *>(...))` instead of hiding it.
- **`reinterpret_cast` misuse cleaned up (TS04)** — downcast and
  upcast reinterprets across the class hierarchy (`PD_Document`,
  `GR_PangoRenderInfo`, `fp_TOCContainer`, `fp_FrameContainer`,
  `fl_BlockLayout`, `FV_View`, `PX_ChangeRecord_FmtMark`,
  `PP_Revision`) are now `static_cast` or plain implicit conversions,
  so the compiler verifies the relationship and the correct
  base-subobject adjustment is guaranteed.  Scalar bit-puns
  (`signedLoWord`/`signedHiWord`, RTF `\u` export of high Unicode
  values, the `PangoCoverage` layout probe in `getCoverage`) now use
  `memcpy` or a correctly-typed buffer instead of dereferencing
  storage through an unrelated type, and a `UT_uint32*` reinterpreted
  as `int*` for `gtk_widget_get_size_request` in the Lists dialog no
  longer turns an unset size request (`-1`) into a 4-billion-pixel
  preview.
- **RTF import: crash on stray closing brace fixed** — a `}` popped
  with an empty RTF state stack called `std::stack::top()` on an
  empty container (undefined behavior, crash on import); the pop is
  now guarded and falls back to the existing recovery path.
  A `docx -> rtf -> abinova` round-trip that previously aborted now
  converts cleanly.
- **RTF import: explicit formatting toggles no longer inverted** —
  `\b1`, `\i1`, `\super1`, `\sub1` and `\deleted1` (the control words
  carrying an explicit non-zero parameter) were applied inverted, so
  `\b1` turned bold OFF; the parameter value is now honored per the
  RTF spec (`\b1`/`1` = on, `\b0` = off).  An annotation's
  name/value property assembly was also bounded so an odd element
  count cannot read past the property array.
- **Untyped-pointer audit (TS05)** — audited every `void*`/`gpointer`
  channel in `src/` for type-identity loss (callback user-data,
  `g_object` data keys, timer instance data, wvWare element props,
  hash maps and `UT_Vector` payloads; no `std::any`/`std::variant`/
  Boost equivalents exist in the tree).  The one real defect found —
  `PD_Document::setDataItemToken` accepted any pointer into a slot
  that is always an owned `g_strdup`'d MIME-type string, leaking the
  old value and letting a wrong-type pointer reach `g_free` or be
  read back as `char*` — is now typed `const char*` and frees the
  previous token.  The view-to-frame link (`AV_View::m_pParentData`,
  `getParentData`, `XAP_App::rememberFocussedFrame`) is now a real
  `XAP_Frame*` instead of `void*`, so passing a non-frame pointer is
  a compile-time error.
- **Virtual-destructor audit (OO01)** — a `-Wdelete-non-virtual-dtor`
  syntax scan of every translation unit plus a scripted
  class-hierarchy audit (1,046 classes, 721 polymorphic) found no
  live delete-through-base-pointer UB, but five polymorphic bases
  lacked a virtual destructor: `XAP_Drawable`, `XAP_CustomWidget`,
  `XAP_UnixCustomWidget`, `XAP_UnixDialog` and `AP_UnixRuler`.  All
  now have one, closing the latent UB hole for the dialog mixin and
  the drawable/ruler hierarchy.  Also fixed a bad `static_cast`
  between unrelated pointer types in `UT_CRC32::GetCrcByte`
  (regression from the TS03 cast sweep, hidden by stale depfiles).
- **Object-slicing audit (OO02)** — a scripted sweep of all 1,221
  classes for derived objects copied into by-value base
  params/returns/containers/members found no exploitable slicing:
  polymorphic classes are handled through pointers everywhere
  (`PP_Revision`, `fp_Run`, listener/importer hierarchies), and the
  one by-value hierarchy (`PD_URI`/`PD_Object`/`PD_Literal` stored in
  RDF lists and multimaps) documents `PD_Literal` slicing as
  intentional because it carries no members and its type survives in
  `m_objectType`.  Two latent spots hardened anyway:
  `PD_RDFModel::contains` no longer slices `PD_Object` down to
  `PD_URI`, and the (currently unused) `PD_URIListCompare` functor
  takes `const PD_URI&` so a future derived argument cannot slice.
- **Virtual-calls-in-ctor/dtor audit (OO03)** — a scripted audit of
  all 1,221 classes (direct calls plus ctor/dtor -> helper -> virtual
  chains) found one real dispatch bug: `PD_RDFMutation_XMLIDLimited`
  had no destructor, so when an XMLID-restricted RDF mutation died
  uncommitted the base `~PD_DocumentRDFMutation` auto-`commit()`
  statically resolved to the base implementation — which sees only
  the wrapper's always-empty attr/props and early-returns — silently
  skipping the delegate commit and the orphan `pkg:idref` link
  cleanup.  The class now commits (or honors `rollback()`) from its
  own destructor while the override still resolves.  No
  pure-virtual-call abort paths exist; all other flagged sites
  dispatch to implementations the calling class itself provides.
- **Rule-of-3/5 copy-semantics audit (OO04)** — swept the tree for
  classes that own raw resources (delete/free/unref in the
  destructor) while relying on implicit copy operations.  Two real
  violations fixed: `ODe_Style_Style` and `ODi_XMLRecorder` declared
  deep-copying `operator=`s but no copy constructor, so the implicit
  copy ctor shallow-copied owned `m_p*Props`/`m_XMLCalls` pointers —
  a guaranteed double-free on any copy-initialisation; both now have
  proper copy constructors.  `ODi_XMLRecorder::operator=` also
  self-assignment-guards and clears existing calls instead of
  appending, and three `ODe_Style_Style` property `operator=`s no
  longer drop members (`ParagraphProps::m_defaultStyle`,
  `ColumnProps::m_RelColumnWidth`, `CellProps::m_backgroundImage`).
  Copy operations are now `= delete`d on the remaining owners where a
  copy is a latent bug: the `FV_ViewDoubleBuffering` scope guard
  (which also left `m_pPainter` uninitialised), grammar-checker
  `PieceOfText`/`Abi_GrammarCheck`/`HunspellWrap`, ODF style stores
  `ODi_Style_Style_Family`/`ODe_Styles`/`ODe_DocumentData`, MHTML
  `UT_Multipart`, SVG `GR_RSVGVectorImage`, and the OXML element base
  `OXML_ObjectWithAttrProp` (covers the whole element hierarchy).

- **Accidental-hiding audit (OO05)** — a tree-wide
  `-Woverloaded-virtual` sweep (~620 translation units) found ~30
  places where a derived method hid a base overload instead of
  overriding it.  Real dispatch bugs fixed:
  `FV_View::notifyListeners` silently dropped the base's
  `pPrivateData` argument; `IE_Imp_RTF::supportsLoadStylesOnly` was
  `const` while the base method is not, so load-styles-only requests
  for RTF documents were ignored; `IE_Imp_XHTML::appendObject` was
  missing the base's third `props` parameter;
  `IE_Exp_OpenDocument::copyToBuffer` only offered the
  `UT_ByteBufPtr` overload so calls through `IE_Exp*` skipped the
  ODT-aware path; and the RDF semantic-item editor's
  `showEditorWindow` hid its base's `const&` virtuals.  The remaining
  sites were resolved with `using` declarations restoring the base
  overload sets (graphics `fillRect`/`importGraphic`, sniffer
  `recognizeContents`, doc-listener insert hooks, `initialize`
  chains, `createSpecialChangeRecord`, RDF `contains`/`add`, and
  friends).  Also repaired a clean-rebuild break where C++ casts had
  landed in the C-only Blowfish header.
- **Override/final audit (OO06)** — a full-tree `-Wsuggest-override`
  sweep found the codebase already `override`-clean except five
  MHTML sniffer methods, which are now marked.  All 37 leaf
  importer/exporter/graphic `*_Sniffer` classes are now declared
  `final` (they are factory-registered leaves never meant to be
  subclassed; `IE_Imp_RDF_Sniffer` itself stays non-final because
  `IE_Imp_RDF_Calendar_Sniffer` derives from it).  Signature drift in
  these classes will now fail the build instead of silently hiding.
- **Data-race audit (CON01)** — audited every shared mutable
  global/static reachable from a non-main context.  The application is
  effectively single-threaded: the only real worker thread is the
  Help ▸ Check for Updates `GTask`, which correctly confines its work
  to a thread-local result delivered back on the main context, and
  every `UT_Worker`/`UT_Timer`/idle path is a GLib main-loop source,
  not a thread.  The genuine shared-context state lives in signal
  handlers: the crash handler's nested-crash counter
  `s_signal_count` was a plain `gint` mutated inside the signal
  handler — now `volatile sig_atomic_t` as POSIX requires — and the
  test harness's `SIGALRM` watchdog could deadlock on the stdio lock
  if the alarm interrupted a `printf`, so it now uses
  async-signal-safe `write()` + `abort()`.  Also fixed a test-build
  break: `ut_uuid.t.cpp` had an invalid `static_cast` across
  unrelated pointer types left over from the cast sweep.
- **Deadlock / lock-ordering audit (CON02)** — audited every locking
  primitive in the tree.  There are no live mutex users anywhere:
  the only `GMutex` lives inside `UT_MutexImpl`, reachable only
  through `UT_Mutex`, which has zero call sites; no `std::mutex`,
  condition variable, atomic, `GAsyncQueue`, `g_once`, file-lock or
  `gdk_threads` path exists in `src/` or `thirdparty/` — so there are
  no multi-mutex paths and no lock ordering to invert.  The one
  worker thread (the update-check `GTask`) shares no mutable state
  and takes no locks, and nothing nests `gtk_main`/`gtk_dialog_run`.
  Fixed the one defect the audit surfaced: `UT_MutexImpl`'s homegrown
  recursive-lock emulation read `mLocker`/`iLockCount` before the
  mutex was held — and the constructor never initialized either —
  replaced with `GRecMutex`, which provides the intended recursive
  semantics directly.
- **Atomicity / memory-ordering audit (CON03)** — audited the tree
  for the atomic-bug classes: there are no atomics of any kind
  (no `std::atomic`, `g_atomic_*`, `__atomic`/`__sync` builtins,
  `GOnce` or `g_once_init` in `src/`, `thirdparty/` or `test/`), so
  no wrong `memory_order` or check-then-act-on-atomic defect can
  exist.  No plain flag is shared with the only real worker thread
  (the update-check `GTask` exchanges a thread-local result through
  `g_task_return_pointer`, and the dialog widgets it touches are
  `g_object_ref`'d before the task starts); the clipboard and
  drag-and-drop `done`/`abandoned` hand-off flags only ever move on
  the same main context, so timeout-vs-completion is sequential, not
  racy.  Manual refcounts (`AD_Document::m_iRefCount`,
  `fp_ContainerObject::m_iRef`, `XAP_Resource::m_ref_count`, the
  `GR_*::s_iInstanceCount` counters) are reached on the main thread
  only.  Signal-context shared state is already POSIX-correct
  (`volatile sig_atomic_t`, from the CON01 pass).  No changes
  needed.
- **Volatile-as-sync audit (CON04)** — swept `src/`,
  `thirdparty/` and `test/` for `volatile` used as a cross-thread
  flag: none exists.  The only real `volatile` uses are the two
  signal-handler flags made `volatile sig_atomic_t` in CON01
  (`s_signal_count` in `AP_UnixApp::catchSignals`, `trap_reached`
  in `ut_unixAssert.cpp`), which is the correct POSIX idiom —
  `std::atomic` is not required there and only
  `std::atomic_flag` is guaranteed signal-safe anyway.  The lone
  worker thread (update-check `GTask`, CON01–03) shares no
  mutable state, so there is nothing to migrate.  No changes
  needed.
- **Thread-lifecycle audit (CON05)** — swept `src/`,
  `thirdparty/` and `test/` for hand-managed threads: there are no
  `std::thread`, `std::jthread`, `std::async`, `pthread_create`,
  `g_thread_*` or `GThreadPool` uses anywhere (not even a
  `<thread>`/`<future>`/`<pthread>` include), so no join/detach or
  stop-token defects can exist; `UT_Worker`'s `CAN_USE_THREAD` mode
  is compiled out and all workers are GLib main-loop sources.  The
  one worker thread — the Help ▸ Check for Updates `GTask` — could
  let a C++ exception (`new`, `std::string` growth/slicing) escape
  its thread function into GLib's C frames, which would
  `terminate()` the process, and an early escape would leave the
  task uncompleted so the dialog would hang on "Checking for
  updates…".  The thread body is now guarded so the task always
  completes — degrading to "Could not check for updates." — and the
  completion callback's string assembly is guarded the same way
  while still releasing the UI refs.
- **Unbounded-copy / unsafe C-string audit (SEC01)** — swept `src/`
  and the bundled `wv` parser for `strcpy`/`strcat`/`sprintf`/
  `memcpy`/`strncpy` fed by untrusted sizes.  The worst findings
  were in list-label generation: a document-controlled
  `start-value` near `INT32_MAX` made `dec2ascii` write `value/26`
  repeated letters past its 30-byte stack buffer and made
  `dec2roman` build a multi-megabyte string that was `sprintf`'d
  into a 100-byte buffer, and the recursive `_getLabelstr`/
  `dec2hebrew` appended into a fixed 100-element label with no
  bound at all.  All label writes are now bounded (new `maxlen`
  parameter + guarded appends, roman numerals capped at 4999, and
  the position+start-value sum clamped to avoid signed overflow).
  Also fixed: a `strcpy` of a tar member name whose 100-byte field
  is not guaranteed NUL-terminated (untgz path), a
  `strcpy(buff+2, str+3)` over-read in the Adobe uniXXXX glyph-name
  decoder, an RTF-export `sprintf` of an 81-byte list delimiter
  into an 80-byte static buffer, several `strncpy` sites that
  could leave their destination unterminated (transparent-color
  strings, menu label-set language, columns-dialog units), and an
  out-of-bounds `p[len-1]` read when `ABINOVA_DATADIR` is empty or
  a lone quote.  A dozen further `sprintf`/`strcpy`/`strcat` calls
  on fixed buffers were converted to bounded `snprintf` as
  defensive hardening.
- **Format-string audit (SEC02)** — localized strings, GTK `.ui`
  markup templates, menu labels and document-derived strings were
  being passed to `printf`-family calls as the format argument, so a
  malformed translation or crafted input could be interpreted as
  arbitrary `%` directives.  Added
  `UT_checkedPrintfArgCount()` (`src/af/util/xp/ut_string.cpp`), a
  small parser that counts a format's argument requirements while
  rejecting `%n`, `*`-width/precision, unsupported conversions and
  malformed positional syntax.  All non-literal format sites now
  require an exact match before substituting and otherwise print the
  template verbatim — print status, print progress, ruler status
  messages, mark-revisions labels, spell-dictionary errors, menu
  computed labels, page-setup markup and the field page-reference
  message.  Also NUL-terminated `strncpy` destinations that
  `%s`-family calls could later read past (insert-bookmark dialog,
  `wv` style-name copies from `.doc` files).  New unit tests in
  `ut_string.t.cpp` cover the parser.
- **Injection / path-traversal / unsafe-I/O audit (SEC03)** — a
  crafted document could steer exports off the intended directory:
  data-item ids and structure ids embedded in `.abw`/`.abwn` files
  flowed verbatim into HTML/EPUB/LaTeX output filenames, ODT
  `Pictures/` members and `manifest.xml` paths, DOCX `word/media/`
  members and `header<id>.xml`/`footer<id>.xml` names, and MHTML
  `Content-Location:` headers — so a name like `../../hostile` could
  write outside the export directory and a name containing quotes or
  CR/LF could break out of an XML attribute or inject MIME headers.
  Added `UT_sanitizeFileName()` (`src/af/util/xp/ut_path.cpp`), a
  shared allowlist mapping document-controlled names to flat,
  separator/quote/control-character-free base names, applied at every
  export sink.  Also replaced three predictable names in the shared
  temp dir with `g_file_open_tmp()` exclusive creation
  (`UT_createTmpFile`, screenshot capture, online-picture download) —
  closing symlink-attack windows — and switched the screenshot
  `gnome-screenshot` invocation from a `g_strdup_printf` command
  string to argv-form `g_spawn_sync`, removing shell-quoting risk.
  No `system()`/`popen()`/`exec*()` calls exist in the tree; the EPUB
  importer and tar extractor were already hardened (E01).
- **Weak-PRNG / crypto audit (SEC04)** — ODF encrypted export
  generated its per-stream Blowfish salt and IV from
  `g_random_int_range()` (non-cryptographic Mersenne Twister) whenever
  `getrandom()` was unavailable — i.e. always, on non-Linux builds —
  silently producing predictable encryption parameters.  The entropy
  helper now tries `getrandom()` then `/dev/urandom` and fails the
  export cleanly when no OS entropy source exists rather than writing
  weakly-protected ciphertext.  Also fixed two latent gcrypt-build
  bugs in the same file (a decrypted-buffer leak on the error path and
  `gcry_cipher_close` on a possibly-invalid handle).  The rest of the
  audit was clean: `.abwn` encryption uses PBKDF2-SHA256 (600k rounds)
  + AES-256-GCM via OpenSSL EVP with a hard-fail entropy source, and
  all `UT_rand`/`rand()` users are non-security document IDs.
- **Sensitive-data lifetime hardening (SEC05)** — passwords and
  derived key material are now wiped before their memory is released,
  using compiler-proof zeroing (`UT_secureZero`/`UT_secureClearString`
  in `ut_misc`, `wvSecureClear` in `wv`, `memwipe` in the ODF crypto
  helpers — a plain `memset` at end of life can be deleted by the
  optimizer as a dead store).  Covered: `.doc` decrypt keeps no
  cleartext password in `wvParseStruct` past key derivation, per-block
  RC4 keys, MD5 contexts and XOR arrays are wiped on every exit, and
  decrypted whole-stream buffers (including the `wvDecrypt95` gsf
  buffer) are wiped before free; ODF import/export wipes the SHA-1
  password hash and PBKDF2 key, the decrypted-content buffer is wiped
  on every error path, and the inflate grow path no longer `realloc`s
  a plaintext buffer (a moved block would leave a plaintext copy in
  the freed allocation); `.abwn` decrypt wipes the plaintext vector
  before `shrink_to_fit` and on a wrong-password tag failure; the
  document's saved password (`PD_Document::m_savePassword`), the ODF
  importer's password member, and the save-dialog's encryption
  password are wiped on overwrite/destruction, and every
  `UT_UTF8String` password (import dialogs, `ABINOVA_PASSWORD`
  copies) is wiped when its buffer is freed.  Debug traces that
  printed password-derived values in the Word-95 key check were also
  removed.
- **XXE / external-resource hardening (SEC06)** — the shared libxml2
  readers ran with `XML_PARSE_NOENT` (entity substitution on) and no
  network/load restriction, so a crafted XML document could declare
  `SYSTEM` entities pointing at `file://` paths or remote URLs and
  have libxml2 read local files or fetch network resources while
  opening the document.  A new scoped guard
  (`UT_XML_UntrustedParseScope` in `ut_xml.h`) installs a process-wide
  libxml2 external-entity loader that refuses all loads only while an
  untrusted-document parse is active — scoped rather than permanent
  because trusted local resources (e.g. the bundled XSLT stylesheets
  libxslt loads through the same machinery) must keep working.
  Applied to `UT_XML::parse` (both entry points), `UT_HTML::parse`,
  the three document-controlled `xmlParseDoc` calls in the
  MathML/OMML converters, and the `xmlReadMemory` MathML typesetter
  parse; both push parsers also gained `XML_PARSE_NONET`.  Internal
  entities and predefined entities keep expanding as before.  The
  sweep also found that XHTML, Markdown and LaTeX importers resolved
  document-controlled image/stylesheet URIs through
  `UT_go_file_open`, which can fetch `http://`/`https://` and other
  remote schemes — a silent network request (SSRF/tracking-pixel risk)
  on document open.  New `UT_go_url_is_local()` now gates those
  references: plain paths and `file://` still resolve, remote schemes
  are skipped (the user-invoked "Insert Online Picture" feature is
  unaffected).  ODF embedded images (package-internal) and OOXML
  external relationships (already rejected) needed no change.
- **XXE regression pin and Redland-path guard (SEC07)** — an audit of
  every document-facing XML entry point confirmed all native
  `.abw`/`.abwn`, XHTML, ODF and OOXML parses funnel through
  `UT_XML::parse`'s internal `UT_XML_UntrustedParseScope`, and pinned
  that invariant with a new `ie_xxe.t.cpp` suite that generates hostile
  fixtures in-test — external general and parameter entities pointing
  at a local canary file inside `.abw`, `.xhtml`, `.odt` and `.docx`
  documents — asserting the canary never reaches document text (benign
  controls confirm the fixtures otherwise import).  The one remaining
  bypass, the optional `WITH_REDLAND` RDF/XML parse in the ODF importer
  (`librdf_parser_parse_string_into_model`, whose raptor parser shares
  libxml2's entity loader), is now wrapped in the same scope guard.
- **Hyperlink scheme allowlist (URI01)** — clicking a document link
  previously handed whatever scheme it carried to the system
  "open this URI" handler (`UT_go_url_show`), and several schemes are
  app-launchers rather than document openers: `javascript:`/`data:`
  run content inside the browser context, `file://` pointing at an
  executable or a `.desktop`/`.lnk`/`.url` launcher file runs code,
  and any registered scheme (`smb:`, vendor protocols, ...) invokes
  whatever owns it.  Since documents carry links, the new
  `UT_go_url_is_safe()` gate inside `UT_go_url_show` — the single
  point every hyperlink jump, help window, About dialog and embedded
  object activation funnels through — now permits only `http`,
  `https`, `ftp`, `ftps` and `mailto`, resolves `file:` URIs and bare
  paths locally and refuses them when the target is executable or a
  launcher file (directories and missing files still open/report as
  before).  The check runs before `$BROWSER`, the GLib default
  handler, the Unix fallback spawner and Windows `ShellExecuteW`, so
  a hostile `javascript:`/`data:`/`smb:` link produces a refused
  `GError` and no process is ever spawned.
- **Exception-safety audit of destructors (EX01)** — C++ destructors
  are implicitly `noexcept`, so any allocation or throwing call that
  escapes one is an immediate `std::terminate` (crash on close,
  autosave cleanup, or error-path teardown).  A full sweep of all 378
  destructor definitions found and fixed every reachable throwing
  path: the RDF mutation destructors called `commit()` (which
  allocates attribute properties, SPARQL strings and librdf objects),
  `~XAP_App` ran the user-dictionary `save()` (hash enumeration +
  string buffers), `~fl_BlockLayout` could reach TOC relabeling
  (`std::stack` push), `~FL_SelectionPreserver` re-selected via view
  ops, and `~FV_ViewDoubleBuffering` drew on teardown — all now
  log-and-drop instead of terminating.  `~FL_DocLayout` deduplicated
  embed managers through an allocating `std::set`; it now walks the
  two manager maps allocation-free.  `~SpellManager` no longer builds
  an intermediate vector to delete its checkers.  `~XAP_Frame` builds
  the autosave `.info` name with glib instead of `std::string`
  concatenation.  There are no user-declared move operations in the
  tree, so the missing-`noexcept` leg was vacuous.
- **Catch-by-value audit (EX02)** — inventoried every `catch` clause
  in `src/`, `thirdparty/` and `test/` (114 sites): `src/` has zero
  typed catches — all 80 handlers are `catch(...)`, and the only
  typed-catch machinery (`UT_CATCH(x)` → `catch(x)`) has no call
  sites.  The 30 by-value catches that do exist are in vendored
  libwpd/libwps and catch empty standalone exception structs
  (`class FileException {}` — no base class, no members, no
  virtuals), so nothing can be sliced; they were left untouched to
  avoid upstream diff churn.  No changes needed.
- **Swallowed-exception audit (EX03)** — classified every `catch`
  body in `src/` (30 sites) and `thirdparty/` (83 sites): nearly all
  are deliberate `bad_alloc`→`nullptr` translations whose fallback is
  checked downstream, and the destructor/`noexcept` guards added in
  EX01 already log.  Three sites hid real failures with no trace and
  now emit `UT_DEBUGMSG`: `AP_App::saveRecoveryFiles` ran inside the
  `SIGSEGV` handler and a throwing `backup()` silently skipped that
  frame's recovery file; the update-check completion callback in
  `xap_UnixAppImpl` swallowed exceptions untraced; and
  `OXML_Element_Text::setText` could drop a text run from DOCX export
  without a word.  Behaviour is unchanged — the fixes add logging
  only.
- **Missing-return audit (EX04)** — swept every translation unit for
  non-void functions that can fall off the end (using their return
  value is undefined behaviour).  A full rebuild under the existing
  `-Wextra` flag set (which enables `-Wreturn-type`) reports zero
  warnings across all ~650 compiled TUs, and the vendored `wv` C
  parser — built without that warning — passes an explicit
  `-Wreturn-type` syntax check over all 92 sources, as do the `.c`
  files under `src/` and every test driver.  Compiler blind spots
  were audited by hand: all `_WIN32`/`__APPLE__`-gated code paths
  return correctly, both `DEBUG`-gated variants of
  `fp_Line::assertLineListIntegrity` return, the three
  `noreturn`-declared functions genuinely never return, and nothing
  suppresses the warning.  No defects found, no changes needed.
- **Returned-locals audit (EX05)** — swept `src/` and the vendored
  `wv` parser for functions returning pointers/references to stack
  locals or to members of dead temporaries: `return &local`,
  `return localArray`, `return local.c_str()/utf8_str()/data()/str()`,
  pointer locals aliasing a local's buffer (`const char* p =
  s.c_str(); … return p;`), `const T&` returns binding temporaries,
  member access on rvalues (`f().member`), and by-value range-for
  loop variables returned out.  Every flagged site resolves to a
  static buffer (the documented "use quickly" idiom), a heap buffer
  whose ownership transfers to the caller, member storage, a
  caller-owned parameter container, or a by-value return.  No
  dangling-return defects found, no changes needed.
- **Polygon fill bounding box fixed** — `GR_Graphics::polygon()`
  computed the pixel-fill bounding box over `nPoints - 1` vertices,
  silently dropping the last vertex, so polygons whose extreme vertex
  is last were rendered clipped; it also dereferenced `pts[0]` and
  wrapped the loop bound to ~4 billion when called with zero points.
  The bounds loop now covers all vertices and the function rejects
  degenerate input.
- **Defect-driven C++ modernization (MOD02)** — `NULL`→`nullptr` at
  the three remaining variadic-argument terminator sites where the
  integral `NULL` is the wrong type (`g_object_set` ×2 and
  `gsf_outfile_new_child_full`); `size() - 1` loop bounds rewritten
  as `i + 1 < size()` in the HTML tag writer so an empty stack can
  never wrap to ~2⁶⁴; annotation export loops in the HTML and EPUB3
  writers now bound on the smallest of the three parallel vectors so
  a desync truncates instead of throwing from `at()`; hand-computed
  `strlen`-equivalent magic numbers (the ODF `mimetype` length,
  `Pictures/a` / `Object a/` prefix checks) replaced with compile-time
  `sizeof(...) - 1` so they can no longer drift from the literals;
  the dropped-URI whitespace scan rewritten as a `strcspn` byte scan
  instead of a per-character `substr` allocation loop; and the
  `NUM_MODELESSID`, `CRC32_NEGL`, `iMbLenMax`, `iResultCount`
  constants converted to `constexpr` so they can appear in
  constant expressions and carry a real type.
- **Missing-const/`nodiscard` sweep (MOD03)** — const accessors now
  actually read `const`: `fp_FrameContainer`'s `getRotation`,
  `isFlippedHoriz/Vert` and `isTransformed` are const (the last
  remaining reason `getTextRotation`/`getGroupId`/`getInkBounds`/
  `unrotatePoint` needed `const_cast` on `this`), as are
  `GR_UnixCairoGraphics::getWindow` and the `XAP_FakeClipboard`
  query methods; the table-style helpers take `const FV_View*` /
  `const PD_Document*`.  The two lazy caches that cast away const —
  `EV_Menu_LabelSet`'s placeholder-label append and the EPUB
  container's resolved-rootfile path — now use `mutable` members.
  `PD_Document::createDataItem`/`replaceDataItem` and
  `FG_Graphic::createDataItem` are `[[nodiscard]]` and every ignored
  call site now propagates or logs the failure instead of silently
  leaving a `dataid` attribute pointing at a data item that was
  never stored (image/graphic insert, math objects, drag-copy,
  clipboard range export); the math-snapshot manager no longer marks
  a snapshot written when the store failed.
- **Dead-code and unused-entity sweep (MOD04)** — removed the
  never-included `ut_exception.h` exception-shim header (the
  `UT_TRY`/`UT_CATCH`/`UT_THROW` macro layer had zero users), dead
  `#if 0` blocks and write-only bookkeeping in the `.doc` importer,
  a constant-false `else if (0)` branch in the RTF importer, a
  write-only `\rslt*` type enum in the RTF object reader, an
  unread TOC-heading flag in the HTML exporter, and several
  provably-dead helpers (unused ribbon glyph renderers, an orphan
  script-name dialog helper).  The `-Wunused`/warning triage also
  surfaced real latent defects, now fixed: an `inline` declaration
  on `IE_Exp_HTML_DocumentWriter::_handleStyleAndId` whose
  definition lives in another translation unit (an ODR violation),
  `%02X`/`%.2f`/`%d` format buffers that could silently truncate
  their output (table-style color mixing, DOCX `scrgbClr`
  conversion, MathML `mspace` width, margin/spin-box formatting,
  the insert-table column-width preference, TOC level), a
  dictionary parser `fread` that ignored short reads mid-UTF-8
  sequence, and an interactive assert prompt `fgets` that could
  spin on stdin EOF.  Two always-true signed-char comparisons in
  the MathML typesetter were collapsed/fixed so the intended ASCII
  check actually runs.
- **Complexity-hotspot refactors in the format parsers (MOD05)** —
  the worst offender, `wvConvertUnicodeToLaTeX`, was a ~1100-line
  switch whose cases assigned output through a redefined `printf`
  macro; it is now a 362-entry sorted lookup table served by
  `bsearch` (verified byte-identical against the old code for every
  possible input).  The `.doc` importer's `_specCharProc` shrank
  ~420 lines by moving the deeply-nested Word97 picture/textbox
  case into its own `_specCharImage08` helper, and the LaTeX
  importer's `_parseText` gained a `_emitListEnv` helper for list
  environments, removing the deepest nesting in the importer.
- **`.doc` importer valgrind batch verification (DOC20)** — ran a
  full memcheck/leak sweep over a 16-file `.doc` corpus (Word97,
  fields, footnotes, Launchpad bug fixtures, plus corrupt, truncated
  and encrypted fuzz seeds), one instrumented process per file.
  Every file reports zero memory errors and zero definite leaks in
  the wv parser and importer — the earlier hardening (PLCF readers,
  FKP page caches, string-table release, sibling-PLCF cleanup) holds
  on this wider corpus, and a manual alloc/early-return audit of the
  remaining hotspots found all ownership paths correct.  The only
  residual is ~3 KB of fontconfig/pango/gio startup caches,
  identical on every run and outside the document code.
- **Web Layout now reflows immediately on entry** — switching View to
  Web Layout used to keep the stale print pagination until the window
  was resized or the zoom changed; entering the mode now derives the
  window-width page geometry up front and re-paginates, exactly like
  the resize/zoom paths do.  The derivation is shared by all three
  callers and now also refreshes the cached page dimensions, so
  resizing the window or changing the document page size in Web
  Layout updates the layout correctly instead of leaving pages at
  the old width.
- **Headless view-mode regression test** — `make check` now covers
  the Print/Web/Normal layout toggles: a fixture document is laid out
  on a widget-less cairo graphics, driven through print → web →
  window-resize reflow → normal → print, asserting the web page
  tracks the window width, print pagination is restored exactly, and
  PDF export still works at every step.
- **Footnote, endnote and comment teardown hardened** — deleting a
  footnote (or a comment/endnote) used to destroy its layout object
  with `delete this` *inside* the document-notification callback,
  while the deleted strux's format handle — and any other listeners
  still being notified — could still point at it.  Layout destruction
  is now deferred onto a queue owned by `FL_DocLayout` and flushed
  once the change-record dispatch unwinds, so the object stays valid
  for the whole notification.  Along the way the footnote/annotation/
  endnote container code stopped trusting assertion-only type checks:
  the section-layout downcasts are now checked casts, and container
  creation/insertion/format paths tolerate missing pages, null
  containers and missing section layouts instead of dereferencing
  them.  A new `make check` regression covers footnote and comment
  insert → delete → undo → redo round-trips (including deleting a
  footnote mid-document) plus PDF export, and runs under valgrind.
- **Header/footer and section teardown hardened** — removing a header
  or footer (the ribbon "Remove Header/Footer" path) and merging a
  section break back used to `delete this` inside the layout's own
  document-notification callback; both `fl_HdrFtrSectionLayout` and
  `fl_DocSectionLayout` now queue themselves on `FL_DocLayout` and are
  destroyed once the change-record dispatch unwinds.  Related
  hardening: header/footer downcasts guarded only by `isHdrFtr()` now
  survive a missing section layout, a header/footer never bound to a
  doc section tears down cleanly, and the header auto-resize worker is
  detached *before* reformatting so a resize raised during it is not
  silently dropped.  A new `make check` regression drives
  insert → edit → remove → undo on headers and footers plus a
  section-break merge/split round-trip, under valgrind.
- **Header/footer shadow bookkeeping converged on one teardown
  path** — each page of a header/footer is mirrored by a
  `fl_HdrFtrShadow` tracked in a page→shadow pair list while the page
  itself holds the matching `fp_ShadowContainer`; the two sides could
  drift apart when a page or section died out of order.  The
  `fl_HdrFtrSectionLayout` destructor ran its own free loop that
  *double-freed* every pair (a trailing `UT_VECTOR_PURGEALL` ran over
  pointers the loop had already deleted) and never detached the pages'
  shadow containers, leaving each surviving page pointing back at a
  dead layout — a use-after-free on the next page destruction,
  click-to-position lookup or repaint.  All pair/container teardown
  now funnels through `deletePage()` (exactly-once per page removal),
  slot detaches verify the container really belongs to the layout
  being torn down (a sibling first/even/odd header/footer can own the
  slot after a rebind), wrong-owner and orphaned slot containers are
  evicted rather than leaked or handed to a new shadow, and editing a
  header/footer can't be armed on a missing shadow.  A new regression
  case churns forced page breaks + a section break + header/footer
  insert/remove/undo/redo/merge and asserts every page's slots stay in
  sync, leak-clean.
- **Revision-attribute parser hardened** — the `revision="+1,-2,
  !3{props}{attrs}"` attribute parser was a 2002-era `strtok` loop
  running on document-fed strings: revision ids were read with
  `atol()` so a garbage token silently collapsed to id 0 and merged
  with real revisions, and a `}{` misordered brace pair produced
  garbage property strings instead of a rejected token.  The parser
  now uses a bounded `std::string_view` tokenizer (removing the
  reentrancy hazard between the attribute scan and the per-revision
  props scan), requires ids to be plain decimals within `UT_uint32`
  range, requires closing braces strictly after opening braces and a
  single `{attrs}` group consuming the token end, and skips malformed
  tokens rather than folding them in.  `PP_RevisionAttr`'s revision
  list now holds `std::unique_ptr` (fixing a real leak in
  `pruneForCumulativeResult`), and the last-revision lookup cache is
  an index invalidated through one helper — the old raw-pointer cache
  could dangle after `pruneForCumulativeResult` and go stale after
  `changeRevisionId`.  A new `make check` suite covers valid and
  malformed strings plus the cache-invalidation paths.
- **Piece-table revision marks now regression-tested** — a new
  `make check` suite (`pd_Revision.t.cpp`, ~110 assertions) exercises
  the document-level tracked-changes machinery end to end:
  `AD_Revision` id/author/timestamp/version records and the
  auto-revision lookup helpers; `+n` addition, `-n` deletion and
  `!n{props}` format-change marks stamped on text fragments (and
  `+n` on a block strux) while marking is enabled; the
  revision-aware attribute resolution that decides whether marked
  content is hidden or shown at each revision level and under
  "show revisions" mode; and the accept/reject paths — single-mark
  accept and reject for each mark type plus `acceptAllRevisions` and
  `rejectAllHigherRevisions`, asserting both the resulting document
  text and that the marks themselves are consumed.  Any dropped or
  malformed mark fails the suite.
- **Importer feature regressions now fixture-tested** — a new
  `make check` suite (`ie_fixtures.t.cpp`, 14 tests) imports a set of
  minimal hand-built documents under `test/wp/tst04/` (generated by
  `tools/mktst04.py`) and asserts each landed feature's observable
  output: `w:altChunk` grafting, `mc:AlternateContent` chart/SmartArt
  fallback pictures and `[kind]` placeholders, DOCX tracked
  changes/moves/deleted paragraph marks and strux-level revision
  records plus their re-export as `w:ins`/`w:del`/`w:trackChanges`,
  ODF `draw:object` math-vs-preview sniffing and
  `text:tracked-changes` round-trip, WordPerfect headers/footers,
  embedded images, hyperlinks, fields, comments and text boxes, and
  Markdown/LaTeX math becoming real equation objects.
- **Equation import/export round-trips now regression-tested** — a new
  `make check` suite (`ie_math.t.cpp`, 6 tests) pins the Markdown and
  LaTeX math pipelines end to end: `.tex` equation environments and
  `.md` `$…$`/`$$…$$` must arrive as real equation objects — the suite
  fails if raw LaTeX source ever leaks back into the document text as
  the old centered-text fallback — Markdown export must re-emit the
  stored source dollar-delimited, and full `.md`→`.abwn`→`.md` and
  `.tex`→`.abwn`→`.md` round-trips must keep every equation intact.
- **WordPerfect importer hardened** — `.wpd`/`.wps` import leaked the
  current list definition on every document (it was `new`ed per list
  and never freed), crashed in release builds when a malformed file
  emitted a list element with no open list level (a `UT_ASSERT`-only
  guard compiled out before the dereference — now a real bounds
  check), and could emit corrupted margin/indent/line-height
  properties under comma-decimal locales (the float `sprintf`s now run
  under a `LC_NUMERIC=C` transactor for the whole parse, matching the
  section-append path).  Three paragraph-margin members are now
  initialized at construction.
- **WordPerfect header/footer import** — `.wpd` headers and footers
  were silently discarded on import (every content callback
  early-returned behind a 20-year-old "swallow" hack).  The importer now
  captures header/footer content and emits real header/footer sections,
  so header/footer text, formatting, tables, and even footnotes inside
  headers come through — including odd/even variants — and survive
  `.abwn` round-trips.
- **WordPerfect embedded images import** — `.wpd` figure boxes and
  inline pictures were silently dropped (the `insertBinaryObject`
  callback was a no-op).  The importer now decodes the
  `office:binary-data` payload, sniffs the format through the generic
  graphic importer (PNG, JPEG, WPG, …), and inserts the image inline
  for character-anchored graphics or as a positioned image frame —
  honoring the box's size, x/y position, page-vs-paragraph anchoring,
  and text wrap — for floating boxes.
- **WordPerfect hyperlinks, fields, comments, and text boxes import** —
  `.wpd` box hyperlinks were dropped (they now become real `xlink:href`
  hyperlinks wrapping the box's content), page-number/page-count and
  date/time display fields were dropped (they now insert real fields
  that evaluate on layout), comments were dropped (they now import as
  point-anchored annotations with their body text), and text boxes
  were dropped (they now import as bordered text-box frames honoring
  the box's geometry and anchoring).  Drawing shapes and equations
  still have no equivalent — those callbacks now log an explicit
  debug message instead of silently discarding content.
- **`qsort` retired in favor of `std::sort`** — every `qsort` call
  site in `src/` (the `UT_GenericVector::qsort` member plus the raw
  sorts of the `.doc` bookmark table, language and encoding tables,
  and the RTF keyword table) now uses `std::sort` with a typed
  less-than comparator instead of an untyped `void*` function
  pointer, so comparisons inline instead of bouncing through an
  indirect call.  `UT_GenericVector` gained a templated `sort()`
  member for its remaining sorted users (tab-stop vectors, annotation
  layouts, table cell edges).
- **`using namespace std;` removed from the WordPerfect importer's
  public header** — the directive polluted the global namespace of
  every translation unit including it; the header already qualified
  all its `std::` names.
- **Document IDs can no longer collide** — list IDs and
  footnote/endnote IDs created while importing WordPerfect documents,
  and shape IDs (`\shplid`) written during RTF export, now come from
  the document's monotonic unique-ID counter (`PD_Document::getUID`)
  instead of `UT_rand()`, so two generated IDs can never repeat; the
  random values could previously collide and mismatch footnote
  references or list structures.
- **`goto`-driven error paths replaced in the document importers** —
  the RTF, MS Word `.doc`, plain-text, XHTML, `.abw`/`.abwn` and WMF
  importers routed failures through `goto`-to-cleanup jumps that made
  resource ownership hard to follow and hostile to future
  exception-safety work.  All 46 sites now use structured flow: the
  RTF font-table reader's group-state stack and the `.doc` field
  parser's scratch buffers are owned by `std::unique_ptr` (via a new
  `UT_GFreePtr` helper) so early returns can't leak them, the XHTML
  importer's `X_*` check macros return early like the `.abwn`
  importer's already did, and remaining sites became plain
  `if`/`else` or a small lambda.  Import behavior is unchanged.
- **`goto` control flow removed from layout and piece-table code** —
  119 jump sites across the layout listeners (`fl_DocListener`,
  `fl_SectionLayout`, `fl_TOCLayout`, `fl_BlockLayout`,
  `fl_ContainerLayout`), the line breaker and view layer
  (`fb_LineBreaker`, `fv_View*`, `fp_TextRun`), and the piece table
  (`pd_Document`, `pp_AttrProp`, `pt_PT_*`) now use structured
  control flow: shared post-dispatch epilogues run after `switch`
  instead of via `goto finish_up`, loop-exit jumps became `break`
  plus a completion flag where a nested `switch` stood in the way,
  the backward-restart block traversal became an explicit loop, and
  `goto`-to-error-cleanup became scoped early returns.  Layout and
  editing behavior is unchanged.
- **`goto` control flow removed from the application shell, dialogs
  and utilities** — the remaining `goto` batch across frame/document
  loading (`ap_Frame`), clipboard import/export fallback
  (`ap_UnixApp`), the file-open/save and clip-art dialogs, the
  dialog-factory persistence paths, the preferences XML parser,
  command-line argument splitting, UUID clock generation, the
  trinomial `UT_rand` engine and the Pango text-measurement loop now
  use early returns, `break`/`continue`, cleanup lambdas and a done
  flag; the four goto-tangled `UT_UCS2/UCS4_str(i)str` search
  routines were replaced by straightforward canonical substring
  searches, and the never-compiled `#if 0` `initstate`/`setstate`
  code was deleted.  `XAP_Prefs::savePrefsFile` now returns `true`
  on success (it previously returned `false` unconditionally — the
  only caller ignores the value).  Application, dialog and
  conversion behavior is unchanged.
- **Legacy containers modernized in the view layer** — the
  `UT_GenericVector` collections in `fv_View.{h,cpp,cmd}` (block and
  frame lists behind selections, lists, formatting, frame grouping
  and the multi-caret machinery) now use `std::vector`, with the
  owned elements (caret properties, format-diff pairs, note
  conversion records) held by `std::unique_ptr` so early exits can't
  leak them.  The matching table-info vectors shared with the top
  and left rulers moved over as well.  Editing, selection, clipboard
  and ruler behavior is unchanged.
- **Legacy containers modernized in the piece table** — the
  `UT_GenericVector`/`UT_StringPtrMap` collections in
  `src/text/ptbl/xp` now use `std::vector`/`std::unordered_set`:
  document listeners keep their stable sparse/null-slot IDs,
  undo/redo change records and attribute/property tables are owned
  by `std::unique_ptr`, and the checksum-sorted AP lookup uses
  `std::lower_bound`.  The `enumStyles`/`getAllUsedStyles`/
  `getAllViews` signatures were updated along with their callers in
  the RTF/HTML/Abinova/ODF exporters and the style dialogs.
  Document load/save, undo/redo and attribute-map deduplication are
  unchanged.
- **Legacy containers modernized in the layout engine** — the
  remaining `UT_GenericVector` collections in `src/text/fmt/xp`
  (section/container layout lists, document-layout page/note/TOC
  registries, line runs, table row/column properties, selection
  ranges, TOC entries and header/footer shadow pages) now use
  `std::vector`, with owned elements held by `std::unique_ptr` so
  teardown is automatic and page/section iteration order is
  preserved.  Pagination, tables, sections, headers/footers and
  text selection behavior is unchanged.
- **Legacy containers modernized in importers/exporters and the
  application framework** — the last `UT_Vector`/`UT_GenericVector`/
  `UT_StringPtrMap`/`UT_GenericStringMap` uses across `src/af` and
  `src/wp` (importer/exporter sniffer registries, table import,
  edit-method/menu/toolbar registries, dialog factories, spell
  checking, MHTML multipart parsing and the ODF exporter's style
  maps) now use `std::vector`/`std::map`, completing the codebase's
  container sweep.  File-format registries, table import, spell
  check and ODT/RTF export behave identically.
- **Right-click context lookup hardened** — a right-click whose
  document position resolved inside a frame used to cast whatever
  layout contained the clicked block to a frame layout and
  dereference its first frame container unconditionally, so a click
  inside a table nested in a frame read the wrong geometry and a
  half-loaded frame with no containers could crash; the lookup now
  type-checks the layout, walks the containing-layout chain up to
  the real frame layout when the strux lookup misses (mid-load),
  and only touches verified frame containers.  Clicks that map to
  no document position (stale layouts, off-page coordinates) now
  report "no context" instead of showing a menu for the document
  start, and a second context menu requested while one is already
  open is ignored instead of leaking the first popup.
- **Image import hardened against hostile files** — the SVG sniffer
  used to hand perfect confidence to any binary containing the four
  bytes `<svg` in its first 4 KB (and logged "NOT SVG" on a match);
  it now parses the buffer as XML and accepts it only when the root
  element is `<svg>`. PNGs were stored after checking only the IHDR
  header, so truncated or corrupt bodies surfaced as failures at
  render time; the importer now decodes the entire stream
  (bounded, row at a time) before accepting it. Images decoded
  through GdkPixbuf are also bounded: declared dimensions over
  16384 px or 64 Mi pixels are scaled down via the loader's
  `size-prepared` hint where the codec supports it, and any
  still-oversized result is downscaled after load, so a
  20000x20000 image can no longer allocate unbounded memory.
- **Temporary files are created again** — `UT_createTmpFile` passed a
  full `/tmp/...` path to `g_file_open_tmp`, which only accepts a
  basename template and failed every call, so features that spill
  data to a temp file (e.g. embedded media for external handlers)
  silently did nothing. It now passes the basename and lets GLib
  place the file in the temp directory itself.
- **Property strings with a trailing `;` parse again** —
  `UT_splitPropsToArray` was meant to tolerate a trailing semicolon
  but the segment walk choked on the empty tail and returned
  `nullptr`, dropping every property; the separator is now trimmed
  up front.
- **Container edge-case fixes** — `UT_GenericVector::insertItemAt`
  accepted index `count+1`, which slipped a wrapped-huge length into
  `memmove` (heap corruption); `copy()` returned `true` on failure
  and `false` on success; `UT_Bijection::nth1/nth2` dereferenced a
  null array on an empty map. All three are fixed, and the test
  suite now pins the containers' sparse-slot, ownership, bounds and
  shallow-copy semantics (3946 assertions) as the contract for the
  CPP06-09 `std::` migration.
- **URL escaping actually escapes now** — `UT_UTF8Stringbuf::escapeURL`
  and `UT_escapeURL` delegated to libxml2's `xmlURIEscape`, which
  refuses strings that are not already valid URIs — so any href or
  file path containing a space or non-ASCII byte was emitted
  completely unescaped (and `UT_escapeURL` returned an empty string).
  Both now percent-encode per RFC 1738 themselves, so links and
  relationship targets with spaces or UTF-8 names survive export.
  The matching decoder also swallowed a `%` that was not followed by
  two hex digits (`"100%sure"` decoded to `"100re"`); non-escape `%`
  sequences now pass through literally.
- **Utility correctness fixes from the new af/util test suite** —
  `UT_UTF8Stringbuf::appendUCS4/appendUCS2` now skip invalid Unicode
  scalars (surrogates, > U+10FFFF) instead of encoding them as
  garbage bytes or truncating the rest of the buffer;
  `UT_UTF8_Base64Decode` no longer emits a phantom byte when input
  ends in `=` padding; `UT_XML_cloneConvAmpersands` consumes both
  characters of a literal `&&`; `UT_parse_attributes` no longer
  copies past freshly-cleared buffers; `UT_untgz` only copies the
  requested archive member into the caller's buffer;
  `UT_URI`-relative paths count the `../`s in the reference URI, not
  the target; `UT_UUID` comparisons are properly lexicographic and
  UUIDs built from a raw `struct uuid` validate correctly;
  `UT_ScriptLibrary` no longer seeds its sniffer list with five null
  entries; and `UT_XML::sniff` reports invalid XML when a parse
  produced no content instead of always claiming success.
- **Image transparency outlines no longer double-free** —
  `GR_Image::DestroyOutline()` deleted every outline point but left
  the pointers in `m_vecOutLine`, so a second destroy (or the
  `GenerateOutline` reuse path) walked dangling pointers and
  double-freed; the vector is now cleared after the points are
  deleted, which also fixes `isOutLinePresent()` reporting stale
  state after a destroy.
- **Piece-table correctness fixes from the new text/ptbl test
  suite** — `PD_Document::findForwardStyleStrux` and
  `isStruxBeforeThis` no longer dereference a missing fragment when
  called at document position 0 or on the first strux;
  `PD_DocIterator::find` reports the correct position for backward
  matches instead of the forward-search offset; the ODF package
  id-reference URI constant was corrected
  (`.../common#idref`); `PP_RevisionAttr` records added via
  `addRevision(const PP_Revision*)` keep their deletion id and
  payload instead of round-tripping through an unsigned-negated
  string that both wrapped the id and dropped the revision's
  properties; `getLowestDeletionRevision` answers correctly when
  every mark is a deletion; and `mergeAll`/`mergeAttr` no longer
  silently drop bare revision marks during a merge. Two new
  `TF_Test` suites (`pt_DocEdits.t.cpp`, `pd_RDFDoc.t.cpp`) plus a
  large `pp_Revision.t.cpp` extension raise `text/ptbl` line
  coverage to ~65%.
- **Select-all / copy on documents containing a manual Table of
  Contents no longer crashes** — `fp_TextRun::appendTextToBuf` fed a
  null/out-of-range pointer into `UT_GrowBuf::append` when a run's
  block offset ran past the end of the block buffer (as happens with
  the bookmark runs generated by manual TOCs); the range is now
  clamped to what the block buffer actually holds. Three new
  `TF_Test` suites (`fv_EditOps.t.cpp`, `fv_TableOps.t.cpp`,
  `fv_RefsTOC.t.cpp`) drive the headless `FV_View` command surface —
  editing, clipboard, undo/redo, formatting, fields, bookmarks,
  hyperlinks, lists, sorting, borders, comments, revisions, math,
  tables (insert/merge/split/resize/styles/borders), TOCs, captions,
  cross-references, index/citation/bibliography sections, cover
  pages, header/footer presets and footnotes — and raise `text/fmt`
  line coverage from ~41% to ~55%.
- **Piece-table core audit closed out** — a sweep of the fragment/
  change-record layer (`pf_Frag*`, `pt_PT_*`, `px_CR_*`) fixed a set
  of latent wedge/corruption bugs: several undo/redo early-return
  paths leaked the "undo in progress" flag, which made every later
  edit silently refuse to run; an unbalanced `endUserAtomicGlob`
  wrapped the unsigned nesting counter so all subsequent edits fused
  into one giant undo unit; delete-object change records kept
  dangling fragment handles; `tryDownCastStrux` dereferenced a null
  tree node on unattached fragments; ten `pf_Frag_Strux_Section*`
  constructors initialized the base with a copy-pasted wrong strux
  type; a degenerate zero-length span record could carry
  uninitialized fields; block-offset math on undo records could
  underflow into bogus offsets; and annotation struxes were missing
  from the begin/end pairing table used by exporters. New
  `pt_DocEdits.t.cpp` cases lock each invariant down.
- **Input-dispatch machinery audited** — the key/mouse/toolbar event
  layer (`ev_*`): binding lookups in `EV_EditBindingMap` now clamp the
  mouse-button/mouse-op/mouse-context and named-key table indices that
  could address outside their fixed arrays (a named-key code above
  `EV_COUNT_NVK`, or an event word with no button/op/context bits,
  wrapped the index into unbounded territory); `EV_EditBindingMap`,
  `EV_EditEventMapper`, `EV_Toolbar_Layout` and
  `EV_Toolbar_ActionSet` gained real bounds/null checks where
  assert-only guards could crash a release build. Mouse release now
  reports the button actually released instead of the lowest-numbered
  held button, and `EV_Mouse::signal` iterates a size snapshot so a
  listener registering mid-signal can no longer invalidate the
  walk. The GTK toolbar's widget vector now stays index-aligned with
  the layout even when a slot is skipped, and the dead 856-line
  `keysym2ucs` X11 table was dropped — GTK4 does the translation via
  `gdk_keyval_to_unicode`.
- **Dialog and preview base classes audited** — the untouched
  `ap_Dialog_*`/`xap_*` utility layer: the Background dialog's color
  buffer is now written with `snprintf` instead of `sprintf` (the
  `"transparent"` case only fit by luck); the Zoom dialog's zoom-type
  member was never initialized and its page-width/whole-page paths
  could dereference a missing view; `XAP_Preview`'s protected
  constructor left its graphics pointer indeterminate so a queued
  redraw was undefined behaviour; `XAP_CustomWidget` and
  `XAP_FontPreview` now tolerate being asked to draw before a
  graphics context exists; the annotation preview's uninitialized
  font/metric members and null-active-frame dereference are fixed;
  and the WordCount, LaTeX, Merge Cells and Split Cells dialogs no
  longer crash when invoked while no document frame or table block
  is available.
- **HTML export headers and footers rewritten** — documents with
  headers/footers previously exported malformed HTML in which the
  header `<div>` wrapped the whole document (it was opened before the
  `<html>`/`<body>` preamble) and the footer text was silently
  dropped because the body walk's internal "skip this story" flag was
  still set when the footer was re-walked. Header/footer stories are
  now emitted as properly nested `<div>`s inside `<body>` with their
  content intact; stray empty paragraphs leaked from skipped stories
  are gone; `header-even`/`-first`/`-last` story types are recognised
  as headers instead of being misfiled as footers; multiple stories
  of the same class accumulate instead of leaking the overwritten
  ranges; and a header/footer record with no `type` attribute no
  longer crashes the exporter.
- **Crypto secret-lifetime audit (`.abwn` encryption)** — the
  AES-256-GCM helper no longer relies on end-of-path wipes for its
  derived key. `UT_abwn_encrypt`/`UT_abwn_decrypt` derived the PBKDF2
  key into a stack buffer that was only zeroed on the normal return
  path, so a `std::bad_alloc` from the `std::vector` header/output
  work between derivation and the wipe would leave the key live on
  the unwound stack. The key now sits under a scoped
  `UT_SecureBufferGuard` (new in `ut_raii.h`) that wipes on every
  exit including exception unwinding, and the crypto file's last
  plain `memset` (the EVP symbol-table reset) uses `UT_secureZero`
  as well. The wider passphrase chain was re-audited and is already
  covered: password entry flows through `UT_UTF8String` (wiped when
  its buffer is freed) into `PD_Document::m_savePassword` and the
  save-dialog member (both wiped on overwrite/destruction), plus a
  guarded export-time copy; HMAC/PBKDF2 intermediates, the
  wrong-password partial plaintext and the decrypted vector all get
  `UT_secureZero`. KDF parameters verified sound: PBKDF2-HMAC-SHA256
  at 600,000 iterations matches current OWASP guidance, with a
  20-million-iteration sanity cap against crafted files, 16-byte
  salt and a 12-byte GCM nonce.
- **Insert Picture preview rework (dialog freeze)** — the file
  chooser's preview pane read and decoded the whole selected file
  synchronously on the UI thread on *every* selection change and
  *every* repaint of the preview widget, and then discarded the
  result into a scratch backing surface that never reached the
  screen — selecting a large image stalled the dialog repeatedly
  while the preview stayed blank. The decode now runs once per
  selected file inside the draw callback onto GTK's `cairo_t`, the
  result is cached per URI so repaints are free, files over 64 MiB
  are skipped (they remain insertable, just not previewed), and the
  preview visibly renders again.
- **Wayland dialog/context-menu freeze fixed** — on a live Wayland
  session a right-click menu or dialog could freeze the whole
  application permanently ("not responding"): when the compositor
  never configured a popup — a denied grab, teardown mid-present, or
  a popup requested while the window was unmapped — GTK's popup path
  blocks in `wl_display_dispatch_queue` and the nested event loops
  that waited only for the popover's `closed` signal never returned.
  The context-menu path now refuses to present a popover on an
  unmapped toplevel, unwinds on unmap/destroy as well as `closed`,
  and carries a present watchdog; modal dialogs and the print
  preview now also quit their nested loops when the window is
  destroyed without a response.
- **Equation import hardened against hostile math source** — the
  built-in typesetter's LaTeX/MathML parsers now enforce a nesting-depth
  cap and a node budget, so a document containing thousands of nested
  braces or an oversized equation can no longer overflow the stack or
  grow an unbounded parse tree; such input now reports a parse error and
  the importer falls back to displaying the raw source as italic text
  (truncated with an ellipsis instead of emitting megabytes verbatim).
  The same change fixed a latent segfault where a text run split to
  zero length during line breaking dereferenced an empty itemization —
  visible previously as a crash on paragraphs of repeated `{`/`}`.
  Normal equations are unaffected.
- **Layout re-break no longer crashes on endnote-heavy documents** —
  on documents combining endnotes, multi-column sections and frames,
  the re-break/page-reap churn could delete a column or page while an
  endnote container (or a column, footnote, annotation or frame
  container) still pointed back at it; the next section collapse then
  dereferenced the dead host and crashed. Dying columns and pages now
  clear every back-link that outliving containers may hold, and the
  collapse path validates a container's parent before detaching it.
- **Screen offset math no longer crashes on emptied sections** —
  during the transient window where a document section owns no pages
  (e.g. mid-delete while a redraw is pending), asking the view for a
  page's on-screen offset could dereference a null page pointer; the
  section walk now treats such sections as contributing zero height.
- **Drag-and-drop no longer crashes at drag start** — starting a
  visual text/image drag could use-after-free the clipboard content
  providers: the code released the file/RTF providers right after
  handing them to the union provider, which owns (not references)
  them, so `gdk_drag_begin` dereferenced dead objects.
- **"Layout bomb" documents can no longer exhaust memory or hang
  layout** — document loading now enforces structural caps on inputs
  that were previously unbounded: total piece-table fragments
  (1,000,000), container nesting depth (32) with a tighter bound for
  nested tables (8), style definitions (65,536), list definitions
  (8,192) and list-parent chains (64), table grids (32767×1024, the
  same row limit Word documents), and ODF repeated rows/columns and
  cell spans. Cell attach indices are clamped to the allocated grid —
  a document claiming `right-attach="2000000"` previously drove layout
  loops past the end of the row/column arrays and crashed. Anything
  past a cap degrades to a truncated-but-openable document instead of
  an OOM, a crash, or a never-terminating layout pass; normal
  documents are unaffected.
- **Undo history and clipboard/drop payloads are now bounded** — the
  undo history grew by one record per atomic edit for the whole
  session; it is now capped at 200 undoable operations (new
  `MaxUndoOps` preference, 0 disables the cap). Pruning drops the
  oldest operations and always keeps multi-record undo groups whole,
  so undo can never stop mid-operation. Clipboard reads and writes and
  drag-and-drop payloads over 64 MB are refused instead of being
  materialized into memory, and a refused paste or drop now shows an
  explanatory message instead of looking like an empty clipboard.
- **WordPerfect import no longer crashes on document metadata** — a
  `.wpd` whose extended document summary sets a category (`dc:type`)
  crashed on a null dereference: the lookup tested `dc:type` but
  dereferenced `dc:category`.  The fix reads the key it tests, and the
  metadata map now also accepts the `librevenge:`/`meta:` spellings
  libwps emits (`dc:creator`, `meta:initial-creator`, `meta:keyword`,
  `dc:description`), so author/keywords/abstract survive import from
  both engines.
- **Frame paint fixes found by the new frame-paint coverage suite** —
  frames with a picture fill (`a:blipFill`) could have their image
  swallowed by an opaque flat fill painted on top; the fill-alpha
  paint now skips image fills, and the image painter applies the
  alpha to its own underlay instead.  The clip rectangle for
  vertical-text (`vert`/`vert270`) frames was un-rotated around the
  wrong origin, so clipping landed on the wrong region.  And a
  caller painting through the raw cairo context could run under a
  stale clip left behind by an earlier container —
  `GR_CairoGraphics::getCairo()` now applies the pending clip before
  handing the context out, which is what made image-filled frames
  disappear on screen.
- **DOCX import accepts more valid elements** — found by the new
  OOXML element-validation coverage suite: the importer's keyword
  table misrouted four element names so `<w:activeWritingStyle>`,
  `<w:doNotHyphenateCaps>` and `<w:checkBox>` (form fields) were
  rejected on sight and `w:drawingGridVerticalOrigin`/`...Spacing`
  in `settings.xml` mapped to the horizontal-grid keywords;
  `<w:matchSrc>` inside `altChunkPr` was not registered at all.
  All six now validate correctly, so affected documents no longer
  silently drop those settings/form-field constructs.
- **Table import fixes found by the new XHTML/RTF coverage suites** —
  an XHTML `<tr>` still open when `</table>` or a `<thead>`/`<tbody>`/
  `<tfoot>` boundary arrived had its cells silently dropped (the row
  is now flushed at the boundary); ragged rows now pad to the first
  row's real cell count; and pad-cell insertion no longer corrupts
  the row/column cursor.  In RTF tables, a cell starting a
  horizontal merge (`\clmgf`) kept `right-attach:1`, so `\clmrg`
  continuation cells rendered as extra columns instead of being
  absorbed into the span.  And three piece-table anchor drops:
  caption text anchored before the table strux, images/objects
  anchored before an end-cell strux, and character formats applied
  through a format mark on such spans were all silently lost.
- **Static-analysis hardening sweep across importers, layout and the
  app framework** — a clang analyzer pass over all ~645 translation
  units surfaced ~50 real defects now fixed: a stack overflow in the
  RTF importer's style based-on/followed-by tables (fixed-size arrays
  replaced by bounded vectors), unchecked null dereferences on
  malformed RTF/DOC/ODF/XHTML input, leaked text runs and document
  ranges on importer/exporter early-exit paths, a piece-table
  fragment container that could leave a multi-step glob unclosed on
  failure, and a stale-pointer style-name read in the Styles dialog.
  Full finding list in `.devin/AUDIT01-report.md`.
- **Sanitizer-driven crash/leak fixes in window teardown and importers** —
  closing a document window no longer risks a use-after-free from the
  input-method context: the frame now finishes GTK teardown while its
  view is still alive and detaches the IM context's client widget early,
  and the ribbon weak-references the notebook and spin widgets it
  subscribes to so late "switch-page" emissions can't reach freed
  objects. Also fixed: an open RTF annotation leaked when the document
  never closed it, grouped-shape frame data leaked on malformed RTF,
  a document-layout property set leaked on frame relocation, the PNG
  dimension reader could orphan a reference count when libpng aborted
  mid-read, an undefined-behaviour downcast in annotation text
  extraction, and a zero-length `memmove` on a null buffer when reading
  an empty paragraph.
- **Drag-to-edge autoscroll no longer jumps back to the top** —
  dragging a text selection (or a dragged block/image/frame) past the
  bottom edge of the window could make the view snap back up instead
  of stopping at the end of the document. Scroll requests are now
  clamped to the document bounds before they reach the scrollbar, the
  autoscroll "missed ticks" accelerator is per-drag state instead of
  file-global (and resets between drags), and the repeating scroll
  worker is actually torn down on mouse-release, abort and view
  destruction — previously it kept scrolling from stale mouse
  coordinates after the drag had ended.

### GTK4 port (core migration)

- **Frontend ported to GTK4** — event controllers replace event
  signals; `gtk_drawing_area_set_draw_func`; `GdkClipboard` + lazy
  `GdkContentProvider`; `GMenu`/`GSimpleAction`/`GtkPopoverMenuBar`;
  `GtkPopover` replaces popup windows + seat grabs; embedded
  `GtkFileChooserWidget`; `GtkCheckButton` groups replace
  `GtkRadioButton`; `AbiWidget` subclasses `GtkWidget` directly;
  nested-`GMainLoop` shim replaces `gtk_dialog_run`;
  `GtkColorChooserWidget` replaces goffice `GOComboColor`.
- **Persistent backing-surface rendering** — the canvas draws into a
  real image surface emulating the old window framebuffer; the draw
  callback blits it (recording surfaces can't be scraped).
- **Double-buffering machinery disabled on GTK4** — paints outside
  the draw callback are invisible anyway; leaked cairo groups gone.
- **UI event pump restored during load/print** — `_nullUpdate` drives
  `GMainContext` (bounded per call); large files no longer freeze the
  app solid while laying out.
- **Deprecated APIs replaced** — `g_action_map_add_action` for
  `g_simple_action_group_insert`; `gtk_widget_get_color` (4.10+) for
  style-context color queries.
- **GTK2-era `--enable-menubutton` dead code removed** — it used APIs
  that cannot compile under GTK4.
- **Print preview rewritten from scratch** — the GTK4 dialog
  (`xap_UnixDlg_PrintPreview`) renders each page once into a cairo
  recording surface (vector ops replay losslessly at any zoom), shows
  a scrolled page strip with drop shadows, a header bar with page
  navigation (previous/next arrows, spin entry, "/ N" label), zoom
  out/in buttons and a preset popover (50–400 %), Fit Width / Whole
  Page toggles, a Print button that hands off to the normal GTK print
  dialog, and Close/Escape to dismiss. The initial fit is deferred
  until the drawing area has a real allocation (it used to compute
  ~17 % zoom against a zero-size window), paper is painted white
  beneath the recorded print content (print graphics intentionally
  skip the paper fill), and Win32 `&` mnemonics are stripped from
  GTK labels. Menu and toolbar Print Preview actions now invoke this
  in-app dialog instead of the external viewer path.
- **Clipboard subsystem hardened** (`xap_UnixClipboard`) — the
  `GdkContentProvider` no longer holds a raw owner pointer that could
  outlive the clipboard object (providers are weak-ref'd and disowned
  at teardown); synchronous clipboard reads run a nested main loop
  bounded by a 5 s timeout + `GCancellable` so a dead peer can't
  freeze the editor, and abandoned reads free their context from the
  late callback; stream reads are capped at 64 MiB to stop hostile
  payloads exhausting memory; `canPaste()` now checks real clipboard
  formats instead of always returning true; foreign clipboard text
  is served from an owned buffer and never contaminates the local
  fake clipboard; the fake clipboard owns copies of its format names
  (previously raw `const char*` that could dangle); local clipboard
  reads hit the fake clipboard directly instead of round-tripping
  through our own async provider (which could deadlock).
- **Drag-and-drop hardened** (`xap_UnixFrameImpl`) — drop reads are
  bounded (64 MiB) and time out after 10 s with a `GCancellable`;
  `text/uri-list` payloads are NUL-terminated before
  `g_uri_list_extract_uris` (out-of-bounds read risk); dropped URIs
  are scheme-checked — only `file:` URIs reach the local
  document/image loaders, remote or hostile schemes are refused;
  `UT_go_get_mime_type` NULL results are handled instead of
  dereferenced; `s_loadImage`/`s_pasteText`/`s_pasteFile` guard
  against missing views so a drop on a not-yet-initialized frame
  can't crash.
- **Copying an untitled document no longer crashes** — the HTML
  clipboard exporter dereferenced NULL basenames from
  `UT_go_basename_from_uri()`/`getFileName()` in
  `IE_Exp_HTML_NavigationHelper`, `IE_Exp_HTML::_createChapter`,
  `IE_Exp_HTML::_writeDocument` and `IE_Exp_HTML_DataExporter`;
  untitled documents now export with an "untitled" fallback name.
- **`GR_CairoPrintGraphics` hardened** — `setResolutionRatio` rejects
  non-finite/non-positive ratios that would poison every font-size
  conversion; `startPrint`/`startPage`/`endPrint` NULL-check the
  cairo context and `endPrint` resets the show-page flag (also fixed
  a duplicated `GR_CairoPrintGraphics::` qualified name).
- **Last `GtkTreeView` dialogs ported to GTK4 list widgets** — the
  Insert Hyperlink bookmark list is now a `GtkListView` over a
  `GtkStringList`; the Revisions list is a `GtkColumnView` over a
  `GListStore` of row objects with clickable column-header sorting
  (still opening on newest-first by date) and double-click/Enter to
  accept; the Stylist is a `GtkListView` over a `GtkTreeListModel`
  with `GtkTreeExpander` rows — style categories still expand and
  can't be selected, double-click applies the style, and the current
  style auto-expands and scrolls into view.
- **Insert-table picker selection visible again** — the deprecated
  `gtk_style_context_get_color`/`get_background_color` lookups were
  replaced with `gtk_widget_get_color`, and the toolbar table-size
  grid no longer forces `GTK_STATE_FLAG_SELECTED` onto its own context
  mid-draw (a no-op in GTK4, which left selected cells invisible); it
  now renders cells through `.view` style donors, so the chosen rows ×
  columns highlight in the theme accent and the unselected grid shows
  again too.
- **GTK 4.10 show/hide deprecation swept (wp side)** — all 202
  `gtk_widget_show`/`gtk_widget_hide` calls in `src/wp/ap/gtk`
  (dialogs, status bar, ruler, frame impl, annotation preview) now use
  `gtk_widget_set_visible`; identical semantics, no behavior change.
- **GTK 4.10 show/hide deprecation swept (af side)** — all 67
  `gtk_widget_show`/`gtk_widget_hide` calls in `src/af` (toolbar,
  dialog helper, frame impl, table/clip-art/file/font-chooser/symbol/
  HTML-options widgets) now use `gtk_widget_set_visible`; identical
  semantics, no behavior change.
- **`GtkComboBox` → `GtkDropDown` migration, part 1** —
  `xap_GtkComboBoxHelpers` now ships a `GtkDropDown`-shaped helper API
  (`XAPDropDownItem` row object carrying the old column payloads,
  `GListStore` model, `GtkSignalListItemFactory` + property expression
  for labels, and select-by-int/text/string lookups) alongside the
  legacy shim, so remaining dialog ports are mechanical.  The file
  type picker in Open/Save-As, the Border & Shading and Format Table
  dialogs, Page Setup (page size + both unit selectors), the RDF
  editor XMLID filter and the Semantic Stylesheets picker were
  converted; `changed` handlers were rewired to `notify::selected`.
  The helpers look the selected row up by model position rather than
  `gtk_drop_down_get_selected_item`, whose reference accounting on
  GTK 4.14 returns a borrowed pointer (unref'ing it freed live model
  rows — found and fixed by the headless helper test).
- **`GtkComboBox` → `GtkDropDown` migration, part 2** — every
  remaining combo in the GTK front end now uses the `XAP_dropDown*`
  helpers: the Paragraph, Options, Format Footnotes, Format TOC,
  Styles and Insert Symbol dialogs, the EPUB-export split-level
  picker, and the toolbar/ribbon zoom and style selectors.  Widgets
  that were editable combos-with-entry (the font-size box in both
  toolbars, the bookmark-name field) became a `GtkEntry` paired with
  a drop-down or history popover, since GTK4 has no editable-combo
  equivalent; the custom `AbiFontCombo` already followed that
  pattern.  Selection payloads and `changed`→`notify::selected`
  semantics are preserved, so each converted widget selects and
  persists the same values as before.  No `gtk_combo_box_*` calls
  remain outside the legacy helper shim.
- **`GtkTreeView` → `GtkListView`/`GtkColumnView` migration,
  groundwork** — new `xap_GtkListHelpers` API provides the shared
  building blocks for the deprecated `GtkTreeView`/`GtkListStore`/
  `GtkCellRenderer` stack: `GListStore` row stores over the reusable
  `XAPDropDownItem` row object (text + int + two string payloads), a
  default text-cell `GtkSignalListItemFactory`, single-selection model
  wiring with TreeView-identical semantics (no autoselect,
  unselectable), selected-item accessors, and a `GtkColumnView`
  text-column helper with optional header sorting.  The Open
  Documents/Compare dialog (`xap_UnixDlg_ListDocuments`) is the
  reference port — it lists and activates document rows identically,
  with the pattern documented in the helper header for the remaining
  dialog batches.
- **`GtkTreeView` → `GtkListView`/`GtkGridView`, batch A (af/xap
  dialogs)** — the Font dialog's font/style/size lists, the Encoding,
  Set Language and More Windows list dialogs, and the Clip Art picker
  all run on `GListStore` + `GtkSingleSelection` +
  `GtkSignalListItemFactory` now.  The font list draws each family
  name in its own font (the old font-preview cell renderer), and Clip
  Art previews render via `GdkTexture` because `GdkPixbuf` is not a
  `GdkPaintable` on GTK4.  Double-click/Enter still activates a row;
  the Language dialog keeps its no-proofing, auto-detect and
  make-default behaviours.
- **`GtkTreeView` → `GtkListView`/`GtkColumnView`, batch B (wp/ap
  dialogs)** — the Go to, New (templates), Insert Field and Insert
  Date & Time dialogs now run on `GListStore` + `GtkSingleSelection`
  like batch A.  Go to's annotation tab is a real `GtkColumnView`
  with sortable ID/Title/Author columns, and its Back/Forward
  buttons wrap the bookmark and RDF-link selections exactly like the
  old list navigation.  Page Setup's page-size list was already a
  `GtkDropDown` and is unchanged.
- **`GtkTreeView` → `GtkListView`, batch C (Styles dialog)** — the
  Create and Modify Styles dialog's style list now runs on
  `GListStore` + `GtkSingleSelection` + `GtkSignalListItemFactory`,
  sorted by localized style name through a `GtkSortListModel` with a
  collation-aware `GtkStringSorter`.  Each row keeps the original
  (unlocalized) style name so selection still drives the paragraph/
  character preview panes and the New/Modify/Delete paths exactly as
  before; a newly created style is still scrolled to and selected.
- **`GtkTreeView` → `GtkListView`/`GtkColumnView`, batch D (RDF
  dialogs)** — the RDF editor and SPARQL query results now run on a
  `GtkColumnView` over a `GListStore` of row objects with a
  `GtkSortListModel` driven by per-column custom sorters and a
  `GtkMultiSelection`.  RDF editor cells stay editable (edits commit
  on Enter or focus-out and write through to the document's RDF
  model, Ctrl/Shift multi-select is preserved), and the SPARQL
  dialog still rebuilds its result columns per query.  The Insert
  Reference contact picker uses a `GtkListView` backed by a real
  `GtkTreeListModel` + `GtkTreeExpander` for its Contacts hierarchy.
- **`GtkTreeView` migration complete — dead tree/combo code
  removed** — with every real list now on GTK4 list widgets, the
  last `GtkTreeView`-era code went away: the unused `GTKCommon`
  tree helpers (selection/iteration utilities superseded by the
  `XAP_single_selection_*` helpers), the dead `GtkComboBox`
  compatibility shim (only its `GtkDropDown` half remains), an old
  disabled block in the Font dialog, and a long-unused spell-dialog
  `.ui` file that still declared a `GtkTreeView`.  Style-donor
  selectors were renamed from `GtkTreeView.view` to `textview.view`
  to match the `GtkTextView` donors they have actually mapped to
  since the GTK4 port.  No `gtk_tree_view_*`, `gtk_list_store_*`,
  `gtk_combo_box_*` or `gtk_cell_*` calls remain in the source tree.
- **Deprecation residual sweep** — the last `UT_UCSChar` references
  (test-dump helpers, the `LE2BE16` macro, design docs) moved to
  `UT_UCS4Char`, so the `[[deprecated]]` typedef now has zero users;
  the vendored Blowfish crypto dropped the removed-in-C++17
  `register` keyword; the `ABI_W_NO_DEPRECATED` pragma around the
  champlain headers is documented as covering their own deprecated
  decls only; and a write-only "deprecated" incremental AttrProp in
  the RDF mutation class was removed rather than maintained.
- **File-open/save-as preview tracks the selection again** — the GTK4
  `GtkFileChooserWidget` no longer emits `selection-changed` itself,
  so connecting to it logged a critical and the live preview never
  updated; the dialog now finds the browse view's embedded
  `GtkSelectionModel` and hooks the signal there.
- **Options dialog opens without criticals** — `GtkStackPage`
  objects fetched from the builder were run through a `GtkWidget`
  cast and every `gtk_stack_page_set_title` logged an invalid-cast
  critical.
- **Background dialog builds clean on GTK4** — the removed
  `xalign`/`yalign` button properties are replaced with widget-level
  `halign`/`valign`.
- **ClipArt dialog no longer spins or asserts** — it scanned its
  clip-art directory on a self-rescheduling idle source (unbounded
  memory growth, never-idle dialog) and called `g_file_test` on a
  possibly-null path when no directory was configured; the fill is
  now one-shot and null-safe.
- **Styles dialog disconnects its selection handler before
  teardown** — `notify::selected` could fire while the list model
  was being disposed and read dying rows.

### Performance

- **Copy is instant again on large selections** — copying used to
  serialize the selection into five formats (RTF, XHTML, HTML4, ODT and
  UTF-8 text) up front on every copy. The copy now freezes the selected
  range into a snapshot document and the rich formats are exported only
  if a paste actually asks for them (text and image data stay eager).
  Clipboard content is also immune to edits made after the copy, so
  paste can no longer pick up later document state or leftover formats
  from a previous copy.
- **Font selector** — lazy `GtkListItemFactory` + incremental sort:
  popup is instant (was ~2.7 s+ blocked measuring ~2000 fonts).
- **Insert Symbol dialog opens ~10× faster** — the point-size search
  in `XAP_Draw_Symbol::setFontToGC` rescanned the font's whole glyph
  coverage (up to ~1M codepoints for big fonts) on every binary-search
  step and once more for the preview pane.  Coverage is
  size-independent, so it is now collected once per font.
- **Large-file load** — event pump during layout keeps the UI live on
  multi-MB documents.
- **`s_getDragInfo`** — static init flag; the MIME table no longer
  accumulates duplicates per call.
- **Image drag-out** — duplicated ~60-line block extracted to a shared
  helper.
- **Layout no longer scales quadratically with page/paragraph
  count** — a callgrind profile of large documents showed three
  compounding O(n²) hot spots, all removed: page-neighbour and
  page-geometry queries (`fp_Page::getNext`/`getPrev`/
  `getPageNumber`) ran a linear scan of the page list on every call —
  the dominant cost in both document open and per-keystroke layout —
  now resolved in O(1) from an index cached on each `fp_Page`;
  the column breaker's container fill loop did a per-element
  find-and-erase on the container vector and now bulk-moves
  contiguous ranges with insertion hints; and the
  reformat-pending list deduplicated with a linear `std::find`,
  now backed by a mirror set. Large documents open and re-lay out
  proportionally faster; small documents are unaffected.
- **Property evaluation is memoized** — resolving a CSS property for a
  run walked its span/block/section attribute lists, the named style's
  `basedOn` chain, the document defaults and the static initial values,
  for every property of every run on every format pass (~2.9 million
  evaluations on a 9,500-paragraph document — the single largest cost
  in layout). Results are now cached per attribute-set combination for
  the document's lifetime, cutting a `doc → PDF` conversion of that
  document roughly in half; `ABINOVA_EVAL_CACHE=off` disables the cache
  for profiling or debugging.
- **Per-run property resolution is memoized too** — each text run now
  also skips the whole `lookupProperties` pass (the ~18 property
  evaluations, font lookup and field probe) when nothing it depends on
  changed since the previous call, so the repeated re-format rounds a
  keystroke triggers no longer redo identical work. Documents load and
  convert noticeably faster still on top of the evaluation cache.
- **UI freezes removed** — three classes of guaranteed main-thread
  stalls are gone. Piece-table changes no longer busy-sleep for a
  full second waiting on a redraw flag that can only clear on the
  same thread; urgent status-bar messages no longer sleep the UI
  thread; and autosave now skips serialization entirely when the
  content hasn't changed since the last recovery file, defers while
  edits are in flight, and writes through a temporary file renamed
  into place so a crash mid-save can't corrupt the recovery copy.
  Large picked files (media embeds, online pictures), drag/drop and
  clipboard payloads now load asynchronously in bounded chunks
  instead of one synchronous read that could hang the UI on big or
  slow sources. A new `make check-freeze` gate keeps this honest:
  a main-loop heartbeat watchdog under xvfb fails the suite if the
  event loop stops servicing events past its bound, plus unit-level
  time bounds on the piece-table change path, urgent status
  messages and the autosave serializer.

### Fonts

- **Carlito is the default document font** — property table, `Normal`
  style, view default, all 63 `normal.awt-*` templates.
- **99 bundled fonts** under `fonts/` installed with the app and
  registered via `FcConfigAppFontAddDir`: Carlito (Calibri metric),
  Caladea (Cambria metric), Intos family (Aptos metric, from
  muglug/intos), Liberation set, DejaVu, OpenSymbol, Gentium,
  Gentium Book, Noto Sans/Serif, Source Sans 3 / Serif 4 / Code Pro,
  Linux Libertine / Biolinum — mirroring the LibreOffice/OpenOffice
  bundled collection with per-family licenses.
- **Font substitution config** — `fonts/abiword-fonts.conf` maps
  Calibri→Carlito, Cambria→Caladea, Aptos→Intos, Times New
  Roman→Liberation Serif, Arial→Liberation Sans, Courier
  New→Liberation Mono, etc.
- **Bundled fonts actually install** — stale `ABIWORD_DATADIR`/
  `ABIWORD_ICONDIR`/`ABIWORD_SERIES` variables left over from the
  rename meant `make install` dropped `fonts/` (and help, artwork,
  templates, mime info) into a literal `@ABIWORD_DATADIR@` directory,
  so the fontconfig substitution rules only ever loaded from the
  build tree.  All datadir references now use the `ABINOVA_*`
  substituted names and `Calibri Light`→Carlito etc. resolve after a
  real install too.

### Build system and repository cleanup

- **Plugins removed from the build** — `openxml`, `epub`, `grammar`,
  `mht`, `wmf`, `wordperfect`, `wpg` moved into `src/wp/impexp/` and
  `rsvg` deleted outright; regenerated `m4/plugin-list.m4` /
  `plugin-configure.m4` / `plugin-builtin.m4` / `plugin-makefiles.m4`;
  the loadable plugin list is now empty.
- **33 obsolete plugins removed** — applix, bmp, clarisworks, command,
  docbook, eml, garble, gimp, google, hancom, hrtext, iscii, kword,
  latex, loadbindings, mif, mswrite, openwriter, opml, paint,
  passepartout, pdb, pdf, presentation, s5, sdw, t602, testharness,
  urldict, wikipedia, wml, xslfo.
- **8 dead/GTK3-locked plugins removed** — aiksaurus, collab, gdict,
  goffice, mathview, ots, gda, psion (+ `HAVE_GO_MATH_EDITOR` paths,
  `--with-goffice`).
- **Dead platform backends removed** — Cocoa, Win32, Qt (~110 k
  lines); the tree carries a single GTK toolkit.
- **Minimum dependency versions raised to a known-good set** —
  GTK4 ≥ 4.14.5 (`GDK_VERSION_4_14` encode follows), GLib/GIO ≥
  2.80.0, Pango ≥ 1.52.1, cairo ≥ 1.18.0, librsvg ≥ 2.58.0,
  libgsf ≥ 1.14.51, FriBidi ≥ 1.0.13, libxslt ≥ 1.1.39,
  zlib ≥ 1.3, enchant-2 ≥ 2.3.3, Boost ≥ 1.83 — all match the
  versions the tree is developed and tested against.
- **Sandboxed newer-GTK development toolchain** —
  `tools/build-gtk-prefix.sh` builds GTK4 (default 4.22, the latest
  stable series) plus only the deps the distro is too old for (pango,
  harfbuzz, libepoxy, libdrm, wayland; glib overridable via
  `GLIB_MINVER`/`GLIB_REF`) into
  `~/.local/abinova-gtk-dev`, fetching standalone meson/ninja into
  the prefix so no system packages are needed; a generated `env.sh`
  switches `PKG_CONFIG_PATH`/`LD_LIBRARY_PATH` so a worktree build
  uses the new GTK while normal builds stay on the system GTK.
  Verified end-to-end: configure + full build + run on GTK 4.22.5.
- **Fixed: vendored `wv` config.h was untracked** — the hand-written
  `thirdparty/wv-1.2.9/config.h` was matched by the `config.h` rule
  in `.gitignore`, so fresh clones/worktrees failed compiling
  `wvConfig.c` (`xmlparse.h` not found); added a `!` negation and
  tracked the file.
- **macOS and Windows build support via GTK's native backends** —
  `tools/build-macos.sh` (Homebrew + GTK/Quartz) and
  `tools/build-windows-msys2.sh` (MSYS2 MINGW64/UCRT64 + GTK/Win32)
  install dependencies, run configure and build; configure.ac now
  detects the host and drops the `x11`/`gtk4-unix-print`
  pkg-config requirements off X11 platforms, the remaining Xlib
  calls are guarded by `GDK_WINDOWING_X11`/`HAVE_SIGACTION`/
  `HAVE_EXECINFO_H`, and `XParseGeometry` was replaced by a portable
  parser (`s_parseGeometry`) so `--geometry` still works everywhere.
- **FreeBSD build support** — `tools/build-freebsd.sh` parallels the
  macOS/MSYS2 scripts: installs the `pkg` dependency set (gtk4,
  libgsf, enchant2, hunspell, boost, …), exports the
  `/usr/local`/`libdata/pkgconfig` paths the base toolchain doesn't
  search by default, then configures and builds with `gmake` (BSD
  `make` cannot run automake output).
- **Linux build script with distro detection** —
  `tools/build-linux.sh` completes the per-OS script set: apt
  (Debian/Ubuntu + derivatives) and zypper (openSUSE/SLES) package
  maps covering the full configure dependency set, picked by
  `--distro debian|ubuntu|suse` or autodetected from
  `/etc/os-release` (`ID`, then `ID_LIKE` for derivatives like
  Zorin/Mint), plus a `--print-deps` dry-run mode that lists the
  resolved packages without needing root.
- **Packaging dependency manifest** — `dist/BUNDLED-DEPS.md`
  classifies the entire `libabinova-4.0.so` link closure (78 `ldd`
  entries: 27 direct + 50 transitive) into vendored-in /
  bundle-as-shared / safe-system, and enumerates the runtime-loaded
  modules a bundle must still locate — enchant backends, gdk-pixbuf
  loaders, GIO modules incl. the GnuTLS TLS backend, GTK4
  print/input/media modules (gstreamer powers embedded media),
  GSettings schemas, dictionaries, CA certs and `artwork/`.
- **Vendored libraries confirmed built-in** — hunspell, wv, libwpd,
  libwpg, libwps and librevenge compile as `noinst` convenience
  archives folded statically into `libabinova-4.0.so`: a staged
  install ships only `libabinova` (no vendored `.so`/`.a`/`.la`),
  the binary's only library dependency besides libc is libabinova
  itself, and boost is used header-only so no compiled boost library
  needs bundling.
- **Vendored-library upgrade procedure** —
  `thirdparty/VENDORED.json` inventories all six vendored libraries
  (upstream URL, tarball + sha256, vendored paths, per-file local
  deltas vs pristine upstream): the five librevenge-family libs and
  hunspell are byte-identical to upstream, while `wv-1.2.9` carries
  53 patched files + 2 local files documented per-file. The
  `tools/vendor-check.py` checker re-verifies the manifest against
  the real trees and can regenerate wv's local patch series, and
  `thirdparty/UPGRADING.md` documents the drop-in upgrade recipe.
- **Self-contained Linux bundle script** — `dist/linux-bundle.sh`
  assembles a relocatable `abinova-<ver>-linux-<arch>/` directory:
  staged `make install`, the manifest's `bundle` shared-lib closure
  copied into `lib/`, `RUNPATH=$ORIGIN/../lib` set on the binary and
  every bundled lib via `patchelf`, gdk-pixbuf loaders + cache and a
  compiled `gschemas.compiled` shipped, and the datadir flattened to
  the bundle root so the app locates `artwork/`/`fonts/`/`help/` by
  walking up from its own path — the bundled `bin/abinova` runs with
  no `LD_LIBRARY_PATH`, wrapper, or system GTK.
- **macOS `.app` bundle stage** — `tools/build-macos.sh --bundle`
  assembles a self-contained `Abinova.app`: the Homebrew dylib
  closure is copied into `Contents/Frameworks` with every install
  name (and each dylib's own `-id`) rewritten to
  `@executable_path/../Frameworks`, gdk-pixbuf loaders ship with a
  relocatable `loaders.cache`, GSettings schemas are compiled in, and
  `Info.plist` exports the `.abwn`/`.abw` document types and
  registers `.docx`/`.doc`/`.odt`/`.rtf` associations.  A small
  launcher pins `ABINOVA_DATADIR`, `GDK_BACKEND=quartz` and the
  module/schema paths; a verify pass fails the build on any
  non-system dep left outside the bundle, and everything is ad-hoc
  codesigned (arm64 binaries refuse to launch unsigned —
  Developer-ID signing and notarization remain a later packaging
  step).  `--universal` merges an x86_64 slice via `lipo` on Apple
  Silicon.
- **Windows one-folder bundle stage** —
  `tools/build-windows-msys2.sh --bundle` assembles a relocatable
  `abinova-<ver>-windows-<arch>/` folder: `bin/abinova.exe` beside its
  entire non-system DLL closure (an `objdump -p` import walk to a
  fixpoint, with a Windows system-DLL allowlist), a side-by-side
  `abinova.exe.manifest` declaring Windows 10 compat plus
  `longPathAware`, the datadir contents at the bundle root, compiled
  GSettings schemas, gdk-pixbuf loaders with a relocatable
  `loaders.cache`, and the enchant spellcheck backends.  A verify
  pass fails the build on any import left unresolved outside the
  bundle.  The process start also drops the current directory from
  the DLL search path (`SetDllDirectory` +
  `SetDefaultDllDirectories`), so a stray DLL beside a document can
  no longer shadow a bundled dependency.  The collection logic is
  plain POSIX sh + objdump and equally collects an MXE
  cross-compiled tree via `--stage DIR --dll-dirs`.
- **Windows manifest: high-DPI + UTF-8 codepage** — the generated
  `abinova.exe.manifest` now also declares `dpiAwareness` =
  `PerMonitorV2` (with a `dpiAware` `true/pm` fallback for pre-1703
  builds), so Windows no longer bitmap-scales the app into a blurry
  window on >100% display scaling, and `activeCodePage` = UTF-8
  (Windows 10 1903+), so any narrow `*A` API a straggler calls still
  sees document paths as UTF-8.  CJK input-method support is
  confirmed: GTK 4.14 ships a built-in IMM32 `ime` module (compiled
  into libgtk, so bundles need no extra file) that the app's
  `GtkIMMulticontext` picks up automatically when the active
  keyboard layout is an IME; composition/candidate UI is the IME's
  own window (in-document preedit is off by design).
- **HiDPI/Retina rendering is native-resolution** — the canvas,
  rulers, symbol map and every other custom-drawn widget rasterize
  their backing surface at the monitor's real device scale (2x on a
  Retina Mac) instead of painting a logical-pixel image that GTK
  then upscaled blurry.  Caret save/restore scrapes, DrawingML
  image-tile fills, frame drop shadows, drag thumbnails and the
  ribbon's baked WordArt/equation preview tiles follow the same
  scale; PDF export was always vector and is unchanged.
- **Runtime-module bundling** — all three bundle scripts now ship
  the parts `ldd`/`otool`/`objdump` cannot see: enchant-2 spellcheck
  backends, GIO modules (incl. the libgiognutls TLS backend) with a
  regenerated `giomodule.cache`, a `certs/ca-certificates.crt` trust
  store for the update check, the GTK4 `immodules`/`media`/
  `printbackends` dirs, the GStreamer plugins, and the `dlopen`'d
  `libcrypto`.  At startup the app locates them itself: it exports
  `GIO_EXTRA_MODULES`, `GTK_PATH`, `GST_PLUGIN_SYSTEM_PATH_1_0` and
  `GSETTINGS_SCHEMA_DIR` pointing at the bundle (user-set values win),
  rewrites the cache-relative pixbuf `loaders.cache` to absolute
  paths under `$XDG_CACHE_HOME`, loads the bundled CA bundle into a
  `GTlsFileDatabase` for each update-check TLS connection, and — for
  distro enchant builds whose compiled-in provider dir is not
  relocatable — self-loads the bundled `enchant-2` backends through
  the `EnchantProvider` ABI when the broker finds no providers.
- **Bundled dictionaries + fontconfig** — all three bundles now ship
  real data files: the build host's hunspell spelling dictionaries
  land at `<bundle>/hunspell` and hyphenation patterns at
  `<bundle>/hyphen` (pattern files are kept out of the hunspell dir
  so enchant never advertises one as a language).  At startup the
  app appends the bundle root to `XDG_DATA_DIRS` — putting the
  dictionaries in reach of the enchant backends, the grammar
  checker's search-path list and the hyphenator at once — while
  `HunspellWrap` and `ut_hyphen` also probe
  `<AbiSuiteLibDir>/{hunspell,hyphen}` explicitly.  A machine with
  no system hunspell still gets spellcheck; user and system
  dictionaries keep precedence over the bundled baseline.  The
  Windows bundle stages the MSYS2 `etc/fonts` fontconfig tree
  (relocatable via fontconfig's Windows tokens) and the macOS
  bundle a generated `Resources/fontconfig/fonts.conf` plus the
  resolved `conf.d` rules — both export `FONTCONFIG_FILE` unless
  the user already set one.  Linux deliberately relies on the
  host's fontconfig and only registers the bundled `fonts/`
  collection through `FcConfigAppFontAddDir`.  Bundled `artwork/`
  (Shapes, 3D Models and Icons galleries) and the `fonts/` set are
  confirmed inside every bundle — the UI is English-only, so no
  locale files are needed.
- **Bundle verification matrix** — `dist/bundle-verify.sh` smoke-tests
  the packed output per OS.  Its Linux legs run the bundle inside real
  clean distro containers (Debian stable-slim, Ubuntu 24.04, openSUSE
  Leap 15.6) and assert that the binary starts, a `.docx` exports to a
  valid PDF, and `ldd` resolves nothing outside the bundle except the
  libc family.  The legs use docker/podman when present and otherwise
  pull the same Docker Hub image rootfs through the anonymous OCI
  registry API and run it under `bwrap` — no daemon needed, and the
  host's `/usr` cannot mask a missing bundled library.  The `macos`,
  `windows` and `freebsd` legs print their runner steps on foreign
  hosts and run real `otool`/`objdump`/`ldd` gates on matching ones;
  the macOS leg requires an arm64 machine (GitHub `macos-14` or later).
- **Signing + installer layer for the bundles** — macOS:
  `dist/sign-macos.sh` ad-hoc-codesigns every Mach-O inside-out by
  default (mandatory for the binary to launch at all on Apple
  Silicon), upgrades to a hardened-runtime Developer-ID signature
  with `--identity`/`ABINOVA_CODESIGN_IDENTITY`, and submits to
  `notarytool` + staples the ticket with
  `--notarize-profile`/`ABINOVA_NOTARY_PROFILE`; the same flags are on
  `tools/build-macos.sh`.  Windows: `dist/sign-windows.sh`
  Authenticode-signs every PE file in the bundle via `signtool`
  (cert from `ABINOVA_SIGN_SHA1`/`ABINOVA_SIGN_PFX`, RFC3161
  timestamped), and `dist/abinova-setup.nsi` builds a real NSIS
  installer — Start Menu/desktop shortcuts, Add/Remove Programs
  entry, owned `.abwn`/`.abw`/`.zabw`/`.zabwn`/`.awt` associations,
  "Open with"/Default-Apps registration for `.docx`/`.doc`/`.odt`/
  `.rtf` and friends without stealing existing handlers, and a full
  uninstaller; the build script runs both automatically when the
  tools/credentials exist.  Linux: each bundle now ships
  `install-desktop.sh`/`uninstall-desktop.sh`, which install the
  `.desktop` launcher (with `Exec=` resolved to the bundle's actual
  location), the hicolor icons, an `application/x-abinova`
  shared-mime-info package and the AppStream metainfo per-user under
  `~/.local/share` or system-wide under `/usr/local/share`.  See
  `dist/SIGNING.md` for the certificate setup.
- **Hand-rolled `.deb` packager** — `dist/make-deb.sh` wraps a staged
  Linux bundle into an unsigned `abinova_<ver>-<rel>_<arch>.deb`:
  the payload lands under `/opt/abinova-<ver>/`, `/usr/bin/abinova`
  symlinks to the bundled binary, and the desktop launcher (with
  `Exec=` pointed at `/usr/bin/abinova`), hicolor icons,
  `application/x-abinova` MIME package and AppStream metainfo install
  as tracked package files, so `dpkg -r`/`apt remove` reverses the
  whole install.  The package declares no dependencies — the bundle
  already carries its library closure.
- **macOS app-integration layer** — the bundle is a well-behaved Mac
  citizen beyond mere signing.  `Info.plist` registers the document
  types and the `GApplication` is created with
  `G_APPLICATION_HANDLES_OPEN` (macOS build only — other platforms
  keep argv handling unchanged), so Finder double-click and
  dock-drops actually reach the running app through
  `GApplication::open` instead of being silently dropped, and when
  a launch delivers documents that way the throwaway untitled
  window that activation created first is dropped — only while it
  is still pristine, so nothing typed is ever lost.  Cmd+Q is bound
  to `querySaveAndExit` on macOS
  only (Cmd+Shift+Q keeps `clearParaFormatting` there; other
  platforms are unchanged), alongside the existing Cmd+, Preferences.
  The distribution decision is documented in `dist/SIGNING.md`: the
  app is deliberately **unsandboxed** (direct Developer-ID
  distribution, not the App Store), and `dist/Abinova.entitlements`
  ships as an empty plist that `sign-macos.sh` applies via
  `codesign --entitlements` — the single documented extension point
  if a capability is ever needed.  A Gatekeeper first-run table in
  the same doc explains what users see for notarized,
  Developer-ID-but-not-notarized and ad-hoc builds.
- **Flatpak package** — a new flatpak-builder manifest at
  `io.github.janos_szenfner.Abinova.yml` (repo root) builds Abinova
  on `org.gnome.Platform`//51 with a tight permission set: Wayland +
  X11-fallback sockets, `home` filesystem access for documents, and
  dconf persistence — deliberately no `--share=network` and no CUPS
  socket (printing goes through `org.freedesktop.portal.Print`).
  The runtime already ships gtk4, enchant-2-with-hunspell,
  glib-networking + CA certs and the gstreamer stack, so the manifest
  only adds two modules — libgsf (OLE2/zip structured storage) and
  boost headers — before building Abinova itself via autotools.
  `tools/build-flatpak.sh` wraps the flow: it fetches the
  Platform/Sdk from flathub, builds, smoke-tests `abinova --version`
  inside the build sandbox, `--install` installs user-level, and
  `--bundle` writes `dist/abinova-<ver>-<arch>.flatpak`.
- **Release workflow also ships a repack Flatpak** — a second
  manifest, `io.github.janos_szenfner.Abinova.yaml`, lets the
  tag-triggered GitHub release job wrap the self-contained Linux
  bundle into `abinova-<ver>-x86_64.flatpak` on
  `org.freedesktop.Platform`//24.08 and attach it to the GitHub
  Release alongside the tar.xz, .deb and .rpm — no separate local
  flatpak-builder run needed for published artifacts.
- **Update-check platform caveats documented** — `dist/SIGNING.md`
  now records that a sandboxed `.app` MUST request
  `com.apple.security.network.client` or Check for Updates always
  reports failure; the README documents that proxy handling is GLib's
  (`*_proxy` environment variables everywhere, GNOME system settings
  where the glib-networking backend is installed — no macOS System
  Settings / Windows WinHTTP integration, so corporate-proxy users on
  those platforms set `https_proxy`) and that the first update check
  on Windows may trigger an expected Defender Firewall prompt.  No
  code change.
- **Dead preprocessor branches resolved** — `TOOLKIT_*`,
  `XP_TARGET_*`, `XP_MAC`, constant `XAP_DONTUSE_XOR`; OS/compiler
  macros kept for future GTK4 ports to Windows/macOS.
- **Dead-code elimination pass** (~6.3k lines) — removed all `#if 0`
  regions, never-enabled feature toggles
  (`ENABLE_RESOURCE_MANAGER`, `BUILD_ODT_GCT`, `ENABLE_UCS2_STRINGS`,
  `BIDI_RTL_DOMINANT`, `ABI_GRAPHICS_PLUGIN`, `EXPORT_XPM_TO_BMP`,
  `CHECKED_ENDIANNESS`), the unused `UT_Mutex` wrapper and
  `XAP_Resource`/`XAP_ResourceManager` classes (zero call sites),
  three orphan headers, and a handful of uncalled helper functions
  and dead stores — no behavior change.
- **`Old-Doc/` removed** — the folder holding historical pre-experiment
  documentation (old README/NEWS/ChangeLog/INSTALL/AUTHORS, design
  notes) deleted along with its `EXTRA_DIST` entries.
- **Credits feature removed** — ribbon Help button, classic Help menu
  item, `helpCredits` edit method, menu id, label/status strings,
  stock/toolbar icons, gresource alias, build refs, `credits.html`
  pages and nav links in all help locales.
- **`flatpak/` removed** — the stale upstream Flatpak manifest
  (old `com.abisource.AbiWord` app id, `abiword` command, patches
  for dependencies of long-deleted plugins) was deleted; it was
  not referenced by the build.
- **Classic menubar removed — ribbon is the only UI** — the
  `EV_UnixMenuBar` widget and the Help → Interface
  "Classic Menus"/"Ribbon" toggle were removed along with the
  `viewClassicUI`/`viewRibbonUI` edit methods, the `RibbonUI`
  preference, and the `HELP_UI*` menu ids/strings. `EV_UnixMenu`
  remains as the action/model container that backs the ribbon's
  `menu.*` GActions and the right-click context menus.
- **Plugin system removed entirely** — `xap_Module`,
  `xap_ModuleManager`, `xap_UnixModule`, the plugin-manager dialog
  (xp + gtk + `.ui`), `TOOLS_PLUGINS` menu/action/edit method, the
  `AutoLoadPlugins` preference and Options checkbox, `plugins/` and
  `src/plugins/` trees, `m4/plugin-list.m4` and the generated
  `plugin-*.m4` machinery, plus every configure/Makefile plugin
  hook. All former functionality is compiled into `libabinova`.
- **UI localization removed — English only** — `po/` (all `.po`
  catalogs and generated `.strings` files), `AP_DiskStringSet`,
  `XAP_DiskStringSet`, `loadStringsFromDisk`,
  `UT_getFallBackStringSetLocale`, the `StringSet`/
  `StringSetDirectory`/`UseEnvLocale` preferences, the Options
  language picker, the `--dumpstrings` debug flag, and localized
  desktop/metainfo entries. The UI always uses the built-in
  English string set; document-language features are unaffected.
- **French and Polish help removed** — the `help/fr-FR/` and
  `help/pl-PL/` documentation trees, the help-window language
  picker, and the `howtotranslation.html` guide (the localization
  system it documents is gone). Remaining en-US help no longer
  references the Plugin Manager dialog, the classic menubar or
  upstream `abisource.com` links (BugZilla/mailing list/CVS
  instructions replaced by the project repository).
- **`tools/` cleanup — Perl replaced by Python, dead scripts
  removed** — `cdump.pl` (the build-time image→C-array generator
  used for `ap_wp_sidebar.cpp`) and `generate-rtf.pl` (RTF keyword
  table generator) were replaced by `cdump.py` and
  `generate-rtf.py`; the Python versions produce byte-identical
  output and the RTF generator now emits the `bsearch`ed keyword
  table in strict `strcmp` order instead of trusting input-file
  order. `rtf-keywords.txt` was resynced with the shipped headers
  (15 missing keywords added — `abiembed`, `abilatexdata`, `rdf*`,
  `svgblip`, `brdrnone`, `deltamoveid`, `fillColor`, `ftech` and
  more — plus ordering fixes). Dead scripts removed:
  `generate_changelog.php` (immediately `die()`d — SVN-era) and
  `generate_changelog.py` (unused release-tag tooling).
  `release.sh` was rewritten for Abinova — version read from
  `configure.ac`, `abinova-*` tarballs, current branch, optional
  `SKIP_DISTCHECK`/`NO_GPG`. `clang-fmt.py` retained.
- **`user/wp/` data reduced** — `readme.txt`/`readme.abw` (stale
  upstream release notes, unreferenced by any code) removed, and
  the 72 per-locale `system.profile-*` files collapsed into a
  single `system.profile`: the locale-dependent defaults are now
  derived in `AP_Prefs::overlaySystemPrefs()` (ruler inches for
  en-US, cm elsewhere; RTL default for ar/dv/fa/he/ps/syr/ur/yi;
  smart quotes off under KOI8 encodings), while `system.profile`
  remains the administrator-override hook applied last. The
  `DefaultPageSize`/`DocumentLocale` attributes formerly carried
  by the eu/ro profiles had no corresponding preference keys and
  were dead weight.
- **Root directory audit** — removed `Doxyfile` (stale upstream
  Doxygen config, no docs pipeline), `dumpstrings.pl` (served the
  removed `--dumpstrings` flag), root `abiword.png` (unreferenced —
  the bundled icons under `icons/` are used instead) and the stray
  tracked test artifact `Untitled1.saved`. `AUTHORS.md` rewritten
  (it pointed at the deleted `AUTHORS.old` and listed the upstream
  maintainer). Desktop entry rebuilt: MimeType list now matches the
  actually-registered importers (added `x-abinova`, DOCX, EPUB,
  Markdown, LaTeX, MHT, WordPerfect, MS Works; removed dead-plugin
  formats). AppStream metainfo fixed: GitHub URLs, modern
  `<developer id=…>` tag, gettext tag and upstream 3.x release
  history dropped — `appstreamcli validate` passes. `abinova.keys`
  gained the `application/x-abinova` association.
- **Application ID renamed to `io.github.janos_szenfner.Abinova`**
  — the GApplication id (single-instance/D-Bus name), the
  gresource prefix `/com/abisource/Abinova` →
  `/io/github/janos_szenfner/Abinova`, the desktop file →
  `io.github.janos_szenfner.Abinova.desktop` (`Icon=abinova`), the
  metainfo file + `<id>`/`<launchable>`, and the icon-theme name
  (`abiword` → `abinova`, icon files renamed accordingly).
  `AC_INIT`'s bug-report URL now points at the GitHub repository.
  Internal `abiword-*` stock-icon identifiers and RDF/format
  identifiers are unchanged.
- **`.abwn` document header updated** — the informational comment
  now points at `https://github.com/janos-szenfner/Abinova` and
  names Abinova as the generator (the AWML doctype, namespaces and
  `abiword.*`/`dc.format` metadata keys are format identifiers and
  remain for compatibility).
- **Dead files removed** — `gr_UnixCairoImage`, `ut_PerlBindings`,
  `ut_stack`, dialog stubs, duplicate `ODc_Crypto`,
  `ie_exp_WordPerfect`, orphaned test fragments, `linkgrammarwrap`
  (unused since the hunspell switch), `--enable-menubutton` code.
- **Vendored third-party libraries** — `librevenge 0.0.6`,
  `libwpd 0.10.3`, `libwpg 0.3.4`, `libwps 0.4.14` (upgraded from
  0.4.11), `wv-1.2.9`, `hunspell-1.7.4` (upgraded from 1.7.0 —
  faster ICONV tries, lower dictionary memory use, XDG dictionary
  dirs, compound/affix/morphology fixes and a word-acceptance trace
  API) — all built as noinst convenience libs; no external downloads
  needed. The 43 MB `link-grammar-5.12.5` tree was dropped.
- **Build hardening** — `autoreconf` fixed for modern autoconf;
  vendored `AX_*` macros; GTK-only configure; `omml_xslt` install dir
  moved to `ABIWORD_DATADIR`; build-tree libtool in the test wrapper.
- **Historical documentation removed** (formerly `Old-Doc/`); `README.md`
  (feature overview + per-commit modification log) and this
  `CHANGELOG.md` (categorized changelog) carry the experimental
  no-warranty notice.
- **README restructured** — table of contents added; the
  NotebookBar ribbon description reorganized into a tab-by-tab
  section (File/Home/Insert/References/Layout/Review/View/Help +
  contextual Table/Equation tabs); stale claims fixed (remaining
  plugins, Mermaid rendering, `plugins/` layout row).
- **`.abw` format documented** — new README section covers the
  AWML document structure, content model, `props` syntax, all
  format extensions in this fork (`fileformat="1.2"` nested
  anchors, `text-*` effects, `frame-*` arrangement state, math
  `display`/`latexid`, `section-break`, `toc-level`,
  `annotation-resolved`) and an honest ODF-coverage comparison.
- **Classic menubar/embedded layouts deleted** — the ribbon is the
  only chrome: `ap_Menu_Layouts_MainMenu.h` (384-line classic File/
  Edit/View/… layout) and `ap_Menu_Layouts_Embedded.h` are gone;
  `ap_Menu_Layouts_All.h` keeps an empty `Main` stub so
  `EV_UnixMenuBar` still owns the shared action group and label set
  that the ribbon buttons and the right-click context popovers
  (`ap_ML_Context*.h`, all retained) resolve against.
- **Plugin-era dynamic menu API removed** — with no plugins left,
  nothing could mutate menus at runtime: `EV_Menu::addMenuItem`,
  `EV_Menu::_doAddMenuItem`/`EV_UnixMenu::_doAddMenuItem`,
  `EV_Menu_Layout::addLayoutItem`/`addFakeLayoutItem`/`m_iMaxId`,
  `EV_searchMenuLabel`, and the whole `XAP_Menu_Factory` mutation
  surface (`getNewID`, `addNewMenuAfter/Before`, `removeMenuItem`,
  `resetMenusToDefault`, `addNewLabel`, `removeLabel`,
  `resetLabelsToDefault`, `createContextMenu`, `removeContextMenu`,
  `GetMenuLabelSetLanguageCount`, `GetNthMenuLabelLanguageName`)
  deleted — the factory is now a pure static-table lookup
  (`CreateMenuLayout`/`FindContextMenu`/`CreateMenuLabelSet`).
  `xap_Menu_LabelSet.h` reduced to nothing and deleted.
- **Mail-merge feature removed** — intentional: the ribbon never
  mapped it. `ie_mailmerge.cpp/.h` (787 + 170 lines), the `--merge`
  CLI option, `AP_Convert::setMergeSource` plus its
  Save/Print listener classes, `PD_Document`'s merge map
  (`getMailMergeField`/`mailMergeFieldExists`/`setMailMergeField`/
  `clearMailMergeMap`/`m_mailMergeMap`), `ap_Args` plumbing,
  DLG_MailMerge_* strings and `test/wp/mailmerge/` fixtures all gone.
  `MERGEFIELD` field import stays for DOC/DOCX compatibility —
  `fp_FieldMailMergeRun` now always renders `«fieldname»`, matching
  Word's unmerged display, instead of consulting a map nothing could
  populate.
- **Remaining mail-merge field machinery removed** — the dedicated
  `mail_merge` field type is gone entirely (`fd_Field::FD_MailMerge`,
  `fp_FieldMailMergeRun`, `FIELD_UPDATE_MAILMERGE`, the `mail_merge`
  field catalogue entry and strings, the DOCX importer/exporter
  branches, and the whole `w:mailMerge`/`w:odso`/`convMailMergeEsc`
  settings-element validation block). Old documents still open
  safely: DOCX `MERGEFIELD` fields (both `w:fldSimple` and complex
  `w:fldChar`/`w:instrText` forms) now degrade to their stored result
  text (`«FieldName»` or the last merged value), and the `.doc`
  importer's `F_MERGEFIELD` emits the same literal text — matching
  how other unsupported field types fall back, and how Word renders
  an unmerged merge field.
- **Evolution Data Server integration removed** — configure.ac no
  longer detects `evolution-data-server`/`libebook`; the
  `WITH_EVOLUTION_DATA_SERVER` blocks resolved to their non-EDS
  paths; the `IE_Imp_RDF_VCard`/`IE_Imp_RDF_VCard_Sniffer` importer
  classes (only reachable through that integration) deleted from
  `ie_imp_RDF.*` while `IE_Imp_RDF` and `IE_Imp_RDF_Calendar` stay.
- **Permanently-disabled RDF contact paths removed** —
  `AP_MENU_ID_RDFANCHOR_EXPORTSEMITEM` (dead item in the RDF-anchor
  context menu) and `AP_MENU_ID_RDF_SEMITEM_NEW_CONTACT_FROM_FILE`
  (in no layout, vCard import was an upstream stub) deleted with
  their edit methods (`rdfAnchorExportSemanticItem`,
  `rdfInsertNewContactFromFile`), action entries, label strings and
  the `ap_GetState_RDF_Contact` state function.
- **Optional libFuzzer/ASan build + first importer harness** —
  `tools/build-fuzz.sh` maintains a clang
  `-fsanitize=fuzzer-no-link,address` instrumented copy of the tree
  under `fuzz-build/tree` (the main tree stays GCC) and builds every
  `fuzz/fuzz_*.cpp` into a fuzz binary. The first harness,
  `fuzz/fuzz_abw.cpp`, feeds bytes through the native `.abw`/`.abwn`
  sniff + import path (`IE_Imp::fileTypeForContents` then
  `PD_Document::readFromFile` on an in-memory GsfInput) under a
  headless `AP_UnixApp`; a seed corpus lives in `fuzz/corpus/abw`.
  Crashes, timeouts and OOMs are written as `crash-*`/`timeout-*`/
  `oom-*` reproducer files under the `-artifact_prefix` directory.
- **Fuzz harnesses for the binary importers** — `fuzz_doc`
  (legacy Word `.doc` through the vendored wv parser), `fuzz_rtf`
  and `fuzz_wpd` (WordPerfect through vendored libwpd) join
  `fuzz_abw`, all sharing the same sniff+`readFromFile` plumbing in
  the new `fuzz/fuzz_common.h`. Seed corpora live in
  `fuzz/corpus/{doc,rtf,wpd}` — small in-repo `.doc`/`.rtf`
  fixtures plus hand-built minimal WP6 `.wpd` files exercising the
  header, index, single/variable/fixed-length function-group
  parsers.
- **Fuzz harnesses for the container importers** — `fuzz_odt`,
  `fuzz_docx` and `fuzz_mht` cover the zip-based and MHTML entry
  points. Bounded runs found and fixed real importer bugs:
  double-`g_object_unref` on corrupt zip members in both the ODF and
  OOXML XML-stream parsers, a NULL `std::string` assignment for
  ragged XHTML table rows, an unsigned-underflow bounds check in the
  PNG memory reader, and zip-bomb whole-member materialization —
  declared member sizes are now capped by
  `UT_MAX_ARCHIVE_MEMBER_SIZE` (256 MB) across the ODF, OOXML, EPUB,
  crypto and shared-XML importers. Also fixed an
  `ODi_StreamListener` constructor that dereferenced a null
  `ODi_ElementStack*` in its initializer list (latent UB that clang
  folds into a null element-stack pointer). Seed corpora live in
  `fuzz/corpus/{odt,docx,mht}`, including a saved zip-bomb
  reproducer.
- **Fuzz smoke target + crash-reproducer regression wiring** —
  `make check-fuzz` (`tools/check-fuzz.sh`) replays every built
  `fuzz_<fmt>` target over its `fuzz/corpus/<fmt>` seeds plus pinned
  reproducers in `fuzz/regress/<fmt>/`; it is non-failing by default
  (skips when the instrumented build is absent) and
  `FUZZ_CHECK_STRICT=1` turns any crash into a failure.
  `tools/fuzz-add-reproducer.sh <fmt> <artifact>` pins a
  `crash-*`/`oom-*`/`timeout-*` artifact into the regression corpus
  and replays it on the spot. Seed corpora gained edge-case inputs
  (truncated/corrupt/garbage variants) per format, and the known
  `doc07_float.doc` layout hang is pinned under
  `fuzz/regress/doc/` until DOC19 fixes it.
- **Vendored-library CVE inventory + direct-parser fuzz targets** —
  `thirdparty/VENDORED.json` now records a per-library CVE review
  (`advisories`/`advisory_note` with affected ranges and fixed-in
  versions, checked against NVD and Debian OSV): every vendored
  version is currently past all published CVEs, and wv-1.2.9 is
  documented as effectively maintained in-tree given its dead
  upstream and local hardening patch set. New fuzz targets
  `fuzz_libwpd`, `fuzz_libwpg` and `fuzz_libwps` feed bytes straight
  into the vendored parsers' public APIs (bypassing the importer
  glue, at parity with upstream's own `*fuzzer.cpp` drivers) using
  the librevenge dummy generator sinks — the dummy generators are
  now compiled into `librevenge.la`. Seed corpora live in
  `fuzz/corpus/{libwpd,libwpg,libwps}` (regenerate with
  `tools/mkvendseeds.py`); all three replay clean and survived 15s
  bounded runs with zero crashes.
- **Fuzz harnesses for the remaining importers** — `fuzz_epub`,
  `fuzz_xhtml`, `fuzz_md`, `fuzz_tex`, `fuzz_wps` and `fuzz_wpg`
  close the format-coverage gap: every claimed import format now has
  a `fuzz_<fmt>` target pinned through the sniff+`readFromFile` glue
  (`.wps`/`.wpg` exercise Abinova's importer entry points, unlike
  the raw `fuzz_libwps`/`fuzz_libwpg` vendored-API drivers). The new
  targets immediately found and fixed real bugs: a
  heap-buffer-overflow in `UT_go_url_resolve_relative` when a
  Markdown image is imported with an empty base URI (stream loads
  have no filename), a LaTeX sniffer suffix table whose leading-dot
  entries could never resolve `.tex`/`.latex`/`.ltx`, and two
  infinite loops in the LaTeX importer on a trailing backslash
  (one grew `pending` until OOM, the other spun in `_parseText`).
  Seed corpora live in `fuzz/corpus/{epub,xhtml,md,tex,wps,wpg}` and
  both fuzzer-found reproducers are pinned under
  `fuzz/regress/tex/`.
- **Sanitizer suite gate (`make check-asan` / `make check-ubsan`)** —
  `tools/check-san.sh` maintains a scratch
  `-fsanitize=address,undefined` build under `san-build/tree/`
  (rsync'd sources, configured `--with-sanitizer`, incremental
  rebuilds thereafter) and runs the whole `make check` suite inside
  it: the unit suite under ASan+UBSan+LSan and the `rt-check`
  round-trip corpus through the instrumented binary. It is opt-in and
  the gate is real — bringing it green surfaced and fixed an
  uninitialized `m_bSplitDocument` read on the MHT export path, bound
  edit-bindings dropped unfreed by `EV_EditBindingMap::removeBinding`
  and `resetAll`, a menu label leaked by `EV_Menu_LabelSet::addLabel`,
  a `PP_AttrProp` leaked per footnote/endnote insert, unchecked
  `fl_BlockLayout*` downcasts on non-block layout siblings,
  `free`/`delete[]` allocator mismatches on document buffers, a
  dangling broken-cell cache in split table containers, and a
  use-after-free of a fragment whose format change could recreate it.
- **Valgrind corpus gate (`make check-valgrind`)** —
  `tools/check-valgrind.sh` converts a bounded corpus — one
  representative fixture per importer (abw/doc/odt/docx/wpd/tex/md/
  rtf/mht/txt) — to PDF on the normal build under
  `valgrind --leak-check=full --errors-for-leak-kinds=definite`, so any
  memcheck error or definite leak fails the leg; `tools/valgrind.supp`
  holds the suppressions for leaks owned by third-party startup code
  (gio/GVFS module singletons, fontconfig/expat/cairo caches).
  Opt-in, and it skips cleanly when valgrind or the built binary is
  absent.
- **Code coverage tooling (`--enable-coverage` + `make coverage`)** —
  configuring with `--enable-coverage` compiles the `src/` tree with
  gcov instrumentation (`--coverage` on the AF/TEXT/IMPEXP/WP
  `CPPFLAGS` chain and the link flags, `-O0` for accurate line
  attribution). After exercising the code (`make check`), the new
  `make coverage` target captures the counters with the vendored
  lcov 1.16 in `tools/lcov/` (perl + gcov only — no system lcov
  needed), filters the report down to first-party sources, renders an
  HTML report to `coverage-html/` and writes the standard lcov
  tracefile `coverage.info` plus a one-screen
  `coverage-summary.txt`. All coverage artifacts are gitignored.
  `make coverage` also prints a per-directory breakdown
  (`tools/coverage-dirs.sh`, written to `coverage-dirs.txt`) covering
  `af/{util,xap,ev,gr,tf}`, `text/{fmt,ptbl}`, `wp/impexp` and
  `wp/ap/{xp,gtk,grammar}` with per-subdirectory rows, and
  `tools/coverage-dirs.sh coverage.info --worklog .devin/WORKLOG.md`
  records a dated baseline table. Baseline measured on this tree:
  45.2% lines / 54.4% functions from `make check` alone.
- **af/xap framework glue covered by the headless test suite** — new
  `TF_Test` suites exercise `xap_Prefs` (schemes, typed values,
  recent/geometry/font/log handling, XML load-save round-trips),
  `xap_EncodingManager` (iconv conversion, locale/codepage/charset
  tables, CJK and smart-quote paths), `XAP_Dictionary`, `XAP_Log`,
  `XAP_Args`, status-bar and fake-clipboard plumbing, resource
  managers, the dialog factory plus the xp-side dialog state
  containers, `XAP_App` and `AD_Document`. `af/xap/xp` line coverage
  rose from ~46.8% to 68.7%.

- **Legacy pre-Word97 pictures import from `.doc`** — the
  `SUPPORTS_OLD_IMAGES` path now actually works end to end:
  `wvGetPICF` dispatches on the payload bytes (an
  OfficeArtInlineSpContainer/BSE/blip record means the Word8 path,
  anything else means the pre-97 "old graphic" header + raw
  bitmap/metafile path) instead of trusting `mfp_mm`, and the
  vendored wv build gained `MATCHED_TYPE` for little-endian hosts so
  `write_*ubit` stops emitting byte-swapped headers in the escher
  wrapper it synthesizes around legacy picture data. Crop and scale
  are honored too: PICF goal size × mx/my scale and legacy header
  crops are imported, the inline shape's OfficeArt `cropFrom*`
  properties are mapped to the image crop attributes, and floating
  images get `cropFrom*` mapped to the frame's `image-src-rect`.
  A per-picture stream leak in the importer was closed along the
  way.

- **Embedded OLE objects in `.doc` are no longer dropped** — an
  `EMBED` field whose `sprmCPicLocation`/`sprmCFOle2` marker names an
  `ObjectPool/_<id>` storage now falls back to the object's stored
  presentation when the field result produced no picture: `\003PRINT`
  (MFPF header + WMF), `\003EPRINT` (EMF), then an image payload
  wrapped in `\001Ole10Native` (package objects), and finally a gray
  placeholder box so the object stays visible. Picture chars (0x01 /
  0x08) inside a field *result* now reach the image handlers instead
  of being buffered as field text — they carry the object's on-screen
  presentation — and an emitted field-result picture suppresses the
  ObjectPool fallback so nothing is inserted twice. The bare U+0001
  OLE marker also tries the object storage when no PICF parses.
- **WMF pictures actually render** — the libwmf importer now
  rasterizes through its GD/PNG backend instead of converting to SVG:
  the resulting `FG_GraphicVector` images painted blank in our cairo
  renderers, while PNG output renders everywhere (embedded `.doc`
  metafiles and standalone `.wmf` imports alike).
- **`.doc` image bytes extractable via a clean wv API** — vendored
  `wv-1.2.9` gains `wvGetDocEscher`/`wvGetStoreBlip`/
  `wvFindBlipBySPID`/`wvExtractBlipData` helpers over the OfficeArt
  blip store (FBSE-embedded, `foDelay`-deferred and bare
  `OfficeArtBlip` slots), with the blip payload stream's ownership
  made explicit (`wvReleaseBlip` now frees it — store slots used to
  leak one stream per blip per parse). A new `wvblip` debug tool in
  `thirdparty/` lists or dumps the pictures in a `.doc`, and
  `tools/mkdoc07.py` generates the synthetic picture fixtures used
  to verify it.
- **Floating pictures in Word 97+ `.doc` render** — an
  `OfficeArtBlip` PNG/JPEG anchored by an `FSPA` (the U+0008
  embedded-object marker) now flows through the image pipeline into
  a positioned `frame-type:image` frame at the anchor's recorded
  size and page/paragraph coordinates, instead of importing as
  invisible text. Blip payload ownership in the importer was
  hardened at the same time: both the legacy PICF path and the
  floating path now extract bytes through `wvExtractBlipData`
  (which consumes the stream) and release the `Blip` afterward, so
  no stream pointer is left dangling and blip names no longer leak.
- **Page/column bookkeeping and ruler-info paths hardened** — the
  code that reflows pages for Web/Normal view and feeds the rulers
  dereferenced page column leaders, footnote/annotation containers and
  section-layout pointers guarded only by debug asserts (or not at
  all), so a page in a transient state during relayout could crash the
  release build. All of those lookups are now null-checked, the
  top/left ruler info structs reset through a proper `reset()` instead
  of an in-place destroy-and-placement-new, and typed property lookups
  use checked casts. Two wrong-index scans were also fixed: the
  per-page page-break search only ever inspected the first column
  row, and footnote/annotation height accounting compared the wrong
  column leader.

- **RTF importer buffer types cleaned up** — keyword and parameter
  buffers in the `.rtf` importer are now declared `char`/`char*`,
  matching the NUL-terminated control-word strings they hold, instead
  of `unsigned char` forced through a `reinterpret_cast` at every
  `strcmp`/`atol`/`strncpy` call site (~160 casts removed; the few
  remaining ones sit at genuine byte boundaries — gsf reads, byte
  buffers, UCS-4 span views). Import behavior is unchanged.
- **Markdown math imports as real equations** — inline `$…$` and
  fenced `$$…$$` blocks now become real equation objects (PTO_Math):
  the LaTeX source is parsed by the built-in typesetter, stored as
  MathML + LaTeX data items, and typeset live (fractions, radicals,
  scripts, sums/integrals, matrices, align environments). Sources
  that fail conversion keep the old centred-italic plain-text
  fallback.
- **LaTeX math imports as real equations** — `.tex` math
  environments (`equation`, `displaymath`, `eqnarray`, `align`,
  `math` and their starred forms), inline `$…$`/`\(…\)` and display
  `$$…$$`/`\[…\]` math now become real equation objects (PTO_Math)
  through the same shared helper as the Markdown importer, instead
  of centred italic source text. Unconvertible sources keep the
  italic plain-text fallback.
- **Embedded media objects** — inserting video/audio from the Media
  popover now stores the media stream inside the document as a
  playable object (poster frame with a play badge; double-click plays
  through GTK4 `GtkMediaFile`/`GtkVideo`) instead of inserting a
  `file://` link. Media survives `.abwn` saves and `.docx`
  round-trips (exported under `word/media/*` with Word-compatible
  `a:videoFile`/`a:audioFile`/`p14:media` markup and re-imported as
  media objects). Unsupported file types keep the `file://` link
  fallback, and the Object popover's "Embedded Object…" embeds any
  file with system-handler activation.
- **Media dropdown "Browser" rows work** — the Media popover's
  "Video Browser…" and "Audio Browser…" entries previously did
  nothing; they now open the file picker and embed the chosen media
  the same way "from File" does.
- **Object > "Embedded Object…" row actually works** — the row was
  wired but dead: `insEmbeddedObject` sat out of alphabetical order
  in the binary-searched edit-method table, so the lookup always
  missed and the button silently did nothing. The table is fully
  sorted again (the same misplacement was hiding `dlgFont` behind
  `dlgImageProperties`); the row now opens a file picker, embeds
  any file as a document data item with an icon poster, and
  double-click opens it in the system handler.
- **Markdown export preserves equations** — math objects now write
  back to `.md` as `$…$` (inline) or `$$…$$` (display) LaTeX instead
  of being dropped; documents without a stored LaTeX source fall
  back to converting the MathML, so equations round-trip through
  Markdown.
- **Round-trip corpus harness in `make check`** —
  `tools/rt-check.sh` (run as the new `unix/rtwrap.sh` automake test)
  converts a curated matrix of fixtures — native `.abw`, `.docx`,
  `.odt`, `.rtf`, `.doc`, `.wpd`, `.md`, `.txt`, `.mht` — through the
  docx/odt/rtf/doc/abwn/html/txt/md exporters, validates each output's
  structure (zip members + stored mimetype for containers, XML
  well-formedness for `.abwn`, magic bytes for RTF), re-imports it and
  asserts the normalized text survives the round-trip; image fixtures
  additionally assert the image data-item count is preserved. Any
  failed export, structural defect, text difference or lost image
  fails `make check`.
- **GTK dialog smoke test in `make check`** — the new
  `unix/dlgswrap.sh` test drives `dialog-smoke`, which walks every
  dialog registered in the dialog-factory table, opens it on a
  display (`xvfb-run` when available, otherwise the live
  `DISPLAY`/`WAYLAND_DISPLAY`, skipping when neither exists) and
  fails on GTK/GLib criticals, crashes or hangs; each dialog runs in
  its own process under `timeout` so failures are attributed per
  id. Known-defect dialogs are listed explicitly as expected
  failures, not silently tolerated.
- **Portability guard in `make check`** — `tools/portguard.sh` (run
  as `unix/portwrap.sh`) asserts no `/tmp` string literals in
  shipped code and no new Unix-only API calls (`unistd.h` functions)
  in cross-platform `xp` sources beyond a checked-in baseline.
- **Remaining hard-coded temp paths removed** — the RTF importer's
  fallback directory and the clipboard-dump debug path now use
  `g_get_tmp_dir()` instead of a literal `/tmp`.
- **ODF export writes well-formed comment bodies** — a comment's body
  paragraphs used to be serialized across the open tags of the
  paragraph the comment was anchored in, producing malformed
  `content.xml`; they now nest inside `office:annotation`.
- **`.abwn` export declares the `text:` namespace** — documents
  imported from ODF keep `text:note-citation` attributes on footnote
  fields; saving them to `.abwn` used to emit an unbound prefix,
  producing malformed XML.
- **RTF export table-cell parse bounded** — a table row whose
  cell-width property lacked a `/` separator could read past the end
  of the property list and never advance, hanging the export.
- **Full-format round-trip matrix in `make check`** — `rt-check.sh`
  gained export-only and import-only legs plus whole-directory
  conversion sweeps, and its matrix now covers every importer and
  exporter (docx, odt, rtf, doc, abw/abwn/zabw, epub, mht, xhtml/html,
  tex/latex, md, txt, wpd, psitext/psiword) with a feature-complete
  fixture exercising styles, lists, notes, comments, tables, images,
  math, TOC, fields, links, headers/footers and sections.
- **wp/ap/xp app layer covered by the headless test suite** — new
  `TF_Test` suites sweep the full registered edit-method table
  (~630 methods invoked in-process against a real widget-less
  document/view under a signal+watchdog guard, with headless-only
  failures pinned by name), every menu action's state/dynamic-label
  hook and every toolbar action's state hook in both unselected and
  selected views, the toolbar icon ID/name/data lookup tables,
  `AP_Convert` headless file conversion, and `AP_Preview_Abi`
  construction/drawing across the non-scroll preview modes.
  `wp/ap/xp` line coverage rose from ~25% to ~47%.
- **Coverage ratchet (`make check-coverage`)** — the new
  `check-coverage` target runs the whole `make check` suite in an
  `--enable-coverage` build, regenerates the lcov report, and fails
  when total first-party line coverage regresses below the 50% floor
  enforced by `tools/coverage-gate.sh` (`COVERAGE_MIN_PCT` overrides
  the floor). The `ap_KeyBindings` test suite now also loads the
  emacs and vi compatibility key maps plus their operator-prefixed
  sub-maps, pinning representative bindings and the dead-key tables.
- **GTK dialog instantiation smoke carries `wp/ap/gtk` coverage** —
  measured with gcov counters reset between runs: the headless suite
  alone covers just 1.5% of `wp/ap/gtk` lines, and adding the
  `dialog-smoke` instantiation pass (every factory-registered dialog
  constructed, presented and dismissed on a display) lifts the
  directory to 49.4% and total first-party coverage from 49.3% to
  59.6% — the on-display smoke is what keeps every dialog's
  constructor and `.ui` load path under test.
- **Scripted-interaction driver pushes `wp/ap/gtk` coverage past
  60%** — the new `unix/drvwrap.sh` test drives `ui-drive`: every
  factory-registered dialog gets its widget tree exercised for real
  (notebook/stack pages, popovers, list rows, entries, buttons), a
  main window's ribbon/panes are walked, and the `AbiWidget` public
  API is driven on a staged scratch document — `wp/ap/gtk` line
  coverage rose from ~50% to ~67%. The pass surfaced and fixed real
  bugs: message boxes and the frame impl assumed the frame toplevel
  is always a `GtkWindow` (it is a plain widget under `AbiWidget`
  embedding), and the `AbiWidget` change-listener cast every top
  change record to a span record even when the record was another
  type, reading past the allocation.
- **`ui-drive --ev` leg carries `af/ev/gtk` + `af/gr/gtk` coverage
  past 60%** — the scripted-interaction driver gained an
  event-plumbing and cairo-graphics leg on a live frame:
  `EV_UnixMenu` lazy action creation, activation and boolean/radio
  state changes, popup menu synthesis, `EV_UnixMouse` and
  `ev_UnixKeyboard` entry paths driven with the null current event
  the GTK handlers forward outside a real dispatch (the
  `gdk_*_event_get_*` getters are `g_return_val_if_fail`'d, so the
  modifier maps and edit-event-mapper dispatch all execute),
  keysym→UCS conversion, the full graphics cursor-name table, image
  codec and blip-effect rendering, print graphics, and media-embed
  fixtures that drive the GtkMediaManager path. `af/ev/gtk` line
  coverage rose from 38.3% to 64.6% and `af/gr/gtk` from 43.8% to
  71.1%.
- **`ui-drive --fmt` leg carries `text/fmt/gtk` coverage past
  40%** — the scripted-interaction driver gained a Wayland-focused
  leg for the gtk half of the view layer: the full `FvTextHandle`
  mode/position/visibility/drag API with real gesture emissions and
  draw-callback snapshots, in-view selection handles driven through
  `setVisualSelectionEnabled`, `extSelToXY` and scroll re-updates,
  the paste options tag end to end (a real copy→paste through the
  live Wayland clipboard arms the floating tag and every popover
  entry — Merge, Keep Text Only, Keep Source, Paste Special, dismiss
  — runs the actual apply-paste-option path), visual text drags that
  build the GDK drag content providers out to `gdk_drag_begin`,
  inline-image drags located by probing the document-position→pixel
  map, and positioned-frame drags through the frame-edit state
  machine. The wrapper prefers `GDK_BACKEND=wayland` on a live
  compositor and falls back to the default backend; `text/fmt/gtk`
  line coverage rose from 22.2% to 87.3%.
- **`make check` no longer pops test windows on your desktop** — the
  display-driving test wrappers (`unix/dlgswrap.sh`,
  `unix/drvwrap.sh`) now prefer `xvfb-run` whenever it is installed,
  falling back to the live `DISPLAY`/`WAYLAND_DISPLAY` only when it
  is absent. Running the suite on a logged-in desktop used to open
  dozens of real dialog windows on screen. Wayland and GDK backend
  hints are stripped before re-entering under Xvfb so GTK cannot
  redirect the windows back to the real session, and
  `ABINOVA_TEST_LIVE_DISPLAY=1` forces the live display for legs that
  genuinely need it (portal-mediated file choosers, the `--fmt`
  leg's Wayland-backend paths).
- **Xvfb test runs can no longer leak onto a live Wayland
  session** — the display-driving wrappers now pin
  `GDK_BACKEND=x11` under `xvfb-run` instead of merely unsetting
  `WAYLAND_DISPLAY`. GTK4's Wayland backend falls back to the
  default `wayland-0` socket in `XDG_RUNTIME_DIR` when the
  variable is unset, so on a machine with a live compositor the
  old scrub still let test dialogs open on the user's real
  session and die on protocol errors.
- **Coverage ratchet raised to a 65% floor (measured 67.7%)** —
  `tools/coverage-gate.sh` and the `make check-coverage` target now
  fail when total first-party line coverage regresses below 65%
  (was 50%). The push over the bar came from a new kitchen-sink
  corpus: `tools/mkcov11.py` generates `test/wp/cov11/cov11.docx` —
  exercising the OOXML importer's full element matrix
  (paragraph/run properties, tabs, fields, hyperlinks, bookmarks,
  `sdt`, `proofErr`, ruby, smartTag, move/perm ranges, notes,
  comments, numbering, inline and every anchor-wrap DrawingML mode,
  WPS and VML textboxes, OLE objects, merged/nested/floating
  tables, OMML math, two `sectPr` sections) plus its
  styles/numbering/fontTable/footnotes/endnotes/comments/theme/
  header/footer parts — `cov11.odt` (automatic styles, fields,
  notes, frames, lists, sections, index marks) and a placeable
  `cov11.wmf`, all wired into `tools/rt-check.sh` alongside a new
  `enc:` leg that drives the `ABINOVA_PASSWORD` encrypted-ODT
  export path (`ODc_Crypto`) headlessly. The new corpus surfaced
  and fixed a real crash: exporting a positioned image with no
  wrap-mode property crashed the DOCX exporter on a NULL `strcmp`.
  Per-directory gains include `wp/impexp/openxml` 57.5% -> 73.2%
  and `wp/impexp/odf` 68.5% -> 79.9%.
- **Coverage ratchet raised to a 70% floor (measured 70.5%)** —
  the final coverage push added a `PX_ChangeRecord` undo-record
  unit suite, table-sum-field and inline-SVG fixtures, and
  round-trip sweeps over the whole fuzz seed corpora (epub, xhtml,
  markdown, tex, wpg, wps, libwpd/libwpg/libwps). It surfaced a
  real crash: a `sum_rows`/`sum_cols` field placed outside a table
  dereferenced a NULL table strux when rendering or printing — it
  now displays `???` like Word does.
- **Committed coverage baseline (`.devin/COVERAGE.md`)** — the test
  suite now publishes a checked-in coverage report alongside the
  gitignored HTML output: overall line/function/branch numbers
  (currently 71.8% / 80.8% / 42.3% of the countable denominator),
  an explicit definition of what counts toward the coverage target
  and which sources are excluded and why (system headers, vendored
  `thirdparty/`, the `fuzz-build` scratch tree, autotest drivers,
  generated code — globs in `tools/coverage-excludes.txt`), a
  per-directory breakdown, and the worst-covered directories and
  files ranked by uncovered lines. `tools/coverage.sh` captures
  branch coverage in the same pass and regenerates
  `.devin/COVERAGE.md` via `tools/coverage-report.sh` on every
  `make coverage`/`make check-coverage` run, so the baseline stays
  current.
- **Atomic save moved behind a portable helper** — the
  write-temp-then-rename sequence in the exporter core
  (`IE_Exp::writeFile`) now lives in `ut_go_file.cpp` as
  `UT_go_file_atomic_temp_name` / `UT_go_file_atomic_replace` /
  `UT_go_file_atomic_abort`, with the POSIX implementation
  (rename + permission restore + file/directory fsync) preserved
  and a `g_file_set_contents()` fallback for non-POSIX platforms.
  Linux behavior is unchanged; the split unblocks the Windows
  (MoveFileEx) and macOS port work.
- **Atomic save on Windows** — `UT_go_file_atomic_replace` now has a
  real `_WIN32` implementation: `MoveFileExW` with
  `MOVEFILE_REPLACE_EXISTING` performs the overwrite swap that MSVC
  `rename()` refuses, the previous file's attributes are preserved
  (the read-only bit is dropped for the move and restored after), and
  the result is flushed to disk via `_commit()`. Windows builds no
  longer fall back to the non-atomic `g_file_set_contents()` path.
- **Portable OS entropy for encrypted documents** — both crypto
  consumers (`.abwn` AES-GCM salt/nonce, ODF salt/IV) now draw random
  bytes through a shared `UT_go_random_bytes()` helper that picks the
  right OS source per platform: `BCryptGenRandom` (CNG) on Windows,
  `arc4random_buf` on macOS and the BSDs, `getrandom(2)` on
  Linux/glibc, and `/dev/urandom` on other POSIX systems. There is
  still deliberately no PRNG fallback — if no OS entropy source is
  available, encryption fails rather than emit a predictable key.
  Document encryption previously could not work at all on
  macOS/Windows builds.
- **Hunspell dictionaries found on every OS** — the grammar
  checker's dictionary search (`src/wp/ap/grammar/HunspellWrap.cpp`)
  previously looked only in `/usr/share` and `/usr/local/share`, so
  grammar checking silently did nothing off-Linux. The search now
  honors `$DICPATH`, the XDG data dirs (`$XDG_DATA_HOME/hunspell`
  and `hunspell` under each `$XDG_DATA_DIRS` entry), the legacy
  `myspell` dirs, `~/Library/Spelling` + `/Library/Spelling` on
  macOS, and `%APPDATA%\hunspell`, `%LOCALAPPDATA%\hunspell` and a
  `hunspell` dir next to the install location on Windows.
- **Opening links/help in a browser is portable** —
  `UT_go_url_show()` now goes through GLib's
  `g_app_info_launch_default_for_uri()` on every platform (the system
  URI handler: mimeapps/xdg-open on Linux, LaunchServices on macOS,
  registry protocol handlers on Windows) instead of a Unix-only
  browser search. On Unix an explicit `$BROWSER` still wins for
  `http(s)` links and is now parsed as the conventional
  colon-separated command list (with `%s`/`%1` placeholders and
  command arguments); the previous implementation treated the whole
  variable as a single program name, so it could never honor entries
  like `firefox -new-tab` or `firefox:chromium`. ShellExecute remains
  as a Windows fallback and now reports failures instead of always
  claiming success.
- **Remaining POSIX-ism sweep in shared headers** — `ut_raii.h` no
  longer includes `unistd.h` (`UT_ScopedFD` closes through GLib's
  `g_close()`, which maps to `_close` on Windows), the MSVC `ssize_t`
  typedef in `enchant_checker.h` is now pointer-sized (`intptr_t`;
  the old `long` was 32-bit on Win64, wrong for enchant's `ssize_t`
  API), and a leftover `off_t` in the RDF debug path became
  `std::streamoff`. No `/tmp` literals remain in shipped code.
- **`UT_LocaleTransactor` is now thread-local** — the RAII guard used
  by every importer/exporter to pin `LC_NUMERIC=C` previously mutated
  the *process-wide* locale via `setlocale()`, which would race with
  locale-sensitive C calls on any other thread once an import ever
  runs off the main thread. On POSIX it now uses
  `newlocale()`/`uselocale()`/`freelocale()`, confining the change to
  the calling thread; on Windows it enables
  `_configthreadlocale(_ENABLE_PER_THREAD_LOCALE)` so the existing
  `setlocale()` calls become per-thread. Behavior inside the scope is
  unchanged — only the process-wide side effect is gone.
- **ARM/LLP64 portability audit** — a sweep for constructs that break
  where `char` is unsigned (ARM Linux, Apple Silicon, Windows on ARM)
  or `long` is 32-bit (Windows LLP64). Byte-oriented code already uses
  `UT_Byte`/`U8` correctly, but two classes of real defects were
  fixed: `ctype.h` calls (`isdigit`, `isspace`, `tolower`, …) that
  received raw `char` — undefined behavior for bytes ≥ 0x80 on
  signed-`char` platforms and sign-sensitive on ARM — now pass
  `unsigned char` values across ~30 sites in the importers and utility
  code, and the ODF manifest parser no longer reads its 64-bit
  `manifest:size` through 32-bit `atol` on Windows (`strtoll` now).
  `time_t` values are printed/parsed at full width (`%lld`/`strtoll`),
  fixing document revision timestamps on Win64 and post-2038 on all
  platforms. No page-size or unaligned-access defects found; no
  functional change on x86-64 Linux.
- **Executable self-discovery is portable** — locating the running
  binary (used to find the `artwork/` galleries and the clipart
  directory when running uninstalled) no longer reads Linux-only
  `/proc/self/exe` directly. The new `UT_go_self_exe_path()` helper
  uses `GetModuleFileNameW` on Windows, `_NSGetExecutablePath` on
  macOS, `sysctl(KERN_PROC_PATHNAME)` on FreeBSD/DragonFly (which
  works without procfs), and keeps `/proc/self/exe` on Linux and
  other POSIX systems. No functional change on Linux.
- **Encrypted `.abwn` backend discovery is multi-OS** — the
  AES-256-GCM helper's `dlopen` candidate list now covers macOS
  (`libcrypto.3.dylib`/`libcrypto.dylib`, Homebrew openssl@3 on
  arm64 + intel, MacPorts, and the system LibreSSL — LibreSSL has
  shipped the full EVP GCM API since 2.x) and Windows, where the
  same EVP table is reached via `LoadLibrary`/`GetProcAddress` on
  `libcrypto-3-x64.dll`/`libcrypto-3-arm64.dll`/`libcrypto-3.dll`/
  `libcrypto-1_1*.dll`/`libcrypto.dll` — the exe's own directory and
  System32 are searched first so a bundled dll wins, then the
  standard search order for PATH-installed OpenSSL. A candidate that
  opens but lacks an EVP symbol falls through to the next
  instead of failing outright. New `dist/RUNTIME-DEPS.md` seeds the
  packaging manifest with runtime-loaded dependencies (libcrypto,
  enchant backends, pixbuf loaders, GIO/TLS modules, schemas) that
  `ldd`/`otool`/`dumpbin` cannot see. No functional change on Linux.

- **Windows/macOS `#ifdef` branches compile-checked** — every
  `_WIN32`/`_MSC_VER`/`__MINGW32__`/`G_OS_WIN32`/`__APPLE__`-gated code
  path in `src/` (110 preprocessor sites across 49 files) was run
  through a `g++ -fsyntax-only` battery against minimal SDK decl
  shims, covering the MinGW, MSVC, and macOS configurations this
  Linux tree never compiles. Two latent Windows build breakers were
  found and fixed: the `_MSC_VER` dictionary-path setup in the spell
  checker still called enchant-1's `enchant_broker_set_param()` —
  removed, since enchant-2 providers locate their own dictionaries —
  and the `_WIN32` URI argument decoder used a `static_cast` that
  illegally strips `const` (now `const_cast`). No functional change
  on Linux.

- **Spellcheck, print, and embedded-object hardening sweep** —
  dictionary switching in the Enchant backend now releases the old
  dictionary through its owning provider instead of leaking it, and the
  missing-dictionary cache matches language tags exactly rather than by
  substring, so a failed tag like `xen_NOPE` can no longer shadow a
  valid `en` lookup. Context-menu spell suggestions guard against
  missing squiggles, stale block text, and absent dictionaries, and two
  busy-wait loops that could hang spell-check layout were removed.
  Print dialog and GTK print-operation paths initialize their
  range/selection/output state and guard frame/view/cairo pointers, so
  printing to file on a printerless or headless system no longer
  dereferences null state. Double-clicking an embedded object now
  spills its payload to a sanitized, owner-only (`0600`) temp file —
  hostile document-controlled names like `../../evil.sh` cannot escape
  the temp dir or produce an executable file — and embed managers,
  runs, and the DOCX image-name path reject null or out-of-range
  embeds instead of crashing.

- **Dead configure options removed** — `configure.ac` no longer
  advertises options that can never work in this tree:
  `--with-darwinports` and `--with-fink` (defunct Mac package
  managers), `--with-abisdk` (the last
  `-mmacosx-version-min=10.4` stanza — the real macOS floor lives in
  `tools/build-macos.sh`), and `--with-champlain` plus the
  `champlain-gtk-0.12` pkg-config probe (a GTK3/Clutter stack that
  cannot exist beside GTK4). The hardcoded `TOOLKIT="gtk"`
  indirection is flattened to literal `gtk` include paths and the
  never-defined `TOOLKIT_GTK`/`TOOLKIT_GTK_ALL` macros are gone.
  `configure --help` now lists only options that do something.
- **Dead ispell dictionary removed** — `user/wp/dictionary/american.hash`
  was a 2003-era ispell-format hash file shipped in tarballs but never
  installed or referenced; spell checking runs on enchant + hunspell
  today. The whole `user/wp/dictionary/` directory and its build
  wiring (`configure.ac` output, `SUBDIRS`/`DIST_SUBDIRS`) are gone.
- **Full license audit; cover gallery trimmed to clean designs** —
  every vendored library, artwork gallery, font directory and bundled
  asset now carries its license file in-tree and inside packaged
  bundles: upstream's `COPYING` was restored to `thirdparty/wv-1.2.9`
  (GPL-2.0+), `artwork/shapes/` gained `LICENSE.txt` documenting its
  LibreOffice Breeze-theme provenance (GPL-2.0+), `user/wp/clipart/`
  gained a provenance/attribution README, and `icons/` gained one for
  the original app icon. `make install` now also installs the
  vendored libraries' license texts under
  `<datadir>/licenses/<lib>/` plus `COPYING`, `COPYRIGHT.TXT` and the
  new `dist/THIRD-PARTY-NOTICES.md` audit file, so every bundle ships
  them. The audit found that seventeen of the built-in cover-page
  templates were mechanical conversions of Microsoft Word's own
  cover-page documents — including embedded Microsoft artwork — and
  are not redistributable; they were removed along with
  `tools/mkcovers.py`. The **Cover Page** gallery now offers four
  presets drawn entirely in code (Frame, Motion, Sideline, Yearly).
- **Shared test-harness primitives** (`src/af/tf/xp/`) — three
  headers every `.t.cpp` suite and the `ui-drive` driver can use:
  `tf_guard.h` (an in-process crash/hang watchdog — a deadline
  thread kills a wedged action with `SIGUSR2` and `siglongjmp`s back
  to the call site, so a hang or crash becomes a test failure
  instead of a frozen run; plus main-loop `pump`/`pump_for`/
  `drain_pending`, an `idle_sentinel` main-loop-responsiveness
  probe, and the combined `responsive_after` check), `tf_actions.h`
  (programmatic enumeration of every registered edit method, menu
  action and toolbar action via new `EV_Menu_ActionSet`/
  `EV_Toolbar_ActionSet` `getFirstId`/`getLastId` — the registered
  sets are the test list, no hand-maintained action table) and
  `tf_widgets.h` (GTK4 widget-tree traversal plus find-by-type/
  name/`abi-em-*`-row lookups so tests activate ribbon buttons and
  popover rows by name). The `ap/xp` sweeps' private `em_guard.h`
  is now an alias over `tf_guard`, and `ui_drive.cpp` drops ~450
  lines of open-coded duplicates. A new `tf_guard.t.cpp` demo suite
  proves the watchdog actually fires (reaps a 2s-blocking handler
  as HUNG, classifies a fatal signal as FAULT, times out a starved
  idle sentinel) and that the enumerators list the real action
  sets.
- **State-cycling regression suite** (`fv_StateCycle.t.cpp`) —
  every multi-state control is driven through the same entry point
  the UI uses (the `revisionDisplayMode` edit method with its real
  UCS4 payload, `setViewMode`, the `cmd*TOC`/`cmd*CoverPage`
  commands the ribbon rows invoke), each transition guarded by
  `tf_guard::call` so a wedge becomes a failure instead of a frozen
  run. After every step the suite asserts three invariants: the
  transition applied its flag combo, the control is still live (the
  next transition works), and document data is preserved — a
  display mode must never destroy what it hides. Covers the
  Display-for-Review selector cycling
  all↔simple↔no-markup↔original twice (with revision records,
  fields and text verified identical throughout — the TRACK01
  regression class), view modes round-tripping page geometry, the
  TOC insert→update→update→remove cycle, and cover-page
  insert/replace/remove plus undo-as-one-unit/redo. A dedicated
  negative test proves a deliberately-wedged selector state fails
  the flag assert before the real transition un-wedges it.
- **Structural-content regression suite** (`fv_StructContent.t.cpp`)
  — count/shape/attribute assertions on generated content, no
  display needed: every cover preset is inserted and its emitted
  frame/field/shape census compared against the declared preset
  (badge's seal custGeom + two text frames + image blob, facet's
  blue base band + overlay images, and so on), the TOC command is
  asserted to emit its strux pair with the preset props and correct
  field markers, and header/footer presets are checked for their
  declared fields. A deliberately-dropped shape fails the census,
  so the suite catches misgenerated or silently-missing content
  that pixel tests would only hint at.
- **DOCX fidelity corpus** (`ie_covercorpus.t.cpp`) — each
  Microsoft-template-derived reference cover `.docx` is imported
  and the re-exported document markup is asserted for the design
  elements it must retain: anchored-image and custGeom shape paths,
  header/footer struxes, resolved fields, theme colours and
  per-file textual markers. The fixtures themselves are not
  committed (licensing); the suite takes the directory from
  `COVER_FIXTURES_DIR` and `SKIP`s cleanly when a file is absent,
  and the expectation table is committed at
  `test/wp/tst05/FIXTURES.md` so the coverage contract is visible
  in-repo. `testwrap` also pins `LC_ALL=C` so a comma-decimal
  desktop locale can no longer leak into `printf`/`atof`-sensitive
  assertions.
- **Popover/menu lifecycle leg** (`ui-drive --popovers`, wired into
  `make check` via `drvwrap`) — every ribbon menu button's popover
  is opened, each row activated, and the suite asserts the row
  stays sensitive and the popover re-opens; check popovers verify
  the tick lands on the clicked row, and the contextText/
  contextTOC/contextImage edit methods are exercised through the
  real nested-loop popup path with a genuine item activation. The
  freeze and popovers legs now each copy the shared fixture to a
  fresh scratch file — a wrapper-timeout kill mid-leg was able to
  leave `rich.abw` truncated for the next leg.
- **Table Design style-options widget path is now regression-tested**
  (`ui-drive --tabledesign`, wired into `make check` via `drvwrap`) —
  the six Table Style Options checkboxes previously had zero coverage
  on the user-facing chain (checkbutton `toggled` → `tableStyleOpt`
  edit method → `tbl-look` strux write → ribbon refresh read-back),
  which is how a silently-dropped write shipped as "unclickable"
  checkboxes. The leg inserts a real table, parks the caret in a
  cell, and activates every check for real, asserting GTK *effective*
  sensitivity (an insensitive ancestor is invisible to
  `get_sensitive`), the stored `tbl-look` after each toggle, tick
  persistence across refresh (the snap-back signature), and the
  rendered cell/char props recomputed from the `fl_TableStyles`
  recipe — on a styleless table (tick + recorded look, deliberately
  no re-render, matching Word's implicit Table Grid) and a
  GridTable2-styled one. `UI_DRIVE_TBLNEG=deadgroup|deadwire`
  negative controls force the ancestor-sensitivity and dead-write
  classes; both, and a real revert of the strux-position fix, turn
  the leg red.
- **Golden-image render suite** (`fv_GoldenCovers.t.cpp`) — page 0 of
  a headless `FV_View` is painted onto a widget-less
  `DGP_SCREEN` Cairo surface (no display or xvfb needed) and the
  raster is diffed pixel-for-pixel against committed reference PNGs
  in `test/wp/tst06/goldens/`: all 21 cover presets, the 17 matching
  docx-import renders, plus TOC and table pages. A 6% tolerance
  absorbs the drifting `@date` line and antialiasing noise while a
  same-pipeline render normally diffs at under 1%; a separate check
  proves a wrong render (a different preset's cover) exceeds the
  tolerance so the diff is not degenerate. Each docx cover is also
  compared against its preset's render as downscaled tiles with
  per-pair tolerances — the same design built two ways must match in
  gross composition. `ABINOVA_REGEN_GOLDENS=1` regenerates the
  references after an intentional change; a missing golden fails
  loudly rather than silently blessing the current render.
- **Seeded interaction-fuzzing suite** (`fv_Fuzz.t.cpp`) — a
  deterministic PRNG walks a weighted table of UI-facing actions
  (text/paragraph insert and delete, selection, cursor motion,
  character-format toggles, undo/redo, view and markup mode
  switches, revision tracking, field insert/update, TOC
  insert/update/remove, cover insert/remove, bookmarks) against a
  fresh document per seed. Every step runs inside the
  `tf_guard` watchdog — deferred idle work included — so a hang or
  crash fails with the seed/step/action triple for exact replay,
  and `ABINOVA_FUZZ_SEEDS`/`ABINOVA_FUZZ_STEPS` reproduce a report
  verbatim. Between steps the suite asserts the document still
  parses (layout alive, bounds sane, text extractable), the main
  loop still services an idle sentinel, the end state round-trips
  through `.abwn` export and reimport, and draining the undo stack
  restores the seed text exactly. A negative main proves a wedged
  action is reaped and reported instead of hanging the suite. The
  first run already paid off: it drove out a null-deref in
  `fl_BlockLayout::doclistener_insertBlock` — undoing a structural
  insert into an empty block that carries frames (the cover-page
  undo path) dereferenced a NULL `pLastRun` while transferring the
  frames.
- **Coverage wave-1 landed** — new suites exercise the WMF image
  importer (`.wmf` type detection, raster conversion, malformed and
  truncated input rejection — `wp/impexp/wmf` coverage rose 4.7% ->
  83.9%), `sum_rows`/`sum_cols` table fields through the real layout
  engine, the RDF semantic-item API (contacts, events, relations,
  rollback), and a kitchen-sink RTF fixture covering lists,
  revisions, annotations, endnotes, tables, headers/footers and
  fields. The dialog smoke sweep and UI driver now register and
  initialize the EPUB export-options dialog, lifting
  `wp/impexp/epub` coverage 70.4% -> 81.7%. The WMF importer's
  never-reachable SVG conversion path was removed — it always
  rasterizes through libwmf. Overall line coverage: 71.83% ->
  72.24%.
- **Coverage wave-3 landed** — the RTF importer suite
  (`ie_rtf.t.cpp`) pins the abi-extension keywords, the annotation
  lifecycle, `\revtbl` revision marks and the `\b1`-style
  explicit-parameter path (fixing a real inversion where `\b1`
  applied bold-*off*), and a new legacy-`.doc` importer suite
  (`ie_msdoc.t.cpp`) drives synthetic Word97 binaries generated by
  `tools/mkdoccov.py` (`test/wp/doccov/`): in-table properties
  (borders, shading, cell padding, header rows, exact heights),
  horizontal and vertical cell merges, `PlcfLst`/`PlfLfo` list
  decoding, bookmarks, footnotes/endnotes, ranged and point comments
  with author/initials metadata, and a `TOC` field. Overall line
  coverage: 72.24% -> 72.80% (`wp/impexp/xp` 69.3% -> 72.4%).
- **Coverage wave on the GTK event layer landed** — the scripted
  UI driver's `--ev` leg now synthesizes a non-popup menu layout
  (exercising the menu accelerator-attribute path the ribbon app's
  empty "Main" layout never reaches), drives the menu-bar
  lifecycle, the spelling-suggestion popup's dynamic-label
  refresh, the font combo's filter/popup/apply paths, every
  toolbar control class (toggle throw-back, table-grid picker,
  font/size combos, colour menu-buttons) through a real
  destroy-and-rebuild cycle, and injects real X11 input
  (modifier-click, drag, wheel, navigation/dead keys) via XTest.
  It caught a genuine use-after-free: `EV_UnixToolbar::destroy()`
  kept its widget records after disposing their widgets, so a
  toolbar rebuild left state refreshes resolving stale freed
  pointers — the records are now dropped along with the widgets.
  `af/ev/gtk` line coverage 64.1% -> 78.5%; overall 73.68% ->
  73.94%.
- **Coverage wave on the event model and GTK graphics landed** —
  `ev_Tables.t.cpp` grew table-driven mains over the event-queue
  machinery (call-data constructors, context-callback dispatch,
  dynamic edit-method add/lookup/remove, binding-map bounds, mouse
  and keyboard binding sweeps, shortcut rendering, event-mapper
  guards, and the menu/toolbar layout+label+action containers), and
  a new `gr_Gtk.t.cpp` suite exercises the headless GTK graphics
  paths — pixbuf image load/PNG round-trip/crop/transparency,
  DrawingML blip effects, SVG vector images, cairo print graphics,
  the widget-less cairo graphics, and the math/media embed
  managers. It caught a real use-after-free:
  `EV_EditMethodContainer::removeEditMethod()` never invalidated
  the name-lookup cache, so a subsequent `findEditMethodByName()`
  could hand back a pointer to the freed method — the cache is now
  file-scoped and erased on removal. `af/ev/xp` line coverage
  87.2% -> 95.0%, `af/gr/gtk` 83.3% -> 92.5%; overall 74.2% ->
  74.3%.
- **Coverage wave on the Unix utility, formatter-widget, grammar
  and embedding entry-point tails landed** — new `ut_unix.t.cpp`
  exercises PATH lookup, directory/stat helpers, filename
  legalisation, the GLib idle/timer wrappers and the interactive
  assert prompt (including the abort and break answers via
  signal-catching and a forked process group); `libabinova.t.cpp`
  drives the embedding entry points in forked children;
  `fv_UnixWidgets.t.cpp` covers the frameless selection-handle /
  paste-tag / drag-mode paths plus a realized-frame overlay walk;
  `ap_Grammar.t.cpp` covers word tokenisation, hunspell dictionary
  discovery (DICPATH, the en_*.dic fallback scan, the no-dictionary
  early return) and `Abi_GrammarCheck::CheckBlock`. The wave caught
  a real crash: `FV_FrameEdit::_mouseDrag()` dereferenced the frame
  layout/container unconditionally in resize/drag-existing mode,
  so a drag event with no frame selected (e.g. the frame deleted
  mid-drag) segfaulted — both blocks are now guarded.
  `af/util/unix` line coverage 65.1% -> 97.7%, `text/fmt/gtk`
  87.0% -> 89.2%, `wp/ap/grammar` 87.2% -> 95.5%, `wp/main`
  11.1% -> 100%; overall 74.3% -> 74.6%.
- **Coverage program closed at a documented plateau** — the final
  whole-denominator re-measurement on zeroed counters reads 73.2%
  line / 82.3% function / 43.1% branch coverage of the countable
  first-party denominator. `.devin/COVERAGE.md` now carries a
  closing plateau assessment — spliced in from the committed
  `tools/coverage-plateau.md` on every regeneration — that
  enumerates the residual gaps and why no further test wave
  retires them: live-session UI paths, modal/native dialog flows,
  format-variant arms in the legacy importers, defensive
  error-recovery branches, and Redland-gated RDF code. The
  `make check-coverage` ratchet floor moves to 72% so the level
  the drive reached cannot silently regress.
- **Pre-release dead-code gate ran clean (report only)** — a
  cppcheck `--enable=unusedFunction` sweep (614 hits, each
  verdict-classified against the whole tree), a `-Wunused` rebuild
  of all 643 production objects (8 minor warnings), a 0%-coverage
  cross-check (all 42 files verified live-but-untested), an orphan
  file / `Makefile.am` audit, and a `#if 0`/FIXME inventory are
  recorded with per-item verdicts in
  `.devin/RELEASE-CHECKLIST.md`. Findings feed the removal pass:
  ~180 unreferenced functions to verify, two `make dist` integrity
  gaps (a stale `EXTRA_DIST` path and eight test files missing from
  the dist list), and five dead locals/stores. No code was removed
  in this pass.
- **Pre-release dead-code removal landed** — the verified-unreferenced
  half of the sweep's worklist: 144 dead functions deleted
  (~2,200 lines) across `af/`, `text/fmt`, `text/ptbl`, `wp/ap` and
  `wp/impexp`, plus the `make dist` fixes (stale `EXTRA_DIST` path,
  the eight missing test files, `abwn.dtd` now shipped) and the five
  dead locals/stores. Kept on review: the installed `abi_widget_*`
  embedding API, doclistener table callbacks, virtual overrides,
  signal-connected dialog handlers, live inline accessors, and the
  `__dump_*` debugger helpers. The unit suite stays green after
  every removal batch.
- **Release dry-run gate passed** — a clean `git clone` of the tree
  configures and builds from scratch (no uncommitted-only files),
  `dist/linux-bundle.sh` assembles the self-contained bundle and
  `dist/bundle-verify.sh` runs it inside clean Debian, Ubuntu and
  openSUSE rootfs containers: `abinova --version` reports `4.0.0`,
  `ldd` resolves only bundled + libc-family libraries, and a
  `.docx`→`.pdf` conversion succeeds on all three. The version
  sweep found every string consistent (`configure.ac` 4.0.0,
  `--version`, bundle names, man page, NSIS, Flatpak); the AppStream
  metainfo now also declares a `<releases>` entry for 4.0.0.
- **Post-queue code-quality sweep landed** — a four-leg audit of the
  drained task queue (dead code, duplication, performance, security)
  removed the leftover debugging instrumentation the fix series left
  behind: 23 `RULER_TRACE` trace sites across both rulers and the GTK
  ruler glue, an unconditional `NAVDBG` print on every nav-pane
  toggle, six `DBG` prints in the edit-method layer, and two uncalled
  drag-autoscroll test accessors. Ctrl+T/Ctrl+Shift+T hanging-indents
  now share one implementation instead of two near-copies. A
  performance review found no regressions in the recent fixes, and a
  security re-verification confirmed the importer/parser hardening is
  untouched and intact. Findings and verdicts are recorded in
  `.devin/AUDIT06-report.md`.
- **Drag autoscroll machinery consolidated** — the four private
  copies of the two-stage scroll-on-window-edge machinery
  (`FV_VisualDragText`, `FV_VisualInlineImage`, `FV_FrameEdit`,
  `FV_View`) now share one `FV_AutoScroll` helper that owns the
  arming timer, the repeating scroll worker and the acceleration
  counter. Per-class scroll math and teardown gates stay in the
  owning classes, but the lifetime rules — stop-before-delete
  inside the worker's own callback, worker-must-never-fire-on-a-
  dead-owner, accel reset between drags — now live in exactly one
  place instead of four, so the next autoscroll fix lands once.

### Resolved root causes worth noting

- **Table Design style-option checkboxes did nothing** — the six
  Table Style Options toggles (Header Row, Total Row, Banded Rows,
  First/Last Column, Banded Columns) ticked and immediately snapped
  back, as if unclickable. The look flags (`tbl-look`) and style id
  (`tbl-style`) are written to the table strux via `changeStruxFmt`,
  which resolves the strux *containing* each endpoint — the code
  passed the strux's own position, which resolves to the parent
  container, so every write (and the table-wait-index layout bump)
  failed silently and the next ribbon refresh restored the old
  state. Positions now follow the codebase-wide `struxPos + 1`
  convention, so toggles persist, styled tables re-render their
  banding/conditional parts immediately, and styleless tables keep
  the tick recorded (Word parity: the implicit Table Grid has no
  conditional parts).
- **"double free or corruption" after ODF export** — was a stale
  `opendocument.so` in the user plugin dir colliding on
  `ODe_Style_Style::m_NCStyleMappings` with `libabinova`, not an
  exporter bug. The same stale-`.so` hazard applied to
  `openxml.so`/`epub.so`/`grammar.so` — plugin binaries now load only
  for the remaining plugin set.

### Known issues / not done yet

- GTK4 dialog migration is mechanically complete but some dialogs may
  still have layout quirks.
- macOS/Windows GTK4 builds not yet verified.
- Ribbon tab/group labels are hard-coded English (localization
  pending).

## Typing parity (W31)

- Tab on a selection covering one or more whole paragraphs indents the
  paragraphs by one half-inch step instead of replacing the text with a
  tab character (partial single-paragraph selections still get a tab).
- Alt+numpad decimal code entry: hold Alt, type keypad digits, and the
  character for the accumulated decimal code is inserted on release.
- Input-method reset no longer fires on ordinary typing — Space/Enter
  and other IM-consumed keys keep multi-key compose sequences alive;
  resets now happen only on context changes (clicks, focus moves).

## View modes (W39)

- View > Immersive gains **Focus** — a full-screen mode that hides
  every piece of chrome (ribbon, rulers, status bar, side panes) and
  leaves only the document. Escape or the command again leaves it.
- View > Views gains **Read Mode** — full-screen print pages with the
  document locked against edits; arrow keys and Page Up/Down still
  navigate, and Escape returns to the previous layout and chrome.
- Escape now unwinds the mode stack in Word's order: Read Mode, then
  Focus, then Full Screen.

## List numbering (W43)

- New list label generators for OOXML `arabicAlpha` (hijā'ī letter
  order أ ب ت ث …) and `arabicAbjad` (abjad order أ ب ج د ه و …) —
  letters repeat once per pass through the alphabet past 28, matching
  Word (29 → أأ). Import maps `w:numFmt` names to the two new list
  types; export writes them back, so the formats round-trip.
- The Bullets & Numbering dialog and the ribbon Numbering Library can
  apply both styles (new `ARABICALPHA`/`ARABICABJAD` `doListType`
  arguments and preview tiles).
- Fixed imported Hebrew/Arabic-Indic lists dropping their trailing
  delimiter (e.g. the "." from `%1.` label text) and their parent-level
  label prefix.
- Fixed the `w:numFmt` importer never matching `arabicAbjad` (a typo
  read `aravicAbjad`, so those lists silently became bullets), the
  high-valued list types resolving to the wrong style names (and
  `Hebrew List` reading out of bounds) in the style table, and the
  Arabic-Indic digit list exporting under the `arabicAbjad` name it
  doesn't satisfy — it now exports `decimal`.
- **Restrict Editing** (Review > Protect): enforce Word-style document
  protection — *Tracked changes* (all edits forced through revision
  marking, which cannot be switched off) or *Read only* (the document
  is locked against edits), optionally sealed with a password using
  the same SHA-256 `documentProtection` hash Word writes. The state
  travels with the document: `.docx` exports/re-imports
  `w:documentProtection` (including its password verifier), `.abwn`
  keeps it as document properties, and a status-bar notice explains
  blocked typing.
- **Ctrl+Enter** inserts a page break directly (no dialog), like Word.
- Table Layout tab parity: sort dialog (column, text/number/date type, ascending/descending, header-row option), cell-margins dialog with None/Normal/Narrow/Wide presets, vertical cell text (top-to-bottom/bottom-to-top directions render rotated), plus the existing AutoFit and Distribute Rows/Columns actions.
  Inside a table it splits the table at the caret row and the lower
  half continues on the next page; in the first row or a single-row
  table the break lands in a paragraph above the table instead.
- Picture Format contextual ribbon tab: corrections (sharpen/soften, brightness/contrast), color modes (grayscale/sepia/washout/black-and-white), crop-to-rect and crop-to-shape, rotate/flip, picture compression to a target resolution, and Alt Text — plus DOCX import/export of picture alt text (wp:docPr/pic:cNvPr descr) and a:blur/a:biLevel effects
- Layout tab Arrange galleries: Position is now the full 3×3 margin-anchored preset grid (top/middle/bottom × left/center/right, square wrap) — the previous entries silently wrote page offsets of 50–100 inches onto the document section. Wrap Text gains Tight, Through, left/right wrap sides, and Move with Text / Fix Position on Page. The Position, Wrap and Align buttons now also enable for text-box frames, not just pictures.
- References tab: Cross-reference now offers Heading, Figure, Table, Equation, Bookmark and custom caption-label targets — inserting a live REF field (bookmark text), page number, caption number or "above/below", with hidden _Ref bookmarks on the target like Word. Insert Caption gains caption text, numbering formats (1,2,3/a,b,c/A,B,C/i,ii,iii/I,II,III), exclude-label and chapter-number options. Mark Entry gains subentry, "See" cross-references, page-range bookmarks, bold/italic page numbers and Mark All; the index now shows letter headings.
- AutoCorrect/AutoFormat as you type (Word parity): `teh` -> `the` and the common replacements ((c), (tm), 1/2, -->, smileys, `...`) on word boundaries; `*bold*` and `_italic_` markers convert to real formatting on the closing mark; TWo INitial CApitals and accidental cAPS LOCK words are fixed, and undoing/retyping a fixed word adds it to a persistent exception list (AutoCorrectEnable pref to switch off)
- Smart quotes now use Word's rule: they open after whitespace and
  opening delimiters — including guillemets (« ‹), low quotes („ ‚),
  dashes and ( [ { < — and nest across parities (“‘x’”, ‘“x”’).  The
  decision looks at the preceding character in logical order, so
  Hebrew/RTL text gets the closing ” correctly (the צה"ל acronym
  included, instead of gershayim), and quotes curl the moment they
  are typed rather than on the next keystroke.  Fixed: text typed
  through the control channel no longer mojibakes non-ASCII input,
  and AutoCorrect no longer leaves the caret before the space after
  fixing a word.
- **Word editing keys** — Alt+X toggles the character before the
  caret (or a selection) between its Unicode hex code and the
  character (03B1 ↔ α, U+ prefix supported); Alt+Shift+Up/Down
  moves the touched paragraphs up/down, now also inside table
  cells, frames and notes; Ctrl+Alt+H toggles the last-chosen text
  highlight colour (yellow first), removing it when the target is
  already fully highlighted; Ctrl+Tab inside a table cell inserts a
  real tab. Fixed a key-dispatch bug where ribbon keytips swallowed
  every Alt+letter shortcut.
- Draw tab: pen/pencil/highlighter ink annotation overlay — freeform strokes captured over the page persist as positioned custGeom frames (.abwn + .docx round-trip), with eraser, lasso select/delete and a Hide Ink toggle.
- File tab opens a Word-style Backstage view instead of a ribbon page: left navigation (Info, New, Open, Save, Save As, Print, Share, Options), an Info pane with live document statistics (pages, words, paragraphs, characters, lines, comments) and document properties, Protect Document status and Restrict Editing/Inspect Document actions, plus recent files on the Open page. Esc or the back arrow returns to the document.
- The Options dialog now follows Word's File > Options layout — General, Display, Proofing, Save, Advanced pages — and the Display page gains real "Invisible Layout Marks" and "Enable Smooth Scrolling" switches that write the ParaVisible and EnableSmoothScrolling preferences.
