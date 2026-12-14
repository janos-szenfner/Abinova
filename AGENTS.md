# Agent notes

## Build

- `cd src && make -j2` — the in-tree build is configured
  `--enable-maintainer-mode --enable-coverage` **against the
  GTK 4.22 dev prefix** at `~/.local/abinova-gtk-dev` (system GTK
  is only 4.14; the configure floor is 4.20 since W30). The prefix
  lib dir is baked into the link as rpath, so `src/abinova` runs
  without env vars.
- If `configure.ac`/`Makefile.am` changes, the triggered
  `config.status --recheck` re-runs configure **without**
  `PKG_CONFIG_PATH` — source `~/.local/abinova-gtk-dev/env.sh`
  before `make` or it fails to find gtk4 >= 4.20.
- `tools/build-gtk-prefix.sh` rebuilds the prefix (sources live in
  `$GTKDEV_PREFIX/src`).
- Headless check: `xvfb-run -a ./src/abinova --to=pdf
  --to-name=/tmp/x.pdf FILE` then `pdftoppm -png -r 72 /tmp/x.pdf /tmp/x`.
- GUI/control-channel drives under Xvfb: export
  `LD_LIBRARY_PATH=~/.local/abinova-gtk-dev/lib` first — the binary
  otherwise mixes prefix pango with *system* harfbuzz 8.3 (rpath is
  not transitive for pango's own deps) and aborts with
  `hb_object_is_valid` in hb_object_destroy on the first reflow.
  The widget-paintable `ui.screenshot`/`ui.render` methods and
  `ui.key` XTest path are crash-prone in this env — prefer
  `engine.execute` + `document.*` + external `xwd` captures.

## Tests

- Build the suite binary: `cd src/wp/test && make Abinova-test`
  (check_PROGRAMS need an explicit target or `make check`).
- Run filtered tests from the repo root:
  `ABINOVA_TEST_SRC_DIR=/home/szefi/Documents/Github/Abinova xvfb-run -a \
   ./libtool --mode=execute src/wp/test/Abinova-test --prefix "test name"`
- **Always export `ABINOVA_TEST_SRC_DIR`** — without it the fixture-loading
  tests fail spuriously and the print smoke path is never exercised.
- Test TUs in `src/text/fmt/xp/t/*.t.cpp` are amalgamated into one binary;
  helpers in fv_Revisions.t.cpp (RevView, fvrSettle, callEM) are typical.
- `make check` wrappers (testwrap/rtwrap/portwrap/dlgswrap) all pass;
  dlgswrap xfails dialog id 8 (print — interactive gtk print op cannot be
  driven headless, documented FIXME) and 1018 (teardown-only GTK critical).
- No gdb installed system-wide; ptrace-attach blocked by yama — launch
  debug targets as gdb children instead of attaching.

## Dependency tracking — silent skew hazard

- 381 of 714 `.deps/*.Plo` files were `# dummy` fossils for much of
  the tree's life (objects compiled in broken environments never
  rewrote them), so **header changes did not recompile dependents**.
  Consequences hit in practice: the 4.2.0 stale `--version`, and a
  dlgTabs crash where `ap_Dialog_Id.h` gained `AP_DIALOG_ID_CHART`
  mid-enum but the dialog-factory table object was never rebuilt —
  every id after the insertion shifted and `requestDialog` returned
  wrong-type objects (valgrind: null write inside the callee).
- Rule: after pulling or editing a **widely-included header** (anything
  in xp/ especially enum/struct layout), force-rebuild the dependents
  or the tree lies.  Cheap belt-and-braces for releases:
  `find src -name "*.lo" ! -newermt "<header-change-date>" -delete`
  then rebuild.
- As of dec 14 the tree was force-rebuilt wholesale; dummies dropped
  381→6 and new compiles write real deps again — but treat any dummy
  resurgence (`head -c 20 file.Plo`) as a red flag.
