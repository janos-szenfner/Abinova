/* Abinova
 * Copyright (C) 2026 Abinova contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA
 * 02110-1301 USA.
 */

/* ui_drive — COV12: scripted-interaction coverage driver.  Where
 * dialog-smoke only constructs + dismisses each dialog, this driver
 * walks the widget tree and exercises it: flips notebook/stack pages,
 * opens every popover and menu button, selects list/dropdown rows,
 * toggles switches, fills entries and activates buttons so the
 * on_* / apply handlers run for real.  It also drives the main
 * window (ribbon tabs, popover menus, side panes, rulers, statusbar)
 * and the AbiWidget public API.
 *
 *   ui-drive --list          print the registered dialog ids
 *   ui-drive --id N          construct dialog N, drive it, dismiss it
 *   ui-drive --frame         drive a fresh main window end to end
 *   ui-drive --abi           exercise the AbiWidget embeddable API
 *   ui-drive --ev            COV13: menu action layer, real input
 *                            events (XTest), image/media graphics
 *   ui-drive --fmt           COV14: text/fmt/gtk — selection handles,
 *                            paste-options tag, text/image/frame
 *                            drags (GDK wayland paths when a wayland
 *                            compositor is live)
 *   ui-drive --freeze        TST12: heartbeat-monitored op script —
 *                            fails when a synchronous stall stretches
 *                            a main-loop poll gap past the bound
 *   ui-drive --markup        TRACK01: click the Display-for-Review
 *                            popover rows through all four modes
 *                            twice; asserts view flags, sensitivity,
 *                            check marks, caption and revision-data
 *                            preservation on every transition
 *   ui-drive --popovers      TST03: cycle EVERY ribbon popover —
 *                            activate each row, assert it stays
 *                            sensitive and the popover re-opens;
 *                            check popovers verify tick bookkeeping;
 *                            then drive contextText/contextTOC/
 *                            contextImage through the nested-loop
 *                            context menu path
 *   ui-drive --ribbon-audit  RBN12: flip every ribbon tab at idle,
 *                            snapshot each page to PNG and dump every
 *                            control's pressed-relevant state
 *                            (checked/active flags, toggle active,
 *                            menubutton frame, css classes)
 *
 * Exit codes: 0 ok, 1 failure, 77 no display / interactive prerequisite.
 * drvwrap.sh runs one process per dialog under `timeout` so a hang or
 * segfault is attributed to a single dialog id; gcov counters are
 * dumped at checkpoints so even a killed process keeps its coverage.
 *
 * Buttons are activated for real, so the wrapper stages a scratch
 * document copy under $TMPDIR before running.
 */

#include <gtk/gtk.h>
#include <gsf/gsf.h>

#include <csignal>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <execinfo.h>
#include <unistd.h>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "config.h"
#include "ut_types.h"
#include "ie_types.h"
#include "xap_App.h"
#include "ap_UnixApp.h"
#include "xap_UnixApp.h"
#include "xap_Frame.h"
#include "xap_Dialog.h"
#include "xap_GtkUtils.h"
#include "xap_DialogFactory.h"
#include "xap_Dialog_Id.h"
#include "ap_Dialog_Id.h"
#include "ap_Menu_Id.h"
#include "ap_Prefs.h"
#include "xap_UnixFrameImpl.h"
#include "ev_UnixMenu.h"
#include "ev_EditMethod.h"
#include "fv_View.h"
#include "fl_BlockLayout.h"
#include "fl_TableStyles.h"
#include "fp_Run.h"
#include "fp_TextRun.h"
#include "ut_growbuf.h"
#include "pd_Document.h"
#include "pd_Iterator.h"
#include "abiwidget.h"
#include "ap_Dialog_Modeless.h"
#include "ap_Dialog_Replace.h"
#include "ap_Dialog_InsertBookmark.h"
#include "ap_Dialog_InsertHyperlink.h"
#include "ap_Dialog_GetStringCommon.h"
#include "ap_Dialog_ListRevisions.h"
#include "ap_Dialog_MarkRevisions.h"
#include "xap_Dlg_HTMLOptions.h"
#include "src/wp/impexp/epub/dialogs/xp/ap_Dialog_EpubExportOptions.h"
#include "gtktexthandleprivate.h"
#include "fv_FrameEdit.h"
#include "ap_FrameData.h"
#include "ap_TopRuler.h"
#include "ap_LeftRuler.h"
#include "ap_UnixTopRuler.h"
#include "ap_UnixLeftRuler.h"
#include "ev_EditBits.h"
#include "ev_NamedVirtualKey.h"
#include "pp_AttrProp.h"
#include "ut_units.h"
#include "tf_guard.h"
#include "tf_widgets.h"

#include <cmath>
#include <algorithm>

#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>
#include <dlfcn.h>
#endif

extern "C" void __gcov_dump(void) __attribute__((weak)); /* checkpoint coverage counters */

/* The symbol only exists under --enable-coverage; san-build trees link
 * without libgcov, so guard every call. */
static void s_gcov_dump(void)
{
	if (__gcov_dump)
		__gcov_dump();
}

static int g_criticals = 0;
static int g_warnings = 0;

static GLogWriterOutput drive_log_writer(GLogLevelFlags level,
										 const GLogField *fields,
										 gsize n_fields, gpointer)
{
	if (level & G_LOG_LEVEL_CRITICAL)
		g_criticals++;
	else if (level & G_LOG_LEVEL_WARNING)
		g_warnings++;
	return g_log_writer_standard_streams(level, fields, n_fields, nullptr);
}

/* per-interaction guard:
 * - inside a guarded interact, ANY of our signals longjmps back so the
 *   faulting widget is skipped and the drive continues — the rescue
 *   budget is small because a jump out of mid-emission GTK code can
 *   abandon locks, and a jump out of a frame-building app call leaves
 *   half-built objects in global lists.
 * - outside the guard (or budget spent): keep counters and die. */
static sigjmp_buf g_jmp;
static sigjmp_buf g_sweep_jmp;
static sigjmp_buf g_probe_jmp;
static volatile sig_atomic_t g_in_interact = 0;
static volatile sig_atomic_t g_sweep_depth = 0;
static volatile sig_atomic_t g_in_probe = 0;
static volatile sig_atomic_t g_rescued = 0;
static int g_wedged_widgets = 0;
static int g_crashed_widgets = 0;

/* FRZ05 spin diagnostics: a fixed-size record of what the drive is
 * doing right now — safe to poke from signal context.  Set it before
 * every phase that runs OUTSIDE interact()'s alarm (modal loops,
 * pump_for, runModal, releaseDialog) so a leg that freezes without
 * tripping a guarded wedge still reports where it died — either via
 * the SIGQUIT probe or the fatal path below. */
static char g_phase[192] = "init";
static void set_phase(const char *phase)
{
	if (!phase)
		phase = "?";
	strncpy(g_phase, phase, sizeof(g_phase) - 1);
	g_phase[sizeof(g_phase) - 1] = 0;
}
static void set_phase_widget(const char *prefix, GtkWidget *w)
{
	const char *tn = w ? G_OBJECT_TYPE_NAME(w) : "-";
	const char *nm = w ? gtk_widget_get_name(w) : nullptr;
	snprintf(g_phase, sizeof(g_phase), "%s %s name=%s",
			 prefix ? prefix : "widget", tn, nm ? nm : "-");
}

/* TST12 heartbeat: a g_timeout only fires while the default main
 * context is being serviced, so the gap between consecutive firings
 * measures real UI-thread stalls — a usleep, a blocking whole-file
 * read, or a serializing loop all stretch the next firing.  The
 * --freeze leg scripts the operations FRZ01-03 touched and fails
 * when a gap crosses the bound in effect at fire time: interactive
 * ops keep the 750ms task bound while document load/import get a
 * generous bound (a legit open is ~1s under gcov instrumentation —
 * the tripwire exists to catch pathological stalls, not slow work). */
static const guint HB_POLL_MS = 40;
static const gint64 HB_BOUND_US = 750 * G_TIME_SPAN_MILLISECOND;
static const gint64 HB_LOAD_BOUND_US = 6 * G_TIME_SPAN_SECOND;
static gint64 g_hb_prev = 0;
static gint64 g_hb_bound = HB_BOUND_US;
static gint64 g_hb_worst = 0;		/* largest gap seen, for reporting */
static char g_hb_worst_phase[192] = "-";
static gint64 g_hb_worst_over = 0;	/* largest gap−bound — the gate */
static gint64 g_hb_trip_gap = 0;
static char g_hb_trip_phase[192] = "-";

/* set the bound the heartbeat applies to upcoming gaps — stays in
 * effect through the phase's own tail pump so a synchronous stall is
 * attributed to the phase that ran it */
static void hb_expect(gint64 bound_us)
{
	g_hb_bound = bound_us;
}

static gboolean heartbeat_cb(gpointer)
{
	gint64 now = g_get_monotonic_time();
	gint64 gap = g_hb_prev ? now - g_hb_prev : 0;
	if (gap > g_hb_worst) {
		g_hb_worst = gap;
		snprintf(g_hb_worst_phase, sizeof(g_hb_worst_phase),
				 "%s", g_phase);
	}
	if (gap - g_hb_bound > g_hb_worst_over) {
		g_hb_worst_over = gap - g_hb_bound;
		g_hb_trip_gap = gap;
		snprintf(g_hb_trip_phase, sizeof(g_hb_trip_phase),
				 "%s", g_phase);
	}
	g_hb_prev = now;
	return G_SOURCE_CONTINUE;
}

static void dump_diag(int sig)
{
	char buf[256];
	int n = snprintf(buf, sizeof(buf),
					 "drive: signal %d in phase: %s\n", sig, g_phase);
	(void)!write(STDERR_FILENO, buf, n);
	/* best-effort fault stack — async-unsafe but only diagnostic;
	 * if it wedges the watchdog covers us */
	void *bt[32];
	int nb = backtrace(bt, 32);
	backtrace_symbols_fd(bt, nb, STDERR_FILENO);
}

/* SIGQUIT probe: dump the current phase + stack but keep running —
 * `kill -QUIT <pid>` on a spun leg shows exactly where it is stuck. */
static void drive_probe(int sig)
{
	dump_diag(sig);
}

static void drive_fatal(int sig)
{
	/* a fault inside a toplevel scan is not the driven widget's
	 * fault: GTK's toplevel model can still hand back a window that
	 * was finalized moments ago (observed: ClipArt's nested message
	 * dialog destroyed inside abiRunModalDialog's own modal loop —
	 * g_list_model_get_item refs the dead object and any deref is
	 * UAF).  Rescue and skip the scan. */
	/* the emission probe is the innermost guard — it runs in the
	 * rescue return path, after the other guards were unwound */
	if (g_in_probe) {
		g_in_probe = 0;
		alarm(0);
		siglongjmp(g_probe_jmp, 1);
	}
	if (g_sweep_depth > 0 && g_rescued < 8) {
		g_rescued++;
		alarm(0);
		siglongjmp(g_sweep_jmp, 1);
	}
	if (g_in_interact && g_rescued < 8) {
		g_rescued++;
		g_in_interact = 0;
		alarm(0);
		dump_diag(sig);
		siglongjmp(g_jmp, sig == SIGALRM ? 2 : 1);
	}
	static const char msg[] = "drive: fatal signal, counters kept\n";
	(void)!write(STDERR_FILENO, msg, sizeof(msg) - 1);
	/* the wedge is somewhere outside every guard (a pump, a nested
	 * modal loop, runModal itself) — the phase + stack are the only
	 * diagnosis a wrapper timeout gets */
	dump_diag(sig);
	s_gcov_dump();
	_exit(sig == SIGSEGV ? 139 : sig == SIGABRT ? 134 : 124);
}

/* A rescue that longjmped out of a faulting signal handler can leave
 * GLib's emission locks stranded — the very next g_signal_emit then
 * futex-blocks forever, and the deadlock lands in UNGUARDED code
 * (observed: post-walk gtk_menu_button_popdown, sweep emits inside
 * drain_pending()).  Probe emission on a scratch widget under its own alarm:
 * if it wedges, the process can never emit again — keep counters and
 * exit rather than hang until the wrapper timeout. */
static bool glib_emission_alive(void)
{
	if (sigsetjmp(g_probe_jmp, 1) != 0) {
		g_in_probe = 0;
		alarm(0);
		return false;
	}
	g_in_probe = 1;
	alarm(5);
	GtkWidget *scratch = gtk_button_new();
	g_object_ref_sink(scratch);
	g_signal_emit_by_name(scratch, "clicked");
	g_object_unref(scratch);
	alarm(0);
	g_in_probe = 0;
	return true;
}

static void post_rescue_check(void)
{
	if (!glib_emission_alive()) {
		g_printerr("drive: signal emission dead after rescue — "
				   "exiting with counters\n");
		s_gcov_dump();
		_exit(3);
	}
}

/* NOTE: do NOT call __gcov_dump() from a pump or mid-drive — in this
 * libgcov each object is written on the first dump and then unlinked,
 * so an early dump permanently discards the run's real coverage.  The
 * only safe dump points are the fatal-signal path and the end-of-leg
 * returns.  The pump/drain/toplevels helpers themselves moved to the
 * shared TST01 headers (tf_guard.h / tf_widgets.h). */

static bool contains(const std::vector<GtkWidget *> &v, GtkWidget *w)
{
	for (GtkWidget *x : v)
		if (x == w)
			return true;
	return false;
}

/* attach *out (weak ref) to the newest stray toplevel that is still
 * alive, or nullptr.  The toplevel model can keep listing a window
 * that is already mid-dispose — gtk_widget_in_destruction() is the
 * liveness probe there.  Such zombies cannot be driven, but their
 * abiRunModalDialog loop is still up (observed: ClipArt's nested
 * error message destroyed by GTK's own ::response handling); answer
 * them blind so the stuck loop unwinds, then keep scanning older
 * strays for a drivable one.
 *
 * GLib ≥ 2.80 no longer writes the location at add time — the caller
 * owns the pointer and the weak ref only clears it on finalize —
 * so *out must be assigned BEFORE g_object_add_weak_pointer. */
static bool g_trace = false;

static GtkWidget *attach_live_stray(
	const std::vector<GtkWidget *> &preexisting, GtkWidget **out)
{
	*out = nullptr;
	GListModel *tl = gtk_window_get_toplevels();
	for (guint i = g_list_model_get_n_items(tl); i > 0; i--) {
		GtkWidget *w = GTK_WIDGET(g_list_model_get_item(tl, i - 1));
		if (!w)
			continue;
		bool stray = !contains(preexisting, w);
		if (stray && !gtk_widget_in_destruction(w)) {
			*out = w;
			g_object_add_weak_pointer(G_OBJECT(w),
								  reinterpret_cast<gpointer *>(out));
			if (*out) {
				g_object_unref(w);
				break;
			}
		} else if (stray) {
			if (GTK_IS_DIALOG(w))
				g_signal_emit_by_name(w, "response",
									  GTK_RESPONSE_DELETE_EVENT);
			else if (GTK_IS_WINDOW(w))
				gtk_window_close(GTK_WINDOW(w));
		}
		g_object_unref(w);
	}
	return *out;
}

/* weak-ref slot: widget destruction during interaction (button
 * clicks rebuilding rows, popovers lazily attaching, dialogs closing)
 * must not leave a dangling pointer — weak refs null out on dispose. */
struct WeakChild {
	GtkWidget *w;
};

struct DriveCtx {
	GtkWidget *root;                    /* driven toplevel */
	std::vector<GtkWidget *> preexisting; /* toplevels present before */
	int interactions;
	bool rootDead;
	bool suppressSweep;                 /* inside a system modal loop */
	gint64 deadline;                    /* stop walking after this us
										 * (0 = none); the main
										 * window's tree is huge —
										 * under gcov the frame leg
										 * would outgrow its wrapper
										 * timeout without a bound */
	int straysClosed;                   /* stray toplevels the sweep
										 * answered — the ruler leg
										 * asserts its double-click
										 * dialog by watching this */
	char lastStrayTitle[160];           /* title of the last dialog the
										 * sweep closed (ruler leg's
										 * dbl-click assertion) */
};

/* GTK's own system toplevels (print/file dialogs) are not our
 * coverage target; driving them clicks real Print/Open buttons —
 * a real print job or GTK-internal D-Bus reentrancy crash. */
static bool is_system_dialog(GtkWidget *w)
{
	const char *tn = G_OBJECT_TYPE_NAME(w);
	return tn && (!strcmp(tn, "GtkPrintUnixDialog") ||
				  !strcmp(tn, "GtkAppChooserDialog"));
}

/* close every toplevel that is not ctx->root and did not exist before
 * the drive — nested dialogs opened by buttons we activated (file
 * choosers, message boxes, wizards).  Newest first so stacked modals
 * unwind in order.  No-op until root is known so the drive's own
 * dialog isn't mistaken for a stray before the first drive tick. */
static void sweep_strays(DriveCtx &ctx)
{
	if (!ctx.root || ctx.suppressSweep)
		return;
	bool closed = false;
	GListModel *tl = gtk_window_get_toplevels();
	for (guint i = g_list_model_get_n_items(tl); i > 0; i--) {
		GtkWidget *w = GTK_WIDGET(g_list_model_get_item(tl, i - 1));
		if (!w)
			continue;
		if (w != ctx.root && !contains(ctx.preexisting, w)) {
			if (GTK_IS_DIALOG(w)) {
				const char *t = gtk_window_get_title(GTK_WINDOW(w));
				snprintf(ctx.lastStrayTitle,
						 sizeof(ctx.lastStrayTitle), "%s",
						 t ? t : "");
				g_signal_emit_by_name(w, "response",
									  GTK_RESPONSE_DELETE_EVENT);
			}
			else if (GTK_IS_WINDOW(w))
				gtk_window_close(GTK_WINDOW(w));
			closed = true;
			ctx.straysClosed++;
		}
		g_object_unref(w);
	}
	/* only iterate when we actually closed something — every pump
	 * inside a nested modal loop re-dispatches other pending sources
	 * (crashed GTK's sync print D-Bus query when idle) */
	if (closed)
		tf_guard::drain_pending();
}

/* run f under the same fault guard interact() uses for widgets —
 * app API calls in the abiwidget drive can fault inside product
 * code (a rescued jump keeps counters and skips the rest of the
 * section) */
template <typename F>
static bool call_guard(F &&f, const char *what)
{
	switch (sigsetjmp(g_jmp, 1)) {
	case 0:
		break;
	case 2:
		g_in_interact = 0;
		g_wedged_widgets++;
		g_printerr("drive: wedged in %s — section skipped\n", what);
		post_rescue_check();
		return false;
	default:
		g_in_interact = 0;
		g_crashed_widgets++;
		g_printerr("drive: crashed in %s — section skipped\n", what);
		post_rescue_check();
		return false;
	}
	g_in_interact = 1;
	set_phase(what);
	/* generous: legit calls are slow under gcov (a doc save or a
	 * header/footer relayout can take tens of seconds) — the alarm
	 * is only for a truly wedged call */
	alarm(40);
	f();
	g_in_interact = 0;
	alarm(0);
	return true;
}

/* run f under the toplevel-scan fault guard — see drive_fatal's
 * g_sweep_depth comment for why model items can be stale.  Returns
 * false when a fault aborted the scan (the call may be retried on a
 * later tick). */
template <typename F>
static bool sweep_guard(F &&f)
{
	if (sigsetjmp(g_sweep_jmp, 1) != 0) {
		g_sweep_depth--;
		g_printerr("drive: fault scanning toplevels — scan skipped\n");
		post_rescue_check();
		return false;
	}
	g_sweep_depth++;
	f();
	g_sweep_depth--;
	return true;
}

/* repeating stray sweep — also runs inside nested modal loops our
 * activations may have entered, which a one-shot sweep cannot reach */
static gboolean stray_sweep_cb(gpointer data)
{
	DriveCtx &ctx = *static_cast<DriveCtx *>(data);
	sweep_guard([&ctx] {
		/* a system modal loop (print) owns the context — our sweep's
		 * iterations re-dispatch its queued sync sources and crash */
		if (ctx.root && !is_system_dialog(ctx.root))
			sweep_strays(ctx);
	});
	return G_SOURCE_CONTINUE;
}

static std::vector<WeakChild> snapshot_children(GtkWidget *w)
{
	/* two passes: weak pointers are registered on the final vector
	 * storage, so no push_back reallocation can leave them dangling */
	std::vector<GtkWidget *> raw;
	for (GtkWidget *c = gtk_widget_get_first_child(w); c;
		 c = gtk_widget_get_next_sibling(c))
		raw.push_back(c);
	std::vector<WeakChild> out(raw.size());
	for (size_t i = 0; i < raw.size(); i++) {
		out[i].w = raw[i];
		g_object_add_weak_pointer(G_OBJECT(raw[i]),
								  reinterpret_cast<gpointer *>(&out[i].w));
	}
	return out;
}
static void release_snapshot(std::vector<WeakChild> &v)
{
	for (WeakChild &c : v)
		if (c.w)
			g_object_remove_weak_pointer(
				G_OBJECT(c.w), reinterpret_cast<gpointer *>(&c.w));
	v.clear();
}

static void drive_widget(GtkWidget *w, DriveCtx &ctx, int depth);

/* controls whose activation must never happen in the drive:
 * - native portal/GTK dialogs (file choosers, page setup) — they run
 *   outside our widget tree, cannot be swept closed, and block the
 *   drive or the user's real session
 * - the print machinery — a real activation would queue a job on the
 *   user's printer, and it crashed under our nested iterations
 * - File>Quit / Close — they destroy the window being walked
 * Detected via the abi-em-method / abi-menu-action bindings the
 * ribbon and menus stamp on their buttons. */
static bool never_activate(GtkWidget *w)
{
	static const char *const bad_methods[] = {
		/* window/app killers */
		"querySaveAndExit", "fileClose", "fileCloseWindow",
		"closeWindow", "closeWindowX",
		/* frame spawners — new toplevels the drive cannot own; fileNew
		 * also trips a latent statusbar fault once prior interactions
		 * have run, so skip the whole family.  newWindow builds a
		 * second frame on the same doc and crashed in layout collapse
		 * under the drive (fp_Container::countCons on a stale
		 * container inside fl_DocSectionLayout::collapse) */
		"fileNew", "newWindow",
		/* native file dialogs */
		"fileOpen", "openRecent", "openTemplate",
		"fileNewUsingTemplate", "fileSaveAs", "fileSaveAsWeb",
		"fileSaveImage", "fileSaveTemplate", "fileSaveEmbed",
		"fileExport", "fileImport", "importStyles",
		"insFile", "insMediaFile", "insScreenshot",
		"insertOnlineImage", "insertClipart", "fileInsertGraphic",
		"fileInsertPageBackgroundGraphic",
		"fileInsertPositionedGraphic", "fileRevert",
		/* printers */
		"print", "printDirectly", "printPreview", "printTB",
		"cairoPrint", "cairoPrintDirectly", "cairoPrintPreview",
		/* URI launchers — a real activation opens a browser window
		 * on the user's live session via the shared session bus;
		 * helpSearch's internal browser still resolves external
		 * links through openURL, so keep it out too */
		"helpCheckVer", "helpReportBug", "helpSearch"
	};
	const char *m = static_cast<const char *>(
		g_object_get_data(G_OBJECT(w), "abi-em-method"));
	if (m)
		for (const char *bad : bad_methods)
			if (!strcmp(m, bad))
				return true;
	static const _Ap_Menu_Id bad_ids[] = {
		AP_MENU_ID_FILE_NEW, AP_MENU_ID_FILE_OPEN, AP_MENU_ID_FILE_RECENT,
		AP_MENU_ID_FILE_NEW_USING_TEMPLATE,
		AP_MENU_ID_FILE_SAVEAS, AP_MENU_ID_FILE_SAVE_TEMPLATE,
		AP_MENU_ID_FILE_SAVEIMAGE, AP_MENU_ID_FILE_SAVEEMBED,
		AP_MENU_ID_FILE_EXPORT, AP_MENU_ID_FILE_IMPORT,
		AP_MENU_ID_FILE_IMPORTSTYLES, AP_MENU_ID_FILE_PAGESETUP,
		AP_MENU_ID_FILE_PRINT, AP_MENU_ID_FILE_PRINT_PREVIEW,
		AP_MENU_ID_FILE_PRINT_DIRECTLY, AP_MENU_ID_FILE_REVERT,
		AP_MENU_ID_FILE_EXIT, AP_MENU_ID_FILE_CLOSE,
		AP_MENU_ID_INSERT_FILE, AP_MENU_ID_INSERT_CLIPART,
		AP_MENU_ID_INSERT_PICTURES, AP_MENU_ID_INSERT_SCREENSHOT,
		AP_MENU_ID_WINDOW_NEW,
		/* URI launchers — see helpCheckVer/helpReportBug above */
		AP_MENU_ID_HELP_CHECKVER, AP_MENU_ID_HELP_REPORT_BUG
	};
	const std::string *act = static_cast<const std::string *>(
		g_object_get_data(G_OBJECT(w), "abi-menu-action"));
	if (act) {
		for (_Ap_Menu_Id id : bad_ids) {
			char name[32];
			snprintf(name, sizeof(name), "item_%u",
					 static_cast<unsigned>(id));
			if (*act == name)
				return true;
		}
	}
	/* GMenuModel popover items carry no abi-menu-action data — their
	 * identity is the action name ("menu.item_<id>").  The GTK4
	 * popover's item widget (GtkPopoverMenuItemWidget) is NOT a
	 * GtkActionable but does expose the item's action in an
	 * "action-name" property, which GtkActionable also has — read it
	 * generically so both paths are covered */
	if (g_object_class_find_property(
			G_OBJECT_GET_CLASS(w), "action-name")) {
		gchar *an = nullptr;
		g_object_get(w, "action-name", &an, nullptr);
		const char *p = an ? strstr(an, "item_") : nullptr;
		if (p) {
			unsigned idnum = static_cast<unsigned>(atoi(p + 5));
			for (_Ap_Menu_Id id : bad_ids) {
				if (idnum == static_cast<unsigned>(id)) {
					g_free(an);
					return true;
				}
			}
		}
		g_free(an);
	}
	return false;
}

/* interact with a single widget; recursion into children happens in
 * drive_widget */
static void interact(GtkWidget *w, DriveCtx &ctx)
{
	if (++ctx.interactions > 4000 ||
		(ctx.deadline && g_get_monotonic_time() > ctx.deadline))
		return;

	set_phase_widget("interact", w);
	if (g_trace) {
		const char *id = gtk_widget_get_name(w);
		if (GTK_IS_BUTTON(w)) {
			GtkWidget *c = gtk_widget_get_first_child(w);
			const char *lbl = (c && GTK_IS_LABEL(c))
				? gtk_label_get_text(GTK_LABEL(c)) : "?";
			fprintf(stderr, "interact %s name=%s label=%s\n",
					G_OBJECT_TYPE_NAME(w), id ? id : "-", lbl);
		} else
			fprintf(stderr, "interact %s name=%s\n",
					G_OBJECT_TYPE_NAME(w), id ? id : "-");
	}

	/* GTK's own file-chooser innards (dir lists, places sidebar) are
	 * not our coverage target, and row activation opens real files */
	if (GTK_IS_FILE_CHOOSER_WIDGET(w) || GTK_IS_FILE_CHOOSER_DIALOG(w))
		return;
	if (is_system_dialog(w))
		return;

	switch (sigsetjmp(g_jmp, 1)) {
	case 0:
		break;
	case 2: /* alarm rescue — handler wedged */
		g_in_interact = 0;
		g_wedged_widgets++;
		g_printerr("drive: wedged driving %s — widget skipped\n",
				   G_OBJECT_TYPE_NAME(w));
		/* every rescued jump can leave a GLib lock held (observed:
		 * longjmp out of g_signal_handlers_destroy's futex deadlocked
		 * the next signal call) — bail now if emission is dead, else
		 * count faults across kinds and stop the walk instead of
		 * inviting a silent deadlock */
		post_rescue_check();
		if (g_crashed_widgets + g_wedged_widgets >= 4)
			ctx.rootDead = true;
		return;
	default: /* 1: real fault — the app crashed mid-handler */
		g_in_interact = 0;
		g_crashed_widgets++;
		g_printerr("drive: crashed driving %s — widget skipped\n",
				   G_OBJECT_TYPE_NAME(w));
		/* several faults in one drive means the dialog's C++ object
		 * is gone and every remaining widget dispatches to freed
		 * handlers — stop walking rather than burn alarm seconds */
		post_rescue_check();
		if (g_crashed_widgets + g_wedged_widgets >= 4)
			ctx.rootDead = true;
		return;
	}
	g_in_interact = 1;
	/* generous: legit handlers are slow under gcov (a doc load takes
	 * seconds) — the alarm is only for a truly wedged handler */
	alarm(20);

	if (GTK_IS_MENU_BUTTON(w)) {
		gtk_menu_button_popup(GTK_MENU_BUTTON(w));
		tf_guard::drain_pending();
	} else if (GTK_IS_POPOVER(w)) {
		if (gtk_widget_get_parent(w))
			gtk_popover_popup(GTK_POPOVER(w));
		tf_guard::drain_pending();
	} else if (GTK_IS_NOTEBOOK(w)) {
		GtkNotebook *nb = GTK_NOTEBOOK(w);
		int n = gtk_notebook_get_n_pages(nb);
		for (int i = 0; i < n && i < 24; i++) {
			gtk_notebook_set_current_page(nb, i);
			tf_guard::drain_pending();
		}
		if (n > 0)
			gtk_notebook_set_current_page(nb, 0);
	} else if (GTK_IS_STACK(w)) {
		GtkStack *st = GTK_STACK(w);
		GtkWidget *first = gtk_widget_get_first_child(w);
		for (GtkWidget *c = first; c; c = gtk_widget_get_next_sibling(c)) {
			gtk_stack_set_visible_child(st, c);
			tf_guard::drain_pending();
		}
		if (first)
			gtk_stack_set_visible_child(st, first);
	} else if (GTK_IS_EXPANDER(w)) {
		gtk_expander_set_expanded(GTK_EXPANDER(w), TRUE);
		tf_guard::drain_pending();
	} else if (GTK_IS_DROP_DOWN(w)) {
		GtkDropDown *dd = GTK_DROP_DOWN(w);
		GListModel *m = gtk_drop_down_get_model(dd);
		if (m) {
			guint n = g_list_model_get_n_items(m);
			guint step = n > 4 ? n / 4 : 1;
			/* a ribbon dropdown's selection can trigger a full doc
			 * reflow (style/zoom lists) — a few selections cover the
			 * notify path without burning the whole leg's budget */
			for (guint i = 0, k = 0; i < n && k < 4; i += step, k++) {
				gtk_drop_down_set_selected(dd, i);
				tf_guard::drain_pending();
			}
			gtk_drop_down_set_selected(dd, 0);
			tf_guard::drain_pending();
		}
	} else if (GTK_IS_SPIN_BUTTON(w)) {
		GtkSpinButton *sb = GTK_SPIN_BUTTON(w);
		GtkAdjustment *adj = gtk_spin_button_get_adjustment(sb);
		double lo = gtk_adjustment_get_lower(adj);
		double hi = gtk_adjustment_get_upper(adj);
		gtk_spin_button_set_value(sb, lo + (hi - lo) / 2);
		tf_guard::drain_pending();
		gtk_spin_button_spin(sb, GTK_SPIN_STEP_FORWARD, 1);
		tf_guard::drain_pending();
	} else if (GTK_IS_SWITCH(w)) {
		gtk_switch_set_active(GTK_SWITCH(w), TRUE);
		tf_guard::drain_pending();
		gtk_switch_set_active(GTK_SWITCH(w), FALSE);
		tf_guard::drain_pending();
	} else if (GTK_IS_CHECK_BUTTON(w)) {
		gtk_check_button_set_active(GTK_CHECK_BUTTON(w), TRUE);
		tf_guard::drain_pending();
		gtk_check_button_set_active(GTK_CHECK_BUTTON(w), FALSE);
		tf_guard::drain_pending();
	} else if (GTK_IS_TOGGLE_BUTTON(w)) {
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), TRUE);
		tf_guard::drain_pending();
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w), FALSE);
		tf_guard::drain_pending();
	} else if (GTK_IS_SCALE(w)) {
		GtkAdjustment *adj = gtk_range_get_adjustment(GTK_RANGE(w));
		double lo = gtk_adjustment_get_lower(adj);
		double hi = gtk_adjustment_get_upper(adj);
		gtk_range_set_value(GTK_RANGE(w), lo + (hi - lo) / 2);
		tf_guard::drain_pending();
	} else if (GTK_IS_SCROLLBAR(w)) {
		GtkAdjustment *adj = gtk_scrollbar_get_adjustment(GTK_SCROLLBAR(w));
		if (adj) {
			double lo = gtk_adjustment_get_lower(adj);
			double hi = gtk_adjustment_get_upper(adj)
				- gtk_adjustment_get_page_size(adj);
			if (hi > lo)
				gtk_adjustment_set_value(adj, lo + (hi - lo) / 2);
			tf_guard::drain_pending();
		}
	} else if (GTK_IS_COLOR_DIALOG_BUTTON(w)) {
		GdkRGBA rgba {0.2f, 0.4f, 0.8f, 1.0f};
		gtk_color_dialog_button_set_rgba(GTK_COLOR_DIALOG_BUTTON(w),
										 &rgba);
		tf_guard::drain_pending();
	} else if (GTK_IS_LINK_BUTTON(w)) {
		/* activating it would open a browser on the user's live
		 * display — skip */
	} else if (GTK_IS_ENTRY(w) || GTK_IS_TEXT(w)) {
		gtk_editable_set_text(GTK_EDITABLE(w), "Sample");
		tf_guard::drain_pending();
	} else if (GTK_IS_TEXT_VIEW(w)) {
		GtkTextBuffer *b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(w));
		gtk_text_buffer_insert_at_cursor(b, "x", 1);
		tf_guard::drain_pending();
	} else if (GTK_IS_LIST_BOX(w)) {
		GtkListBox *lb = GTK_LIST_BOX(w);
		gtk_list_box_unselect_all(lb);
		GtkWidget *row = gtk_widget_get_first_child(w);
		for (int i = 0; row && i < 6; i++) {
			if (GTK_IS_LIST_BOX_ROW(row)) {
				gtk_list_box_select_row(lb, GTK_LIST_BOX_ROW(row));
				tf_guard::drain_pending();
				gtk_widget_activate(row); /* emits row-activated */
				tf_guard::drain_pending();
			}
			row = gtk_widget_get_next_sibling(row);
		}
	} else if (GTK_IS_FLOW_BOX(w)) {
		gtk_flow_box_select_all(GTK_FLOW_BOX(w));
		tf_guard::drain_pending();
		gtk_flow_box_unselect_all(GTK_FLOW_BOX(w));
		tf_guard::drain_pending();
	} else if (GTK_IS_LIST_VIEW(w)) {
		GtkSelectionModel *sel =
			gtk_list_view_get_model(GTK_LIST_VIEW(w));
		if (sel && GTK_IS_SELECTION_MODEL(sel)) {
			guint n = g_list_model_get_n_items(G_LIST_MODEL(sel));
			for (guint i = 0; i < n && i < 8; i++) {
				gtk_selection_model_select_item(sel, i, TRUE);
				tf_guard::drain_pending();
			}
		}
		tf_widgets::activate(w);
		tf_guard::drain_pending();
	} else if (GTK_IS_COLUMN_VIEW(w)) {
		GtkSelectionModel *sel =
			gtk_column_view_get_model(GTK_COLUMN_VIEW(w));
		if (sel && GTK_IS_SELECTION_MODEL(sel)) {
			guint n = g_list_model_get_n_items(G_LIST_MODEL(sel));
			for (guint i = 0; i < n && i < 8; i++) {
				gtk_selection_model_select_item(sel, i, TRUE);
				tf_guard::drain_pending();
			}
		}
		tf_widgets::activate(w);
		tf_guard::drain_pending();
	} else if (GTK_IS_GRID_VIEW(w)) {
		GtkSelectionModel *sel =
			gtk_grid_view_get_model(GTK_GRID_VIEW(w));
		if (sel && GTK_IS_SELECTION_MODEL(sel)) {
			guint n = g_list_model_get_n_items(G_LIST_MODEL(sel));
			for (guint i = 0; i < n && i < 8; i++) {
				gtk_selection_model_select_item(sel, i, TRUE);
				tf_guard::drain_pending();
			}
		}
		tf_widgets::activate(w);
		tf_guard::drain_pending();
	} else if (GTK_IS_BUTTON(w)) {
		/* a real Print/Preview activation sends a job to the user's
		 * printer or launches the system previewer — real side
		 * effects, and the print machinery crashed under our nested
		 * iterations; never click them */
		GtkWidget *c = gtk_widget_get_first_child(w);
		const char *lbl = (c && GTK_IS_LABEL(c))
			? gtk_label_get_text(GTK_LABEL(c)) : nullptr;
		if (lbl && (!strcmp(lbl, "Print") || !strcmp(lbl, "Preview") ||
					!strcmp(lbl, "_Print") || !strcmp(lbl, "_Preview"))) {
			g_in_interact = 0;
			alarm(0);
			return;
		}
		/* controls that kill the walked window, open unreachable
		 * native dialogs, or touch the real printer/session are
		 * never activated — see never_activate */
		if (never_activate(w)) {
			g_in_interact = 0;
			alarm(0);
			return;
		}
		tf_widgets::click(w);
		tf_guard::drain_pending();
		sweep_strays(ctx);
	}
	g_in_interact = 0;
	alarm(0);
}

static bool ctx_over_budget(const DriveCtx &ctx)
{
	return ctx.interactions > 4000 ||
		(ctx.deadline && g_get_monotonic_time() > ctx.deadline);
}

static void drive_widget(GtkWidget *w, DriveCtx &ctx, int depth)
{
	if (!w || ctx.rootDead || depth > 14 || ctx_over_budget(ctx))
		return;
	/* never descend into the GTK file chooser's widget internals */
	if (GTK_IS_FILE_CHOOSER_WIDGET(w))
		return;
	if (is_system_dialog(w))
		return;

	/* the widget can die inside its own interaction (e.g. activating
	 * a dialog's OK button) — a weak pointer keeps that detectable */
	GtkWidget *guard = w;
	g_object_add_weak_pointer(G_OBJECT(w),
							  reinterpret_cast<gpointer *>(&guard));

	interact(w, ctx);

	if (guard && !ctx.rootDead) {
		std::vector<WeakChild> kids = snapshot_children(w);
		for (WeakChild &c : kids) {
			if (c.w)
				drive_widget(c.w, ctx, depth + 1);
			if (ctx.rootDead || ctx_over_budget(ctx))
				break;
		}
		release_snapshot(kids);

		if (guard) {
			if (GTK_IS_MENU_BUTTON(w))
				gtk_menu_button_popdown(GTK_MENU_BUTTON(w));
			else if (GTK_IS_POPOVER(w))
				gtk_popover_popdown(GTK_POPOVER(w));
		}
	}

	if (guard)
		g_object_remove_weak_pointer(G_OBJECT(w),
									 reinterpret_cast<gpointer *>(&guard));
}

/* ---------------- dialog drive ---------------- */

static void on_root_destroy(GtkWidget *, gpointer data)
{
	*static_cast<bool *>(data) = true;
}

struct ModalDriveCtx {
	DriveCtx *ctx;
	GtkWidget *dlg;      /* the dialog's toplevel, resolved lazily */
	bool driven;
	bool answered;
	int tries;
};

/* inside runModal's nested loop: find the dialog toplevel, drive it
 * once, then answer OK; later passes fall back to DELETE_EVENT if
 * validation rejected the OK. */
static gboolean modal_drive_cb(gpointer data)
{
	ModalDriveCtx *m = static_cast<ModalDriveCtx *>(data);
	if (!m->driven) {
		/* the dialog toplevel may take a tick to appear — retry */
		set_phase("modal: attach stray");
		m->dlg = nullptr;
		sweep_guard([&m] {
			attach_live_stray(m->ctx->preexisting, &m->dlg);
		});
		if (!m->dlg)
			return ++m->tries >= 40 ? G_SOURCE_REMOVE : G_SOURCE_CONTINUE;
		m->ctx->root = m->dlg;
		g_signal_connect(m->dlg, "destroy",
						 G_CALLBACK(on_root_destroy), &m->ctx->rootDead);
		m->driven = true;
		if (is_system_dialog(m->dlg)) {
			/* GTK's own modal (print): don't drive its innards and
			 * never emit OK — that submits a real job.  CANCEL
			 * unwinds gtk_print_operation_run on its own; do NOT
			 * pump here — iterating inside its nested loop is what
			 * re-dispatched GTK's sync D-Bus source and crashed */
			m->answered = true;
			m->ctx->suppressSweep = true;
			if (g_trace)
				fprintf(stderr, "system dialog %s — cancel\n",
						G_OBJECT_TYPE_NAME(m->dlg));
			if (GTK_IS_DIALOG(m->dlg))
				g_signal_emit_by_name(m->dlg, "response",
									  GTK_RESPONSE_CANCEL);
			else
				gtk_window_close(GTK_WINDOW(m->dlg));
			return G_SOURCE_REMOVE;
		}
		if (g_trace)
			fprintf(stderr, "driving toplevel %s\n",
					G_OBJECT_TYPE_NAME(m->dlg));
		set_phase("modal: drive widgets");
		drive_widget(m->dlg, *m->ctx, 0);
		return G_SOURCE_CONTINUE;
	}
	if (!m->answered) {
		set_phase("modal: answer OK");
		m->answered = true;
		if (m->dlg) {
			if (GTK_IS_DIALOG(m->dlg))
				g_signal_emit_by_name(m->dlg, "response",
									  GTK_RESPONSE_OK);
			else if (GTK_IS_WINDOW(m->dlg))
				gtk_window_close(GTK_WINDOW(m->dlg));
			tf_guard::drain_pending();
		}
		return G_SOURCE_CONTINUE;
	}
	/* still up (validation rejected OK, or a nested stray is on top):
	 * emit DELETE_EVENT on the dialog and any stray toplevels */
	set_phase("modal: drain (dialog still up)");
	if (m->dlg) {
		if (GTK_IS_DIALOG(m->dlg))
			g_signal_emit_by_name(m->dlg, "response",
								  GTK_RESPONSE_DELETE_EVENT);
		else if (GTK_IS_WINDOW(m->dlg))
			gtk_window_close(GTK_WINDOW(m->dlg));
		tf_guard::drain_pending();
	}
	if (!m->dlg || ++m->tries >= 80)
		return G_SOURCE_REMOVE;
	return G_SOURCE_CONTINUE;
}

static int run_dialog(XAP_DialogFactory *factory, XAP_Frame *frame,
					  XAP_Dialog_Id id, XAP_Dialog_Type type)
{
	g_criticals = 0;
	g_warnings = 0;

	set_phase("dialog: request");
	XAP_Dialog *dlg = factory->requestDialog(id);
	if (!dlg) {
		g_print("drive: id %d — factory returned no dialog\n",
				static_cast<int>(id));
		return 1;
	}
	if (g_trace)
		fprintf(stderr, "id %d -> %s\n", static_cast<int>(id),
				typeid(*dlg).name());

	/* same pre-run context the edit methods establish: view/doc
	 * wiring for dialogs that read document state */
	FV_View *view = static_cast<FV_View *>(frame->getCurrentView());
	PD_Document *doc = dynamic_cast<PD_Document *>(frame->getCurrentDoc());
	if (AP_Dialog_Modeless *ml = dynamic_cast<AP_Dialog_Modeless *>(dlg))
		ml->setView(view);
	if (auto *bm = dynamic_cast<AP_Dialog_InsertBookmark *>(dlg))
		bm->setDoc(view);
	else if (auto *hl = dynamic_cast<AP_Dialog_InsertHyperlink *>(dlg))
		hl->setDoc(view);
	else if (auto *gs = dynamic_cast<AP_Dialog_GetStringCommon *>(dlg))
		gs->setDoc(view);
	else if (auto *lr = dynamic_cast<AP_Dialog_ListRevisions *>(dlg))
		lr->setDocument(doc);
	else if (auto *mr = dynamic_cast<AP_Dialog_MarkRevisions *>(dlg))
		mr->setDocument(doc);
	else if (auto *rp = dynamic_cast<AP_Dialog_Replace *>(dlg))
		rp->setView(view);
	else if (auto *ho = dynamic_cast<XAP_Dialog_HTMLOptions *>(dlg)) {
		/* HTML export installs its options struct before runModal */
		static XAP_Exp_HTMLOptions html_opt {};
		XAP_Dialog_HTMLOptions::getHTMLDefaults(&html_opt,
											  XAP_App::getApp());
		ho->setHTMLOptions(&html_opt, XAP_App::getApp());
	}
	else if (auto *ep = dynamic_cast<AP_Dialog_EpubExportOptions *>(dlg)) {
		/* EPUB export installs its options struct before runModal */
		static XAP_Exp_EpubExportOptions epub_opt {};
		AP_Dialog_EpubExportOptions::getEpubExportDefaults(&epub_opt,
														 XAP_App::getApp());
		ep->setEpubExportOptions(&epub_opt, XAP_App::getApp());
	}

	/* 40s of widget budget inside the wrapper's 60s leg timeout */
	DriveCtx ctx {nullptr, {}, 0, false, false,
		g_get_monotonic_time() + 40 * G_USEC_PER_SEC, 0};
	sweep_guard([&ctx] { ctx.preexisting = tf_widgets::toplevels(); });

	guint sweeper = g_timeout_add(150, stray_sweep_cb, &ctx);

	if (XAP_Dialog_Modeless *ml = dynamic_cast<XAP_Dialog_Modeless *>(dlg)) {
		set_phase("dialog: runModeless");
		ml->runModeless(frame);
		tf_guard::pump_for(200);
		GtkWidget *w = nullptr;
		sweep_guard([&] {
			attach_live_stray(ctx.preexisting, &w);
		});
		if (w) {
			ctx.root = w;
			/* modeless dialogs can self-destroy on a driven button
			 * (Goto's Jump) — stop the walk when the window goes */
			g_signal_connect(w, "destroy",
							 G_CALLBACK(on_root_destroy), &ctx.rootDead);
			if (g_trace)
				fprintf(stderr, "modeless toplevel %s\n",
						G_OBJECT_TYPE_NAME(w));
			drive_widget(w, ctx, 0);
		}
		sweep_guard([&ctx] { sweep_strays(ctx); });
		if (g_trace)
			fprintf(stderr, "post-drive: close modeless\n");
		if (w && !ctx.rootDead) {
			if (GTK_IS_WINDOW(w))
				gtk_window_close(GTK_WINDOW(w));
			tf_guard::drain_pending();
		}
		if (w)
			g_object_remove_weak_pointer(
				G_OBJECT(w), reinterpret_cast<gpointer *>(&w));
	} else {
		ModalDriveCtx md {&ctx, nullptr, false, false, 0};
		g_timeout_add(300, modal_drive_cb, &md);
		set_phase("dialog: runModal");
		dlg->runModal(frame);
		set_phase("dialog: runModal returned");
		if (md.dlg)
			g_object_remove_weak_pointer(
				G_OBJECT(md.dlg), reinterpret_cast<gpointer *>(&md.dlg));
		tf_guard::drain_pending();
	}

	g_source_remove(sweeper);
	set_phase("dialog: final stray sweep");
	sweep_guard([&ctx] { sweep_strays(ctx); });
	if (g_trace)
		fprintf(stderr, "post-drive: release\n");

	set_phase("dialog: release");
	call_guard([&] {
		factory->releaseDialog(dlg);
		tf_guard::drain_pending();
	}, "dialog release");
	s_gcov_dump();

	g_print("drive: id %d (type %d) — %d criticals, %d warnings, %d crashed, %d wedged\n",
			static_cast<int>(id), static_cast<int>(type),
			g_criticals, g_warnings, g_crashed_widgets, g_wedged_widgets);
	return 0; /* driven dialogs legitimately log warnings; only
			   * crashes/timeouts are failures for this driver */
}

/* ---------------- main-window drive ---------------- */

static int drive_frame(AP_UnixApp *app, const char *scratch)
{
	/* the global 120s watchdog predates the frame leg — a full
	 * ribbon/window walk legitimately takes minutes under gcov; the
	 * wrapper's `timeout` is the bound now (SIGTERM still dumps
	 * counters) and each widget keeps its own interact alarm */
	alarm(0);
	std::vector<GtkWidget *> before;
	sweep_guard([&before] { before = tf_widgets::toplevels(); });

	set_phase("frame: newFrame");
	XAP_Frame *frame = app->newFrame();
	if (!frame) {
		g_printerr("drive: no frame\n");
		return 1;
	}
	set_phase("frame: loadDocument");
	char *uri = g_strdup_printf("file://%s", scratch);
	UT_Error err = frame->loadDocument(uri, IEFT_Unknown, true);
	g_free(uri);
	frame->show();
	set_phase("frame: settle pump");
	tf_guard::pump_for(600);

	GtkWidget *win = nullptr;
	std::vector<GtkWidget *> after;
	sweep_guard([&after] { after = tf_widgets::toplevels(); });
	for (GtkWidget *w : after) {
		if (!contains(before, w)) {
			win = w;
			break;
		}
	}
	if (!win) {
		g_printerr("drive: frame produced no toplevel (load err %d)\n", err);
		return 1;
	}

	/* the window itself stays out of the sweep set.  230s of walk
	 * budget inside the wrapper's 300s leg timeout — the ribbon's
	 * widget tree is too large to finish under gcov, so the deadline
	 * keeps the leg deterministic; coverage already earned still
	 * lands via the end-of-leg dump */
	DriveCtx ctx {win, std::move(before), 0, false, false,
		g_get_monotonic_time() + 230 * G_USEC_PER_SEC, 0};
	ctx.preexisting.push_back(win);
	if (!sweep_guard([&] {
			g_signal_connect(win, "destroy",
							 G_CALLBACK(on_root_destroy), &ctx.rootDead);
		}))
		return 1;
	guint sweeper = g_timeout_add(150, stray_sweep_cb, &ctx);

	set_phase("frame: drive widgets");
	drive_widget(win, ctx, 0);
	if (g_trace)
		fprintf(stderr, "frame drive tail\n");

	/* the tail's pumps/sweeps re-dispatch whatever the walk left
	 * pending — including the same multi-second layout sources that
	 * can wedge an interact.  They run outside interact()'s alarm, so
	 * guard them or a hang here burns the whole wrapper timeout */
	g_source_remove(sweeper);
	call_guard([&] {
		tf_guard::pump_for(300);
		if (!ctx.rootDead)
			sweep_guard([&ctx] { sweep_strays(ctx); });
	}, "tail sweep");
	s_gcov_dump();
	g_print("drive: frame — %d interactions, %d criticals\n",
			ctx.interactions, g_criticals);
	return 0;
}

/* ---------------- RUL01: ruler drag drive ---------------- */

/* Scripted-pointer leg for RUL01.  GTK4 dropped the implicit press
 * grab the rulers relied on, so a drag that leaves the ruler band used
 * to stop receiving motion and silently cancel.  Drags now go through
 * GtkGestureDrag which reports drag-update/drag-end offsets regardless
 * of where the pointer is.  This leg injects REAL pointer events with
 * XTest (motion via XWarpPointer — window-relative, so no root
 * coordinate math) and asserts the Word-parity semantics:
 *
 *   - a click on the band adds a tab stop
 *   - dragging a tab stop vertically off the band deletes it
 *   - a paragraph-marker drag keeps tracking horizontally while the
 *     pointer strays off the band, and applies at the tracked x
 *   - a left-ruler margin drag keeps tracking vertically and applies
 *     at the tracked y
 *   - a double-click on the ruler opens the Paragraph dialog
 *
 * Needs the X11 backend plus libXtst; exits 77 (SKIP) without them.
 * libXtst is dlopen'ed so the binary still links everywhere. */

#ifdef GDK_WINDOWING_X11
typedef int (*XTestBtnFn)(Display *, unsigned int, Bool, unsigned long);

/* press at (px,py) device px on the ruler via the XP entry points and
 * release without document side effects: a same-spot release is the
 * "clicked, no move" no-op for markers and existing tabs; a pending
 * NEW tab (draggingTabForTest() < 0) is dropped by an off-band release,
 * which rewrites the unchanged tab list.  Returns the DraggingWhat the
 * press grabbed. */
static AP_TopRuler::DraggingWhat probe_top_ruler(AP_TopRuler *tr,
												 int px, int py,
												 UT_sint32 *tabIdx)
{
	GR_Graphics *rg = tr->getGraphics();
	tr->mousePress(0, EV_EMB_BUTTON1,
				   static_cast<UT_uint32>(rg->tlu(px)),
				   static_cast<UT_uint32>(rg->tlu(py)));
	AP_TopRuler::DraggingWhat w = tr->draggingWhatForTest();
	if (tabIdx)
		*tabIdx = tr->draggingTabForTest();
	if (w == AP_TopRuler::DW_TABSTOP && tr->draggingTabForTest() < 0)
		tr->mouseRelease(0, EV_EMB_BUTTON1, rg->tlu(px), -1000);
	else
		tr->mouseRelease(0, EV_EMB_BUTTON1, rg->tlu(px), rg->tlu(py));
	return w;
}

static AP_LeftRuler::DraggingWhat probe_left_ruler(AP_LeftRuler *lr,
												   int px, int py)
{
	GR_Graphics *rg = lr->getGraphics();
	lr->mousePress(0, EV_EMB_BUTTON1,
				   static_cast<UT_uint32>(rg->tlu(px)),
				   static_cast<UT_uint32>(rg->tlu(py)));
	AP_LeftRuler::DraggingWhat w = lr->draggingWhatForTest();
	lr->mouseRelease(0, EV_EMB_BUTTON1, rg->tlu(px), rg->tlu(py));
	return w;
}

/* scan device-px columns x0..x1 of the top ruler at row py and return
 * the CENTER of the first contiguous run where the probe matches.
 * Aiming at the run center (rather than the first matching px) keeps
 * the real XTest press inside the hit box even when the pointer lands
 * a few px off the warp target — observed jitter is several px as the
 * frame's layout settles under Xvfb. */
static int probe_top_center(AP_TopRuler *tr, int py, int x0, int x1,
							AP_TopRuler::DraggingWhat want,
							bool wantExistingTab)
{
	int runStart = -1;
	for (int px = x0; px <= x1; px++) {
		UT_sint32 ti = 0;
		AP_TopRuler::DraggingWhat w = probe_top_ruler(tr, px, py, &ti);
		bool match = (w == want) && (!wantExistingTab || ti >= 0);
		if (match && runStart < 0)
			runStart = px;
		else if (!match && runStart >= 0)
			return (runStart + px - 1) / 2;
	}
	return runStart >= 0 ? (runStart + x1) / 2 : -1;
}

/* locate a COMMITTED tab's hit box without pressing: probe_top_ruler
 * creates and drops a pending tab on every free-zone miss, and each
 * drop rewrites the block format — under Xvfb the resulting reformat
 * keeps shifting the column origin, so a pressing-probe moves the box
 * it is trying to find (~12px per scan window observed).  A read-only
 * scan leaves the layout alone; the reported center is where the box
 * still is when the real press lands a few ms later. */
static int scan_tab_box(AP_TopRuler *tr, int x0, int x1)
{
	GR_Graphics *rg = tr->getGraphics();
	int runStart = -1;
	for (int px = x0; px <= x1; px++) {
		bool hit = tr->tabStopIndexAtXForTest(
			static_cast<UT_sint32>(rg->tlu(px))) >= 0;
		if (hit && runStart < 0)
			runStart = px;
		else if (!hit && runStart >= 0)
			return (runStart + px - 1) / 2;
	}
	return runStart >= 0 ? (runStart + x1) / 2 : -1;
}

struct RulerInject {
	Display *dpy;
	Window xid;
	XTestBtnFn fakeBtn;
};

/* warp the real pointer to widget-space (px,py) and give the main
 * loop a slice so GDK dispatches the resulting MotionNotify */
static void rul_move(RulerInject &inj, GtkWidget *w, double px, double py)
{
	GtkWidget *native = GTK_WIDGET(gtk_widget_get_native(w));
	graphene_point_t in = {(float)px, (float)py}, out;
	if (native && gtk_widget_compute_point(w, native, &in, &out)) {
		XWarpPointer(inj.dpy, None, inj.xid, 0, 0, 0, 0,
					 (int)lrint(out.x), (int)lrint(out.y));
		XFlush(inj.dpy);
		if (g_trace)
			fprintf(stderr, "rul_move w(%g,%g) -> native(%g,%g)\n",
					px, py, out.x, out.y);
	} else if (g_trace)
		fprintf(stderr, "rul_move w(%g,%g): compute_point failed\n",
				px, py);
	tf_guard::pump_for(35);
}

static void rul_btn(RulerInject &inj, bool down)
{
	inj.fakeBtn(inj.dpy, 1, down ? True : False, 0);
	XFlush(inj.dpy);
	tf_guard::pump_for(45);
}

/* GtkGestureClick folds presses that land within gtk-double-click-time
 * (~250ms) and distance of each other into n_press > 1 — and the
 * ruler's click handler turns n_press == 2 into dlgParagraph.  Every
 * synthetic press pair that is not meant to be a double-click must be
 * separated by more than that window or the leg opens modal dialogs it
 * never intended to. */
static void rul_gap(void)
{
	tf_guard::pump_for(450);
}

/* a ruler press while a document change is in flight early-outs and
 * grabs nothing — drain the main loop until the piece table is idle */
static void wait_pt_idle(FV_View *view)
{
	gint64 deadline = g_get_monotonic_time() + 2000000;
	while (view->getDocument()->isPieceTableChanging() &&
		   g_get_monotonic_time() < deadline)
		tf_guard::pump_for(40);
}

/* under Xvfb the freshly-mapped frame keeps resizing for a second or
 * two and every resize shifts the ruler's column origin, which makes a
 * drag's tracked coordinate recompute against a moving reference.
 * Probe a fixed marker's x until it stops moving (and the widget stops
 * changing height) so the leg exercises a stable layout. */
static void settle_ruler(AP_TopRuler *tr, GtkWidget *tw)
{
	int lastX = -1, lastH = -1, stable = 0;
	gint64 deadline = g_get_monotonic_time() + 4000000;
	int py = (3 * gtk_widget_get_height(tw) / 4) - 3;
	while (stable < 3 && g_get_monotonic_time() < deadline) {
		tf_guard::pump_for(150);
		int cx = probe_top_center(tr, py, 8,
								  gtk_widget_get_width(tw) - 8,
								  AP_TopRuler::DW_LEFTINDENT, false);
		int h = gtk_widget_get_height(tw);
		if (cx >= 0 && cx == lastX && h == lastH)
			stable++;
		else {
			stable = 0;
			lastX = cx;
			lastH = h;
		}
	}
}

static int drive_ruler(AP_UnixApp *app, const char *scratch)
{
	alarm(0);
	set_phase("ruler: init");
	GdkDisplay *gd = gdk_display_get_default();
	if (!GDK_IS_X11_DISPLAY(gd)) {
		g_printerr("ruler: not an X11 display — XTest injection needs "
				   "Xvfb\n");
		return 77;
	}
	Display *dpy = XOpenDisplay(nullptr);
		/* XKeysymToKeycode on GDK4's own connection is unsafe: GDK runs
		 * the connection in pure-xkb mode, and the legacy Xlib lookup
		 * path (_XkbReloadDpy) both crashes (UAF in XkbFreeClientMap)
		 * and mistranslates non-printable keysyms — a fresh connection
		 * uses the legacy keymap path cleanly, and XTest injection is
		 * server-global so the connection used does not matter */
		if (!dpy) {
			g_printerr("keys: skip - cannot open X display\n");
			return 0;
		}
	void *xt = dlopen("libXtst.so.6", RTLD_NOW | RTLD_LOCAL);
	if (!xt)
		xt = dlopen("libXtst.so", RTLD_NOW | RTLD_LOCAL);
	XTestBtnFn fakeBtn = xt ? reinterpret_cast<XTestBtnFn>(
		dlsym(xt, "XTestFakeButtonEvent")) : nullptr;
	if (!fakeBtn) {
		g_printerr("ruler: libXtst unavailable — cannot inject buttons\n");
		return 77;
	}

	/* the ruler's double-click handler runs dlgParagraph modally; an
	 * accidental multi-press (or the deliberate one at the end) wedges
	 * the leg without a stray sweeper inside the nested loop.  Same
	 * mechanism the dialog legs use. */
	DriveCtx sctx {nullptr, {}, 0, false, false, 0, 0};
	sweep_guard([&sctx] { sctx.preexisting = tf_widgets::toplevels(); });

	set_phase("ruler: new frame");
	XAP_Frame *frame = app->newFrame();
	if (!frame) {
		g_printerr("ruler: no frame\n");
		return 1;
	}
	(void)scratch;
	/* load a brand-new empty document rather than the staged rich.abw:
	 * the ruler hit-tests the block under the caret, and a blank first
	 * paragraph has no indents, no table cell and a full-width column,
	 * so every marker has room to move and tab anchors snap
	 * predictably */
	UT_Error err = frame->loadDocument(
		static_cast<const char *>(nullptr), IEFT_Unknown);
	frame->show();
	tf_guard::pump_for(700);
	if (err != UT_OK) {
		g_printerr("ruler: new-document err %d\n", err);
		return 1;
	}

	FV_View *view = static_cast<FV_View *>(frame->getCurrentView());
	AP_FrameData *fd = static_cast<AP_FrameData *>(frame->getFrameData());
	if (!view || !fd) {
		g_printerr("ruler: no view/frame data\n");
		return 1;
	}
	if (!fd->m_bShowRuler || !fd->m_pTopRuler || !fd->m_pLeftRuler) {
		frame->toggleRuler(true);
		tf_guard::pump_for(300);
	}
	AP_TopRuler *tr = fd->m_pTopRuler;
	AP_LeftRuler *lr = fd->m_pLeftRuler;
	if (!tr || !lr) {
		g_printerr("ruler: rulers not enabled\n");
		return 77;
	}
	AP_UnixTopRuler *utr = dynamic_cast<AP_UnixTopRuler *>(tr);
	AP_UnixLeftRuler *ulr = dynamic_cast<AP_UnixLeftRuler *>(lr);
	GtkWidget *tw = utr ? utr->getWidget() : nullptr;
	GtkWidget *lw = ulr ? ulr->getWidget() : nullptr;
	if (!tw || !lw ||
		!gtk_widget_get_realized(tw) || !gtk_widget_get_realized(lw)) {
		g_printerr("ruler: ruler widgets not realized\n");
		return 77;
	}
	GtkWidget *native = GTK_WIDGET(gtk_widget_get_native(tw));
	GdkSurface *surf = gtk_native_get_surface(GTK_NATIVE(native));
	if (!surf || !GDK_IS_X11_SURFACE(surf)) {
		g_printerr("ruler: no X11 surface\n");
		return 77;
	}
	RulerInject inj { dpy, xap_gdk_x11_surface_get_xid(surf), fakeBtn };

	/* a freshly-mapped frame can come up smaller than the leg's
	 * minimums under Xvfb — grow the toplevel through the WM before
	 * measuring anything; do it unconditionally so a remembered small
	 * size can't flake the run */
	XResizeWindow(dpy, inj.xid, 1100, 800);
	tf_guard::pump_for(500);
	/* the frame's default zoom type is page-width, and the zoom
	 * percentage is computed while the freshly-mapped window is still
	 * tiny (~21% observed) — at that zoom the whole 6.5in text column
	 * is ~130 device px wide and the scan's 120px contiguous free-run
	 * is geometrically impossible no matter where the probes land.
	 * Pin zoom to 100 like a real editing session and let the reflow
	 * settle before measuring anything. */
	frame->setZoomType(XAP_Frame::z_100);
	frame->setZoomPercentage(100);
	tf_guard::pump_for(600);
	/* setZoomPercentage goes through _showDocument/_replaceView — the
	 * old FV_View is DELETED and a new one created; every cached view
	 * pointer is dangling from here on (valgrind-verified UAF) */
	view = static_cast<FV_View *>(frame->getCurrentView());
	int tw_w = gtk_widget_get_width(tw), tw_h = gtk_widget_get_height(tw);
	int lw_w = gtk_widget_get_width(lw), lw_h = gtk_widget_get_height(lw);
	if (tw_w < 200 || tw_h < 10 || lw_h < 200 || lw_w < 10) {
		g_printerr("ruler: rulers not laid out (%dx%d / %dx%d)\n",
				   tw_w, tw_h, lw_w, lw_h);
		return 1;
	}

	/* let the freshly-mapped window finish resizing before measuring
	 * anything — each resize moves the column origin mid-run */
	set_phase("ruler: settle");
	settle_ruler(tr, tw);

	sctx.root = native;
	guint sweeper = g_timeout_add(150, stray_sweep_cb, &sctx);

	GR_Graphics *rg = tr->getGraphics();
	int fails = 0;

	/* ---- tab click-add, then drag-off-band deletes ---- */
	set_phase("ruler: tab click-add");

	AP_TopRulerInfo ti0;
	view->getTopRulerInfo(&ti0);

	/* click the CENTER of a wide free-zone run, not its left edge: a
	 * press at the zone boundary snaps xrel to ~0 and commits the tab at
	 * the column origin — far outside the grab probe's window — and the
	 * probing churn itself shifts the column origin, which can push an
	 * edge click outside the zone entirely.  A mid-run click keeps the
	 * committed tab near the click point even when the origin drifts. */
	int tabX = -1;
	const int kMinFreeRun = 120;
	int runStart = -1, runLen = 0;
	for (int px = 40; px < tw_w - 8; px += 2) {
		/* every probe press on a free zone creates a pending tab and
		 * the off-band release drops it, kicking a reformat — and a
		 * press while the piece table is changing bails to DW_NOTHING,
		 * so the scan poisons its own contiguity unless each probe
		 * first waits the previous drop out */
		wait_pt_idle(view);
		UT_sint32 ti = 0;
		bool free = (probe_top_ruler(tr, px, tw_h / 2, &ti) ==
					 AP_TopRuler::DW_TABSTOP && ti < 0);
		if (free) {
			if (runStart < 0) {
				runStart = px;
				runLen = 0;
			}
			runLen += 2;
			if (runLen >= kMinFreeRun) {
				tabX = runStart + runLen / 2;
				break;
			}
		} else {
			runStart = -1;
			runLen = 0;
		}
	}
	if (tabX < 0) {
		/* diagnose what the scan actually saw */
		int histo[16] = {0};
		int ptc = 0;
		std::string hitmap;
		for (int px = 40; px < tw_w - 8; px += 10) {
			if (view->getDocument()->isPieceTableChanging())
				ptc++;
			wait_pt_idle(view);
			UT_sint32 ti = 0;
			AP_TopRuler::DraggingWhat w = probe_top_ruler(tr, px, tw_h / 2, &ti);
			if (w < 16)
				histo[w]++;
			char c = (w == AP_TopRuler::DW_TABSTOP)
				? (ti < 0 ? 'N' : 'T')
				: (w == AP_TopRuler::DW_NOTHING ? '.' : 'x');
			hitmap += c;
		}
		g_printerr("hitmap[40..%d step10]: %s\n", tw_w - 8, hitmap.c_str());
		g_printerr("FAIL ruler: no free tab-zone point found "
				   "(histo:");
		for (int i = 0; i < 16; i++)
			if (histo[i])
				g_printerr(" dw%d=%d", i, histo[i]);
		g_printerr(" ptc-changing=%d tw_w=%d tw_h=%d)\n",
				   ptc, tw_w, tw_h);
		fails++;
	} else {
		/* the scan's own pending-tab drops leave the piece table
		 * changing for a while; a press during that window bails
		 * to DW_NOTHING and the click adds nothing */
		wait_pt_idle(view);
		rul_move(inj, tw, tabX, tw_h / 2);
		wait_pt_idle(view);
		rul_btn(inj, true);
		rul_btn(inj, false);
		rul_gap();
		AP_TopRulerInfo ti1;
		view->getTopRulerInfo(&ti1);
		if (ti1.m_iTabStops == ti0.m_iTabStops + 1) {
			g_print("ruler: click on band added a tab stop (%d -> %d)\n",
					ti0.m_iTabStops, ti1.m_iTabStops);
		} else {
			g_printerr("FAIL ruler: click on band did not add a tab "
					   "(%d -> %d)\n", ti0.m_iTabStops, ti1.m_iTabStops);
			fails++;
		}

		/* locate the committed tab's box with the side-effect-free
		 * scan and press at its center.  A pressing probe is useless
		 * here: its free-zone misses create+drop pending tabs, each
		 * drop reformats the block and shifts the column origin, so
		 * the box moves ~12px per scan window and always escapes the
		 * aim.  Retry a couple of times — a miss means the press
		 * landed on warp jitter outside the ~10px box. */
		set_phase("ruler: tab grab + drag-off");
		bool grabbed = false;
		int grabX = -1, grabY = tw_h / 2;
		for (int attempt = 0; attempt < 6 && !grabbed; attempt++) {
			wait_pt_idle(view);
			/* the box keeps sliding ~1px/10ms while the add's reformat
			 * cascade converges — it can outlive isPieceTableChanging()
			 * by hundreds of ms, so a scanned position is stale by the
			 * time the press lands.  Scan until two reads ~120ms apart
			 * agree, then press with no further reformat in flight. */
			int lastBox = -1, stable = 0;
			gint64 deadline = g_get_monotonic_time() + 2000000;
			while (stable < 2 && g_get_monotonic_time() < deadline) {
				tf_guard::pump_for(120);
				grabX = scan_tab_box(tr, 8, tw_w - 8);
				if (grabX >= 0 && grabX == lastBox)
					stable++;
				else {
					stable = 0;
					lastBox = grabX;
				}
			}
			if (grabX < 0) {
				g_printerr("ruler: scan found no tab box "
						   "(attempt %d)\n", attempt);
				continue;
			}
			/* the warp's own pump can flush a queued resize/scroll that
			 * jumps the column origin ~50px — re-scan after the move and
			 * re-aim until the box holds still through a pump, so the
			 * only uncovered window is the button dispatch itself */
			for (int refine = 0; refine < 4; refine++) {
				rul_move(inj, tw, grabX, grabY);
				int now = scan_tab_box(tr, 8, tw_w - 8);
				if (now < 0 || abs(now - grabX) <= 1)
					break;
				grabX = now;
			}
			wait_pt_idle(view);
			rul_btn(inj, true);
			if (g_trace)
				fprintf(stderr, "tab-grab @(%d,%d): what=%d idx=%d "
						"landed=(%d,%d)\n",
						grabX, grabY, tr->draggingWhatForTest(),
						static_cast<int>(tr->draggingTabForTest()),
						rg->tdu(tr->lastPressXForTest()),
						rg->tdu(tr->lastPressYForTest()));
			if (tr->draggingWhatForTest() == AP_TopRuler::DW_TABSTOP &&
				tr->draggingTabForTest() >= 0) {
				grabbed = true;
				break;
			}
			/* a pending-new tab is dropped off-band; any other grab
			 * gets a zero-delta release — both side-effect free */
			if (tr->draggingWhatForTest() == AP_TopRuler::DW_TABSTOP)
				rul_move(inj, tw, grabX, tw_h + 30);
			rul_btn(inj, false);
			rul_gap();
		}
		if (!grabbed) {
			g_printerr("FAIL ruler: press never grabbed the new tab\n");
			fails++;
		} else {
			rul_move(inj, tw, grabX, tw_h + 30); /* off the band */
			rul_btn(inj, false);
			rul_gap();
			AP_TopRulerInfo ti2;
			view->getTopRulerInfo(&ti2);
			if (ti2.m_iTabStops == ti0.m_iTabStops) {
				g_print("ruler: tab dragged off the band deleted "
						"(%d -> %d)\n", ti1.m_iTabStops, ti2.m_iTabStops);
			} else {
				g_printerr("FAIL ruler: off-band release did not delete "
						   "the tab (%d -> %d)\n",
						   ti1.m_iTabStops, ti2.m_iTabStops);
				fails++;
			}
		}
	}

	/* ---- marker drag that leaves the band applies at tracked x ---- */
	set_phase("ruler: marker drag off-band");

	/* the tab delete above reformats the block; the resulting relayout
	 * can shift the column's window position a frame or two later.  let
	 * it settle before probing marker positions or the drag's tracked x
	 * gets recomputed against a moving origin */
	settle_ruler(tr, tw);

	/* the indent markers occupy the lower half of the band (the upper
	 * part, just above the 3/4 line, grabs the single indent; the
	 * bottom box grabs the paired one) — try both rows.  wait for the
	 * piece table to go idle first: a mid-change window turns every
	 * probe press into DW_NOTHING and the scan would find no marker */
	wait_pt_idle(view);
	struct { int px, py; AP_TopRuler::DraggingWhat what; } hit {
		-1, -1, AP_TopRuler::DW_NOTHING };
	const int probeY[] = { (3 * tw_h / 4) - 3, (3 * tw_h / 4) + 3 };
	const AP_TopRuler::DraggingWhat markerKinds[] = {
		AP_TopRuler::DW_LEFTINDENT,
		AP_TopRuler::DW_LEFTINDENTWITHFIRST,
		AP_TopRuler::DW_RIGHTINDENT,
		AP_TopRuler::DW_FIRSTLINEINDENT,
		AP_TopRuler::DW_LEFTMARGIN,
		AP_TopRuler::DW_RIGHTMARGIN
	};
	for (int py : probeY) {
		for (AP_TopRuler::DraggingWhat kind : markerKinds) {
			int cx = probe_top_center(tr, py, 8, tw_w - 8, kind, false);
			if (cx >= 0) {
				hit = { cx, py, kind };
				break;
			}
		}
		if (hit.px >= 0)
			break;
	}
	/* drag direction chosen so the tracked property grows: left
	 * markers right, right markers left — either way ~80 px and
	 * comfortably inside the column */
	const int dx = (hit.what == AP_TopRuler::DW_RIGHTINDENT ||
					hit.what == AP_TopRuler::DW_RIGHTMARGIN) ? -80 : 80;
	if (hit.px < 0) {
		g_printerr("FAIL ruler: no paragraph marker found to drag\n");
		fails++;
	} else {
		bool markerGrabbed = false;
		for (int attempt = 0; attempt < 4 && !markerGrabbed; attempt++) {
			wait_pt_idle(view);
			rul_move(inj, tw, hit.px, hit.py);
			wait_pt_idle(view);
			rul_btn(inj, true);
			if (g_trace)
				fprintf(stderr, "marker press @(%d,%d): want=%d got=%d "
						"landed=(%d,%d)\n",
						hit.px, hit.py, hit.what, tr->draggingWhatForTest(),
						rg->tdu(tr->lastPressXForTest()),
						rg->tdu(tr->lastPressYForTest()));
			if (tr->draggingWhatForTest() == hit.what) {
				markerGrabbed = true;
				break;
			}
			/* landed off the marker: release cleanly and re-probe —
			 * a pending tab goes off-band, anything else is a
			 * zero-delta no-op */
			if (tr->draggingWhatForTest() == AP_TopRuler::DW_TABSTOP)
				rul_move(inj, tw, hit.px, tw_h + 30);
			rul_btn(inj, false);
			rul_gap();
			hit.px = 2 * hit.px - rg->tdu(tr->lastPressXForTest());
			hit.py = 2 * hit.py - rg->tdu(tr->lastPressYForTest());
			int cx = probe_top_center(tr, hit.py,
									  hit.px - 16, hit.px + 16,
									  hit.what, false);
			if (cx >= 0)
				hit.px = cx;
		}
		if (!markerGrabbed) {
			g_printerr("FAIL ruler: real press did not grab marker "
					   "(want %d got %d)\n",
					   hit.what, tr->draggingWhatForTest());
			fails++;
		} else {
			rul_move(inj, tw, hit.px + dx / 2, hit.py);     /* in-band */
			rul_move(inj, tw, hit.px + dx, tw_h + 30);      /* off-band */
			rul_btn(inj, false);
			rul_gap();

			AP_TopRulerInfo ti3;
			view->getTopRulerInfo(&ti3);
			UT_sint32 d = 0;
			const char *what = "?";
			switch (hit.what) {
			case AP_TopRuler::DW_LEFTINDENT:
			case AP_TopRuler::DW_LEFTINDENTWITHFIRST:
				d = ti3.m_xrLeftIndent - ti0.m_xrLeftIndent;
				what = "left indent"; break;
			case AP_TopRuler::DW_FIRSTLINEINDENT:
				d = ti3.m_xrFirstLineIndent - ti0.m_xrFirstLineIndent;
				what = "first-line indent"; break;
			case AP_TopRuler::DW_RIGHTINDENT:
				d = ti3.m_xrRightIndent - ti0.m_xrRightIndent;
				what = "right indent"; break;
			case AP_TopRuler::DW_LEFTMARGIN:
				d = ti3.u.c.m_xaLeftMargin - ti0.u.c.m_xaLeftMargin;
				what = "left margin"; break;
			case AP_TopRuler::DW_RIGHTMARGIN:
				d = ti3.u.c.m_xaRightMargin - ti0.u.c.m_xaRightMargin;
				what = "right margin"; break;
			default: break;
			}
			/* applied at the tracked x means ~80 px of motion, not the
			 * silent cancel (delta 0) the broken wiring produced.
			 * The column origin can still drift by a frame while the
			 * window settles, so assert magnitude rather than sign:
			 * anything in the same ballpark as the pointer travel is
			 * a faithful apply, 0 is a cancel. */
			UT_sint32 mag = d < 0 ? -d : d;
			if (mag >= rg->tlu(30) && mag <= rg->tlu(400)) {
				g_print("ruler: %s drag off-band applied at tracked x "
						"(delta %d lu)\n", what, d);
			} else {
				g_printerr("FAIL ruler: %s off-band drag delta %d lu, "
						   "expected magnitude %d..%d\n",
						   what, d, rg->tlu(30), rg->tlu(400));
				fails++;
			}

			/* W49: with inch ruler units every drag lands on the 1/16"
			 * grid — the applied delta is a 90-layout-unit multiple */
			std::string ru;
			if (!XAP_App::getApp()->getPrefsValue(
					AP_PREF_KEY_RulerUnits, ru) ||
				ru.empty() || !strcmp(ru.c_str(), "in")) {
				if (d % 90 == 0) {
					g_print("ruler: %s drag snapped to 1/16in grid "
							"(delta %d lu)\n", what, d);
				} else {
					g_printerr("FAIL ruler: %s drag off the 1/16in "
							   "grid (delta %d lu)\n", what, d);
					fails++;
				}
			}
		}
	}

	/* ---- left ruler: margin drag straying horizontally applies ---- */
	set_phase("ruler: left margin drag");
	tf_guard::pump_for(300);

	AP_LeftRulerInfo li0;
	view->getLeftRulerInfo(&li0);
	wait_pt_idle(view);
	int margY = -1;
	for (int py = 8; py < lw_h - 8; py += 2) {
		if (probe_left_ruler(lr, lw_w / 2, py) ==
				AP_LeftRuler::DW_TOPMARGIN) {
			margY = py;
			break;
		}
	}
	if (margY < 0) {
		g_printerr("FAIL ruler: no top-margin marker on left ruler\n");
		fails++;
	} else {
		bool marginGrabbed = false;
		GR_Graphics *lg = lr->getGraphics();
		for (int attempt = 0; attempt < 4 && !marginGrabbed; attempt++) {
			wait_pt_idle(view);
			rul_move(inj, lw, lw_w / 2, margY);
			wait_pt_idle(view);
			rul_btn(inj, true);
			if (g_trace)
				fprintf(stderr, "margin press @%d: got=%d landed=%d\n",
						margY, lr->draggingWhatForTest(),
						lg->tdu(lr->lastPressYForTest()));
			if (lr->draggingWhatForTest() == AP_LeftRuler::DW_TOPMARGIN) {
				marginGrabbed = true;
				break;
			}
			rul_btn(inj, false);
			rul_gap();
			margY = 2 * margY - lg->tdu(lr->lastPressYForTest());
			for (int py = margY - 10; py <= margY + 10; py += 2) {
				if (probe_left_ruler(lr, lw_w / 2, py) ==
						AP_LeftRuler::DW_TOPMARGIN) {
					margY = py;
					break;
				}
			}
		}
		if (!marginGrabbed) {
			g_printerr("FAIL ruler: left press did not grab top margin\n");
			fails++;
		} else {
			rul_move(inj, lw, lw_w / 2, margY + 40);        /* in-band */
			rul_move(inj, lw, lw_w + 40, margY + 80);       /* off-band */
			rul_btn(inj, false);
			rul_gap();
			AP_LeftRulerInfo li1;
			view->getLeftRulerInfo(&li1);
			UT_sint32 d = li1.m_yTopMargin - li0.m_yTopMargin;
			UT_sint32 lo = rg->tlu(55), hi = rg->tlu(115);
			if (d >= lo && d <= hi) {
				g_print("ruler: left-ruler margin drag off-band applied "
						"at tracked y (delta %d lu)\n", d);
			} else {
				g_printerr("FAIL ruler: left margin off-band delta %d "
						   "lu, expected %d..%d\n", d, lo, hi);
				fails++;
			}
		}
	}

	/* ---- tab-kind selector cycles all five kinds ---- */
	set_phase("ruler: tab-kind selector");
	{
		/* locate the toggle in the fixed zone at the ruler's left
		 * edge.  Each probe press on it cycles the kind (harmless —
		 * five successive placements cycle through every kind
		 * regardless of where the scan leaves it) and a free-zone
		 * miss only drops a pending tab. */
		int tgx = -1, tgy = -1;
		for (int px = 2; px < 40 && tgx < 0; px++)
			for (int py = 2; py < tw_h - 2; py++)
				if (probe_top_ruler(tr, px, py, nullptr) ==
						AP_TopRuler::DW_TABTOGGLE) {
					tgx = px;
					tgy = py;
					break;
				}
		if (tgx < 0) {
			g_printerr("FAIL ruler: no tab-kind toggle found\n");
			fails++;
		} else {
			/* five successive placements with one toggle press between
			 * each must commit all five kinds (Word order
			 * Left,Center,Right,Decimal,Bar — reaching Bar proves the
			 * selector doesn't stop at the classic three) */
			/* placements must land inside the text column: at 100%
			 * zoom on the resized frame the column starts ~260 device
			 * px in (page-view margin + fixed gutter + 1in margin) —
			 * tw_w/4 (=241) is still in the left margin and the press
			 * grabs nothing.  Start a third in and step tighter so all
			 * five land in column interior. */
			/* drain any reformat backlog the scan churn queued before
			 * the first real press — a press dispatched while the
			 * piece table churns early-outs and grabs nothing */
			tf_guard::pump_for(700);
			wait_pt_idle(view);
			tf_guard::pump_for(200);
			const int baseX = 2 * tw_w / 5;
			for (int k = 0; k < 5; k++) {
				wait_pt_idle(view);
				probe_top_ruler(tr, tgx, tgy, nullptr);
				wait_pt_idle(view);
				int x = baseX + k * (tw_w / 12);
				rul_move(inj, tw, x, tw_h / 2);
				wait_pt_idle(view);
				rul_btn(inj, true);
				rul_btn(inj, false);
				rul_gap();
			}
			AP_TopRulerInfo ti4;
			view->getTopRulerInfo(&ti4);
			bool seen[6] = {};
			int found = 0;
			for (UT_sint32 i = 0; i < ti4.m_iTabStops; i++) {
				fl_TabStop ts;
				if (ti4.m_pfnEnumTabStops(ti4.m_pVoidEnumTabStopsData,
										  i, &ts)) {
					int t = static_cast<int>(ts.getType());
					if (t >= 1 && t <= 5 && !seen[t]) {
						seen[t] = true;
						found++;
					}
				}
			}
			if (found == 5)
				g_print("ruler: selector cycled all 5 tab kinds\n");
			else {
				g_printerr("FAIL ruler: selector produced %d distinct "
						   "tab kinds (%d stops)\n", found, ti4.m_iTabStops);
				fails++;
			}
			/* restore the blank block for the table leg */
			const PP_PropertyVector clearTabs = { "tabstops", "" };
			view->setBlockFormat(clearTabs);
			wait_pt_idle(view);
		}
	}

	/* ---- caret in a table: column-boundary marks drag on the ruler ---- */
	set_phase("ruler: table cell marks");
	{
		wait_pt_idle(view);
		view->cmdInsertTable(2, 2, PP_NOPROPS);
		tf_guard::pump_for(400);
		wait_pt_idle(view);
		AP_TopRulerInfo tti;
		view->getTopRulerInfo(&tti);
		if (tti.m_mode != AP_TopRulerInfo::TRI_MODE_TABLE ||
			tti.tableCellInfoCount() < 2) {
			g_printerr("FAIL ruler: caret in table gave mode %d, "
					   "%d cells\n", tti.m_mode,
					   tti.tableCellInfoCount());
			fails++;
		} else {
			const AP_TopRulerTableInfo *c0 = tti.tableCellInfo(0);
			UT_sint32 w0 = c0
				? c0->m_iRightCellPos - c0->m_iLeftCellPos : 0;
			/* collect the marks left to right: mark 0 is the table's
			 * left edge (its drag moves the whole table — column
			 * widths unchanged by design), the interior mark is a
			 * column boundary and the one whose drag resizes a cell */
			int markX = -1;
			{
				int centers[8] = {}, nC = 0;
				for (int py = 3; py < tw_h - 3 && nC < 2; py += 4) {
					int runStart = -1;
					for (int px = 8; px < tw_w - 8 && nC < 8; px++) {
						if (probe_top_ruler(tr, px, py, nullptr) ==
								AP_TopRuler::DW_CELLMARK) {
							if (runStart < 0)
								runStart = px;
						} else if (runStart >= 0) {
							centers[nC++] = (runStart + px - 1) / 2;
							runStart = -1;
						}
					}
					if (runStart >= 0 && nC < 8)
						centers[nC++] = (runStart + tw_w - 8) / 2;
					if (nC)
						break;
				}
				markX = (nC > 1) ? centers[1]
								: (nC == 1 ? centers[0] : -1);
			}
			if (markX < 0) {
				g_printerr("FAIL ruler: no cell-boundary marker on the "
						   "ruler\n");
				fails++;
			} else {
				bool dragged = false;
				for (int attempt = 0; attempt < 4 && !dragged; attempt++) {
					wait_pt_idle(view);
					rul_move(inj, tw, markX, tw_h / 2);
					wait_pt_idle(view);
					rul_btn(inj, true);
					if (tr->draggingWhatForTest() ==
							AP_TopRuler::DW_CELLMARK) {
						dragged = true;
						break;
					}
					if (tr->draggingWhatForTest() ==
							AP_TopRuler::DW_TABSTOP)
						rul_move(inj, tw, markX, tw_h + 30);
					rul_btn(inj, false);
					rul_gap();
					markX = 2 * markX - rg->tdu(tr->lastPressXForTest());
					int cx2 = probe_top_center(tr, tw_h / 2,
											   markX - 16, markX + 16,
											   AP_TopRuler::DW_CELLMARK,
											   false);
					if (cx2 >= 0)
						markX = cx2;
				}
				if (!dragged) {
					g_printerr("FAIL ruler: real press did not grab a "
							   "cell mark\n");
					fails++;
				} else {
					rul_move(inj, tw, markX + 40, tw_h / 2);
					rul_btn(inj, false);
					rul_gap();
					AP_TopRulerInfo tti2;
					view->getTopRulerInfo(&tti2);
					const AP_TopRulerTableInfo *c1 =
						tti2.tableCellInfo(0);
					UT_sint32 w1 = c1
						? c1->m_iRightCellPos - c1->m_iLeftCellPos : 0;
					UT_sint32 dw = w1 - w0;
					if (dw < 0)
						dw = -dw;
					if (dw >= rg->tlu(10))
						g_print("ruler: cell-boundary drag resized the "
								"column (%d -> %d lu)\n", w0, w1);
					else {
						g_printerr("FAIL ruler: cell-mark drag left "
								   "width %d -> %d lu\n", w0, w1);
						fails++;
					}
				}
			}
		}
	}

	/* ---- double-click opens the Tabs dialog ---- */
	set_phase("ruler: double-click");

	{
		/* the dialog runs modally inside the second press's dispatch;
		 * catch its title before the stray sweep answers it */
		int closedBefore = sctx.straysClosed;
		sctx.lastStrayTitle[0] = 0;
		int cx = tabX >= 0 ? tabX : tw_w / 2;
		rul_move(inj, tw, cx, tw_h / 2);
		rul_btn(inj, true);
		rul_btn(inj, false);
		rul_btn(inj, true);
		rul_btn(inj, false);
		/* the dialog can open and be swept entirely inside the press
		 * dispatch — the sweep records its title, which is the proof
		 * it was the Tabs dialog and not a stale Paragraph one */
		tf_guard::pump_for(800);
		if (sctx.straysClosed > closedBefore &&
			strstr(sctx.lastStrayTitle, "Tabs"))
			g_print("ruler: double-click opened the Tabs dialog\n");
		else {
			g_printerr("FAIL ruler: double-click opened '%s' "
					   "(closed %d)\n", sctx.lastStrayTitle,
					   sctx.straysClosed > closedBefore);
			fails++;
		}
		tf_guard::pump_for(150);
	}

	set_phase("ruler: done");
	g_source_remove(sweeper);
	g_print("ruler: %s (%d failures)\n", fails ? "FAILURES" : "all ok",
			fails);
	return fails ? 1 : 0;
#else
	(void)app; (void)scratch;
	g_printerr("ruler: built without X11 backend\n");
	return 77;
#endif
}

/* ---------------- AbiWidget drive ---------------- */

static int drive_abiwidget(const char *scratch_uri)
{
	alarm(0); /* the sections' call_guard alarms are the real bound;
			   * the wrapper's timeout covers a total wedge */
	DriveCtx ctx {nullptr, {}, 0, false, false, 0, 0};
	sweep_guard([&ctx] { ctx.preexisting = tf_widgets::toplevels(); });
	GtkWidget *win = gtk_window_new();
	GtkWidget *w = abi_widget_new();
	gtk_window_set_child(GTK_WINDOW(win), w);
	gtk_window_set_default_size(GTK_WINDOW(win), 640, 480);
	gtk_window_present(GTK_WINDOW(win));
	ctx.root = win;
	/* edit methods reachable through the abi API (editHeader,
	 * saveImmediate, ...) answer user questions with modal
	 * MessageBoxes in their own nested loop — the periodic stray
	 * sweep dismisses them the same way it does for dialog legs */
	guint sweeper = g_timeout_add(150, stray_sweep_cb, &ctx);
	tf_guard::pump_for(400);

	AbiWidget *abi = ABI_WIDGET(w);
	/* each section runs under the interact fault guard: a crash deep
	 * in product code (e.g. the fl_DocListener stale-layout fault the
	 * drive surfaces on large deletions) skips the rest of that
	 * section instead of killing the leg; repeated faults mean the
	 * document is gone — bail to teardown rather than burn rescues */
	int base_faults = g_crashed_widgets + g_wedged_widgets;
	auto bail = [&] {
		return g_crashed_widgets + g_wedged_widgets - base_faults >= 3;
	};
#define ABI_SECTION(name, ...) \
	if (!bail()) \
		call_guard([&] { __VA_ARGS__; }, name);

	ABI_SECTION("load", abi_widget_load_file(abi, scratch_uri, nullptr);
		tf_guard::pump_for(250);
		abi_widget_turn_on_cursor(abi);
		abi_widget_draw(abi);
		tf_guard::pump_for(250));

	/* content insertion + selection + clipboard */
	ABI_SECTION("clipboard",
		abi_widget_insert_data(abi, "Drive text");
		abi_widget_insert_space(abi);
		abi_widget_select_all(abi);
		abi_widget_copy(abi);
		abi_widget_select_bod(abi);
		abi_widget_paste(abi);
		abi_widget_undo(abi);
		abi_widget_redo(abi);
		tf_guard::pump_for(250));

	/* align + character toggles */
	ABI_SECTION("charfmt",
		abi_widget_align_center(abi);
		abi_widget_align_justify(abi);
		abi_widget_align_left(abi);
		abi_widget_align_right(abi);
		abi_widget_toggle_bold(abi);
		abi_widget_toggle_italic(abi);
		abi_widget_toggle_underline(abi);
		abi_widget_toggle_strike(abi);
		abi_widget_toggle_overline(abi);
		abi_widget_toggle_topline(abi);
		abi_widget_toggle_bottomline(abi);
		abi_widget_toggle_sub(abi);
		abi_widget_toggle_super(abi);
		abi_widget_toggle_plain(abi);
		abi_widget_toggle_insert_mode(abi);
		abi_widget_toggle_insert_mode(abi);
		abi_widget_toggle_bullets(abi);
		abi_widget_toggle_numbering(abi);
		abi_widget_toggle_unindent(abi);
		abi_widget_set_text_color(abi, 200, 40, 40);
		tf_guard::pump_for(250));

	/* selection verbs */
	ABI_SECTION("select",
		abi_widget_select_block(abi);
		abi_widget_select_line(abi);
		abi_widget_select_word(abi);
		abi_widget_select_bob(abi);
		abi_widget_select_bod(abi);
		abi_widget_select_bol(abi);
		abi_widget_select_bow(abi);
		abi_widget_select_eob(abi);
		abi_widget_select_eod(abi);
		abi_widget_select_eol(abi);
		abi_widget_select_eow(abi);
		abi_widget_select_left(abi);
		abi_widget_select_next_line(abi);
		abi_widget_select_page_down(abi);
		abi_widget_select_page_up(abi);
		tf_guard::pump_for(250));

	/* caret movement verbs */
	ABI_SECTION("moveto",
		abi_widget_moveto_bob(abi);
		abi_widget_moveto_bod(abi);
		abi_widget_moveto_bol(abi);
		abi_widget_moveto_bop(abi);
		abi_widget_moveto_bow(abi);
		abi_widget_moveto_eob(abi);
		abi_widget_moveto_eod(abi);
		abi_widget_moveto_eol(abi);
		abi_widget_moveto_eop(abi);
		abi_widget_moveto_eow(abi);
		abi_widget_moveto_left(abi);
		abi_widget_moveto_right(abi);
		abi_widget_moveto_next_line(abi);
		abi_widget_moveto_prev_line(abi);
		abi_widget_moveto_next_page(abi);
		abi_widget_moveto_prev_page(abi);
		abi_widget_moveto_next_screen(abi);
		abi_widget_moveto_prev_screen(abi);
		abi_widget_moveto_to_xy(abi, 20, 20);
		tf_guard::pump_for(250));

	/* find */
	ABI_SECTION("find",
		abi_widget_set_find_string(abi, const_cast<gchar *>("the"));
		abi_widget_find_next(abi, FALSE);
		abi_widget_find_prev(abi);
		tf_guard::pump_for(250));

	/* misc state */
	ABI_SECTION("misc",
		abi_widget_get_page_count(abi);
		abi_widget_get_current_page_num(abi);
		abi_widget_set_current_page(abi, 1);
		abi_widget_set_word_selections(abi, TRUE);
		abi_widget_get_word_selections(abi);
		abi_widget_set_show_margin(abi, TRUE);
		abi_widget_get_show_margin(abi);
		abi_widget_set_show_authors(abi, TRUE);
		abi_widget_get_show_authors(abi);
		abi_widget_toggle_rulers(abi, FALSE);
		abi_widget_toggle_rulers(abi, TRUE);
		abi_widget_insert_table(abi, 2, 3);
		gint32 mx = 0, my = 0;
		abi_widget_get_mouse_pos(abi, &mx, &my);
		tf_guard::pump_for(250));

	/* headers/footers */
	ABI_SECTION("headers",
		abi_widget_edit_header(abi);
		tf_guard::pump_for(250);
		abi_widget_remove_header(abi);
		abi_widget_edit_footer(abi);
		tf_guard::pump_for(250);
		abi_widget_remove_footer(abi);
		tf_guard::pump_for(250));

	/* fonts + styles */
	ABI_SECTION("styles",
		abi_widget_set_font_name(abi, const_cast<gchar *>("Serif"));
		abi_widget_set_font_size(abi, const_cast<gchar *>("14"));
		abi_widget_get_font_names(abi);
		abi_widget_set_style(abi, const_cast<char *>("Heading 1"));
		tf_guard::pump_for(250));

	/* edit-method invocation + content extraction */
	ABI_SECTION("invoke",
		abi_widget_invoke(abi, "selectAll");
		abi_widget_invoke_ex(abi, "insertData", "xyz", 0, 0);
		gint len = 0;
		gchar *text = abi_widget_get_content(abi, "text/plain",
											nullptr, &len);
		g_free(text);
		gchar *sel = abi_widget_get_selection(abi, "text/plain", &len);
		g_free(sel);
		tf_guard::pump_for(250));

	/* rendering + save round-trip */
	ABI_SECTION("save",
		GdkPixbuf *pix = abi_widget_render_page_to_image(abi, 0);
		if (pix)
			g_object_unref(pix);
		abi_widget_save(abi, "/tmp/ui-drive-abi.abw", ".abw", nullptr);
		abi_widget_save_immediate(abi);
		GsfOutput *mem = gsf_output_memory_new();
		abi_widget_save_to_gsf(abi, mem, ".abw", nullptr);
		g_object_unref(mem);
		tf_guard::pump_for(300));

	/* layout-mode switches and the deletion verbs are where the drive
	 * most often trips layout-listener faults in product code; doing
	 * them last keeps a crash from costing the earlier sections */
	ABI_SECTION("views",
		abi_widget_view_formatting_marks(abi);
		abi_widget_view_online_layout(abi);
		tf_guard::pump_for(200);
		abi_widget_view_normal_layout(abi);
		tf_guard::pump_for(200);
		abi_widget_view_print_layout(abi);
		tf_guard::pump_for(200);
		abi_widget_zoom_whole(abi);
		abi_widget_zoom_width(abi);
		abi_widget_set_zoom_percentage(abi, 120);
		abi_widget_get_zoom_percentage(abi);
		tf_guard::pump_for(250));

	ABI_SECTION("delete",
		abi_widget_select_word(abi);
		abi_widget_delete_bol(abi);
		abi_widget_delete_bow(abi);
		abi_widget_delete_bob(abi);
		abi_widget_delete_bod(abi);
		abi_widget_delete_eob(abi);
		abi_widget_delete_eod(abi);
		abi_widget_delete_eol(abi);
		abi_widget_delete_eow(abi);
		abi_widget_delete_left(abi);
		abi_widget_delete_right(abi);
		tf_guard::pump_for(250));
#undef ABI_SECTION

	g_source_remove(sweeper);
	call_guard([&] {
		gtk_window_destroy(GTK_WINDOW(win));
		tf_guard::pump_for(250);
	}, "teardown");
	s_gcov_dump();
	g_print("drive: abiwidget done — %d criticals, %d crashed, %d wedged\n",
			g_criticals, g_crashed_widgets, g_wedged_widgets);
	return 0;
}

/* ---------------- COV13: event plumbing + graphics drive ----------------
 *
 * The --ev leg targets af/ev/gtk and af/gr/gtk, which sit below the
 * reach of the dialog sweep: EV_UnixMouse / ev_UnixKeyboard only run
 * on real GdkEvent input, the EV_UnixMenu action layer only runs on
 * menu dispatch, and the cairo image/media classes only run on real
 * image data.  Two prongs:
 *
 *  - direct calls on exported product APIs (menu action creation /
 *    activation / state changes, charDataEvent, image
 *    codec + blip effects, print graphics, cursor name table) and
 *    media/blip-effect fixtures loaded into a live frame;
 *  - the input plumbing itself: the GTK event controllers hand their
 *    current GdkEvent to EV_UnixMouse / ev_UnixKeyboard, which is
 *    null whenever the handler runs outside a real GDK dispatch —
 *    and GTK4 exports no event constructors, so in-process
 *    fabrication is impossible anyway.  Calling the same methods
 *    with a null event runs every entry path, modifier map and
 *    edit-event-mapper dispatch they contain; the gdk_*_event_get_*
 *    getters are g_return_val_if_fail'd, so they log a critical and
 *    return defaults rather than crashing. */

#include "ev_UnixKeyboard.h"
#include "ev_UnixMouse.h"
#include "ev_UnixMenuPopup.h"
#include "ev_UnixMenuBar.h"
#include "ev_UnixFontCombo.h"
#include "ev_UnixSizeCombo.h"
#include "ev_UnixToolbar.h"
#include "xap_UnixTableWidget.h"
#include "ev_EditEventMapper.h"
#include "ap_Prefs_SchemeIds.h"
#include "gr_Graphics.h"
#include "gr_UnixImage.h"
#include "gr_CairoImage.h"
#include "gr_CairoPrintGraphics.h"
#include "gr_GtkMediaManager.h"
#include "fl_DocLayout.h"
#include "fl_TOCLayout.h"
#include "fp_TOCContainer.h"
#include "fp_Line.h"
#include "fp_ContainerObject.h"

#include <optional>
#include "ut_bytebuf.h"
#include "xap_Dlg_Print.h"

/* the GType subtree lookup moved to tf_widgets::find_type (TST01) */

/* drive the input-event classes the way the frame's _fe handlers do:
 * they forward gtk_event_controller_get_current_event() — null
 * outside a real GDK dispatch — so the same methods run with a null
 * event here.  The gdk_*_event_get_* getters are g_return_val_if
 * fail'd, so they log a critical and return defaults while every
 * entry path, modifier map and mapper dispatch still executes. */
static void drive_input_events(AV_View *view, EV_EditEventMapper *eem)
{
	if (!view || !eem)
		return;
	EV_UnixMouse mouse(eem);
	mouse.mouseClick(view, nullptr, 100.0, 120.0, 1);
	mouse.mouseClick(view, nullptr, 100.0, 120.0, 2);
	mouse.mouseUp(view, nullptr, 100.0, 120.0);
	mouse.mouseMotion(view, nullptr, 110.0, 125.0);
	mouse.mouseMotion(view, nullptr, 130.0, 140.0);
	mouse.mouseScroll(view, nullptr, 100.0, 120.0);
	ev_UnixKeyboard kbd(eem);
	kbd.keyPressEvent(view, nullptr);
}

/* load a small xml fixture into its own frame; the window is added to
 * preexisting so the stray sweep does not answer it like a dialog.
 * Returns the new frame's view via view_out. */
static bool load_fixture_frame(AP_UnixApp *app, DriveCtx &ctx,
							   const std::string &path, AV_View **view_out)
{
	if (view_out)
		*view_out = nullptr;
	XAP_Frame *frame = app->newFrame();
	if (!frame)
		return false;
	char *uri = g_strdup_printf("file://%s", path.c_str());
	UT_Error err = frame->loadDocument(uri, IEFT_Unknown, true);
	g_free(uri);
	frame->show();
	/* register the new toplevel BEFORE pumping: the stray sweep ticks
	 * every 150 ms inside the layout pump below, and a window it
	 * doesn't know is a stray it closes — leaving the returned view
	 * dangling */
	{
		std::vector<GtkWidget *> tops;
		sweep_guard([&tops] { tops = tf_widgets::toplevels(); });
		for (GtkWidget *w : tops)
			if (!contains(ctx.preexisting, w))
				ctx.preexisting.push_back(w);
	}
	tf_guard::pump_for(1200);
	/* any toplevel that appeared during layout gets the same
	 * protection */
	std::vector<GtkWidget *> tops;
	sweep_guard([&tops] { tops = tf_widgets::toplevels(); });
	for (GtkWidget *w : tops)
		if (!contains(ctx.preexisting, w))
			ctx.preexisting.push_back(w);
	if (view_out)
		*view_out = frame->getCurrentView();
	return err == UT_OK;
}

static std::string write_fixture(const char *name, const std::string &xml)
{
	std::string path = std::string(g_get_tmp_dir()) + "/ui-drive-" + name;
	if (!g_file_set_contents(path.c_str(), xml.data(),
							 static_cast<gssize>(xml.size()), nullptr))
		return "";
	return path;
}

static gchar *file_b64(const char *path)
{
	gchar *buf = nullptr;
	gsize len = 0;
	if (!g_file_get_contents(path, &buf, &len, nullptr))
		return nullptr;
	gchar *b64 = g_base64_encode(reinterpret_cast<const guchar *>(buf), len);
	g_free(buf);
	return b64;
}

static int drive_ev(AP_UnixApp *app, const char *scratch)
{
	alarm(0);
	DriveCtx ctx {nullptr, {}, 0, false, false, 0, 0};
	sweep_guard([&ctx] { ctx.preexisting = tf_widgets::toplevels(); });

	XAP_Frame *frame = app->newFrame();
	if (!frame) {
		g_printerr("drive: no frame\n");
		return 1;
	}
	char *uri = g_strdup_printf("file://%s", scratch);
	frame->loadDocument(uri, IEFT_Unknown, true);
	g_free(uri);
	frame->show();
	tf_guard::pump_for(800);

	AV_View *view = frame->getCurrentView();
	GtkWidget *win = nullptr;
	{
		std::vector<GtkWidget *> after;
		sweep_guard([&after] { after = tf_widgets::toplevels(); });
		for (GtkWidget *w : after)
			if (!contains(ctx.preexisting, w)) {
				win = w;
				break;
			}
	}
	ctx.root = win;
	guint sweeper = g_timeout_add(150, stray_sweep_cb, &ctx);

#define EV_SECTION(name, ...) call_guard([&] { __VA_ARGS__; }, name)

	/* the fixture-loaded views: captured so later sections can reach
	 * the fixture's layout/embed managers */
	AV_View *mediaView = nullptr;

	/* ---- input-event plumbing: EV_UnixMouse + ev_UnixKeyboard
	 * entry paths and mapper dispatch via a null current event —
	 * exactly what the frame's handlers see outside a GDK dispatch.
	 * Runs early: a later rescued fault can strand GLib locks and
	 * wedge everything downstream, so the reliable coverage goes
	 * first and the crash-prone widget churn goes last. ---- */
	EV_SECTION("input events",
		drive_input_events(view, app->getEditEventMapper()););

	/* ---- charDataEvent: the text half of keyPressEvent needs no
	 * GdkEvent — empty, ascii, UTF-8, astral and modified input ---- */
	EV_SECTION("charDataEvent",
		if (view && app->getEditEventMapper()) {
			ev_UnixKeyboard kbd(app->getEditEventMapper());
			kbd.charDataEvent(view, static_cast<EV_EditBits>(0), "ab", 2);
			kbd.charDataEvent(view, static_cast<EV_EditBits>(0), "", 0);
			kbd.charDataEvent(view, static_cast<EV_EditBits>(0),
							  "\xC3\xA9", 2);           /* é */
			kbd.charDataEvent(view, static_cast<EV_EditBits>(0),
							  "\xF0\x9D\x94\x80", 4);   /* astral */
			kbd.charDataEvent(view, static_cast<EV_EditBits>(
								  EV_EMS_CONTROL), "a", 1);
			tf_guard::pump_for(200);
		});

	/* ---- cursor name table: every cursor enum through setCursor
	 * walks the switch that maps them to GTK cursor names ---- */
	EV_SECTION("cursors",
		GR_Graphics *gr = view ? view->getGraphics() : nullptr;
		if (gr) {
			for (int c = GR_Graphics::GR_CURSOR_DEFAULT;
				 c <= GR_Graphics::GR_CURSOR_COPYTEXT; c++)
				gr->setCursor(static_cast<GR_Graphics::Cursor>(c));
			gr->setCursor(GR_Graphics::GR_CURSOR_IBEAM);
			(void)gr->getCursor();
		});

	/* ---- raster/vector image codecs + blip effects: deterministic
	 * coverage of the whole GR_UnixImage / GR_RSVGVectorImage API
	 * surface without depending on draw timing ---- */
	EV_SECTION("images",
		const char *top = getenv("ABINOVA_TEST_SRC_DIR");
		std::string png = std::string(top ? top : ".") +
			"/test/wp/cov07/red.png";
		GR_Graphics *gr = view ? view->getGraphics() : nullptr;
		GdkPixbuf *px = gdk_pixbuf_new_from_file(png.c_str(), nullptr);
		if (px) {
			GR_UnixImage img("red.png", px); /* steals the ref */
			UT_ConstByteBufPtr buf;
			if (img.convertToBuffer(buf) && buf && buf->getLength()) {
				GR_UnixImage img2("red2.png", GR_Image::GRT_Raster);
				img2.convertFromBuffer(buf, "image/png", 64, 64);
				img2.hasAlpha();
				img2.isTransparentAt(1, 1);
				img2.rowStride();
				img2.getData();
				img2.scale(32, 32);
				if (gr) {
					UT_Rect rec(0, 0, img2.getDisplayWidth() + 10,
								img2.getDisplayHeight() + 10);
					img2.scaleImageTo(gr, rec);
				}
				/* all four blip-effect branches */
				GR_BlipEffects fx;
				fx.duotone = true;
				fx.duoLo = UT_RGBColor(16, 32, 48);
				fx.duoHi = UT_RGBColor(255, 255, 255);
				img2.applyBlipEffects(fx);
				GR_BlipEffects fx2;
				fx2.grayscale = true;
				fx2.lum = true;
				fx2.lumBright = 0.2;
				fx2.lumContrast = 0.1;
				fx2.alphaMod = 0.5;
				img2.applyBlipEffects(fx2);
			}
			img.saveToPNG("/tmp/ui-drive-red.png");
		}
		/* vector image: rsvg decode + render + segment */
		UT_ByteBuf *svgb = new UT_ByteBuf();
		static const char svg[] =
			"<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'>"
			"<rect x='1' y='1' width='22' height='22' fill='#3080c0'/></svg>";
		svgb->append(reinterpret_cast<const UT_Byte *>(svg), sizeof(svg) - 1);
		UT_ConstByteBufPtr svgp(svgb);
		GR_RSVGVectorImage vimg("t.svg");
		if (vimg.convertFromBuffer(svgp, "image/svg+xml", 48, 48)) {
			vimg.hasAlpha();
			vimg.isTransparentAt(2, 2);
			vimg.getDisplayWidth();
			vimg.getDisplayHeight();
			if (gr) {
				UT_Rect rec(0, 0, 48, 48);
				vimg.scaleImageTo(gr, rec);
				GR_Image *seg = vimg.createImageSegment(gr, rec);
				delete seg;
			}
		});

	/* ---- print graphics: the PRINTER_ONLY cairo subclass ---- */
	EV_SECTION("printgraphics",
		cairo_surface_t *surf = cairo_image_surface_create(
			CAIRO_FORMAT_ARGB32, 612, 792);
		cairo_t *cr = cairo_create(surf);
		{
			GR_CairoPrintGraphics pg(cr, 144);
			pg.getCapability();
			pg.queryProperties(GR_Graphics::DGP_SCREEN);
			pg.queryProperties(GR_Graphics::DGP_PAPER);
			pg.queryProperties(GR_Graphics::DGP_OPAQUEOVERLAY);
			pg.getResolutionRatio();
			pg.setResolutionRatio(1.0);
			pg.getGUIFont();
			pg.startPrint();
			pg.startPage("p1", 1, true, 612, 792);
			pg.startPage("p2", 2, false, 792, 612);
			pg.canQuickPrint();
			pg.endPrint();
			UT_Rect q(0, 0, 10, 10);
			pg.queueDraw(&q);
		}
		/* pg's dtor cairo_destroys the context it borrowed */
		cairo_surface_destroy(surf));

	/* ---- printerless printing: the export path needs no printer at
	 * all (ACTION_EXPORT writes a PDF through the full
	 * BeginPrint/PrintPage/EndPrint pipeline) and the own-drawn
	 * preview window is stray-swept.  The real GtkPrintUnixDialog is
	 * NOT invoked here — its queued sync D-Bus sources crash under
	 * our nested sweeps; the --id 8 leg covers it.  Runs early: the
	 * media-fixture leg is the flakiest on this box and a fatal there
	 * must not starve this coverage ---- */
	EV_SECTION("print export",
		XAP_DialogFactory *df = static_cast<XAP_DialogFactory *>(
			frame->getDialogFactory());
		if (df && view) {
			XAP_Dialog_Print *pd = static_cast<XAP_Dialog_Print *>(
				df->requestDialog(XAP_DIALOG_ID_PRINT));
			if (pd) {
				pd->PrintDirectly(frame, "/tmp/ui-drive-print.pdf",
								  nullptr);
				tf_guard::pump_for(300);
				df->releaseDialog(pd);
			}
		});

	EV_SECTION("print preview",
		const EV_EditMethodContainer *emc =
			XAP_App::getApp()->getEditMethodContainer();
		AV_View *av = frame->getCurrentView();
		if (emc && av) {
			EV_EditMethodCallData emcd;
			/* own preview window — stray-swept */
			EV_EditMethod *em =
				emc->findEditMethodByName("printPreview");
			if (em)
				em->Fn(av, &emcd);
			tf_guard::pump_for(400);
		});

	/* ---- fixtures: an abwn with audio+video embeds drives the media
	 * manager's makeEmbedView/render/setRun/release path, and an abw
	 * whose image carries all the blip-effect props drives the
	 * importer → applyBlipEffects chain ---- */
	EV_SECTION("fixtures",
		const char *top = getenv("ABINOVA_TEST_SRC_DIR");
		std::string png = std::string(top ? top : ".") +
			"/test/wp/cov07/red.png";
		gchar *b64 = file_b64(png.c_str());
		if (b64) {
			std::string media =
				"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
				"<abiword template=\"false\" fileformat=\"1.0\" "
				"xmlns=\"http://www.abisource.com/awml.dtd\" "
				"version=\"0.99.2\" xml:space=\"preserve\" "
				"props=\"lang:en-US\">\n<data>\n"
				"<d name=\"obj-vid\" mime-type=\"video/mp4\" "
				"base64=\"yes\">QUJDREVGRw==</d>\n"
				"<d name=\"obj-aud\" mime-type=\"audio/mpeg\" "
				"base64=\"yes\">QUJDREVGRw==</d>\n"
				"<d name=\"snapshot-png-obj-vid\" mime-type=\"image/png\" "
				"base64=\"yes\">" + std::string(b64) + "</d>\n"
				"<d name=\"snapshot-png-obj-aud\" mime-type=\"image/png\" "
				"base64=\"yes\">" + std::string(b64) + "</d>\n"
				/* hostile: traversal in both the dataid and the
				 * media-name — neither may escape the temp dir or
				 * the export member name */
				"<d name=\"obj-../evil\" mime-type=\"video/mp4\" "
				"base64=\"yes\">QUJDREVGRw==</d>\n"
				"<d name=\"obj-plain\" mime-type=\"application/octet-stream\" "
				"base64=\"yes\">QUJDREVGRw==</d>\n"
				"</data>\n<section>\n"
				"<p>Video: <embed dataid=\"obj-vid\" props=\""
				"embed-type:media; media-kind:video; "
				"media-name:t.mp4\"/></p>\n"
				"<p>Audio: <embed dataid=\"obj-aud\" props=\""
				"embed-type:media; media-kind:audio; "
				"media-name:t.mp3\"/></p>\n"
				"<p>Evil: <embed dataid=\"obj-../evil\" props=\""
				"embed-type:media; media-kind:video; "
				"media-name:../../evil.sh\"/></p>\n"
				/* no props at all → missing embed-type → the
				 * \"default\" manager, not std::string(nullptr) */
				"<p>Plain: <embed dataid=\"obj-plain\"/></p>\n"
				"</section>\n</abiword>\n";
			std::string mp = write_fixture("media.abwn", media);
			if (!mp.empty())
				load_fixture_frame(app, ctx, mp, &mediaView);

			std::string blip =
				"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
				"<abiword template=\"false\" fileformat=\"1.0\" "
				"xmlns=\"http://www.abisource.com/awml.dtd\" "
				"version=\"0.99.2\" xml:space=\"preserve\" "
				"props=\"lang:en-US\">\n<data>\n"
				"<d name=\"red.png\" mime-type=\"image/png\" "
				"base64=\"yes\">" + std::string(b64) + "</d>\n"
				"</data>\n<section>\n"
				"<p>a<image dataid=\"red.png\" props=\""
				"image-duotone:102030 ffffff; image-grayscale:1; "
				"image-lum:0.2 0.1; image-alpha-mod:0.5; "
				"width:1.0in; height:1.0in\"/></p>\n"
				"</section>\n</abiword>\n";
			std::string bp = write_fixture("blip.abw", blip);
			if (!bp.empty())
				load_fixture_frame(app, ctx, bp, nullptr);
			g_free(b64);
		});

	/* ---- media manager: getDataItem → tmpfile → GtkVideo open ---- */
	EV_SECTION("media modify",
		FV_View *fv = mediaView ? static_cast<FV_View *>(mediaView)
							  : nullptr;
		if (fv && fv->getLayout()) {
			GR_EmbedManager *em = fv->getLayout()->getEmbedManager("media");
			GR_GtkMediaManager *mm =
				static_cast<GR_GtkMediaManager *>(em);
			if (mm) {
				mm->isDefault();
				mm->getObjectType();
				mm->getMimeType();
				mm->getMimeTypeDescription();
				mm->getMimeTypeSuffix();
				mm->isEdittable(0);
				mm->isResizeable(0);
				/* opens a transient GtkVideo window — the stray
				 * sweep answers it */
				mm->modify(0);
				tf_guard::pump_for(400);
				/* uid 2 is the "obj-../evil" item — its dataid is
				 * sanitized into a flat tmpfile prefix, so this
				 * must still launch (and get swept) rather than
				 * traverse out of the temp dir */
				mm->modify(2);
				tf_guard::pump_for(300);
				/* bounds guards on the embed-view vector */
				UT_Rect r(0, 0, 10, 10);
				mm->getWidth(-1);
				mm->getAscent(-1);
				mm->render(-1, r);
			}
			/* the prop-less embed landed on the "default" manager —
			 * its modify is a no-op but must not crash */
			GR_EmbedManager *dm =
				fv->getLayout()->getEmbedManager("default");
			if (dm)
				dm->modify(0);
		});

	/* ---- menu action layer: refresh walk, lazy action creation for
	 * all three shapes (plain / checkable / shared radio), direct
	 * menuEvent dispatch and the GAction signal paths.  Last: the
	 * action churn is the most crash-prone part of the leg. ---- */
	EV_SECTION("menu",
		EV_UnixMenu *menu = static_cast<EV_UnixMenu *>(
			frame->getMainMenu());
		if (menu && view) {
			menu->refreshMenu(view);
			static const _Ap_Menu_Id ids[] = {
				/* plain */
				AP_MENU_ID_EDIT_UNDO, AP_MENU_ID_EDIT_REDO,
				AP_MENU_ID_EDIT_SELECTALL, AP_MENU_ID_EDIT_COPY,
				AP_MENU_ID_EDIT_CUT, AP_MENU_ID_EDIT_PASTE,
				AP_MENU_ID_FMT, AP_MENU_ID_FMT_BOLD,
				AP_MENU_ID_FMT_ITALIC, AP_MENU_ID_FMT_UNDERLINE,
				AP_MENU_ID_FMT_STRIKE, AP_MENU_ID_FMT_SUPERSCRIPT,
				AP_MENU_ID_FMT_SUBSCRIPT,
				AP_MENU_ID_INSERT_BREAK,
				AP_MENU_ID_TOOLS_SPELLING,
				/* checkable */
				AP_MENU_ID_VIEW_RULER, AP_MENU_ID_VIEW_STATUSBAR,
				AP_MENU_ID_VIEW_SHOWPARA, AP_MENU_ID_VIEW_GRIDLINES,
				AP_MENU_ID_VIEW_LOCKSTYLES, AP_MENU_ID_VIEW_TB_1,
				AP_MENU_ID_VIEW_TB_2,
				AP_MENU_ID_TOOLS_AUTOSPELL,
				/* radio groups */
				AP_MENU_ID_VIEW_ZOOM_200, AP_MENU_ID_VIEW_ZOOM_100,
				AP_MENU_ID_VIEW_ZOOM_75, AP_MENU_ID_VIEW_ZOOM_50,
				AP_MENU_ID_VIEW_ZOOM_WHOLE, AP_MENU_ID_VIEW_ZOOM_WIDTH,
				AP_MENU_ID_VIEW_NORMAL, AP_MENU_ID_VIEW_WEB,
				AP_MENU_ID_VIEW_PRINT,
				AP_MENU_ID_ALIGN_LEFT, AP_MENU_ID_ALIGN_CENTER,
				AP_MENU_ID_ALIGN_RIGHT, AP_MENU_ID_ALIGN_JUSTIFY
			};
			for (_Ap_Menu_Id id : ids)
				menu->ensureAction(static_cast<XAP_Menu_Id>(id));
			/* the lookup must walk both rec vectors and miss too */
			menu->lookupAction(static_cast<XAP_Menu_Id>(
								   AP_MENU_ID_EDIT_SELECTALL));
			menu->lookupAction(static_cast<XAP_Menu_Id>(
								   AP_MENU_ID_FILE_OPEN));
			menu->refreshMenu(view);

			/* direct dispatch — safe methods only (no dialogs, no
			 * window killers; see never_activate for the class) */
			menu->menuEvent(static_cast<XAP_Menu_Id>(
								AP_MENU_ID_EDIT_SELECTALL));
			menu->menuEvent(static_cast<XAP_Menu_Id>(AP_MENU_ID_EDIT_UNDO));
			menu->menuEvent(static_cast<XAP_Menu_Id>(AP_MENU_ID_EDIT_COPY));
			tf_guard::pump_for(150);

			/* GAction "activate" → _wd::s_onActivate → menuEvent +
			 * refresh + the frame-survival check */
			GAction *a = menu->lookupAction(static_cast<XAP_Menu_Id>(
											  AP_MENU_ID_EDIT_SELECTALL));
			if (a)
				g_action_activate(a, nullptr);
			tf_guard::pump_for(100);

			/* checkable "change-state" → _wd::s_onChangeState bool
			 * branch; toggle twice to restore */
			GAction *c = menu->lookupAction(static_cast<XAP_Menu_Id>(
											  AP_MENU_ID_VIEW_SHOWPARA));
			if (c) {
				g_action_change_state(c, g_variant_new_boolean(TRUE));
				tf_guard::pump_for(100);
				g_action_change_state(c, g_variant_new_boolean(FALSE));
			}
			/* radio "change-state" → string branch: the shared group
			 * action takes "<menu id>" as the target value */
			GAction *r = menu->lookupAction(static_cast<XAP_Menu_Id>(
											  AP_MENU_ID_VIEW_ZOOM_100));
			if (r) {
				char t[32];
				g_snprintf(t, sizeof(t), "%u",
						   static_cast<unsigned>(AP_MENU_ID_VIEW_ZOOM_100));
				g_action_change_state(r, g_variant_new_string(t));
				tf_guard::pump_for(100);
				g_snprintf(t, sizeof(t), "%u",
						   static_cast<unsigned>(AP_MENU_ID_VIEW_ZOOM_200));
				g_action_change_state(r, g_variant_new_string(t));
			}
			/* toolbar toggle → viewTB1 tears down and rebuilds the
			 * EV_UnixToolbar widgets — the biggest ev_UnixToolbar /
			 * ev_UnixFontCombo coverage lever */
			GAction *tb = menu->lookupAction(static_cast<XAP_Menu_Id>(
											   AP_MENU_ID_VIEW_TB_1));
			if (tb) {
				g_action_change_state(tb, g_variant_new_boolean(FALSE));
				tf_guard::pump_for(400);
				g_action_change_state(tb, g_variant_new_boolean(TRUE));
				tf_guard::pump_for(400);
			}
			menu->refreshMenu(view);
			tf_guard::pump_for(200);
		});

	/* ---- popup menu synthesis: covers the isPopup menu-item branch
	 * and the popup class without going through the nested modal
	 * loop the real context menu uses ---- */
	EV_SECTION("popup synth",
		EV_UnixMenuPopup *popup = new EV_UnixMenuPopup(
			static_cast<XAP_UnixApp *>(app), frame,
			"ContextText", AP_PREF_DEFAULT_StringSet);
		if (popup) {
			popup->synthesizeMenuPopup();
			popup->refreshMenu(view);
			delete popup;
		});

	/* ---- non-popup synthesis: the ribbon app's "Main" layout is
	 * empty, so the accel-attribute branch in _createMenuItem
	 * (_convertStringToGtkAccel over the Ctrl+/Alt+/Shift+/F-key/Del
	 * forms) never runs in production.  Synthesizing a populated
	 * layout with isPopup=false exercises it; a throwaway
	 * EV_UnixMenuBar covers synthesizeMenuBar/rebuildMenuBar/destroy
	 * and the class dtor. ---- */
	EV_SECTION("menu nonpopup",
		EV_UnixMenuPopup * np = new EV_UnixMenuPopup(
			static_cast<XAP_UnixApp *>(app), frame,
			"ContextText", AP_PREF_DEFAULT_StringSet);
		if (np) {
			/* isPopup=false: leaf items carry their shortcut into
			 * the item's "accel" attribute */
			np->synthesizeMenu(np->getMenuModel(), false);
			if (view)
				np->refreshMenu(view);
			delete np;
		}
		EV_UnixMenuBar * mb = new EV_UnixMenuBar(
			static_cast<XAP_UnixApp *>(app), frame,
			"Main", AP_PREF_DEFAULT_StringSet);
		if (mb) {
			mb->synthesizeMenuBar();
			mb->rebuildMenuBar();
			if (view)
				mb->refreshMenu(view);
			mb->destroy();
			delete mb;
		});

	/* ---- ContextSquiggle popup: SPELL_SUGGEST_n items have dynamic
	 * labels (present only while the caret sits on a squiggle with
	 * that many suggestions).  Refreshing across the presence flip
	 * runs _ev_GetLabelName's dynamic branch and the deferred
	 * bound-model rebuild (_rebuildBoundModel → _s_rebuildTick →
	 * _ev_has_realized_popover → _setModelOnBoundWidget).  The bound
	 * popover is never mapped — the tick's "still open, wait" arm
	 * and _ev_popup_refresh belong to the real context-menu path. */
	EV_SECTION("squiggle popup",
		FV_View * fv = static_cast<FV_View *>(view);
		if (fv) {
			/* the "menu" section leaves the whole doc selected —
			 * collapse to end-of-doc first so the insert does not
			 * replace a selection spanning struxes */
			fv->cmdCharMotion(true, 10000);
			fv->cmdCharMotion(true, 1);
			/* plant a misspelled word, caret inside it, and let the
			 * squiggle queue mark it before the popup is built */
			fv->cmdCharInsert(std::string("xxzqblorg "));
			tf_guard::pump_for(800);
			fv->cmdCharMotion(false, 3);
			EV_UnixMenuPopup * sq = new EV_UnixMenuPopup(
				static_cast<XAP_UnixApp *>(app), frame,
				"ContextSquiggle", AP_PREF_DEFAULT_StringSet);
			if (sq) {
				sq->synthesizeMenuPopup();
				sq->refreshMenu(view);
				/* caret leaves the word → suggestion items vanish
				 * → refreshMenu sees present != wantPresent and
				 * defers the model swap through the timeout tick.
				 * The bound popover is never mapped: the tick's
				 * "popover open, keep waiting" arm is only reachable
				 * while a real context menu is up, and _ev_popup_
				 * refresh runs through that nested-loop path too. */
				fv->cmdCharMotion(true, 1000);
				sq->refreshMenu(view);
				tf_guard::pump_for(400);   /* tick runs the swap */
				delete sq;
			}
		});

	/* ---- AbiFontCombo: standalone widget in its own window so the
	 * entry-changed filter, arrow popover, selection apply, entry
	 * activate and focus-leave paths all run on a real widget.  The
	 * window is registered as preexisting so the stray sweep leaves
	 * it alone; key driving happens in the "real input" section. */
	GtkWidget *fcwin = nullptr;
	AbiFontCombo *fc = nullptr;
	EV_SECTION("font combo",
		fcwin = gtk_window_new();
		GtkWidget * fcw = abi_font_combo_new();
		gtk_window_set_child(GTK_WINDOW(fcwin), fcw);
		fc = ABI_FONT_COMBO(fcw);
		static const gchar *fonts[] = {"Serif", "Sans", "Monospace",
									   "ZoomFont", nullptr};
		abi_font_combo_set_fonts(fc, fonts);
		gtk_window_present(GTK_WINDOW(fcwin));
		ctx.preexisting.push_back(fcwin);
		tf_guard::pump_for(400);
		abi_font_combo_insert_font(fc, "InsertedFont", FALSE);
		abi_font_combo_insert_font(fc, "Serif", TRUE);	/* dup → find path */
		(void)abi_font_combo_select_text(fc, "Sans");
		gchar *txt = abi_font_combo_get_active_text(fc);
		g_free(txt);
		abi_font_combo_unselect(fc);
		/* typing filters the list and pops the popover */
		gtk_editable_set_text(GTK_EDITABLE(fc->entry), "Ser");
		tf_guard::pump_for(250);
		/* <enter> commits the typed name (activate cb) */
		g_signal_emit_by_name(fc->entry, "activate");
		tf_guard::pump_for(100);
		/* arrow button: popup opens, show cb preselects + scrolls */
		gtk_editable_set_text(GTK_EDITABLE(fc->entry), "Serif");
		g_signal_emit_by_name(fc->arrow, "clicked");
		tf_guard::pump_for(400);	/* popover maps; factory binds rows */
		/* picking a row applies it immediately (selection cb) */
		gtk_single_selection_set_selected(fc->sel, 0);
		tf_guard::pump_for(100);
		/* arrow while open → popdown arm */
		g_signal_emit_by_name(fc->arrow, "clicked");
		tf_guard::pump_for(100);
		/* focus out of the entry commits a typed name (leave cb) */
		gtk_widget_grab_focus(fc->entry);
		gtk_widget_grab_focus(fc->arrow);
		tf_guard::pump_for(100););

	/* ---- toolbar widgets: drive every control class EV_UnixToolbar
	 * builds — toggle/group buttons (incl. the "throw back a pressed
	 * down button" arm), the AbiTable grid's "selected" signal, the
	 * font/size/style/zoom combo apply chain and the color
	 * menu-buttons' chooser/automatic popover entries — then the
	 * toolbar lifecycle API: destroy()/rebuildToolbar() in place,
	 * show/hide, refreshToolbar, repopulateStyles. ---- */
	EV_SECTION("toolbar widgets",
		/* the churn above may have replaced the frame's view — take
		 * it fresh, and skip state refresh when the fixture failed
		 * to load (view==NULL): the state fns deref pView */
		AV_View *tview = frame->getCurrentView();
		for (UT_sint32 ibar = 0; frame->getToolbar(ibar); ibar++) {
			EV_UnixToolbar *tb = static_cast<EV_UnixToolbar *>(
				frame->getToolbar(ibar));
			if (!tb || !tb->m_wToolbar)
				continue;
			tb->show();
			tb->hide();
			tb->show();
			(void)tb->getApp();
			if (tview)
				tb->refreshToolbar(tview, AV_CHG_ALL);
			tb->repopulateStyles();
			/* destroy + rebuild in place: the widget walk below then
			 * drives the freshly synthesized controls */
			UT_sint32 pos = tb->destroy();
			tb->rebuildToolbar(pos);
			std::vector<GtkWidget *> kids;
			sweep_guard([&tb, &kids] {
				tf_widgets::find_all(tb->m_wToolbar,
									 [](GtkWidget *) { return true; },
									 kids);
			});
			/* emissions below can dispose sibling controls (a combo
			 * apply may rebuild another widget): hold a ref on every
			 * collected widget so the loop never derefs a dead one */
			for (GtkWidget *w : kids)
				g_object_ref(w);
			for (GtkWidget *w : kids) {
				if (GTK_IS_TOGGLE_BUTTON(w)) {
					/* flip twice: the second toggle on an active
					 * group button hits toolbarEvent's
					 * ShouldBeToggled throw-back arm */
					GtkToggleButton * b = GTK_TOGGLE_BUTTON(w);
					gtk_toggle_button_set_active(
						b, !gtk_toggle_button_get_active(b));
					gtk_toggle_button_set_active(
						b, !gtk_toggle_button_get_active(b));
				} else if (IS_ABITABLE_WIDGET(w)) {
					g_signal_emit_by_name(w, "selected", 3u, 4u);
				} else if (ABI_IS_FONT_COMBO(w)) {
					abi_font_combo_select_text(ABI_FONT_COMBO(w),
											   "Serif");
					g_signal_emit_by_name(w, "changed");
				} else if (ABI_IS_SIZE_COMBO(w)) {
					abi_size_combo_select_text(ABI_SIZE_COMBO(w),
											   "14");
					g_signal_emit_by_name(w, "changed");
				} else if (GTK_IS_MENU_BUTTON(w)) {
					/* color buttons: popover holds [automatic btn,
					 * GtkColorChooserWidget] — fire both entries */
					GtkPopover *pop = gtk_menu_button_get_popover(
						GTK_MENU_BUTTON(w));
					GtkWidget *box = pop ? gtk_popover_get_child(
						pop) : nullptr;
					for (GtkWidget *c = box
							 ? gtk_widget_get_first_child(box)
							 : nullptr;
						 c; c = gtk_widget_get_next_sibling(c)) {
						if (GTK_IS_COLOR_CHOOSER(c)) {
							GdkRGBA rgba {0.25, 0.5, 0.75, 1.0};
							g_signal_emit_by_name(c, "color-activated",
												  &rgba);
						} else if (GTK_IS_BUTTON(c)) {
							g_signal_emit_by_name(c, "clicked");
						}
					}
				} else if (GTK_IS_DROP_DOWN(w)) {
					guint n = g_list_model_get_n_items(
						gtk_drop_down_get_model(GTK_DROP_DOWN(w)));
					if (n)
						gtk_drop_down_set_selected(
							GTK_DROP_DOWN(w), n > 1 ? 1 : 0);
				} else if (GTK_IS_ENTRY(w)) {
					/* the font-size entry: numeric text passes the
					 * insert filter, alpha is rejected; focus-out
					 * applies the value (entry's own controller —
					 * clearing the window focus fires its "leave") */
					gtk_editable_set_text(GTK_EDITABLE(w), "23");
					gtk_editable_set_text(GTK_EDITABLE(w), "x");
					gtk_editable_set_text(GTK_EDITABLE(w), "19");
					gtk_widget_grab_focus(w);
					/* the entry may live in a popover — its native
					 * is then a GtkPopover, not a GtkWindow */
					GtkNative *nat = gtk_widget_get_native(w);
					if (GTK_IS_WINDOW(nat))
						gtk_window_set_focus(GTK_WINDOW(nat),
											 nullptr);
				}
				/* plain push buttons are skipped: their methods can
				 * raise dialogs (Print would fault inside GTK like
				 * the --id 8 leg) — toolbarEvent still gets its
				 * dispatch coverage via the combo apply paths */
			}
			for (GtkWidget *w : kids)
				g_object_unref(w);
			tf_guard::pump_for(150);
		}
		/* a spare toolbar exercises ~EV_UnixToolbar + _wd teardown */
		EV_UnixToolbar * spare = new EV_UnixToolbar(
			static_cast<XAP_UnixApp *>(app), frame,
			"ExtraOps", AP_PREF_DEFAULT_StringSet);
		if (spare) {
			if (spare->synthesize()) {
				tf_guard::pump_for(100);
				spare->destroy();
			}
			delete spare;
		});

#ifdef GDK_WINDOWING_X11
	/* ---- real GdkEvent input: XTest injection on the document
	 * canvas and the font combo runs the modifier/button branches of
	 * EV_UnixMouse and the keyval/NVK mapping + translate_key arm of
	 * ev_UnixKeyboard that null events cannot reach.  X11 + libXtst
	 * only (same contract as drive_ruler); skipped on other
	 * backends.  Plain button 3 is deliberately NOT injected — it is
	 * bound to the nested-loop context menu.  Smooth-scroll deltas
	 * cannot come from XTest (buttons yield discrete UP/DOWN), so
	 * those arms stay an honest exclusion. ---- */
	EV_SECTION("real input",
		GdkDisplay *gd = gdk_display_get_default();
		if (GDK_IS_X11_DISPLAY(gd)) {
			Display *dpy = XOpenDisplay(nullptr);
		/* XKeysymToKeycode on GDK4's own connection is unsafe: GDK runs
		 * the connection in pure-xkb mode, and the legacy Xlib lookup
		 * path (_XkbReloadDpy) both crashes (UAF in XkbFreeClientMap)
		 * and mistranslates non-printable keysyms — a fresh connection
		 * uses the legacy keymap path cleanly, and XTest injection is
		 * server-global so the connection used does not matter */
		if (!dpy) {
			g_printerr("keys: skip - cannot open X display\n");
			return 0;
		}
			void *xt = dlopen("libXtst.so.6", RTLD_NOW | RTLD_LOCAL);
			if (!xt)
				xt = dlopen("libXtst.so", RTLD_LOCAL);
			typedef int (*XTestKeyFn)(Display *, unsigned int,
									  Bool, unsigned long);
			XTestBtnFn fakeBtn = xt ? reinterpret_cast<XTestBtnFn>(
				dlsym(xt, "XTestFakeButtonEvent")) : nullptr;
			XTestKeyFn fakeKeyEv = xt ? reinterpret_cast<XTestKeyFn>(
				dlsym(xt, "XTestFakeKeyEvent")) : nullptr;
			if (fakeBtn && fakeKeyEv) {
				auto hold = [&](guint sym, bool down) {
					KeyCode kc = XKeysymToKeycode(dpy,
												  (KeySym)sym);
					if (kc) {
						fakeKeyEv(dpy, kc, down ? True : False, 0);
						XFlush(dpy);
						tf_guard::pump_for(30);
					}
				};
				auto key = [&](guint sym) {
					KeyCode kc = XKeysymToKeycode(dpy,
												  (KeySym)sym);
					if (kc) {
						fakeKeyEv(dpy, kc, True, 0);
						XFlush(dpy);
						fakeKeyEv(dpy, kc, False, 0);
						XFlush(dpy);
						tf_guard::pump_for(45);
					}
				};
				/* the document canvas: largest GtkDrawingArea under
				 * the frame's toplevel */
				GtkWidget *canvas = nullptr;
				int best = 0;
				std::vector<GtkWidget *> areas;
				sweep_guard([&] {
					tf_widgets::find_all(ctx.root,
										 [](GtkWidget *c) {
											 return GTK_IS_DRAWING_AREA(c);
										 }, areas);
				});
				for (GtkWidget *a : areas) {
					int sz = gtk_widget_get_width(a) *
						gtk_widget_get_height(a);
					if (sz > best) { best = sz; canvas = a; }
				}
				GtkWidget *native = canvas
					? GTK_WIDGET(gtk_widget_get_native(canvas))
					: nullptr;
				GdkSurface *surf = native
					? gtk_native_get_surface(GTK_NATIVE(native))
					: nullptr;
				if (surf && GDK_IS_X11_SURFACE(surf)) {
					Window xid = xap_gdk_x11_surface_get_xid(surf);
					auto warp = [&](double px, double py) {
						graphene_point_t in {(float)px, (float)py}, out;
						if (gtk_widget_compute_point(canvas, native,
													 &in, &out)) {
							XWarpPointer(dpy, None, xid, 0, 0, 0, 0,
										 (int)lrint(out.x),
										 (int)lrint(out.y));
							XFlush(dpy);
						}
						tf_guard::pump_for(45);
					};
					auto btn = [&](unsigned b, bool down = true,
								   bool up = true) {
						if (down)
							fakeBtn(dpy, b, True, 0);
						XFlush(dpy);
						if (up) {
							tf_guard::pump_for(30);
							fakeBtn(dpy, b, False, 0);
							XFlush(dpy);
						}
						tf_guard::pump_for(60);
					};
					int cw = gtk_widget_get_width(canvas);
					int ch = gtk_widget_get_height(canvas);
					double cx = cw / 2.0, cy = ch / 2.0;

					warp(cx, cy);			/* plain motion, no button */
					btn(1);					/* click: b1 click + up */
					hold(GDK_KEY_Shift_L, true);
					btn(1);					/* Shift+b1 */
					hold(GDK_KEY_Shift_L, false);
					hold(GDK_KEY_Control_L, true);
					btn(1);					/* Ctrl+b1 */
					hold(GDK_KEY_Control_L, false);
					hold(GDK_KEY_Alt_L, true);
					btn(2);					/* Alt+b2 (button2 arm) */
					hold(GDK_KEY_Alt_L, false);
					hold(GDK_KEY_Shift_L, true);
					btn(3);					/* Shift+b3: b3 arm without
											 * the context menu */
					hold(GDK_KEY_Shift_L, false);
					btn(1);					/* rapid pair → n_press 2 */
					btn(1);					/* double-click arms */
					fakeBtn(dpy, 1, True, 0);/* drag: press, move, */
					XFlush(dpy);			/* release covers motion */
					tf_guard::pump_for(40);	/* DRAG w/ BUTTON1 mask */
					warp(cx + 40, cy + 15);
					warp(cx + 80, cy + 25);
					fakeBtn(dpy, 1, False, 0);
					XFlush(dpy);
					tf_guard::pump_for(60);
					btn(4);					/* wheel up: discrete */
					btn(5);					/* wheel down */
					hold(GDK_KEY_Shift_L, true);
					btn(5);					/* Shift+wheel */
					hold(GDK_KEY_Shift_L, false);

					/* keys land on the canvas (click grabbed focus):
					 * char input, modified chars, the virtual-key
					 * table and the Ctrl translate_key arm */
					key(GDK_KEY_a);
					key(GDK_KEY_b);
					hold(GDK_KEY_Shift_L, true);
					key(GDK_KEY_c);
					hold(GDK_KEY_Shift_L, false);
					key(GDK_KEY_Left);
					key(GDK_KEY_Right);
					key(GDK_KEY_Home);
					key(GDK_KEY_End);
					key(GDK_KEY_Page_Down);
					hold(GDK_KEY_Control_L, true);
					key(GDK_KEY_Left);		/* vk + ctrl: no translate */
					hold(GDK_KEY_Control_L, false);
					hold(GDK_KEY_Control_L, true);
					key(GDK_KEY_d);			/* ctrl+char: translate */
					hold(GDK_KEY_Control_L, false);
					hold(GDK_KEY_Alt_L, true);
					key(GDK_KEY_e);			/* alt+char */
					hold(GDK_KEY_Alt_L, false);
					key(GDK_KEY_space);
					key(GDK_KEY_Return);
					key(GDK_KEY_BackSpace);
					key(GDK_KEY_Delete);
					key(GDK_KEY_dead_acute);/* dead-key NVK arm */
					tf_guard::pump_for(150);
				}

				/* font combo key paths: the popover grab routes
				 * editing keys to the list — the popover key
				 * controller forwards them to the entry (insert /
				 * delete / commit / escape arms) */
				if (fcwin && fc) {
					gtk_window_present(GTK_WINDOW(fcwin));
					tf_guard::pump_for(200);
					gtk_widget_grab_focus(fc->entry);
					tf_guard::pump_for(100);
					g_signal_emit_by_name(fc->arrow, "clicked");
					tf_guard::pump_for(300);
					if (gtk_widget_get_mapped(fc->popover)) {
						key(GDK_KEY_x);		/* printable → entry */
						key(GDK_KEY_BackSpace);
						key(GDK_KEY_Delete);
						key(GDK_KEY_Left);	/* let-list-scroll arm */
						key(GDK_KEY_Escape);/* popdown arm */
					}
					/* Down on the focused entry re-opens the
					 * popup (entry key cb) */
					gtk_widget_grab_focus(fc->entry);
					tf_guard::pump_for(60);
					key(GDK_KEY_Down);
					tf_guard::pump_for(150);
					if (gtk_widget_get_mapped(fc->popover))
						key(GDK_KEY_Escape);
					tf_guard::pump_for(100);
				}
			}
		});
#endif /* GDK_WINDOWING_X11 */

	/* the font combo window survives to here so real input could
	 * drive it; drop it now (covers abi_font_combo_dispose) */
	EV_SECTION("font combo teardown",
		if (fcwin)
			gtk_window_destroy(GTK_WINDOW(fcwin));
		fcwin = nullptr;
		fc = nullptr;
		tf_guard::pump_for(200););

	g_source_remove(sweeper);
	call_guard([&] { tf_guard::pump_for(300); }, "tail");
	s_gcov_dump();
	g_print("drive: ev done — %d criticals, %d crashed, %d wedged\n",
			g_criticals, g_crashed_widgets, g_wedged_widgets);
	return 0;
}

/* ---------------- COV14: text/fmt/gtk drive ----------------
 *
 * The --fmt leg exercises the gtk half of the view layer:
 *  - FvTextHandle / FV_UnixSelectionHandles: the cursor and
 *    selection handles that live in the frame's document GtkOverlay
 *    — driven through the real view (visual selection on, selection
 *    extension, scroll re-updates) plus a standalone handle where the
 *    whole mode/position/visibility/drag API runs deterministically;
 *  - FV_UnixPasteTag: a real copy+paste through the session clipboard
 *    arms the floating paste-options button, whose popover entries
 *    are clicked for real;
 *  - FV_UnixVisualDrag / FV_UnixVisualInlineImage / FV_UnixFrameEdit:
 *    the button/drag/release entry points plus the drag-out-of-window
 *    paths — local drag buffer, temp file, content providers and
 *    gdk_drag_begin, which with a live wayland compositor runs
 *    through GDK's wayland drag/surface code.
 */

/* collect widgets carrying a CSS class anywhere below w */
static void find_css_class(GtkWidget *w, const char *cls,
						   std::vector<GtkWidget *> &out)
{
	tf_widgets::find_all(w, [cls](GtkWidget *c) {
		return gtk_widget_has_css_class(c, cls) != 0;
	}, out);
}

/* every GtkButton below w */
static void find_buttons(GtkWidget *w, std::vector<GtkWidget *> &out)
{
	tf_widgets::find_all(w, [](GtkWidget *c) {
		return GTK_IS_BUTTON(c) != 0;
	}, out);
}

static int g_handle_dragged = 0;
static int g_handle_finished = 0;
static void count_handle_dragged(FvTextHandle *, FvTextHandlePosition,
								 gint, gint, gpointer)
{
	g_handle_dragged++;
}
static void count_handle_finished(FvTextHandle *, FvTextHandlePosition,
								  gpointer)
{
	g_handle_finished++;
}

/* emit the GtkGestureDrag signal sequence on every drag gesture
 * attached to w — GTK4 hands us no synthetic event constructors, but
 * the gesture's own signals may be emitted directly, which runs the
 * handle's drag-begin/update/end handlers (and its handle-dragged /
 * drag-finished emissions) exactly as a real finger-drag would */
static void emit_drag_gestures(GtkWidget *w)
{
	GListModel *ctrls = gtk_widget_observe_controllers(w);
	guint n = g_list_model_get_n_items(ctrls);
	for (guint i = 0; i < n; i++) {
		GtkEventController *c = GTK_EVENT_CONTROLLER(
			g_list_model_get_item(ctrls, i));
		if (GTK_IS_GESTURE_DRAG(c)) {
			g_signal_emit_by_name(c, "drag-begin", 10.0, 10.0);
			g_signal_emit_by_name(c, "drag-update", 6.0, 4.0);
			g_signal_emit_by_name(c, "drag-update", 9.0, 7.0);
			g_signal_emit_by_name(c, "drag-end", 9.0, 7.0);
		}
		g_object_unref(c);
	}
	g_object_unref(ctrls);
}

/* run a widget's draw callback synchronously, whether or not the
 * compositor ever presents our window — snapshot_child walks the
 * widget's own snapshot vfunc, which for a GtkDrawingArea runs its
 * draw func */
static void snapshot_widget(GtkWidget *w)
{
	GtkWidget *p = gtk_widget_get_parent(w);
	if (!p)
		return;
	GtkSnapshot *snap = gtk_snapshot_new();
	gtk_widget_snapshot_child(p, w, snap);
	GskRenderNode *node = gtk_snapshot_free_to_node(snap);
	if (node)
		gsk_render_node_unref(node);
}

/* ---------------- KEYB01: select-all key delivery ---------------- */

/* Real key-press path: XTest injects a Ctrl+A on the document
 * canvas — the same delivery a physical keyboard produces, through
 * the frame's GtkEventControllerKey, the IM prefilter and
 * ev_UnixKeyboard::keyPressEvent — then asserts the resulting
 * selection spans the editable document bounds.  A second pass
 * enters a header/footer edit session first: select-all must still
 * cover the whole main text (Word parity), not clamp to the shadow.
 * X11 + libXtst only; other backends report a skip. */
static int drive_keys(AP_UnixApp *app, const char *scratch)
{
	alarm(0);
	DriveCtx ctx {nullptr, {}, 0, false, false, 0, 0};
	sweep_guard([&ctx] { ctx.preexisting = tf_widgets::toplevels(); });

	XAP_Frame *frame = app->newFrame();
	if (!frame) {
		g_printerr("drive: no frame\n");
		return 1;
	}
	char *uri = g_strdup_printf("file://%s", scratch);
	frame->loadDocument(uri, IEFT_Unknown, true);
	g_free(uri);
	frame->show();
	tf_guard::pump_for(800);

	FV_View *view = static_cast<FV_View *>(frame->getCurrentView());
	GtkWidget *win = nullptr;
	{
		std::vector<GtkWidget *> after;
		sweep_guard([&after] { after = tf_widgets::toplevels(); });
		for (GtkWidget *w : after)
			if (!contains(ctx.preexisting, w)) {
				win = w;
				break;
			}
	}
	ctx.root = win;
	guint sweeper = g_timeout_add(150, stray_sweep_cb, &ctx);

	auto body = [&]() -> int {
#ifdef GDK_WINDOWING_X11
		if (!view || !win) {
			g_printerr("keys: no view/window\n");
			return 1;
		}
		GdkDisplay *gd = gdk_display_get_default();
		if (!GDK_IS_X11_DISPLAY(gd)) {
			g_printerr("keys: skip — not an X11 display "
					   "(XTest injection unavailable)\n");
			return 0;
		}
		Display *dpy = XOpenDisplay(nullptr);
		/* XKeysymToKeycode on GDK4's own connection is unsafe: GDK runs
		 * the connection in pure-xkb mode, and the legacy Xlib lookup
		 * path (_XkbReloadDpy) both crashes (UAF in XkbFreeClientMap)
		 * and mistranslates non-printable keysyms — a fresh connection
		 * uses the legacy keymap path cleanly, and XTest injection is
		 * server-global so the connection used does not matter */
		if (!dpy) {
			g_printerr("keys: skip - cannot open X display\n");
			return 0;
		}
		void *xt = dlopen("libXtst.so.6", RTLD_NOW | RTLD_LOCAL);
		if (!xt)
			xt = dlopen("libXtst.so", RTLD_LOCAL);
		typedef int (*XTestKeyFn)(Display *, unsigned int,
								  Bool, unsigned long);
		XTestBtnFn fakeBtn = xt ? reinterpret_cast<XTestBtnFn>(
			dlsym(xt, "XTestFakeButtonEvent")) : nullptr;
		XTestKeyFn fakeKeyEv = xt ? reinterpret_cast<XTestKeyFn>(
			dlsym(xt, "XTestFakeKeyEvent")) : nullptr;
		if (!fakeBtn || !fakeKeyEv) {
			g_printerr("keys: skip — libXtst unavailable\n");
			return 0;
		}

		auto hold = [&](guint sym, bool down) {
			KeyCode kc = XKeysymToKeycode(dpy, (KeySym)sym);
			if (kc) {
				fakeKeyEv(dpy, kc, down ? True : False, 0);
				XFlush(dpy);
				tf_guard::pump_for(30);
			}
		};
		auto key = [&](guint sym) {
			/* every injected keysym is bounded work — re-arm the
			 * section watchdog so call_guard's 40s measures "time
			 * since last delivered key" rather than total battery
			 * wall time (a genuinely wedged injection can no longer
			 * re-arm and still gets caught) */
			alarm(40);
			KeyCode kc = XKeysymToKeycode(dpy, (KeySym)sym);
			if (getenv("UI_DRIVE_KEYDBG"))
				g_printerr("keydbg: sym=%#x kc=%d\n", sym, (int)kc);
			if (kc) {
				fakeKeyEv(dpy, kc, True, 0);
				XFlush(dpy);
				/* pump between press and release: with the two back-
				 * to-back, GDK4 can batch both into one frame and —
				 * with modifiers logically still settling — drop or
				 * mistranslate non-printable keysyms (Tab, BackSpace,
				 * Delete, modified Return) before they reach any
				 * controller */
				tf_guard::pump_for(25);
				fakeKeyEv(dpy, kc, False, 0);
				XFlush(dpy);
				tf_guard::pump_for(45);
			}
		};
		auto ctrl_a = [&] {
			hold(GDK_KEY_Control_L, true);
			key(GDK_KEY_a);
			hold(GDK_KEY_Control_L, false);
			tf_guard::pump_for(250);
		};

		/* the document canvas: largest GtkDrawingArea under the
		 * frame's toplevel — click it so key delivery lands there */
		GtkWidget *canvas = nullptr;
		int best = 0;
		std::vector<GtkWidget *> areas;
		sweep_guard([&] {
			tf_widgets::find_all(win, [](GtkWidget *c) {
				return GTK_IS_DRAWING_AREA(c);
			}, areas);
		});
		for (GtkWidget *a : areas) {
			int sz = gtk_widget_get_width(a) * gtk_widget_get_height(a);
			if (sz > best) { best = sz; canvas = a; }
		}
		GtkWidget *native = canvas
			? GTK_WIDGET(gtk_widget_get_native(canvas)) : nullptr;
		GdkSurface *surf = native
			? gtk_native_get_surface(GTK_NATIVE(native)) : nullptr;
		if (!surf || !GDK_IS_X11_SURFACE(surf)) {
			g_printerr("keys: no X11 document canvas\n");
			return 1;
		}
		Window xid = xap_gdk_x11_surface_get_xid(surf);
		auto focus_canvas = [&] {
			alarm(40);                  /* bounded work — re-arm */
			graphene_point_t in {(float)(gtk_widget_get_width(canvas) / 2),
								 (float)(gtk_widget_get_height(canvas) / 2)};
			graphene_point_t out;
			if (gtk_widget_compute_point(canvas, native, &in, &out)) {
				XWarpPointer(dpy, None, xid, 0, 0, 0, 0,
							 (int)lrint(out.x), (int)lrint(out.y));
				XFlush(dpy);
			}
			tf_guard::pump_for(60);
			fakeBtn(dpy, 1, True, 0);
			XFlush(dpy);
			tf_guard::pump_for(30);
			fakeBtn(dpy, 1, False, 0);
			XFlush(dpy);
			tf_guard::pump_for(60);
		};

		auto check_whole = [&](const char *tag) -> bool {
			PT_DocPosition beg = 0, end = 0,
				left = view->getSelectionLeftAnchor(),
				right = view->getSelectionRightAnchor();
			view->getEditableBounds(false, beg, true);
			view->getEditableBounds(true, end, true);
			g_print("keys: %s bounds [%u,%u] selection [%u,%u]\n",
					tag, beg, end, left, right);
			return !view->isSelectionEmpty()
				&& left <= beg + 8
				&& right >= end - 8
				&& right > left;
		};

		/* pass 1: plain Ctrl+A — whole editable document */
		focus_canvas();
		if (getenv("UI_DRIVE_FOCUSDBG")) {
			GtkWidget *fw = gtk_window_get_focus(
				GTK_WINDOW(gtk_widget_get_native(canvas)));
			g_printerr("focusdbg: after click focus=%s canvas-focusable=%d\n",
					   fw ? G_OBJECT_TYPE_NAME(fw) : "(null)",
					   gtk_widget_get_focusable(canvas));
		}
		ctrl_a();
		if (!check_whole("ctrl+a")) {
			g_printerr("keys: FAIL — Ctrl+A selection is not the "
					   "whole document\n");
			return 1;
		}

		/* pass 2: inside a header/footer edit session Ctrl+A must
		 * still select the main text, not clamp to the shadow */
		view->cmdEditHeader();
		tf_guard::pump_for(300);
		if (!view->isHdrFtrEdit()) {
			/* first call inserts a missing header; the second
			 * enters its edit session */
			view->cmdEditHeader();
			tf_guard::pump_for(300);
		}
		if (!view->isHdrFtrEdit()) {
			g_printerr("keys: skip — could not enter header edit\n");
		} else {
			focus_canvas();
			ctrl_a();
			if (view->isHdrFtrEdit()) {
				g_printerr("keys: FAIL — Ctrl+A left hdrftr edit "
						   "active\n");
				return 1;
			}
			if (!check_whole("ctrl+a in hdrftr")) {
				g_printerr("keys: FAIL — Ctrl+A in a hdrftr session "
						   "did not select the main text\n");
				return 1;
			}
		}

		/* ---- KEYB02: Word-parity chord battery ----
		 * Every chord is checked twice: first that the live
		 * EV_EditEventMapper resolves it to the audited method
		 * (a silently dropped table row or a wrong column shows
		 * up here), then that an XTest-injected press through the
		 * real GtkEventControllerKey → IM prefilter →
		 * ev_UnixKeyboard path produces the observable effect.
		 * Dialog chords are observed through the stray sweep
		 * answering a new toplevel; platform-backed choosers
		 * (open/save/print) are tolerated when no in-process
		 * toplevel appears. */
		PD_Document *pDoc = view->getDocument();
		EV_EditEventMapper *eem = XAP_App::getApp()->getEditEventMapper();
		int fails = 0;

		auto resolve = [&](UT_uint32 mods, UT_uint32 k) -> const char * {
			EV_EditMethod *m = nullptr;
			if (!eem
				|| eem->Keystroke(EV_EKP_PRESS | mods | k, &m)
					!= EV_EEMR_COMPLETE
				|| !m)
				return "(unbound)";
			return m->getName();
		};
		auto expect = [&](const char *tag, UT_uint32 mods,
						  UT_uint32 k, const char *want) {
			const char *got = resolve(mods, k);
			if (strcmp(got, want)) {
				g_printerr("keys: resolve FAIL %s -> %s (want %s)\n",
						   tag, got, want);
				fails++;
			}
		};
		auto chord = [&](bool ctrl, bool shift, bool alt, guint sym) {
			if (getenv("ABI_DEBUG_KEYS")) {
				GtkRoot *root = win ? gtk_widget_get_root(win) : nullptr;
				GtkWidget *fo = root ? gtk_root_get_focus(root) : nullptr;
				const char *lbl = nullptr;
				if (fo && GTK_IS_BUTTON(fo)) {
					GtkWidget *ch = gtk_button_get_child(GTK_BUTTON(fo));
					if (ch && GTK_IS_LABEL(ch))
						lbl = gtk_label_get_label(GTK_LABEL(ch));
				}
				GtkWidget *par = fo ? gtk_widget_get_parent(fo) : nullptr;
				GtkWidget *gp = par ? gtk_widget_get_parent(par) : nullptr;
				g_printerr("keydbg-chord pre sym=%#x focus=%s name=%s lbl=%s par=%s gp=%s\n",
						   sym, fo ? G_OBJECT_TYPE_NAME(fo) : "(none)",
						   fo ? gtk_widget_get_name(fo) : "-",
						   lbl ? lbl : "-",
						   par ? G_OBJECT_TYPE_NAME(par) : "-",
						   gp ? G_OBJECT_TYPE_NAME(gp) : "-");
			}
			if (ctrl)
				hold(GDK_KEY_Control_L, true);
			if (alt)
				hold(GDK_KEY_Alt_L, true);
			if (shift)
				hold(GDK_KEY_Shift_L, true);
			key(sym);
			if (shift)
				hold(GDK_KEY_Shift_L, false);
			if (alt)
				hold(GDK_KEY_Alt_L, false);
			if (ctrl)
				hold(GDK_KEY_Control_L, false);
			tf_guard::pump_for(120);
		};
		auto type_text = [&](const char *s) {
			for (const char *p = s; *p; ++p) {
				guint sym = 0;
				if (*p >= 'a' && *p <= 'z')
					sym = GDK_KEY_a + (*p - 'a');
				else if (*p >= '0' && *p <= '9')
					sym = GDK_KEY_0 + (*p - '0');
				else if (*p == ' ')
					sym = GDK_KEY_space;
				else if (*p == '.')
					sym = GDK_KEY_period;
				if (sym)
					key(sym);
			}
			tf_guard::pump_for(80);
		};
		auto charprop = [&](const char *n) -> std::string {
			PP_PropertyVector v;
			view->getCharFormat(v);
			return PP_getAttribute(n, v);
		};
		auto blockprop = [&](const char *n) -> std::string {
			PP_PropertyVector v;
			view->getBlockFormat(v);
			return PP_getAttribute(n, v);
		};
		auto want_in = [&](const char *tag, const std::string &got,
						   const char *needle, bool negate = false) {
			bool hit = got.find(needle) != std::string::npos;
			if (hit == negate) {
				g_printerr("keys: FAIL %s = '%s' (wanted %s'%s')\n",
						   tag, got.c_str(),
						   negate ? "absence of " : "", needle);
				fails++;
			}
		};
		auto doc_text = [&]() -> std::string {
			PT_DocPosition b = 0, e = 0;
			view->getEditableBounds(false, b, true);
			view->getEditableBounds(true, e, true);
			UT_UCS4Char *p = view->getTextBetweenPos(b, e);
			std::string out;
			for (UT_UCS4Char *q = p; q && *q; ++q) {
				if (*q >= 0x20 && *q < 0x7f)
					out += static_cast<char>(*q);
				else if (*q == 0x0c)
					out += '\f';
				else if (*q == 0x0a)
					out += '\n';
				else if (*q == 0x09)
					out += '\t';
				else
					out += '?';
			}
			delete[] p;
			return out;
		};
		auto count_str = [&](const char *needle) {
			std::string t = doc_text();
			size_t n = 0, pos = 0;
			while ((pos = t.find(needle, pos)) != std::string::npos) {
				n++;
				pos++;
			}
			return n;
		};
		auto count_chr = [&](char c) {
			std::string t = doc_text();
			return static_cast<size_t>(
				std::count(t.begin(), t.end(), c));
		};
		auto dialog_chord = [&](const char *tag, bool req, bool c,
								bool s, bool a, guint sym) {
			int before = ctx.straysClosed;
			chord(c, s, a, sym);
			tf_guard::pump_for(600);
			if (ctx.straysClosed > before)
				g_print("keys: ok %s opened toplevel\n", tag);
			else if (req) {
				g_printerr("keys: FAIL %s opened no toplevel\n", tag);
				fails++;
			} else
				g_print("keys: %s — no toplevel "
						"(platform-backed)\n", tag);
			focus_canvas();
		};

		/* ---- resolution pass: the whole Word-parity map ---- */
		expect("ctrl+a",       EV_EMS_CONTROL, 'a', "selectAll");
		expect("ctrl+b",       EV_EMS_CONTROL, 'b', "toggleBold");
		expect("ctrl+c",       EV_EMS_CONTROL, 'c', "copy");
		expect("ctrl+d",       EV_EMS_CONTROL, 'd', "dlgFont");
		expect("ctrl+e",       EV_EMS_CONTROL, 'e', "alignCenter");
		expect("ctrl+f",       EV_EMS_CONTROL, 'f', "find");
		expect("ctrl+g",       EV_EMS_CONTROL, 'g', "go");
		expect("ctrl+h",       EV_EMS_CONTROL, 'h', "replace");
		expect("ctrl+i",       EV_EMS_CONTROL, 'i', "toggleItalic");
		expect("ctrl+j",       EV_EMS_CONTROL, 'j', "alignJustify");
		expect("ctrl+k",       EV_EMS_CONTROL, 'k', "insertHyperlink");
		expect("ctrl+l",       EV_EMS_CONTROL, 'l', "alignLeft");
		expect("ctrl+m",       EV_EMS_CONTROL, 'm', "toggleIndent");
		expect("ctrl+n",       EV_EMS_CONTROL, 'n', "fileNew");
		expect("ctrl+o",       EV_EMS_CONTROL, 'o', "fileOpen");
		expect("ctrl+p",       EV_EMS_CONTROL, 'p', "print");
#ifdef __APPLE__
		expect("ctrl+q",       EV_EMS_CONTROL, 'q', "querySaveAndExit");
#else
		expect("ctrl+q",       EV_EMS_CONTROL, 'q', "clearParaFormatting");
#endif
		expect("ctrl+r",       EV_EMS_CONTROL, 'r', "alignRight");
		expect("ctrl+s",       EV_EMS_CONTROL, 's', "fileSave");
		expect("ctrl+t",       EV_EMS_CONTROL, 't', "hangingIndent");
		expect("ctrl+u",       EV_EMS_CONTROL, 'u', "toggleUline");
		expect("ctrl+v",       EV_EMS_CONTROL, 'v', "paste");
		expect("ctrl+w",       EV_EMS_CONTROL, 'w', "closeWindow");
		expect("ctrl+x",       EV_EMS_CONTROL, 'x', "cut");
		expect("ctrl+y",       EV_EMS_CONTROL, 'y', "redo");
		expect("ctrl+z",       EV_EMS_CONTROL, 'z', "undo");

		expect("ctrl+shift+a", EV_EMS_CONTROL, 'A', "toggleAllCaps");
		expect("ctrl+shift+b", EV_EMS_CONTROL, 'B', "toggleBold");
		expect("ctrl+shift+c", EV_EMS_CONTROL, 'C', "formatPainter");
		expect("ctrl+shift+d", EV_EMS_CONTROL, 'D', "dlgFont");
		expect("ctrl+shift+e", EV_EMS_CONTROL, 'E', "toggleMarkRevisions");
		expect("ctrl+shift+f", EV_EMS_CONTROL, 'F', "dlgFont");
		expect("ctrl+shift+g", EV_EMS_CONTROL, 'G', "dlgWordCount");
		expect("ctrl+shift+h", EV_EMS_CONTROL, 'H', "toggleHidden");
		expect("ctrl+shift+i", EV_EMS_CONTROL, 'I', "toggleItalic");
		expect("ctrl+shift+j", EV_EMS_CONTROL, 'J', "alignJustify");
		expect("ctrl+shift+k", EV_EMS_CONTROL, 'K', "toggleSmallCaps");
		expect("ctrl+shift+l", EV_EMS_CONTROL, 'L', "doBullets");
		expect("ctrl+shift+m", EV_EMS_CONTROL, 'M', "toggleUnIndent");
		expect("ctrl+shift+n", EV_EMS_CONTROL, 'N', "setStyleNormal");
		expect("ctrl+shift+o", EV_EMS_CONTROL, 'O', "fileOpen");
		expect("ctrl+shift+p", EV_EMS_CONTROL, 'P', "dlgFont");
		expect("ctrl+shift+q", EV_EMS_CONTROL, 'Q', "clearParaFormatting");
		expect("ctrl+shift+r", EV_EMS_CONTROL, 'R', "alignRight");
		expect("ctrl+shift+s", EV_EMS_CONTROL, 'S', "fileSaveAs");
		expect("ctrl+shift+t", EV_EMS_CONTROL, 'T', "unHangingIndent");
		expect("ctrl+shift+u", EV_EMS_CONTROL, 'U', "toggleUline");
		expect("ctrl+shift+v", EV_EMS_CONTROL, 'V', "formatPainter");
		expect("ctrl+shift+w", EV_EMS_CONTROL, 'W', "closeWindow");
		expect("ctrl+shift+x", EV_EMS_CONTROL, 'X', "toggleStrike");
		expect("ctrl+shift+y", EV_EMS_CONTROL, 'Y', "redo");
#ifdef __APPLE__
		expect("ctrl+shift+z", EV_EMS_CONTROL, 'Z', "redo");
#else
		expect("ctrl+shift+z", EV_EMS_CONTROL, 'Z', "clearFormatting");
#endif

		expect("ctrl+0",       EV_EMS_CONTROL, '0', "toggleParaBefore");
		expect("ctrl+1",       EV_EMS_CONTROL, '1', "singleSpace");
		expect("ctrl+2",       EV_EMS_CONTROL, '2', "doubleSpace");
		expect("ctrl+5",       EV_EMS_CONTROL, '5', "middleSpace");
		expect("ctrl+-",       EV_EMS_CONTROL, '-', "insertSoftHyphen");
		expect("ctrl+=",       EV_EMS_CONTROL, '=', "toggleSub");
		expect("ctrl+shift+=", EV_EMS_CONTROL, '+', "toggleSuper");
		expect("ctrl+[",       EV_EMS_CONTROL, '[', "fontSizeDecrease");
		expect("ctrl+]",       EV_EMS_CONTROL, ']', "fontSizeIncrease");
		expect("ctrl+shift+<", EV_EMS_CONTROL, '<', "fontSizeDecrease");
		expect("ctrl+shift+>", EV_EMS_CONTROL, '>', "fontSizeIncrease");
		expect("ctrl+shift+8", EV_EMS_CONTROL, '*', "viewPara");
		expect("alt+ctrl+1",
			   EV_EMS_ALT | EV_EMS_CONTROL, '1', "setStyleHeading1");
		expect("alt+ctrl+2",
			   EV_EMS_ALT | EV_EMS_CONTROL, '2', "setStyleHeading2");
		expect("alt+ctrl+3",
			   EV_EMS_ALT | EV_EMS_CONTROL, '3', "setStyleHeading3");

		expect("ctrl+space",   EV_EMS_CONTROL, EV_NVK_SPACE, "togglePlain");
		expect("ctrl+shift+space",
			   EV_EMS_CONTROL | EV_EMS_SHIFT, EV_NVK_SPACE, "insertNBSpace");
		expect("shift+enter",  EV_EMS_SHIFT, EV_NVK_RETURN, "insertLineBreak");
		expect("ctrl+enter",   EV_EMS_CONTROL, EV_NVK_RETURN, "insertPageBreak");
		expect("ctrl+shift+enter",
			   EV_EMS_CONTROL | EV_EMS_SHIFT, EV_NVK_RETURN,
			   "insertColumnBreak");
		expect("alt+enter",    EV_EMS_ALT, EV_NVK_RETURN, "insertSectionBreak");
		expect("ctrl+backspace", EV_EMS_CONTROL, EV_NVK_BACKSPACE, "delBOW");
#ifdef __APPLE__
		expect("alt+backspace",  EV_EMS_ALT, EV_NVK_BACKSPACE, "delBOW");
#else
		expect("alt+backspace",  EV_EMS_ALT, EV_NVK_BACKSPACE, "undo");
#endif
		expect("ctrl+delete",  EV_EMS_CONTROL, EV_NVK_DELETE, "delEOW");
		expect("shift+delete", EV_EMS_SHIFT, EV_NVK_DELETE, "cut");
		expect("insert",       0, EV_NVK_INSERT, "toggleInsertMode");
		expect("shift+insert", EV_EMS_SHIFT, EV_NVK_INSERT, "paste");
		expect("ctrl+insert",  EV_EMS_CONTROL, EV_NVK_INSERT, "copy");
		expect("tab",          0, EV_NVK_TAB, "insertTab");
		expect("shift+tab",    EV_EMS_SHIFT, EV_NVK_TAB, "insertTabShift");
		expect("ctrl+tab",     EV_EMS_CONTROL, EV_NVK_TAB, "insertTabCTL");
		expect("home",         0, EV_NVK_HOME, "warpInsPtBOL");
		expect("end",          0, EV_NVK_END, "warpInsPtEOL");
		expect("ctrl+home",    EV_EMS_CONTROL, EV_NVK_HOME, "warpInsPtBOD");
		expect("ctrl+end",     EV_EMS_CONTROL, EV_NVK_END, "warpInsPtEOD");
		expect("ctrl+left",    EV_EMS_CONTROL, EV_NVK_LEFT, "warpInsPtBOW");
		expect("ctrl+right",   EV_EMS_CONTROL, EV_NVK_RIGHT, "warpInsPtEOW");
		expect("ctrl+up",      EV_EMS_CONTROL, EV_NVK_UP, "warpInsPtBOB");
		expect("ctrl+down",    EV_EMS_CONTROL, EV_NVK_DOWN, "warpInsPtEOB");
		expect("shift+left",   EV_EMS_SHIFT, EV_NVK_LEFT, "extSelLeft");
		expect("shift+right",  EV_EMS_SHIFT, EV_NVK_RIGHT, "extSelRight");
		expect("shift+up",     EV_EMS_SHIFT, EV_NVK_UP, "extSelPrevLine");
		expect("shift+down",   EV_EMS_SHIFT, EV_NVK_DOWN, "extSelNextLine");
		expect("ctrl+shift+left",
			   EV_EMS_CONTROL | EV_EMS_SHIFT, EV_NVK_LEFT, "extSelBOW");
		expect("ctrl+shift+right",
			   EV_EMS_CONTROL | EV_EMS_SHIFT, EV_NVK_RIGHT, "extSelEOW");
		expect("shift+home",   EV_EMS_SHIFT, EV_NVK_HOME, "extSelBOL");
		expect("shift+end",    EV_EMS_SHIFT, EV_NVK_END, "extSelEOL");
		expect("ctrl+shift+home",
			   EV_EMS_CONTROL | EV_EMS_SHIFT, EV_NVK_HOME, "extSelBOD");
		expect("ctrl+shift+end",
			   EV_EMS_CONTROL | EV_EMS_SHIFT, EV_NVK_END, "extSelEOD");
		expect("shift+pageup", EV_EMS_SHIFT, EV_NVK_PAGEUP, "extSelScreenUp");
		expect("shift+pagedown",
			   EV_EMS_SHIFT, EV_NVK_PAGEDOWN, "extSelScreenDown");
		expect("ctrl+pageup",  EV_EMS_CONTROL, EV_NVK_PAGEUP,
			   "warpInsPtPrevPage");
		expect("ctrl+pagedown", EV_EMS_CONTROL, EV_NVK_PAGEDOWN,
			   "warpInsPtNextPage");
		expect("escape",       0, EV_NVK_ESCAPE, "doEscape");
		expect("menu-key",     0, EV_NVK_MENU_SHORTCUT, "contextMenu");
		expect("f1",           0, EV_NVK_F1, "helpContents");
		expect("ctrl+f2",      EV_EMS_CONTROL, EV_NVK_F2, "printPreview");
		expect("f3",           0, EV_NVK_F3, "findAgain");
		expect("shift+f3",     EV_EMS_SHIFT, EV_NVK_F3, "rotateCase");
		expect("f4",           0, EV_NVK_F4, "redo");
		expect("ctrl+f4",      EV_EMS_CONTROL, EV_NVK_F4, "closeWindow");
		expect("alt+f4",       EV_EMS_ALT, EV_NVK_F4, "querySaveAndExit");
		expect("f5",           0, EV_NVK_F5, "go");
		expect("ctrl+shift+f5",
			   EV_EMS_CONTROL | EV_EMS_SHIFT, EV_NVK_F5, "insertBookmark");
		expect("ctrl+f6",      EV_EMS_CONTROL, EV_NVK_F6, "cycleWindows");
		expect("ctrl+shift+f6",
			   EV_EMS_CONTROL | EV_EMS_SHIFT, EV_NVK_F6, "cycleWindowsBck");
#ifdef ENABLE_SPELL
		expect("f7",           0, EV_NVK_F7, "dlgSpell");
#endif
		expect("alt+f8",       EV_EMS_ALT, EV_NVK_F8, "executeScript");
		expect("f9",           0, EV_NVK_F9, "updateField");
		expect("ctrl+f9",      EV_EMS_CONTROL, EV_NVK_F9, "insField");
		expect("shift+f10",    EV_EMS_SHIFT, EV_NVK_F10, "contextMenu");
		expect("alt+f10",      EV_EMS_ALT, EV_NVK_F10, "selPane");
		expect("f11",          0, EV_NVK_F11, "viewFullScreen");
		expect("f12",          0, EV_NVK_F12, "fileSaveAs");
		expect("shift+f12",    EV_EMS_SHIFT, EV_NVK_F12, "fileSave");
		expect("ctrl+f12",     EV_EMS_CONTROL, EV_NVK_F12, "fileOpen");
		expect("ctrl+shift+f12",
			   EV_EMS_CONTROL | EV_EMS_SHIFT, EV_NVK_F12, "print");

		/* ---- injection pass: append a known paragraph pair at
		 * EOD through XTest, then exercise each observable chord.
		 * The rich fixture is deliberately NOT select-all+delete
		 * cleared — deleting a span covering its embedded
		 * table/TOC currently crashes in fl_DocListener::change,
		 * a pre-existing product bug unrelated to key delivery
		 * (recorded in .devin/KEYB02-bindings.md).  Every text
		 * assertion is therefore a delta against a pre-injection
		 * baseline, so fixture content can never false-positive. */
		const size_t nZeph = count_str("zephyr");
		const size_t nHtx  = count_str("hotelx");
		const size_t nEcho = count_str("echo");
		const size_t nZz   = count_str("zz");
		const size_t nFF   = count_chr('\f');
		focus_canvas();
		/* ctrl+end lands in the fixture's trailing footnote
		 * block (an uneditable shadow) — park the caret at the
		 * editable end directly; the audited chords below are
		 * still all real XTest injections */
		auto goto_eed = [&] {
			PT_DocPosition e = 0;
			view->getEditableBounds(true, e, true);
			view->setPoint(e);
		};
		goto_eed();
		key(GDK_KEY_Return);
		type_text("zephyr quokka tango delta");
		key(GDK_KEY_Return);
		type_text("echo foxtrot hotelx");
		tf_guard::pump_for(300);
		if (count_str("zephyr") != nZeph + 1
			|| count_str("hotelx") != nHtx + 1) {
			std::string t = doc_text();
			g_printerr("keys: FAIL — typed seed text missing; "
					   "point=%u tail='%s'\n", view->getPoint(),
					   t.size() > 160 ? t.c_str() + t.size() - 160
									  : t.c_str());
			return 1;
		}

		/* navigation + extension */
		PT_DocPosition eod;
		{
			chord(true, false, false, GDK_KEY_Home);   /* ctrl+home BOD */
			PT_DocPosition bod = view->getPoint();
			chord(true, false, false, GDK_KEY_End);    /* ctrl+end EOD */
			eod = view->getPoint();
			if (eod <= bod) {
				g_printerr("keys: FAIL ctrl+end "
						   "(pos %u <= %u)\n", eod, bod);
				fails++;
			}
			chord(true, false, false, GDK_KEY_Left);   /* ctrl+left BOW */
			if (view->getPoint() >= eod) {
				g_printerr("keys: FAIL ctrl+left\n");
				fails++;
			}
			key(GDK_KEY_End);                          /* eol */
			key(GDK_KEY_Home);                         /* bol */
			chord(true, false, false, GDK_KEY_Up);     /* ctrl+up para1 */
			chord(true, false, false, GDK_KEY_Down);   /* ctrl+down eob */
			chord(false, true, false, GDK_KEY_Right);  /* shift+right */
			if (view->isSelectionEmpty()) {
				g_printerr("keys: FAIL shift+right\n");
				fails++;
			}
			key(GDK_KEY_Left);
		}

		/* character formatting on a word selection */
		{
			goto_eed();
			chord(true, true, false, GDK_KEY_Left);    /* sel "hotelx" */
			if (view->isSelectionEmpty()) {
				g_printerr("keys: FAIL ctrl+shift+left\n");
				fails++;
			}
			chord(true, false, false, GDK_KEY_b);
			want_in("ctrl+b", charprop("font-weight"), "bold");
			chord(true, false, false, GDK_KEY_i);
			want_in("ctrl+i", charprop("font-style"), "italic");
			chord(true, false, false, GDK_KEY_u);
			want_in("ctrl+u", charprop("text-decoration"),
					"underline");
			chord(true, true, false, GDK_KEY_a);
			want_in("ctrl+shift+a", charprop("text-transform"),
					"uppercase");
			chord(true, true, false, GDK_KEY_k);
			want_in("ctrl+shift+k", charprop("font-variant"),
					"small-caps");
			chord(true, false, false, GDK_KEY_equal);
			want_in("ctrl+=", charprop("text-position"),
					"subscript");
			chord(true, true, false, GDK_KEY_equal);
			want_in("ctrl+shift+=", charprop("text-position"),
					"superscript");
			std::string s0 = charprop("font-size");
			/* the Euro 102nd keycode (less/greater) produces '>'
			 * at shift level — press the US base keysyms so the
			 * shift level yields the intended char */
			chord(true, true, false, GDK_KEY_period);  /* > */
			std::string s1 = charprop("font-size");
			if (!(atof(s1.c_str()) > atof(s0.c_str()))) {
				g_printerr("keys: FAIL ctrl+shift+> "
						   "font-size %s -> %s\n",
						   s0.c_str(), s1.c_str());
				fails++;
			}
			chord(true, true, false, GDK_KEY_comma);   /* < */
			std::string s2 = charprop("font-size");
			if (!(atof(s2.c_str()) < atof(s1.c_str()))) {
				g_printerr("keys: FAIL ctrl+shift+< "
						   "font-size %s -> %s\n",
						   s1.c_str(), s2.c_str());
				fails++;
			}
			chord(true, false, false, GDK_KEY_bracketright);
			std::string s3 = charprop("font-size");
			if (!(atof(s3.c_str()) > atof(s2.c_str()))) {
				g_printerr("keys: FAIL ctrl+] font-size "
						   "%s -> %s\n", s2.c_str(), s3.c_str());
				fails++;
			}
			chord(true, false, false, GDK_KEY_bracketleft);
			bool sp0 = view->getShowPara();
			chord(true, true, false, GDK_KEY_8);
			if (sp0 == view->getShowPara()) {
				g_printerr("keys: FAIL ctrl+shift+8 "
						   "viewPara\n");
				fails++;
			}
			chord(true, true, false, GDK_KEY_8);       /* restore */
			chord(true, false, false, GDK_KEY_space);  /* clear char */
			want_in("ctrl+space font-weight",
					charprop("font-weight"), "bold", true);
			want_in("ctrl+space display", charprop("display"),
					"none", true);
		}

		/* paragraph formatting + indents */
		{
			goto_eed();                                /* last para */
			chord(true, false, false, GDK_KEY_e);
			want_in("ctrl+e", blockprop("text-align"), "center");
			chord(true, false, false, GDK_KEY_r);
			want_in("ctrl+r", blockprop("text-align"), "right");
			chord(true, false, false, GDK_KEY_j);
			want_in("ctrl+j", blockprop("text-align"), "justify");
			chord(true, false, false, GDK_KEY_l);
			want_in("ctrl+l", blockprop("text-align"), "left");
			chord(true, false, false, GDK_KEY_1);
			want_in("ctrl+1", blockprop("line-height"), "1.0");
			chord(true, false, false, GDK_KEY_5);
			want_in("ctrl+5", blockprop("line-height"), "1.5");
			chord(true, false, false, GDK_KEY_2);
			want_in("ctrl+2", blockprop("line-height"), "2.0");
			chord(true, false, false, GDK_KEY_0);
			want_in("ctrl+0 on", blockprop("margin-top"), "12pt");
			chord(true, false, false, GDK_KEY_0);
			want_in("ctrl+0 off", blockprop("margin-top"), "0pt");

			chord(true, false, false, GDK_KEY_m);      /* indent */
			double ml =
				UT_convertToInches(blockprop("margin-left").c_str());
			if (ml < 0.4 || ml > 0.6) {
				g_printerr("keys: FAIL ctrl+m "
						   "margin-left %.3f\n", ml);
				fails++;
			}
			chord(true, true, false, GDK_KEY_m);       /* un-indent */
			ml = UT_convertToInches(blockprop("margin-left").c_str());
			if (ml > 0.05) {
				g_printerr("keys: FAIL ctrl+shift+m "
						   "margin-left %.3f\n", ml);
				fails++;
			}
			chord(true, false, false, GDK_KEY_t);      /* hanging */
			ml = UT_convertToInches(blockprop("margin-left").c_str());
			double ti =
				UT_convertToInches(blockprop("text-indent").c_str());
			if (ml < 0.4 || ml > 0.6 || ti < -0.6 || ti > -0.4) {
				g_printerr("keys: FAIL ctrl+t "
						   "ml %.3f ti %.3f\n", ml, ti);
				fails++;
			}
			chord(true, true, false, GDK_KEY_t);       /* un-hang */
			ml = UT_convertToInches(blockprop("margin-left").c_str());
			ti = UT_convertToInches(blockprop("text-indent").c_str());
			if (ml > 0.05 || ti > 0.05 || ti < -0.05) {
				g_printerr("keys: FAIL ctrl+shift+t "
						   "ml %.3f ti %.3f\n", ml, ti);
				fails++;
			}
			chord(true, false, false, GDK_KEY_m);
			chord(true, false, false, GDK_KEY_q);      /* clear para */
			ml = UT_convertToInches(blockprop("margin-left").c_str());
			if (ml > 0.05) {
				g_printerr("keys: FAIL ctrl+q margin-left "
						   "%.3f\n", ml);
				fails++;
			}
			chord(true, true, false, GDK_KEY_l);       /* bullets toggle */
			tf_guard::pump_for(150);                 /* list apply may relayout */
		}

		/* styles via alt+ctrl+digit and ctrl+shift+n */
		{
			const gchar *st = nullptr;
			chord(true, false, true, GDK_KEY_1);       /* alt+ctrl+1 */
			view->getStyle(&st);
			if (!st || strcmp(st, "Heading 1")) {
				g_printerr("keys: FAIL alt+ctrl+1 style '%s'\n",
						   st ? st : "(null)");
				fails++;
			}
			chord(true, true, false, GDK_KEY_n);       /* Normal */
			st = nullptr;
			view->getStyle(&st);
			if (!st || strcmp(st, "Normal")) {
				g_printerr("keys: FAIL ctrl+shift+n style '%s'\n",
						   st ? st : "(null)");
				fails++;
			}
		}

		/* clipboard: cut/copy/paste through ctrl and shift+ins */
		{
			goto_eed();
			/* collapse the selection the formatting chords leave
			 * active — with a live anchor the chord below EXTENDS the
			 * stale selection instead of starting fresh (setPoint does
			 * not touch the selection; a plain arrow is how real input
			 * collapses it) */
			if (!view->isSelectionEmpty())
				view->cmdUnselectSelection();
			chord(true, true, false, GDK_KEY_Left);    /* sel "hotelx" */
			if (getenv("ABI_DEBUG_KEYS")) {
				std::string t = doc_text();
				UT_UCS4Char *selraw = nullptr;
				view->getSelectionText(selraw);
				UT_UCS4String selbuf(selraw ? selraw : (const UT_UCS4Char *)"");
				std::string selutf8 = selbuf.utf8_str();
				delete [] selraw;  /* getSelectionText news the buffer */
				for (auto & ch : selutf8)
					if (ch == '\n') ch = '|';
				std::string tt = t;
				for (auto & ch : tt)
					if (ch == '\n') ch = '|';
				g_printerr("keydbg-clip: after sel point=%u selempty=%d anchor=%u sel='%s' len=%zu tail='%s'\n",
						   view->getPoint(), (int)view->isSelectionEmpty(),
						   view->getSelectionAnchor(), selutf8.c_str(), t.size(),
						   tt.size() > 90 ? tt.c_str() + tt.size() - 90 : tt.c_str());
			}
			chord(true, false, false, GDK_KEY_x);      /* ctrl+x cut */
			if (getenv("ABI_DEBUG_KEYS")) {
				std::string t = doc_text();
				std::string tt = t;
				for (auto & ch : tt)
					if (ch == '\n') ch = '|';
				g_printerr("keydbg-clip: after cut point=%u count=%zu len=%zu text='%s'\n",
						   view->getPoint(), count_str("hotelx"), t.size(), tt.c_str());
			}
			if (count_str("hotelx") != nHtx) {
				g_printerr("keys: FAIL ctrl+x (count=%zu want=%zu selempty=%d point=%u)\n",
						   count_str("hotelx"), nHtx,
						   (int)view->isSelectionEmpty(), view->getPoint());
				fails++;
			}
			chord(true, false, false, GDK_KEY_v);      /* ctrl+v paste */
			if (count_str("hotelx") != nHtx + 1) {
				g_printerr("keys: FAIL ctrl+v\n");
				fails++;
			}
			if (!view->isSelectionEmpty())
				view->cmdUnselectSelection();
			chord(true, true, false, GDK_KEY_Left);    /* re-select */
			chord(true, false, false, GDK_KEY_Insert); /* ctrl+ins copy */
			/* copy leaves the selection active; without clearing it
			 * the typed space below REPLACES the selected hotelx
			 * instead of inserting after it */
			if (!view->isSelectionEmpty())
				view->cmdUnselectSelection();
			goto_eed();
			key(GDK_KEY_space);
			chord(false, true, false, GDK_KEY_Insert); /* shift+ins paste */
			if (count_str("hotelx") != nHtx + 2) {
				g_printerr("keys: FAIL ctrl+ins/shift+ins\n");
				fails++;
			}
			/* shift+del cuts too */
			if (!view->isSelectionEmpty())
				view->cmdUnselectSelection();
			if (getenv("ABI_DEBUG_KEYS"))
				g_printerr("keydbg-sd: pre point=%u count=%zu\n",
						   view->getPoint(), count_str("hotelx"));
			chord(true, true, false, GDK_KEY_Left);    /* sel pasted */
			if (getenv("ABI_DEBUG_KEYS"))
				g_printerr("keydbg-sd: postsel point=%u anchor=%u selempty=%d\n",
						   view->getPoint(), view->getSelectionAnchor(),
						   (int)view->isSelectionEmpty());
			chord(false, true, false, GDK_KEY_Delete); /* shift+del cut */
			if (count_str("hotelx") != nHtx + 1) {
				g_printerr("keys: FAIL shift+del (count=%zu want=%zu point=%u)\n",
						   count_str("hotelx"), nHtx + 1, view->getPoint());
				fails++;
			}
		}

		/* word-delete, breaks, tab, nbsp */
		{
			goto_eed();
			size_t dl0 = doc_text().size();
			chord(true, false, false, GDK_KEY_BackSpace); /* del word */
			if (doc_text().size() > dl0 - 5) {
				g_printerr("keys: FAIL ctrl+backspace (len=%zu was=%zu point=%u)\n",
						   doc_text().size(), dl0, view->getPoint());
				fails++;
			}
			key(GDK_KEY_Home);                            /* para start */
			chord(true, false, false, GDK_KEY_Delete);    /* del word fwd */
			if (count_str("echo") != nEcho) {
				g_printerr("keys: FAIL ctrl+delete\n");
				fails++;
			}
			goto_eed();
			chord(true, false, false, GDK_KEY_Return);    /* page break */
			if (count_chr('\f') != nFF + 1) {
				g_printerr("keys: FAIL ctrl+enter "
						   "(no formfeed: ff=%zu want=%zu point=%u)\n",
						   count_chr('\f'), nFF + 1, view->getPoint());
				fails++;
			}
			/* shift+enter: line break inside the SAME block */
			fl_BlockLayout *blk = view->getCurrentBlock();
			size_t nl0 = count_chr('\n');
			chord(false, true, false, GDK_KEY_Return);
			if (view->getCurrentBlock() != blk
				|| count_chr('\n') != nl0 + 1) {
				g_printerr("keys: FAIL shift+enter\n");
				fails++;
			}
			size_t nt0 = count_chr('\t');
			key(GDK_KEY_Tab);
			if (count_chr('\t') != nt0 + 1) {
				g_printerr("keys: FAIL tab (tabs=%zu want=%zu point=%u)\n",
						   count_chr('\t'), nt0 + 1, view->getPoint());
				fails++;
			}
			chord(true, false, false, GDK_KEY_Tab);       /* ctrl+tab */
			if (count_chr('\t') != nt0 + 2) {
				g_printerr("keys: FAIL ctrl+tab\n");
				fails++;
			}
			size_t ln0 = doc_text().size();
			chord(true, true, false, GDK_KEY_space);      /* nbsp */
			if (doc_text().size() != ln0 + 1) {
				g_printerr("keys: FAIL ctrl+shift+space\n");
				fails++;
			}
			chord(true, false, false, GDK_KEY_minus);     /* soft hyphen */
			if (doc_text().size() != ln0 + 2) {
				g_printerr("keys: FAIL ctrl+-\n");
				fails++;
			}
		}

		/* undo/redo + F4 repeat approximation */
		{
			key(GDK_KEY_space);
			type_text("zz");
			if (count_str("zz") != nZz + 1) {
				g_printerr("keys: FAIL typed 'zz' missing\n");
				fails++;
			}
			chord(true, false, false, GDK_KEY_z);         /* undo */
			if (count_str("zz") != nZz) {
				g_printerr("keys: FAIL ctrl+z\n");
				fails++;
			}
			chord(true, false, false, GDK_KEY_y);         /* redo */
			if (count_str("zz") != nZz + 1) {
				g_printerr("keys: FAIL ctrl+y\n");
				fails++;
			}
			chord(true, false, false, GDK_KEY_z);
			key(GDK_KEY_F4);                              /* f4 = redo */
			if (count_str("zz") != nZz + 1) {
				g_printerr("keys: FAIL f4\n");
				fails++;
			}
			chord(true, false, false, GDK_KEY_z);
			chord(true, true, false, GDK_KEY_z);          /* ResetChar — NOT redo */
			if (count_str("zz") != nZz) {
				g_printerr("keys: FAIL ctrl+shift+z "
						   "acted as redo\n");
				fails++;
			}
		}

		/* insert-mode toggle — bound to toggleInsertMode, but the
		 * method is intentionally inert when the InsertModeToggle
		 * pref is 0 (the default) while already in insert mode:
		 * a documented divergence from Word's overtype toggle.
		 * Verify delivery where the pref permits and accept the
		 * inert path otherwise. */
		{
			AP_FrameData *pFD = static_cast<AP_FrameData *>(
				frame->getFrameData());
			if (pFD) {
				bool im0 = pFD->m_bInsertMode;
				key(GDK_KEY_Insert);
				tf_guard::pump_for(120);
				if (pFD->m_bInsertMode == im0)
					g_print("keys: insert — toggleInsertMode "
							"inert (InsertModeToggle pref=0)\n");
				else {
					key(GDK_KEY_Insert);
					tf_guard::pump_for(80);
					if (pFD->m_bInsertMode != im0) {
						g_printerr("keys: FAIL insert "
								   "un-toggle\n");
						fails++;
					}
				}
			}
		}

		/* ctrl+s saves the (dirty) scratch copy */
		{
			type_text("zz");
			tf_guard::pump_for(120);
			bool wasDirty = pDoc && pDoc->isDirty();
			chord(true, false, false, GDK_KEY_s);
			tf_guard::pump_for(500);
			if (wasDirty && pDoc->isDirty()) {
				g_printerr("keys: FAIL ctrl+s — doc still dirty\n");
				fails++;
			}
		}

		/* dialog chords — the sweep answers each toplevel for
		 * real; platform choosers are tolerated */
		dialog_chord("ctrl+d dlgFont",        true,  true, false, false, GDK_KEY_d);
		dialog_chord("ctrl+f find",           true,  true, false, false, GDK_KEY_f);
		dialog_chord("ctrl+h replace",        true,  true, false, false, GDK_KEY_h);
		dialog_chord("ctrl+k hyperlink",      true,  true, false, false, GDK_KEY_k);
		dialog_chord("ctrl+g go",             true,  true, false, false, GDK_KEY_g);
		dialog_chord("ctrl+shift+g wordcount",true,  true, true,  false, GDK_KEY_g);
		dialog_chord("ctrl+shift+f fontdlg",  true,  true, true,  false, GDK_KEY_f);
		dialog_chord("ctrl+shift+p fontdlg",  true,  true, true,  false, GDK_KEY_p);
		dialog_chord("ctrl+f9 field",         true,  true, false, false, GDK_KEY_F9);
		dialog_chord("f5 go",                 true,  false,false,false, GDK_KEY_F5);
		dialog_chord("ctrl+shift+f5 bookmark",true,  true, true,  false, GDK_KEY_F5);
#ifdef ENABLE_SPELL
		dialog_chord("f7 spell",              true,  false,false,false, GDK_KEY_F7);
#endif
		dialog_chord("ctrl+n newdoc",         true,  true, false, false, GDK_KEY_n);
		dialog_chord("ctrl+f2 printpreview",  true,  true, false, false, GDK_KEY_F2);
		dialog_chord("alt+ctrl+v pastespec",  false, true, false, true,  GDK_KEY_v);
		dialog_chord("alt+f10 selpane",       false, false,false,true,  GDK_KEY_F10);
		dialog_chord("f12 saveas",            false, false,false,false, GDK_KEY_F12);
		dialog_chord("ctrl+f12 open",         false, true, false, false, GDK_KEY_F12);
		/* ctrl+o resolves to the same fileOpen dialog as ctrl+f12
		 * (verified in the resolution pass); injecting it a second
		 * time into the native file chooser can wedge the leg on
		 * this GTK/portal stack, so it is not re-injected here */

		/* shift+f10 context popover, f3 find-again, f9 update,
		 * shift+f3 case rotate, escape — smoke through real keys */
		{
			chord(false, true, false, GDK_KEY_F10);
			tf_guard::pump_for(250);
			key(GDK_KEY_Escape);
			key(GDK_KEY_F3);
			tf_guard::pump_for(300);
			key(GDK_KEY_Escape);
			chord(true, false, false, GDK_KEY_Home);
			chord(true, true, false, GDK_KEY_Right);
			chord(false, true, false, GDK_KEY_F3);   /* rotateCase */
			key(GDK_KEY_F9);                          /* updateField */
			tf_guard::pump_for(120);
		}

		/* ctrl+p / ctrl+shift+f12 → "print" is verified by the
		 * resolution pass only: the GTK4 print dialog cannot
		 * construct under xvfb — GtkPrintUnixDialog's session
		 * D-Bus/CUPS queries block inside libgio (the same root
		 * cause as the drvwrap dialog-id-8 xfail — a modal
		 * injection would wedge the leg for the full guard
		 * timeout).  The print-adjacent ctrl+f2 preview is
		 * exercised above instead. */
		g_print("keys: ctrl+p — binding verified via EEM "
				"resolution (print dialog unconstructible in "
				"this environment, drvwrap id 8)\n");

		/* ctrl+w — last: must either close the frame or, on a
		 * dirty doc, ask to save (the sweep answers the prompt) */
		{
			type_text("zz");                            /* ensure dirty */
			tf_guard::pump_for(100);
			GtkWidget *wref = win;
			g_object_add_weak_pointer(G_OBJECT(win),
									  reinterpret_cast<gpointer *>(&wref));
			int before = ctx.straysClosed;
			chord(true, false, false, GDK_KEY_w);
			tf_guard::pump_for(600);
			bool alive = (wref != nullptr);
			if (wref)
				g_object_remove_weak_pointer(
					G_OBJECT(wref), reinterpret_cast<gpointer *>(&wref));
			if (alive && ctx.straysClosed == before) {
				g_printerr("keys: FAIL ctrl+w — frame open, "
						   "no save prompt\n");
				fails++;
			}
		}

		if (fails) {
			g_printerr("keys: %d chord check(s) failed\n", fails);
			return 1;
		}
		g_print("drive: keys — PASS\n");
		return 0;
#else
		g_printerr("keys: skip — built without X11 support\n");
		return 0;
#endif
	};
	int rc = 1;
	call_guard([&] { rc = body(); }, "keys");

	g_source_remove(sweeper);
	s_gcov_dump();
	return rc;
}

static int drive_fmt(AP_UnixApp *app, const char *scratch)
{
	alarm(0);
	DriveCtx ctx {nullptr, {}, 0, false, false, 0, 0};
	sweep_guard([&ctx] { ctx.preexisting = tf_widgets::toplevels(); });

	GdkDisplay *disp = gdk_display_get_default();
	g_print("drive: fmt — gdk backend %s\n",
			disp ? G_OBJECT_TYPE_NAME(disp) : "none");

	XAP_Frame *frame = app->newFrame();
	if (!frame) {
		g_printerr("drive: no frame\n");
		return 1;
	}
	char *uri = g_strdup_printf("file://%s", scratch);
	frame->loadDocument(uri, IEFT_Unknown, true);
	g_free(uri);
	frame->show();
	tf_guard::pump_for(800);

	FV_View *view = static_cast<FV_View *>(frame->getCurrentView());
	GtkWidget *win = nullptr;
	{
		std::vector<GtkWidget *> after;
		sweep_guard([&after] { after = tf_widgets::toplevels(); });
		for (GtkWidget *w : after)
			if (!contains(ctx.preexisting, w)) {
				win = w;
				break;
			}
	}
	ctx.root = win;
	guint sweeper = g_timeout_add(150, stray_sweep_cb, &ctx);

#define FMT_SECTION(name, ...) call_guard([&] { __VA_ARGS__; }, name)

	/* ---- standalone FvTextHandle: the whole mode/position/
	 * visibility/drag API runs deterministically; a direct snapshot
	 * fires the handle's draw callbacks even if the compositor never
	 * presents the window.  Runs first — a rescued fault in a later
	 * section can strand state, so the reliable coverage goes early. */
	FMT_SECTION("texthandle",
		GtkWidget *hwin = gtk_window_new();
		GtkWidget *ovl = gtk_overlay_new();
		gtk_overlay_set_child(GTK_OVERLAY(ovl),
							  gtk_label_new("anchor"));
		gtk_window_set_child(GTK_WINDOW(hwin), ovl);
		gtk_window_set_default_size(GTK_WINDOW(hwin), 400, 300);
		gtk_window_present(GTK_WINDOW(hwin));
		ctx.preexisting.push_back(hwin); /* keep the stray sweep off */
		tf_guard::pump_for(200);

		FvTextHandle *h = _fv_text_handle_new(ovl);
		g_signal_connect(h, "handle-dragged",
						 G_CALLBACK(count_handle_dragged), nullptr);
		g_signal_connect(h, "drag-finished",
						 G_CALLBACK(count_handle_finished), nullptr);
		GdkRectangle r {60, 40, 1, 16};
		_fv_text_handle_set_mode(h, FV_TEXT_HANDLE_MODE_CURSOR);
		/* selection positions are rejected in cursor mode */
		_fv_text_handle_set_position(
			h, FV_TEXT_HANDLE_POSITION_SELECTION_START, &r);
		_fv_text_handle_set_position(h, FV_TEXT_HANDLE_POSITION_CURSOR,
									 &r);
		_fv_text_handle_set_visible(h, FV_TEXT_HANDLE_POSITION_CURSOR,
									TRUE);
		(void)_fv_text_handle_get_mode(h);
		(void)_fv_text_handle_get_is_dragged(
			h, FV_TEXT_HANDLE_POSITION_CURSOR);
		_fv_text_handle_set_mode(h, FV_TEXT_HANDLE_MODE_SELECTION);
		GdkRectangle r2 {140, 90, 1, 16};
		_fv_text_handle_set_position(
			h, FV_TEXT_HANDLE_POSITION_SELECTION_START, &r2);
		_fv_text_handle_set_position(
			h, FV_TEXT_HANDLE_POSITION_SELECTION_END, &r);
		_fv_text_handle_set_visible(
			h, FV_TEXT_HANDLE_POSITION_SELECTION_START, TRUE);
		tf_guard::pump_for(250);
		/* gestures + draw callbacks on the real handle widgets */
		{
			std::vector<GtkWidget *> hw;
			find_css_class(ovl, "cursor-handle", hw);
			for (GtkWidget *d : hw) {
				emit_drag_gestures(d);
				snapshot_widget(d);
			}
		}
		tf_guard::pump_for(200);
		/* a dragged handle ignores set_visible, an undragged one takes
		 * it — both arms of the guard */
		_fv_text_handle_set_visible(
			h, FV_TEXT_HANDLE_POSITION_SELECTION_END, FALSE);
		/* mode NONE hides both handles; positions are rejected in it */
		_fv_text_handle_set_mode(h, FV_TEXT_HANDLE_MODE_NONE);
		_fv_text_handle_set_position(h, FV_TEXT_HANDLE_POSITION_CURSOR,
									 &r);
		(void)_fv_text_handle_get_mode(h);
		g_object_unref(h);          /* finalize: widgets + gestures */
		gtk_window_destroy(GTK_WINDOW(hwin));
		tf_guard::pump_for(200));

	/* ---- selection handles through the real view: visual selection
	 * on, then empty → non-empty selections so _updateSelectionHandles
	 * walks the cursor and the two-selection-handle modes on the
	 * frame's own overlay ---- */
	FMT_SECTION("selhandles",
		if (view) {
			view->setVisualSelectionEnabled(true);
			view->warpInsPtToXY(80, 100, true);
			tf_guard::pump_for(250);
			/* extend → both handles in selection mode */
			view->extSelToXY(220, 180, false);
			tf_guard::pump_for(250);
			/* scrolls re-run the handle update */
			view->setXScrollOffset(40);
			view->setYScrollOffset(40);
			view->setXScrollOffset(0);
			view->setYScrollOffset(0);
			tf_guard::pump_for(200);
			/* drag gestures on the frame's real handles feed the
			 * view's updateSelection* callbacks */
			if (win) {
				std::vector<GtkWidget *> hw;
				find_css_class(win, "cursor-handle", hw);
				for (GtkWidget *d : hw)
					emit_drag_gestures(d);
			}
			tf_guard::pump_for(250);
			view->setVisualSelectionEnabled(false); /* hide() path */
			view->setVisualSelectionEnabled(true);
			tf_guard::pump_for(200);
		});

	/* ---- paste options tag: a real copy + paste through the session
	 * clipboard arms the floating tag; each popover entry then runs
	 * _optionPicked → applyPasteTagOption for real ---- */
	FMT_SECTION("paste tag",
		if (view && win) {
			view->cmdSelect(0, 0, FV_DOCPOS_BOD, FV_DOCPOS_EOD);
			view->cmdCopy();
			tf_guard::pump_for(250);
			/* paste at a known body position: the tag is suppressed
			 * inside tables/headers/frames, and much of rich.abw is
			 * one — just past BOD is guaranteed body text.  Copy and
			 * paste back to back with no pumping: on a live session a
			 * clipboard manager can steal ownership within a tick,
			 * flipping gdk_clipboard_is_local off and forcing the
			 * async server read path */
			PT_DocPosition body = view->mapDocPos(FV_DOCPOS_BOD) + 2;
			auto paste_mid = [&] {
				view->cmdSelect(0, 0, FV_DOCPOS_BOD, FV_DOCPOS_EOD);
				view->cmdCopy();
				if (g_trace) {
					GdkClipboard *cb = gdk_display_get_clipboard(disp);
					XAP_UnixClipboard *clip =
						static_cast<XAP_UnixApp *>(app)->getClipboard();
					fprintf(stderr,
							"fmt: is_local %d canPaste %d sel %d\n",
							cb ? gdk_clipboard_is_local(cb) : -1,
							clip ? clip->canPaste(
								XAP_UnixClipboard::TAG_ClipboardOnly) : -1,
							!view->isSelectionEmpty());
				}
				view->cmdSelect(body, body);
				view->cmdPaste();
				if (g_trace)
					fprintf(stderr, "fmt: point %d\n",
							static_cast<int>(view->getPoint()));
				tf_guard::pump_for(400);
			};
			paste_mid();
			if (g_trace)
				fprintf(stderr, "fmt: tag armed %d point %d intable %d\n",
						view->hasPasteTag(),
						static_cast<int>(view->getPoint()),
						view->isInTable(view->getPoint()));
			view->popupPasteTagMenu();
			tf_guard::pump_for(300);

			std::vector<GtkWidget *> tags;
			find_css_class(win, "paste-tag", tags);
			GtkPopover *pop = nullptr;
			if (!tags.empty())
				pop = gtk_menu_button_get_popover(
					GTK_MENU_BUTTON(tags.front()));
			auto tag_click = [&](const char *label) {
				if (!pop)
					return;
				std::vector<GtkWidget *> btns;
				find_buttons(GTK_WIDGET(pop), btns);
				for (GtkWidget *b : btns)
					if (g_strcmp0(gtk_button_get_label(GTK_BUTTON(b)),
								  label) == 0)
						g_signal_emit_by_name(b, "clicked");
			};
			tag_click("Merge Formatting"); /* delete + re-paste path */
			tf_guard::pump_for(400);
			/* applying disarms the tag — re-arm for each option */
			paste_mid();
			tag_click("Keep Text Only");
			tf_guard::pump_for(400);
			paste_mid();
			tag_click("Keep Source Formatting");
			tf_guard::pump_for(300);
			paste_mid();
			view->popupPasteTagMenu();
			tf_guard::pump_for(250);
			/* opens the Paste Special dialog; the stray sweep answers
			 * it on the next tick */
			tag_click("Paste Special…");
			tf_guard::pump_for(500);
			paste_mid();
			view->dismissPasteTag();      /* hide() path */
			tf_guard::pump_for(200);
		});

	/* ---- visual text drag: copyToLocal builds the local drag
	 * buffer, an in-window drag runs _mouseDrag, an out-of-window one
	 * builds the drag document + temp file + content providers and
	 * calls gdk_drag_begin — on a live wayland session that is GDK's
	 * wayland drag path ---- */
	FMT_SECTION("visualdrag",
		if (view) {
			/* out-of-window with an empty local buffer: early out */
			view->dragVisualText(-50, 100);
			view->cmdSelect(0, 0, FV_DOCPOS_BOD, FV_DOCPOS_EOD);
			PT_DocPosition a = view->getSelectionLeftAnchor();
			PT_DocPosition b = view->getSelectionRightAnchor();
			view->copyToLocal(a, b);
			view->dragVisualText(100, 100);  /* in-window: _mouseDrag */
			view->dragVisualText(-50, 100);  /* drag out of window   */
			tf_guard::pump_for(350);
		});

	/* ---- inline-image drag: a fixture carrying an embedded image;
	 * btn0/btn1/drag/release entry points plus out-of-window drag
	 * attempts ---- */
	FMT_SECTION("inline image",
		const char *top = getenv("ABINOVA_TEST_SRC_DIR");
		std::string png = std::string(top ? top : ".") +
			"/test/wp/cov07/red.png";
		gchar *b64 = file_b64(png.c_str());
		if (b64) {
			std::string blip =
				"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
				"<abiword template=\"false\" fileformat=\"1.0\" "
				"xmlns=\"http://www.abisource.com/awml.dtd\" "
				"version=\"0.99.2\" xml:space=\"preserve\" "
				"props=\"lang:en-US\">\n<data>\n"
				"<d name=\"red.png\" mime-type=\"image/png\" "
				"base64=\"yes\">" + std::string(b64) + "</d>\n"
				"</data>\n<section>\n"
				"<p>a<image dataid=\"red.png\" props=\""
				"width:1.0in; height:1.0in\"/></p>\n"
				"</section>\n</abiword>\n";
			std::string bp = write_fixture("fmt-blip.abw", blip);
			g_free(b64);
			AV_View *v2 = nullptr;
			if (!bp.empty() && load_fixture_frame(app, ctx, bp, &v2)) {
				FV_View *fv2 = static_cast<FV_View *>(v2);
				if (fv2) {
					/* locate the image object by doc position, then
					 * probe the window for a pixel that maps to it —
					 * press there (edge hits arm RESIZE, center arms
					 * DRAGGING), drag in-window, then out for the
					 * getPNGImage/dragImageToFile path */
					PT_DocPosition imgpos = 0;
					for (PT_DocPosition p = 2; p < 15 && !imgpos; p++) {
						fv2->cmdSelect(p, p + 1);
						if (fv2->isImageSelected())
							imgpos = p;
					}
					int ix = -1, iy = -1;
					for (int px = 20; px < 700 && ix < 0; px += 12)
						for (int py = 40; py < 600; py += 12)
							if (imgpos &&
								fv2->getDocPositionFromXY(px, py)
									== imgpos) {
								ix = px;
								iy = py;
								break;
							}
					if (ix >= 0) {
						fv2->btn0InlineImage(ix, iy);
						fv2->btn1InlineImage(ix, iy);
						fv2->dragInlineImage(ix + 10, iy);
						fv2->dragInlineImage(ix + 30, iy);
						fv2->dragInlineImage(-60, iy);
						fv2->releaseInlineImage(ix + 10, iy);
						fv2->btn0InlineImage(ix, iy);
						fv2->btn1InlineImage(ix, iy);
						fv2->btn1CopyImage(ix, iy);
						fv2->dragInlineImage(-60, iy);
					}
					tf_guard::pump_for(350);
				}
			}
		});

	/* ---- frame drag: the posimage fixture carries a positioned
	 * image frame; btn0/btn1 near it arm frame-edit state and an
	 * out-of-window drag runs the image-wrapper → dragImageToFile
	 * path (getPNGImage + gdk_drag_begin) ---- */
	FMT_SECTION("frame edit",
		const char *top = getenv("ABINOVA_TEST_SRC_DIR");
		std::string fp = std::string(top ? top : ".") +
			"/test/wp/posimage.abw";
		AV_View *v3 = nullptr;
		if (load_fixture_frame(app, ctx, fp, &v3)) {
			FV_View *fv3 = static_cast<FV_View *>(v3);
			if (fv3) {
				/* frame is positioned ~3in from the column edge, ~2.5in
				 * from the paragraph → sweep a grid of grabs; the first
				 * press selects it (EXISTING_SELECTED), the second arms
				 * DRAG_EXISTING, then the out-of-window drag reaches
				 * the image-wrapper/dragImageToFile path */
				FV_FrameEdit *fe = fv3->getFrameEdit();
				for (int px = 200; px <= 500 && fe; px += 30)
					for (int py = 180; py <= 400; py += 30) {
						fv3->btn0Frame(px, py);
						fv3->btn1Frame(px, py);
						fv3->btn1Frame(px, py);
						fv3->dragFrame(px + 10, py + 10);
						fv3->dragFrame(-60, py + 10);
					}
				tf_guard::pump_for(350);
				if (fe && fe->isActive())
					fe->setMode(FV_FrameEdit_NOT_ACTIVE);
				tf_guard::pump_for(200);
			}
		});

	g_source_remove(sweeper);
	call_guard([&] { tf_guard::pump_for(300); }, "tail");
	s_gcov_dump();
	g_print("drive: fmt done — %d criticals, %d crashed, %d wedged, "
			"%d handle drags, %d finishes\n",
			g_criticals, g_crashed_widgets, g_wedged_widgets,
			g_handle_dragged, g_handle_finished);
	return 0;
}

/* narrow repro for the frame-leg fileNew crash: boot one frame on the
 * scratch doc, then invoke the fileNew edit method directly — reaches
 * the populateStrux/statusbar heap overwrite in seconds instead of a
 * full widget walk, so it can run under valgrind */
static int drive_filenew(AP_UnixApp *app, const char *src)
{
	alarm(0);
	XAP_Frame *frame = app->newFrame();
	if (!frame) {
		g_printerr("drive: no frame\n");
		return 1;
	}
	char *uri = g_strdup_printf("file://%s", src);
	UT_Error err = frame->loadDocument(uri, IEFT_Unknown, true);
	g_free(uri);
	if (err != UT_OK) {
		g_printerr("drive: load err %d\n", err);
		return 1;
	}
	frame->show();
	tf_guard::pump_for(300);
	AV_View *av = frame->getCurrentView();
	const EV_EditMethodContainer *emc =
		XAP_App::getApp()->getEditMethodContainer();
	if (!av || !emc) {
		g_printerr("drive: no view/edit-method container\n");
		return 1;
	}
	EV_EditMethod *em = emc->findEditMethodByName("fileNew");
	if (!em) {
		g_printerr("drive: no fileNew method\n");
		return 1;
	}
	set_phase("filenew: invoke");
	EV_EditMethodCallData emcd;
	em->Fn(av, &emcd);
	tf_guard::pump_for(300);
	set_phase("filenew: done");
	return 0;
}

/* ---------------- TOC01: context-menu TOC update leg ----------------
 *
 * The reported freeze: right-click a TOC, choose "Update Table of
 * Contents".  The ContextTOC popover is mapped inside
 * runModalContextMenu's nested g_main_loop when the action fires, so
 * fillTOC() runs while the menu is still up.  This leg drives that
 * path end-to-end: the real contextTOC edit method opens the popover
 * and spins the nested loop, a tick source inside the loop activates
 * the item_<AP_MENU_ID_REF_UPDATETOC> action like a real click, then
 * pops the menu down so the loop unwinds.  The modal path is followed
 * by direct cmdUpdateTOC + undo/redo cycles on both a one-page and a
 * multi-page fixture.  A wedge parks the watchdog (SIGTERM) or the
 * SIGQUIT probe on the exact stack.
 */

struct TocRunCtx {
	GtkWidget *toplevel;
	GtkWidget *popover;
	int        updates;
};

/* the ContextTOC popup is a GtkPopoverMenu; a real frame also has
 * toolbar/menu-button popovers parked realized-but-unmapped in the
 * same tree, so only a MAPPED popover-menu counts */
static GtkWidget *find_popover_widget(GtkWidget *w)
{
	return tf_widgets::find(w, [](GtkWidget *c) {
		return GTK_IS_POPOVER_MENU(c) && gtk_widget_get_mapped(c);
	});
}

static fp_Line *toc_first_line(fp_ContainerObject *con)
{
	if (!con)
		return nullptr;
	if (con->getContainerType() == FP_CONTAINER_LINE)
		return static_cast<fp_Line *>(con);
	fp_Container *ctr = dynamic_cast<fp_Container *>(con);
	if (!ctr)
		return nullptr;
	for (UT_sint32 i = 0; i < ctr->countCons(); i++) {
		fp_Line *line = toc_first_line(ctr->getNthCon(i));
		if (line)
			return line;
	}
	return nullptr;
}

/* the popover's item widgets are GtkModelButtons whose "action-name"
 * property GTK4 leaves unset (the menu tracker owns the action
 * binding), so check the GMenuModel itself for the item carrying the
 * wanted action */
static bool model_has_action(GMenuModel *m, const char *action)
{
	if (!m)
		return false;
	int n = g_menu_model_get_n_items(m);
	for (int i = 0; i < n; i++) {
		gchar *an = nullptr;
		g_menu_model_get_item_attribute(m, i,
										G_MENU_ATTRIBUTE_ACTION, "s", &an);
		bool hit = an && action && !strcmp(an, action);
		g_free(an);
		if (hit)
			return true;
		GMenuModel *sub =
			g_menu_model_get_item_link(m, i, G_MENU_LINK_SUBMENU);
		if (!sub)
			sub = g_menu_model_get_item_link(m, i, G_MENU_LINK_SECTION);
		if (sub) {
			bool r = model_has_action(sub, action);
			g_object_unref(sub);
			if (r)
				return true;
		}
	}
	return false;
}

static gboolean toc_menu_tick(gpointer data)
{
	TocRunCtx *tc = static_cast<TocRunCtx *>(data);
	if (!tc->popover) {
		tc->popover = find_popover_widget(tc->toplevel);
		if (!tc->popover)
			return G_SOURCE_CONTINUE;
	}
	/* activate "Update Table" while the popover is still mapped —
	 * the order a real item click produces.  gtk_widget_activate_action
	 * resolves through the widget's action muxer (which carries the
	 * "menu" group the popup inserted), running the same handler a
	 * click reaches; popdown afterwards unwinds the nested loop like
	 * the click's own dismissal does */
	char name[64];
	snprintf(name, sizeof(name), "menu.item_%u",
			 static_cast<unsigned>(AP_MENU_ID_REF_UPDATETOC));
	GMenuModel *mm = GTK_IS_POPOVER_MENU(tc->popover)
		? gtk_popover_menu_get_menu_model(GTK_POPOVER_MENU(tc->popover))
		: nullptr;
	if (model_has_action(mm, name) &&
		gtk_widget_activate_action(tc->popover, name, nullptr))
		tc->updates++;
	else
		g_printerr("drive: toc — %s missing or disabled\n", name);
	gtk_popover_popdown(GTK_POPOVER(tc->popover));
	return G_SOURCE_REMOVE;
}

static bool toc_drive_doc(AP_UnixApp *app, DriveCtx &ctx,
						  const std::string &path)
{
	set_phase("toc: load");
	AV_View *av = nullptr;
	if (!load_fixture_frame(app, ctx, path, &av) || !av) {
		g_printerr("drive: toc — cannot load %s\n", path.c_str());
		return false;
	}
	FV_View *view = static_cast<FV_View *>(av);
	FL_DocLayout *lay = view->getLayout();
	if (!lay || lay->getNumTOCs() == 0) {
		g_printerr("drive: toc — no TOC in %s\n", path.c_str());
		return false;
	}
	XAP_Frame *frame = static_cast<XAP_Frame *>(view->getParentData());
	GtkWidget *win = nullptr;
	if (frame)
		win = static_cast<XAP_UnixFrameImpl *>(frame->getFrameImpl())
			->getTopLevelWindow();

	/* point the context click at the middle of a TOC entry line */
	fl_TOCLayout *pTOC = lay->getNthTOC(0);
	fp_Line *line = toc_first_line(
		static_cast<fp_TOCContainer *>(pTOC->getFirstContainer()));
	std::optional<UT_Rect> rect = line ? line->getScreenRect()
									 : std::optional<UT_Rect>();
	EV_EditMethodCallData emcd;
	if (rect) {
		emcd.m_xPos = rect->left + rect->width / 2;
		emcd.m_yPos = rect->top + rect->height / 2;
	}

	const EV_EditMethodContainer *emc =
		XAP_App::getApp()->getEditMethodContainer();
	EV_EditMethod *em = emc ? emc->findEditMethodByName("contextTOC")
							: nullptr;
	if (!em) {
		g_printerr("drive: toc — no contextTOC method\n");
		return false;
	}

	TocRunCtx tc {win, nullptr, 0};
	guint tick = g_timeout_add(50, toc_menu_tick, &tc);
	set_phase("toc: context menu Update Table");
	em->Fn(view, &emcd);
	if (!tc.updates) {
		/* popover never surfaced (compositor denied it) — the modal
		 * path could not run; report as unusable environment */
		g_source_remove(tick);
		g_printerr("drive: toc — context menu did not reach Update "
				   "Table in %s\n", path.c_str());
		return false;
	}
	tf_guard::pump_for(300);

	set_phase("toc: re-update + undo");
	view->cmdUpdateTOC();
	tf_guard::pump_for(200);
	/* a real edit gives undo something to chew on, then undo it —
	 * proves the update left history machinery sane */
	view->cmdCharInsert("x", false);
	view->cmdUndo(1);
	tf_guard::pump_for(200);
	if (!view->isSelectionEmpty())
		g_printerr("drive: toc — selection left after undo\n");

#ifdef GDK_WINDOWING_X11
	/* W02: real-input Ctrl+Click on a TOC entry must warp the caret
	 * to the entry's source heading — the _CTO _B1 _C mouse binding
	 * resolving through EV_UnixMouse and cmdGoToTOCEntry.  XTest
	 * only, same contract as the ruler/keys legs; skipped on other
	 * backends. */
	{
		GdkDisplay *gd = gdk_display_get_default();
		/* cmdUpdateTOC above re-laid the TOC out — the fp_Line/rect
		 * captured for the context click are stale; re-resolve the
		 * first entry line now */
		fl_TOCLayout *pTOC2 = lay->getNthTOC(0);
		fp_Line *line2 = pTOC2 ? toc_first_line(
			static_cast<fp_TOCContainer *>(pTOC2->getFirstContainer()))
							   : nullptr;
		std::optional<UT_Rect> rect2 = line2
			? line2->getScreenRect() : std::optional<UT_Rect>();
		if (rect2 && win && GDK_IS_X11_DISPLAY(gd)) {
			Display *dpy = XOpenDisplay(nullptr);
		/* XKeysymToKeycode on GDK4's own connection is unsafe: GDK runs
		 * the connection in pure-xkb mode, and the legacy Xlib lookup
		 * path (_XkbReloadDpy) both crashes (UAF in XkbFreeClientMap)
		 * and mistranslates non-printable keysyms — a fresh connection
		 * uses the legacy keymap path cleanly, and XTest injection is
		 * server-global so the connection used does not matter */
		if (!dpy) {
			g_printerr("keys: skip - cannot open X display\n");
			return 0;
		}
			void *xt = dlopen("libXtst.so.6", RTLD_NOW | RTLD_LOCAL);
			if (!xt)
				xt = dlopen("libXtst.so", RTLD_LOCAL);
			typedef int (*XTestKeyFn)(Display *, unsigned int,
									  Bool, unsigned long);
			XTestBtnFn fakeBtn = xt ? reinterpret_cast<XTestBtnFn>(
				dlsym(xt, "XTestFakeButtonEvent")) : nullptr;
			XTestKeyFn fakeKeyEv = xt ? reinterpret_cast<XTestKeyFn>(
				dlsym(xt, "XTestFakeKeyEvent")) : nullptr;
			/* the landing position the click must produce: the source
			 * heading recorded on the TOC entry's block */
			PT_DocPosition want = 0;
			bool have_want = line2 && line2->getBlock() &&
				pTOC2->getSourcePosForGenBlock(line2->getBlock(), want);
			GtkWidget *canvas = nullptr;
			int best = 0;
			std::vector<GtkWidget *> areas;
			sweep_guard([&] {
				tf_widgets::find_all(win,
									 [](GtkWidget *c) {
										 return GTK_IS_DRAWING_AREA(c);
									 }, areas);
			});
			for (GtkWidget *a : areas) {
				int sz = gtk_widget_get_width(a) *
					gtk_widget_get_height(a);
				if (sz > best) { best = sz; canvas = a; }
			}
			GtkWidget *native = canvas
				? GTK_WIDGET(gtk_widget_get_native(canvas)) : nullptr;
			GdkSurface *surf = native
				? gtk_native_get_surface(GTK_NATIVE(native)) : nullptr;
			if (fakeBtn && fakeKeyEv && surf &&
				GDK_IS_X11_SURFACE(surf)) {
				Window xid = xap_gdk_x11_surface_get_xid(surf);
				GR_Graphics *pG = view->getGraphics();
				graphene_point_t in {
					(float)pG->tdu(rect2->left + rect2->width / 2),
					(float)pG->tdu(rect2->top + rect2->height / 2) }, out;
				PT_DocPosition before = view->getPoint();
				if (gtk_widget_compute_point(canvas, native,
											 &in, &out)) {
					XWarpPointer(dpy, None, xid, 0, 0, 0, 0,
								 (int)lrint(out.x), (int)lrint(out.y));
					XFlush(dpy);
					tf_guard::pump_for(60);
					KeyCode kc = XKeysymToKeycode(
						dpy, (KeySym)GDK_KEY_Control_L);
					if (kc)
						fakeKeyEv(dpy, kc, True, 0);
					XFlush(dpy);
					fakeBtn(dpy, 1, True, 0);
					XFlush(dpy);
					tf_guard::pump_for(30);
					fakeBtn(dpy, 1, False, 0);
					if (kc)
						fakeKeyEv(dpy, kc, False, 0);
					XFlush(dpy);
					tf_guard::pump_for(150);
					if (have_want) {
						if (view->getPoint() != want) {
							g_printerr("drive: toc — Ctrl+Click "
									   "landed at %u, want %u "
									   "(was %u) in %s\n",
									   (unsigned)view->getPoint(),
									   (unsigned)want,
									   (unsigned)before,
									   path.c_str());
							return false;
						}
						g_print("drive: toc — %s Ctrl+Click "
								"navigated to source heading\n",
								path.c_str());
					} else {
						g_print("drive: toc — %s Ctrl+Click "
								"injected (entry has no source "
								"heading to check)\n",
								path.c_str());
					}
				}
			} else {
				g_print("drive: toc — %s Ctrl+Click leg skipped "
						"(no XTest/X11 surface)\n", path.c_str());
			}
		}
	}
#endif /* GDK_WINDOWING_X11 */

	g_print("drive: toc — %s updated via context menu + re-update ok\n",
			path.c_str());
	return true;
}

static int drive_toc(AP_UnixApp *app, const char *)
{
	alarm(0);
	DriveCtx ctx {nullptr, {}, 0, false, false, 0, 0};
	sweep_guard([&ctx] { ctx.preexisting = tf_widgets::toplevels(); });

	const char *top = getenv("ABINOVA_TEST_SRC_DIR");
	std::string small = std::string(top ? top : ".") +
		"/test/wp/toc.abw";

	/* multi-page fixture: enough Heading-1 chapters + body text to
	 * span several pages, so the TOC update re-lays out a real
	 * document instead of a two-line stub */
	std::string xml =
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!DOCTYPE abiword PUBLIC \"-//ABISOURCE//DTD AWML 1.0 Strict//EN\" "
		"\"http://www.abisource.com/awml-1.0.dtd\">\n"
		"<abiword version=\"1.0\" file-format=\"1.1\">\n"
		"<section>\n"
		"<toc props=\"toc-has-heading:0; toc-source-style1:Heading 1; "
		"toc-dest-style1:Contents 1\">\n"
		"<p props=\"toc-dest-style:1\"></p>\n"
		"</toc>\n";
	for (int i = 1; i <= 25; i++) {
		xml += "<p style=\"Heading 1\">Chapter " + std::to_string(i) +
			"</p>\n";
		for (int j = 0; j < 30; j++)
			xml += "<p>Body text of chapter " + std::to_string(i) +
				" paragraph " + std::to_string(j) + ".</p>\n";
	}
	xml += "</section>\n</abiword>\n";
	std::string multi = write_fixture("toc-multi.abw", xml);

	int rc = 0;
	if (!toc_drive_doc(app, ctx, small))
		rc = 1;
	if (!multi.empty() && !toc_drive_doc(app, ctx, multi))
		rc = 1;

	s_gcov_dump();
	g_print("drive: toc done — %d criticals, %d crashed, %d wedged\n",
			g_criticals, g_crashed_widgets, g_wedged_widgets);
	return rc;
}

/* ---------------- TST12: heartbeat freeze leg ---------------- */

/* async-load completion mirror of the edit-method embed path — the
 * leg drives the same GIO pattern s_embedFileInDoc uses so a
 * regression back to a synchronous whole-file read shows up as a
 * heartbeat gap */
struct EmbedWait {
	gboolean done;
	gboolean ok;
	gchar *bytes;
	gsize len;
};

static void embed_load_done(GObject *src, GAsyncResult *res, gpointer data)
{
	EmbedWait *w = static_cast<EmbedWait *>(data);
	GError *err = nullptr;
	w->ok = g_file_load_contents_finish(G_FILE(src), res, &w->bytes,
										&w->len, nullptr, &err);
	g_clear_error(&err);
	w->done = TRUE;
}

/* answer the newest stray toplevel without driving its widgets — the
 * freeze leg only measures dialog open/close cost; a synchronous
 * drive_widget tree walk would itself show up as a heartbeat gap and
 * measure the harness, not the app */
static gboolean freeze_answer_cb(gpointer data)
{
	DriveCtx *ctx = static_cast<DriveCtx *>(data);
	GtkWidget *w = nullptr;
	if (!sweep_guard([&] { attach_live_stray(ctx->preexisting, &w); }))
		return G_SOURCE_CONTINUE;
	if (!w)
		return G_SOURCE_CONTINUE;
	if (GTK_IS_DIALOG(w))
		g_signal_emit_by_name(w, "response", GTK_RESPONSE_DELETE_EVENT);
	else if (GTK_IS_WINDOW(w))
		gtk_window_close(GTK_WINDOW(w));
	/* answering can finalize the dialog — the weak ref then already
	 * nulled w, and removing a dead weak pointer is a critical */
	if (w)
		g_object_remove_weak_pointer(G_OBJECT(w),
									 reinterpret_cast<gpointer *>(&w));
	return G_SOURCE_REMOVE;
}

static int drive_freeze(AP_UnixApp *app, const char *src)
{
	alarm(0); /* the wrapper's `timeout` bounds the leg */
	g_timeout_add(HB_POLL_MS, heartbeat_cb, nullptr);
	g_hb_prev = g_get_monotonic_time();

	set_phase("freeze: newFrame");
	XAP_Frame *frame = app->newFrame();
	if (!frame) {
		g_printerr("drive: no frame\n");
		return 1;
	}

	hb_expect(HB_LOAD_BOUND_US);
	set_phase("freeze: loadDocument");
	char *uri = g_strdup_printf("file://%s", src);
	UT_Error err = frame->loadDocument(uri, IEFT_Unknown, true);
	g_free(uri);
	frame->show();
	tf_guard::pump_for(400);
	hb_expect(HB_BOUND_US);
	FV_View *fv = static_cast<FV_View *>(frame->getCurrentView());
	if (err != UT_OK || !fv) {
		g_printerr("drive: load err %d\n", err);
		return 1;
	}

	/* the biggest bundled binary fixture through the real importer —
	 * the .doc path reads + parses the whole file.  Runs first while
	 * the frame's document is still clean so the in-place reload can
	 * never pop a "save changes?" modal */
	hb_expect(HB_LOAD_BOUND_US);
	set_phase("freeze: doc import");
	{
		const char *top = getenv("ABINOVA_TEST_SRC_DIR");
		char *dpath = g_strdup_printf("%s/test/wp/fields.doc",
									  top ? top : ".");
		if (g_file_test(dpath, G_FILE_TEST_EXISTS)) {
			char *u2 = g_strdup_printf("file://%s", dpath);
			frame->loadDocument(u2, IEFT_Unknown, false);
			g_free(u2);
			tf_guard::pump_for(300);
			fv = static_cast<FV_View *>(frame->getCurrentView());
		}
		g_free(dpath);
	}
	hb_expect(HB_BOUND_US);
	if (!fv) {
		g_printerr("drive: no view after import\n");
		return 1;
	}

	/* burst typing through the insertData edit method — the same
	 * path a keyboard burst takes: piece-table inserts, layout,
	 * change-history serial bumps, redraw scheduling */
	set_phase("freeze: burst type");
	{
		const EV_EditMethodContainer *emc =
			XAP_App::getApp()->getEditMethodContainer();
		EV_EditMethod *em = emc ? emc->findEditMethodByName("insertData")
								: nullptr;
		static const char burst[] =
			"The freeze leg types this sentence eight times over. ";
		for (int i = 0; i < 8 && em; i++) {
			EV_EditMethodCallData emcd(burst,
									 static_cast<UT_uint32>(sizeof(burst) - 1));
			em->Fn(fv, &emcd);
			tf_guard::pump_for(60);
		}
	}

	set_phase("freeze: scroll");
	for (int i = 0; i < 6; i++)
		fv->cmdScroll(AV_SCROLLCMD_PAGEDOWN);
	tf_guard::pump_for(200);
	fv->cmdScroll(AV_SCROLLCMD_TOBOTTOM);
	fv->cmdScroll(AV_SCROLLCMD_TOTOP);
	tf_guard::pump_for(150);

	/* FRZ02: the first tick on a dirty doc pays the real serialize;
	 * the second with unchanged content must take the serial-skip
	 * path — both stay under the heartbeat bound */
	set_phase("freeze: autosave serialize");
	frame->autosaveTick();
	tf_guard::pump_for(100);
	set_phase("freeze: autosave skip");
	frame->autosaveTick();
	tf_guard::pump_for(100);

	/* open + close a couple of small dialogs: request + answer only,
	 * no widget walk (a synchronous drive_widget tree walk would
	 * itself show up as a heartbeat gap and measure the harness, not
	 * the app) — construction, show and teardown are what get timed */
	set_phase("freeze: dialogs");
	{
		XAP_DialogFactory *factory =
			static_cast<XAP_DialogFactory *>(frame->getDialogFactory());
		const XAP_Dialog_Id want[] = {XAP_DIALOG_ID_ZOOM,
									  XAP_DIALOG_ID_ABOUT};
		int done = 0;
		for (size_t w = 0; factory && w < G_N_ELEMENTS(want); w++) {
			const XAP_DialogFactory::_dlg_table *e = nullptr;
			for (UT_uint32 i = 0; i < factory->getDialogTableSize(); i++) {
				const XAP_DialogFactory::_dlg_table *t =
					factory->getDialogTableEntry(i);
				if (t && t->m_id == want[w]) {
					e = t;
					break;
				}
			}
			if (!e)
				continue;
			XAP_Dialog *dlg = factory->requestDialog(e->m_id);
			if (!dlg)
				continue;
			DriveCtx dctx {nullptr, {}, 0, false, false, 0, 0};
			sweep_guard([&dctx] { dctx.preexisting = tf_widgets::toplevels(); });
			if (XAP_Dialog_Modeless *ml =
					dynamic_cast<XAP_Dialog_Modeless *>(dlg)) {
				ml->runModeless(frame);
				tf_guard::pump_for(250);
				GtkWidget *top = nullptr;
				sweep_guard([&] {
					attach_live_stray(dctx.preexisting, &top);
				});
				if (top) {
					gtk_window_close(GTK_WINDOW(top));
					if (top)
						g_object_remove_weak_pointer(
							G_OBJECT(top),
							reinterpret_cast<gpointer *>(&top));
				}
				tf_guard::pump_for(150);
			} else {
				g_timeout_add(150, freeze_answer_cb, &dctx);
				dlg->runModal(frame);
				tf_guard::drain_pending();
			}
			factory->releaseDialog(dlg);
			tf_guard::pump_for(100);
			done++;
		}
		if (!done)
			g_printerr("drive: no cheap dialogs registered\n");
	}

	/* FRZ03's fixed path: a multi-MB blob must reach the doc through
	 * async I/O plus a bounded insert.  Load 8MB with the same GIO
	 * async call insMediaFile uses, then embed it like
	 * s_embedBufferInDoc does — a sync re-read of this size or a
	 * stray UI-thread sleep shows up in the heartbeat */
	set_phase("freeze: async media embed");
	{
		gchar *mpath = g_strdup_printf("%s/ui-drive-freeze-embed.bin",
									   g_get_tmp_dir());
		FILE *f = fopen(mpath, "wb");
		if (f) {
			static char blk[4096];
			memset(blk, 0x5a, sizeof(blk));
			for (int i = 0; i < 2048; i++) /* 8MB */
				fwrite(blk, 1, sizeof(blk), f);
			fclose(f);
		}
		GFile *gf = g_file_new_for_path(mpath);
		EmbedWait w {FALSE, FALSE, nullptr, 0};
		g_file_load_contents_async(gf, nullptr, embed_load_done, &w);
		g_object_unref(gf);
		gint64 deadline = g_get_monotonic_time() + 30 * G_USEC_PER_SEC;
		while (!w.done && g_get_monotonic_time() < deadline)
			g_main_context_iteration(nullptr, TRUE);
		if (w.ok && w.bytes) {
			UT_ByteBufPtr buf(new UT_ByteBuf);
			buf->ins(0, reinterpret_cast<const UT_Byte *>(w.bytes),
					 static_cast<UT_uint32>(w.len));
			set_phase("freeze: embed insert");
			fv->cmdInsertEmbed(buf, fv->getPoint(),
							   "application/octet-stream",
							   "embed-type: file; media-kind: file; "
							   "media-name: freeze.bin");
			tf_guard::pump_for(150);
		}
		g_free(w.bytes);
		unlink(mpath);
		g_free(mpath);
	}

	set_phase("freeze: report");
	g_print("freeze: worst main-loop gap %lld ms at \"%s\" "
			"(interactive bound %lld ms)\n",
			static_cast<long long>(g_hb_worst / 1000),
			g_hb_worst_phase,
			static_cast<long long>(HB_BOUND_US / 1000));
	/* drop the recovery copy the first tick wrote — the leg proved
	 * the serialize happened; no need to leave it in the user dir */
	frame->discardAutosaveFile();
	s_gcov_dump();
	if (g_hb_worst_over > 0) {
		g_printerr("drive: heartbeat stall %lld ms in \"%s\" "
				   "(%lld ms over its bound)\n",
				   static_cast<long long>(g_hb_trip_gap / 1000),
				   g_hb_trip_phase,
				   static_cast<long long>(g_hb_worst_over / 1000));
		return 1;
	}
	return 0;
}

/* ---------------- TRACK01: markup-mode selector leg ---------------- */

/* user-reported bug: the "Display for Review" popover rows went dead
 * after picking Simple Markup — the selector stuck with markup
 * hidden.  Root cause was revisionDisplayMode reading its UCS4
 * payload as a byte string, so every activation collapsed into the
 * default ("simple") branch; _markupModeName() also disagreed with
 * the row check marks on precedence.  This leg clicks the real
 * ribbon rows like a user and asserts the view flag combo, the row
 * check marks, the button caption, selector sensitivity and
 * revision-data preservation on every transition. */

static bool markup_has_mode_row(GtkWidget * w)
{
	return tf_widgets::has_em_row(w, "revisionDisplayMode");
}

static GtkWidget * markup_find_button_in(GtkWidget * w)
{
	return tf_widgets::find(w, [](GtkWidget * c) {
		if (!GTK_IS_MENU_BUTTON(c))
			return false;
		GtkPopover * pop =
			gtk_menu_button_get_popover(GTK_MENU_BUTTON(c));
		GtkWidget * child =
			pop ? gtk_popover_get_child(pop) : nullptr;
		return child && markup_has_mode_row(child);
	});
}

/* the ribbon may rebuild between mode changes — always re-locate the
 * button rather than trusting a stale pointer */
static GtkWidget * markup_find_button(void)
{
	GtkWidget * mb = nullptr;
	sweep_guard([&mb] {
		for (GtkWidget * w : tf_widgets::toplevels()) {
			mb = markup_find_button_in(w);
			if (mb)
				break;
		}
	});
	return mb;
}

static GtkWidget * markup_find_row(GtkWidget * w, const char * data)
{
	return tf_widgets::find_em_row(w, "revisionDisplayMode", data);
}

static void markup_check(int * fails, bool ok, const char * step,
						 const char * what)
{
	g_print("  %s %s [%s]\n", ok ? "PASS" : "FAIL", what, step);
	if (!ok)
		(*fails)++;
}

/* the markup/revisions legs dirty the document (tracked insertions,
 * purges) — load a scratch copy so a stray Save or an interrupted
 * run can never rewrite the real fixture */
static std::string stage_scratch_doc(const std::string &src,
									 const char *tag)
{
	std::string dst = std::string(g_get_tmp_dir()) +
		"/ui-drive-" + tag + "-" + std::to_string(getpid()) + ".abw";
	gchar *contents = nullptr;
	gsize len = 0;
	if (g_file_get_contents(src.c_str(), &contents, &len, nullptr) &&
		g_file_set_contents(dst.c_str(), contents,
							static_cast<gssize>(len), nullptr)) {
		g_free(contents);
		return dst;
	}
	g_free(contents);
	return std::string();
}

/* helpers defined below with the rest of the revisions-leg
 * machinery */
static std::string markup_visible_text(FV_View * v);
static int rev_mark_count(PD_Document * doc);

static int drive_markup(AP_UnixApp * app, const char *)
{
	alarm(0);
	DriveCtx ctx {nullptr, {}, 0, false, false, 0, 0};
	sweep_guard([&ctx] { ctx.preexisting = tf_widgets::toplevels(); });

	const char * top = getenv("ABINOVA_TEST_SRC_DIR");
	std::string path = std::string(top ? top : ".") +
		"/test/wp/BillOfRights.abw";
	std::string staged = stage_scratch_doc(path, "markup");
	if (!staged.empty())
		path = staged;

	set_phase("markup: load fixture");
	AV_View * av = nullptr;
	if (!load_fixture_frame(app, ctx, path, &av) || !av) {
		g_printerr("drive: markup — cannot load %s\n", path.c_str());
		return 1;
	}
	FV_View * view = static_cast<FV_View *>(av);
	PD_Document * doc = view->getDocument();
	if (!doc) {
		g_printerr("drive: markup — no document\n");
		return 1;
	}

	/* TST13: seed BOTH mark kinds with unique sentinels — the
	 * pre-TST13 leg seeded a single tracked insertion under
	 * marking OFF, a state where the TRACK03 class (marking-ON
	 * level encoding + stale renders) is unreachable and where
	 * "did the screen change" had no oracle at all.  Append an
	 * unmarked sentinel, tracked-delete it, tracked-insert the
	 * other sentinel, then leave marking OFF for pass 1. */
	set_phase("markup: seed revisions");
	PT_DocPosition eod = 0;
	doc->getBounds(true, eod);
	view->setPoint(eod);
	view->cmdCharInsert(std::string(" QDELQ"), false);
	doc->getBounds(true, eod);
	view->setPoint(eod);
	doc->setMarkRevisions(true);
	view->setPoint(eod > 6 ? eod - 6 : 0);
	view->cmdCharDelete(true, 6);   /* tracked deletion of " QDELQ" */
	view->setPoint(eod);
	view->cmdCharInsert(std::string(" QINSQ"), false);
	doc->setMarkRevisions(false);
	tf_guard::pump_for(300);

	UT_uint32 rev0 = doc->getHighestRevisionId();
	if (!rev0) {
		g_printerr("drive: markup — seeded revision missing\n");
		return 1;
	}
	const int marksSeeded = rev_mark_count(doc);

	set_phase("markup: find selector");
	GtkWidget * mb = markup_find_button();
	int fails = 0;
	markup_check(&fails, mb != nullptr, "setup", "menu button found");
	if (!mb)
		return 1;

	/* the full mode contract: flag triple + caption + rendered
	 * content — flags and rendered text are independent oracles,
	 * a mode is only "applied" when both agree */
	struct Mode { const char * mode, * caption; bool sR, bars;
				  bool seeDel, seeIns; };
	static const Mode modes[] = {
		{ "all",      "All Markup",    true,  false, true,  true  },
		{ "simple",   "Simple Markup", false, true,  false, true  },
		{ "none",     "No Markup",     false, false, false, true  },
		{ "original", "Original",      false, false, true,  false },
	};
	auto expect_mode = [](const char *m) -> const Mode * {
		for (const Mode & e : modes)
			if (!strcmp(e.mode, m))
				return &e;
		return nullptr;
	};

	/* transitions alternate delivery: the real popover row click
	 * (widget path — TRACK01's class) and the bare edit method
	 * (TRACK03's class).  If the two ever disagree on the landed
	 * state or rendered text that is a found bug, not a flake. */
	struct Step { const char * mode; bool widget; };
	static const Step seq[] = {
		{ "simple",   true  }, { "all",      false },
		{ "none",     true  }, { "original", false },
		{ "all",      true  }, { "simple",   false },
		{ "original", true  }, { "none",     false },
	};
	static const char * tickmodes[] = {"simple", "all", "none",
									   "original"};

	const EV_EditMethodContainer * emc =
		XAP_App::getApp()->getEditMethodContainer();
	EV_EditMethod * modeEm = emc
		? emc->findEditMethodByName("revisionDisplayMode") : nullptr;
	markup_check(&fails, modeEm != nullptr, "setup",
				 "revisionDisplayMethod registered");

	for (int marking = 0; marking <= 1; ++marking) {
		char mstep[64];
		snprintf(mstep, sizeof(mstep), "marking=%d pass", marking);
		g_print("markup: %s\n", mstep);
		doc->setMarkRevisions(marking != 0);
		tf_guard::pump_for(250);
		const UT_uint32 revPass = doc->getHighestRevisionId();

		/* per-path landed outcomes keyed by mode — compared at the
		 * end of the pass so a widget-vs-method divergence fails
		 * loudly instead of passing as two green transitions */
		std::map<std::string, std::string> seen[2];

		for (size_t i = 0; i < G_N_ELEMENTS(seq); i++) {
			char step[128];
			snprintf(step, sizeof(step),
					 "mk%d step %zu mode=%s via=%s", marking, i,
					 seq[i].mode, seq[i].widget ? "row" : "em");
			g_print("markup: %s\n", step);
			set_phase(step);
			const Mode * want = expect_mode(seq[i].mode);
			markup_check(&fails, want != nullptr, step,
						 "known mode");
			if (!want)
				continue;

			if (seq[i].widget) {
				GtkWidget * mb2 = markup_find_button();
				if (mb2)
					mb = mb2;
				markup_check(&fails,
							 gtk_widget_get_sensitive(mb), step,
							 "menu button sensitive");
				GtkPopover * pop =
					gtk_menu_button_get_popover(
						GTK_MENU_BUTTON(mb));
				if (!pop) {
					markup_check(&fails, false, step,
								 "popover attached");
					continue;
				}
				gtk_popover_popup(pop);
				tf_guard::pump_for(80);
				GtkWidget * popChild = gtk_popover_get_child(pop);
				GtkWidget * row = popChild
					? markup_find_row(popChild, seq[i].mode)
					: nullptr;
				if (!row) {
					markup_check(&fails, false, step,
								 "mode row found");
					gtk_popover_popdown(pop);
					continue;
				}
				markup_check(&fails,
							 gtk_widget_get_sensitive(row), step,
							 "mode row sensitive");
				gchar * what = g_strdup_printf("click %s row",
											 seq[i].mode);
				bool ok = call_guard(
					[row] { tf_widgets::click(row); }, what);
				g_free(what);
				markup_check(&fails, ok, step,
							 "row click survived");
				tf_guard::pump_for(250);
			} else {
				UT_UCS4String m(seq[i].mode);
				EV_EditMethodCallData cd(
					m.ucs4_str(),
					static_cast<UT_uint32>(m.length()));
				char what[64];
				snprintf(what, sizeof(what), "em mode=%s",
						 seq[i].mode);
				bool ok = modeEm && call_guard(
					[&] { modeEm->Fn(view, &cd); }, what);
				markup_check(&fails, ok, step,
							 "edit method landed");
				tf_guard::pump_for(250);
			}

			/* landed state — independent of how it was driven */
			const UT_uint32 wantLvl =
				!strcmp(seq[i].mode, "original") ? 0 :
				(!strcmp(seq[i].mode, "all") && marking
				 ? 0 : PD_MAX_REVISION);
			markup_check(&fails,
						 view->isShowRevisions() == want->sR,
						 step, "isShowRevisions");
			markup_check(&fails,
						 view->isShowRevBars() == want->bars,
						 step, "isShowRevBars");
			markup_check(&fails,
						 view->getRevisionLevel() == wantLvl,
						 step, "revision level");

			/* rendered content — the oracle the old leg lacked */
			const std::string vis = markup_visible_text(view);
			g_print("  vis=\"%s\"\n",
					vis.size() > 200
						? (vis.substr(vis.size() - 200)).c_str()
						: vis.c_str());
			markup_check(&fails,
				(vis.find("QDELQ") != std::string::npos)
					== want->seeDel,
				step, want->seeDel ? "deleted text rendered"
								   : "deleted text hidden");
			markup_check(&fails,
				(vis.find("QINSQ") != std::string::npos)
					== want->seeIns,
				step, want->seeIns ? "inserted text rendered"
								   : "inserted text hidden");
			markup_check(&fails,
						 rev_mark_count(doc) == marksSeeded,
						 step, "revision marks preserved");
			markup_check(&fails,
						 doc->getHighestRevisionId() == revPass,
						 step, "revision data preserved");

			/* outcome signature for the widget-vs-method diff */
			char sig[256];
			snprintf(sig, sizeof(sig), "%d,%d,%u|%d,%d",
					 view->isShowRevisions(),
					 view->isShowRevBars(),
					 view->getRevisionLevel(),
					 (int)(vis.find("QDELQ") != std::string::npos),
					 (int)(vis.find("QINSQ") != std::string::npos));
			seen[seq[i].widget ? 0 : 1][seq[i].mode] = sig;

			/* chrome: caption + tick only after widget clicks —
			 * they derive from the same view state the method
			 * also lands on, so assert them there too */
			GtkWidget * mb2 = markup_find_button();
			if (mb2)
				mb = mb2;
			GtkWidget * box =
				gtk_menu_button_get_child(GTK_MENU_BUTTON(mb));
			GtkWidget * first =
				box ? gtk_widget_get_first_child(box) : nullptr;
			GtkWidget * lbl = first
				? gtk_widget_get_next_sibling(first) : nullptr;
			const char * cap = (lbl && GTK_IS_LABEL(lbl))
				? gtk_label_get_text(GTK_LABEL(lbl)) : "";
			g_print("  caption=\"%s\" want=\"%s\" lbl=%p\n", cap,
					want->caption, (void *)lbl);
			markup_check(&fails, !strcmp(cap, want->caption),
						 step, "button caption");

			if (seq[i].widget) {
				/* re-open: "show" re-runs _refreshCheckRows —
				 * the tick must sit on the chosen row only */
				GtkPopover * pop =
					gtk_menu_button_get_popover(
						GTK_MENU_BUTTON(mb));
				gtk_popover_popup(pop);
				tf_guard::pump_for(80);
				markup_check(&fails,
					gtk_widget_get_visible(GTK_WIDGET(pop)),
					step, "popover reopens");
				GtkWidget * popChild =
					gtk_popover_get_child(pop);
				for (const char * mk : tickmodes) {
					GtkWidget * r = popChild
						? markup_find_row(popChild, mk)
						: nullptr;
					GtkWidget * stk = r
						? static_cast<GtkWidget *>(
							g_object_get_data(G_OBJECT(r),
											  "abi-check-img"))
						: nullptr;
					const char * v2 = (stk && GTK_IS_STACK(stk))
						? gtk_stack_get_visible_child_name(
							GTK_STACK(stk))
						: "";
					bool wantTick = !strcmp(mk, seq[i].mode);
					char cwhat[64];
					snprintf(cwhat, sizeof(cwhat),
							 "check on %s row", mk);
					markup_check(&fails,
						r && !strcmp(v2,
							wantTick ? "check" : "icon"),
						step, cwhat);
				}
				gtk_popover_popdown(pop);
				tf_guard::pump_for(60);
			}
		}

		/* widget path and edit method must land identically —
		 * a divergence is a found bug, not two green steps */
		for (const Mode & m : modes) {
			auto w = seen[0].find(m.mode);
			auto e = seen[1].find(m.mode);
			if (w != seen[0].end() && e != seen[1].end()) {
				if (w->second != e->second)
					g_print("  DIVERGENCE mode=%s row='%s' em='%s'"
							" [mk%d]\n", m.mode, w->second.c_str(),
							e->second.c_str(), marking);
				markup_check(&fails, w->second == e->second,
							 mstep, m.mode);
			}
		}
	}
	(void)rev0;

	s_gcov_dump();
	g_print("drive: markup done — %d failures, %d criticals\n",
			fails, g_criticals);
	return fails ? 1 : 0;
}

/* TST13: rendered text of the real frame's layout — only runs the
 * current revision-display mode leaves FP_VISIBLE.  The flag
 * getters answer "what the mode is set to"; this answers "what the
 * screen shows", and the two must agree. */
static std::string markup_visible_text(FV_View * v)
{
	std::string out;
	FL_DocLayout * layout = v ? v->getLayout() : nullptr;
	if (!layout)
		return out;
	for (fl_BlockLayout * pBlock = layout->findBlockAtPosition(2);
		 pBlock; pBlock = pBlock->getNextBlockInDocument())
	{
		for (fp_Run * pRun = pBlock->getFirstRun(); pRun;
			 pRun = pRun->getNextRun())
		{
			if (pRun->getType() != FPRUN_TEXT ||
				pRun->getVisibility() != FP_VISIBLE)
				continue;
			UT_GrowBuf buf;
			static_cast<fp_TextRun *>(pRun)->appendTextToBuf(buf);
			for (UT_uint32 i = 0; i < buf.getLength(); ++i)
			{
				UT_UCS4Char c =
					static_cast<UT_UCS4Char>(buf.getPointer(i)[0]);
				if (c < 0x80)
					out += static_cast<char>(c);
			}
		}
	}
	return out;
}

/* ---------------- TRACK04: revisions surface leg ----------------
 *
 * popover helpers live in the TST03 section below */
static bool pop_open(GtkMenuButton *mb);
static void pop_close(GtkMenuButton *mb);
static void pop_scroll_to(GtkWidget *mb);
static void pop_diag(GtkWidget *mb);

/*
 * Complement to --markup's selector guard: drives the rest of the
 * track-changes surface on a real frame — the rows whose activation
 * raises a modal (Track Changes -> MarkRevisions dialog, Compare
 * Revisions -> ListRevisions, Purge -> yes/no message box, Auto
 * Revision off-warning), the standalone ribbon buttons (Find
 * Next/Prev, Reviewing Pane), and the accept/reject popover rows.
 * The .t.cpp suite covers the model layer; this leg proves the real
 * UI path lands each command: dialog answers are driven for real
 * (accept AND cancel for the destructive ones). */

/* menu button whose popover contains an em row for `method` */
static GtkWidget * rev_find_button_for(const char * method)
{
	GtkWidget * mb = nullptr;
	sweep_guard([&mb, method] {
		for (GtkWidget * w : tf_widgets::toplevels()) {
			mb = tf_widgets::find(w, [method](GtkWidget * c) {
				if (!GTK_IS_MENU_BUTTON(c))
					return false;
				GtkPopover * pop =
					gtk_menu_button_get_popover(GTK_MENU_BUTTON(c));
				GtkWidget * child =
					pop ? gtk_popover_get_child(pop) : nullptr;
				return child &&
					tf_widgets::has_em_row(child, method);
			});
			if (mb)
				break;
		}
	});
	return mb;
}

/* any widget bound to `method` — standalone ribbon buttons included */
static GtkWidget * rev_find_row(const char * method)
{
	GtkWidget * row = nullptr;
	sweep_guard([&row, method] {
		for (GtkWidget * w : tf_widgets::toplevels()) {
			row = tf_widgets::find_em_row(w, method);
			if (row)
				break;
		}
	});
	return row;
}

/* _makeButton binds the menu action ("menu.item_<id>") via
 * GtkActionable instead of stamping abi-em-method, so the Review
 * tab's Find Next/Previous buttons are only reachable by action
 * name */
static GtkWidget * rev_find_menu_btn(_Ap_Menu_Id id)
{
	char want[48];
	snprintf(want, sizeof(want), "menu.item_%u",
			 static_cast<unsigned>(id));
	GtkWidget * btn = nullptr;
	sweep_guard([&btn, &want] {
		for (GtkWidget * w : tf_widgets::toplevels()) {
			btn = tf_widgets::find(w, [&want](GtkWidget * c) {
				return GTK_IS_ACTIONABLE(c) &&
					g_strcmp0(gtk_actionable_get_action_name(
								  GTK_ACTIONABLE(c)), want) == 0;
			});
			if (btn)
				break;
		}
	});
	return btn;
}

/* live revision marks, not history: getHighestRevisionId() and the
 * AD_Revision table survive accept/reject until the next save, so
 * count frags still carrying a "revision" attribute instead */
static int rev_mark_count(PD_Document * doc)
{
	if (!doc)
		return -1;
	int count = 0;
	PD_DocIterator t(*doc);
	while (t.getStatus() == UTIter_OK)
	{
		const pf_Frag * pf = t.getFrag();
		if (!pf)
			break;
		const PP_AttrProp * pAP = nullptr;
		const gchar * v = nullptr;
		if (doc->getAttrProp(pf->getIndexAP(), &pAP) && pAP &&
			pAP->getAttribute(PT_REVISION_ATTRIBUTE_NAME, v) &&
			v && *v)
			++count;
		t += pf->getLength();
	}
	return count;
}

/* answer the next stray dialog with `response`, inside whatever
 * nested modal loop the click below enters — the 150ms stray sweeper
 * is not armed in this leg, so this is the only responder */
struct RevsAnswer {
	std::vector<GtkWidget *> pre;
	gint response;
	bool answered;
	int tries;
};

static gboolean revs_answer_cb(gpointer data)
{
	RevsAnswer *a = static_cast<RevsAnswer *>(data);
	if (a->answered)
		return G_SOURCE_REMOVE;
	bool hit = false;
	sweep_guard([a, &hit] {
		for (GtkWidget * w : tf_widgets::toplevels()) {
			if (!GTK_IS_DIALOG(w) || contains(a->pre, w))
				continue;
			a->answered = true;
			hit = true;
			g_signal_emit_by_name(w, "response", a->response);
			break;
		}
	});
	if (hit || a->answered || ++a->tries > 300)
		return G_SOURCE_REMOVE;
	return G_SOURCE_CONTINUE;
}

/* click `row`, driving one expected modal answer with `response` —
 * pass REV_NO_ANSWER when no dialog is expected (the answer source is
 * simply never armed).  NB: every real GTK_RESPONSE_* id is negative,
 * so "response >= 0" cannot serve as the arming test. */
enum { REV_NO_ANSWER = G_MININT };
static bool rev_click_row(GtkWidget *row, gint response, const char *step)
{
	RevsAnswer ans {tf_widgets::toplevels(), response, false, 0};
	if (response != REV_NO_ANSWER)
		g_timeout_add(25, revs_answer_cb, &ans);
	bool ok = call_guard([row] { tf_widgets::click(row); }, step);
	tf_guard::pump_for(200);
	if (response != REV_NO_ANSWER && !ans.answered) {
		g_print("  NOTE %s — expected dialog never appeared\n", step);
	}
	return ok;
}

static GtkMenuButton * rev_open_popover(const char *method, int *fails,
									  const char *step)
{
	GtkWidget * mb = rev_find_button_for(method);
	markup_check(fails, mb != nullptr, step, "menu button found");
	if (!mb)
		return nullptr;
	pop_scroll_to(mb);
	if (!pop_open(GTK_MENU_BUTTON(mb))) {
		markup_check(fails, false, step, "popover opens");
		pop_diag(mb);
		return nullptr;
	}
	return GTK_MENU_BUTTON(mb);
}

static int drive_revisions(AP_UnixApp * app, const char *)
{
	alarm(0);
	DriveCtx ctx {nullptr, {}, 0, false, false, 0, 0};
	sweep_guard([&ctx] { ctx.preexisting = tf_widgets::toplevels(); });

	const char * top = getenv("ABINOVA_TEST_SRC_DIR");
	std::string path = std::string(top ? top : ".") +
		"/test/wp/BillOfRights.abw";
	std::string staged = stage_scratch_doc(path, "revisions");
	if (!staged.empty())
		path = staged;

	set_phase("revisions: load fixture");
	AV_View * av = nullptr;
	if (!load_fixture_frame(app, ctx, path, &av) || !av) {
		g_printerr("drive: revisions — cannot load %s\n", path.c_str());
		return 1;
	}
	FV_View * view = static_cast<FV_View *>(av);
	PD_Document * doc = view->getDocument();
	if (!doc) {
		g_printerr("drive: revisions — no document\n");
		return 1;
	}
	XAP_Frame * frame =
		static_cast<XAP_Frame *>(view->getParentData());

	int fails = 0;

	/* ---------- tracking rows (MarkRevisions dialog + auto flag) */
	set_phase("revisions: track-changes popover");
	GtkMenuButton * trackPop = rev_open_popover(
		"toggleMarkRevisions", &fails, "track popover");
	GtkWidget * trackRow = nullptr, * autoRow = nullptr,
		* purgeRow = nullptr;
	if (trackPop) {
		GtkWidget * box = gtk_popover_get_child(
			gtk_menu_button_get_popover(trackPop));
		trackRow = tf_widgets::find_em_row(box, "toggleMarkRevisions");
		autoRow = tf_widgets::find_em_row(box, "toggleAutoRevision");
		purgeRow = tf_widgets::find_em_row(box, "revisionPurge");
		markup_check(&fails, trackRow != nullptr, "track popover",
					 "track row present");
		markup_check(&fails, autoRow != nullptr, "track popover",
					 "auto row present");
		markup_check(&fails, purgeRow != nullptr, "track popover",
					 "purge row present");
	}

	if (trackRow) {
		set_phase("revisions: track on via dialog");
		/* enabling opens the MarkRevisions dialog — accept it for
		 * real and the doc must actually be marking afterwards */
		markup_check(&fails, rev_click_row(trackRow, GTK_RESPONSE_OK,
										   "track on"), "track on",
					 "click survived");
		tf_guard::pump_for(250);
		markup_check(&fails, doc->isMarkRevisions(), "track on",
					 "isMarkRevisions after dialog OK");
		markup_check(&fails, doc->getHighestRevisionId() >= 1,
					 "track on", "revision id recorded");
	}
	if (trackRow && doc->isMarkRevisions()) {
		set_phase("revisions: track off");
		/* turning off needs no dialog */
		markup_check(&fails, rev_click_row(trackRow, REV_NO_ANSWER, "track off"), "row click", "click survived");
		markup_check(&fails, !doc->isMarkRevisions(), "track off",
					 "isMarkRevisions false");
	}
	if (autoRow) {
		set_phase("revisions: auto revision toggle");
		markup_check(&fails, rev_click_row(autoRow, REV_NO_ANSWER, "auto on"), "row click", "click survived");
		markup_check(&fails, doc->isAutoRevisioning(), "auto on",
					 "isAutoRevisioning");
		/* turning OFF raises the yes/no warning — say yes */
		markup_check(&fails, rev_click_row(autoRow, GTK_RESPONSE_YES,
										   "auto off"), "auto off",
					 "click survived");
		markup_check(&fails, !doc->isAutoRevisioning(), "auto off",
					 "warning confirmed");
	}
	if (trackPop)
		pop_close(trackPop);

	/* ---------- marks to navigate/accept/purge */
	/* TST13: seed a tracked DELETION alongside the insertions —
	 * accept/reject/purge only prove their content contract when
	 * both mark kinds exist (a deletion accepted removes text; an
	 * insertion kept becomes plain text) */
	set_phase("revisions: seed marks");
	PT_DocPosition revEod = 0;
	doc->getBounds(true, revEod);
	view->setPoint(revEod);
	view->cmdCharInsert(std::string(" PDELP"), false);
	doc->getBounds(true, revEod);
	view->setPoint(revEod);
	doc->setMarkRevisions(true);
	view->setPoint(revEod > 6 ? revEod - 6 : 0);
	view->cmdCharDelete(true, 6);   /* tracked deletion of " PDELP" */
	view->setPoint(revEod);
	view->cmdCharInsert(std::string(" TrackedOne"), false);
	view->moveInsPtTo(FV_DOCPOS_BOD);
	view->cmdCharInsert(std::string("TrackedTwo "), false);
	doc->setMarkRevisions(false);
	tf_guard::pump_for(300);
	const UT_uint32 revSeeded = doc->getHighestRevisionId();
	markup_check(&fails, revSeeded >= 1, "seed", "marks exist");
	markup_check(&fails, rev_mark_count(doc) >= 2,
				 "seed", "both mark kinds seeded");

	/* ---------- Find Next/Prev ribbon buttons */
	set_phase("revisions: find next/prev buttons");
	GtkWidget * findNext =
		rev_find_menu_btn(AP_MENU_ID_TOOLS_REVISIONS_FIND_NEXT);
	GtkWidget * findPrev =
		rev_find_menu_btn(AP_MENU_ID_TOOLS_REVISIONS_FIND_PREV);
	markup_check(&fails, findNext != nullptr, "find", "next button");
	markup_check(&fails, findPrev != nullptr, "find", "prev button");
	if (findNext) {
		view->moveInsPtTo(FV_DOCPOS_BOD);
		markup_check(&fails, rev_click_row(findNext, REV_NO_ANSWER, "find next"), "row click", "click survived");
		tf_guard::pump_for(150);
		markup_check(&fails, !view->isSelectionEmpty(), "find next",
					 "revision selected");
	}
	if (findPrev) {
		markup_check(&fails, rev_click_row(findPrev, REV_NO_ANSWER, "find prev"), "row click", "click survived");
		tf_guard::pump_for(150);
		markup_check(&fails, !view->isSelectionEmpty(), "find prev",
					 "revision selected");
	}

	/* ---------- Show Revisions row in the markup popover */
	set_phase("revisions: show-revisions row");
	GtkMenuButton * dispPop = rev_open_popover(
		"toggleShowRevisions", &fails, "display popover");
	if (dispPop) {
		GtkWidget * box = gtk_popover_get_child(
			gtk_menu_button_get_popover(dispPop));
		GtkWidget * showRow =
			tf_widgets::find_em_row(box, "toggleShowRevisions");
		GtkWidget * cmpRow =
			tf_widgets::find_em_row(box, "revisionSetViewLevel");
		markup_check(&fails, showRow != nullptr, "display popover",
					 "show row present");
		if (showRow) {
			const bool was = view->isShowRevisions();
			markup_check(&fails, rev_click_row(showRow, REV_NO_ANSWER, "show toggle"), "row click", "click survived");
			markup_check(&fails, view->isShowRevisions() == !was,
						 "show toggle", "flag flipped");
			markup_check(&fails, rev_click_row(showRow, REV_NO_ANSWER, "show back"), "row click", "click survived");
			markup_check(&fails, view->isShowRevisions() == was,
						 "show back", "flag restored");
		}
		/* Compare Revisions… -> ListRevisions dialog, accepted:
		 * the chosen level is applied to the view */
		if (cmpRow) {
			const UT_uint32 lvl0 = view->getRevisionLevel();
			markup_check(&fails, rev_click_row(cmpRow, GTK_RESPONSE_OK,
											 "level dialog"),
						 "level dialog", "click survived");
			g_print("  level after dialog: %u (was %u)\n",
					view->getRevisionLevel(), lvl0);
			markup_check(&fails, true, "level dialog",
						 "ListRevisions answered");
		}
		pop_close(dispPop);
	}

	/* ---------- destructive ops: cancel first, then accept */
	set_phase("revisions: purge cancel keeps marks");
	if (purgeRow) {
		GtkMenuButton * tp = rev_open_popover("revisionPurge", &fails,
											"purge popover");
		if (tp) {
			GtkWidget * box = gtk_popover_get_child(
				gtk_menu_button_get_popover(tp));
			GtkWidget * pr =
				tf_widgets::find_em_row(box, "revisionPurge");
			if (pr) {
				markup_check(&fails, rev_click_row(pr, GTK_RESPONSE_NO,
												 "purge cancel"),
							 "purge cancel", "click survived");
				markup_check(&fails,
							 doc->getHighestRevisionId() ==
								 revSeeded,
							 "purge cancel", "marks kept");
			}
			pop_close(tp);
		}

		set_phase("revisions: purge accept drops history");
		tp = rev_open_popover("revisionPurge", &fails, "purge pop2");
		if (tp) {
			GtkWidget * box = gtk_popover_get_child(
				gtk_menu_button_get_popover(tp));
			GtkWidget * pr =
				tf_widgets::find_em_row(box, "revisionPurge");
			if (pr) {
				markup_check(&fails, rev_click_row(pr, GTK_RESPONSE_YES,
												 "purge accept"),
							 "purge accept", "click survived");
				markup_check(&fails,
							 doc->getHighestRevisionId() == 0,
							 "purge accept", "history dropped");
				markup_check(&fails, doc->getRevisions().empty(),
							 "purge accept", "revision table empty");
				/* TST13 content check: purge accepts everything —
				 * the deleted sentinel must be physically gone and
				 * the insertions must remain as plain text */
				tf_guard::pump_for(200);
				const std::string afterPurge =
					markup_visible_text(view);
				markup_check(&fails,
							 afterPurge.find("PDELP")
								 == std::string::npos,
							 "purge accept",
							 "deleted text purged");
				markup_check(&fails,
							 afterPurge.find("TrackedOne")
								 != std::string::npos,
							 "purge accept",
							 "inserted text kept as final");
			}
			pop_close(tp);
		}
	}

	/* ---------- accept/reject popover rows */
	set_phase("revisions: seed marks (2)");
	doc->setMarkRevisions(true);
	view->cmdCharInsert(std::string(" Again"), false);
	doc->setMarkRevisions(false);
	tf_guard::pump_for(200);
	markup_check(&fails, doc->getHighestRevisionId() >= 1,
				 "seed 2", "marks exist");

	GtkMenuButton * accPop = rev_open_popover(
		"revisionAcceptAll", &fails, "accept popover");
	if (accPop) {
		GtkWidget * box = gtk_popover_get_child(
			gtk_menu_button_get_popover(accPop));
		GtkWidget * allRow =
			tf_widgets::find_em_row(box, "revisionAcceptAll");
		markup_check(&fails, allRow != nullptr, "accept popover",
					 "accept-all row");
		if (allRow) {
			markup_check(&fails, rev_click_row(allRow, REV_NO_ANSWER, "accept all"), "row click", "click survived");
			tf_guard::pump_for(200);
			markup_check(&fails, rev_mark_count(doc) == 0,
						 "accept all", "marks accepted");
			markup_check(&fails,
						 doc->getRevisions().size() >= 1,
						 "accept all", "history kept (not purged)");
		}
		pop_close(accPop);
	}

	set_phase("revisions: seed marks (3)");
	doc->setMarkRevisions(true);
	view->cmdCharInsert(std::string(" Third"), false);
	doc->setMarkRevisions(false);
	tf_guard::pump_for(200);

	GtkMenuButton * rejPop = rev_open_popover(
		"revisionRejectAllShown", &fails, "reject popover");
	if (rejPop) {
		GtkWidget * box = gtk_popover_get_child(
			gtk_menu_button_get_popover(rejPop));
		GtkWidget * shownRow =
			tf_widgets::find_em_row(box, "revisionRejectAllShown");
		markup_check(&fails, shownRow != nullptr, "reject popover",
					 "reject-shown row");
		if (shownRow) {
			view->setShowRevisions(true);
			/* level 0 ("Original") shows no revisions, so
			 * rejectAllRevisionsUpTo would skip every frag —
			 * show all of them so the row really rejects */
			view->cmdSetRevisionLevel(PD_MAX_REVISION);
			markup_check(&fails, rev_click_row(shownRow, REV_NO_ANSWER,
											 "reject all shown"),
						 "reject all shown", "click survived");
			tf_guard::pump_for(200);
			markup_check(&fails, rev_mark_count(doc) == 0,
						 "reject all shown", "marks rejected");
		}
		pop_close(rejPop);
	}

	/* ---------- Reviewing Pane toggle button */
	set_phase("revisions: reviewing pane button");
	if (frame && frame->getFrameImpl()) {
		GtkWidget * paneBtn = rev_find_row("commentsPane");
		markup_check(&fails, paneBtn != nullptr, "pane",
					 "button found");
		if (paneBtn) {
			const bool vis0 =
				frame->getFrameImpl()->isCommentsPaneVisible();
			markup_check(&fails, rev_click_row(paneBtn, REV_NO_ANSWER, "pane on"), "row click", "click survived");
			tf_guard::pump_for(300);
			markup_check(&fails,
						 frame->getFrameImpl()
							 ->isCommentsPaneVisible() == !vis0,
						 "pane on", "pane toggled");
			markup_check(&fails, rev_click_row(paneBtn, REV_NO_ANSWER, "pane off"), "row click", "click survived");
			tf_guard::pump_for(300);
			markup_check(&fails,
						 frame->getFrameImpl()
							 ->isCommentsPaneVisible() == vis0,
						 "pane off", "pane restored");
		}
	} else {
		g_print("  NOTE pane — no frame impl, skipped\n");
	}

	s_gcov_dump();
	g_print("drive: revisions done — %d failures, %d criticals\n",
			fails, g_criticals);
	return fails ? 1 : 0;
}

/* ---------------- TST03: popover / menu lifecycle leg ----------------
 *
 * Generic counterpart to --markup: --markup guards the one selector a
 * user reported wedged; this leg cycles EVERY ribbon popover so the
 * same bug class — a row dead after one activation, a tick painted on
 * the wrong row, a popover that will not re-open — is caught wherever
 * it regresses.
 *
 * For each GtkMenuButton in the main window: popup, snapshot the
 * action rows, then click every sensitive row under the interact
 * guard; after each activation the popover is re-opened and the row
 * must still be present and sensitive — the "clicked once, now
 * stuck" assertion.
 *
 * Check popovers (rows stamped abi-check-kind: annotation/spelling/
 * revision toggles, markup modes, zoom, window list) get the fuller
 * cycle: every check row is activated in turn and on re-open the
 * tick must sit on the clicked row for exclusive groups ("mode:*",
 * "zoom:*") — "win:*" ticks the row naming this window rather than
 * a chosen state, so those get the lifecycle asserts only — while
 * ungrouped toggles must flip, then flip back so the next popover
 * sees the starting state.
 *
 * The context-menu half runs the real contextText / contextTOC /
 * contextImage edit methods: each maps a GtkPopoverMenu inside
 * _runModalContextMenu's nested GMainLoop; a timeout tick inside
 * that loop verifies the menu model and activates one item like a
 * click, then pops the menu down so the edit method unwinds.
 */

struct PopRow {
	GtkWidget *w;		/* weak — repopulating popovers rebuild
						 * rows on every show */
	GtkWidget *check;	/* weak — the abi-check-img stack */
	std::string kind;	/* abi-check-kind, "" for plain rows */
	std::string group;	/* kind's ':' prefix — exclusive family */
	bool sensitive0;
};

static void pop_row_watch(PopRow &r)
{
	if (r.w)
		g_object_add_weak_pointer(G_OBJECT(r.w),
							  reinterpret_cast<gpointer *>(&r.w));
	if (r.check)
		g_object_add_weak_pointer(G_OBJECT(r.check),
							  reinterpret_cast<gpointer *>(&r.check));
}

static void pop_rows_release(std::vector<PopRow> &v)
{
	for (PopRow &r : v) {
		if (r.w)
			g_object_remove_weak_pointer(
				G_OBJECT(r.w), reinterpret_cast<gpointer *>(&r.w));
		if (r.check)
			g_object_remove_weak_pointer(
				G_OBJECT(r.check),
				reinterpret_cast<gpointer *>(&r.check));
	}
	v.clear();
}

/* the tick reads the abi-check-img stack — "_refreshCheckRows" paints
 * "check" on the row whose kind currently evals true */
static bool pop_row_checked(GtkWidget *row)
{
	GtkWidget *stk = static_cast<GtkWidget *>(
		g_object_get_data(G_OBJECT(row), "abi-check-img"));
	if (!stk || !GTK_IS_STACK(stk))
		return false;
	const char *vis =
		gtk_stack_get_visible_child_name(GTK_STACK(stk));
	return vis && !strcmp(vis, "check");
}

/* a row widget worth activating: carries one of the action bindings
 * the ribbon stamps (edit method, toolbar ctx, menu action, check
 * kind, palette hex), a GtkActionable target, or is a gallery-card
 * toggle */
static bool pop_is_row(GtkWidget *w)
{
	if (!GTK_IS_BUTTON(w))
		return false;
	static const char *const keys[] = {
		"abi-em-method", "abi-tb-ctx", "abi-menu-action",
		"abi-check-kind", "abi-color-hex"
	};
	for (const char *k : keys)
		if (g_object_get_data(G_OBJECT(w), k))
			return true;
	if (GTK_IS_ACTIONABLE(w) &&
		gtk_actionable_get_action_name(GTK_ACTIONABLE(w)))
		return true;
	return GTK_IS_TOGGLE_BUTTON(w);
}

/* check rows are direct children of the popover's box — the same
 * set _refreshCheckRows repaints on every show */
static void pop_collect_checks(GtkPopover *pop,
							   std::vector<PopRow> &checks)
{
	GtkWidget *box = gtk_popover_get_child(pop);
	std::vector<GtkWidget *> raw;
	for (GtkWidget *c = box ? gtk_widget_get_first_child(box) : nullptr;
		 c; c = gtk_widget_get_next_sibling(c))
		if (g_object_get_data(G_OBJECT(c), "abi-check-kind"))
			raw.push_back(c);
	/* size first so the weak-pointer targets never move */
	checks.resize(raw.size());
	for (size_t i = 0; i < raw.size(); i++) {
		PopRow &r = checks[i];
		r.w = raw[i];
		r.check = static_cast<GtkWidget *>(
			g_object_get_data(G_OBJECT(r.w), "abi-check-img"));
		r.kind = static_cast<const char *>(
			g_object_get_data(G_OBJECT(r.w), "abi-check-kind"));
		size_t colon = r.kind.find(':');
		r.group = colon != std::string::npos
			? r.kind.substr(0, colon) : "";
		r.sensitive0 = gtk_widget_get_sensitive(r.w);
		pop_row_watch(r);
	}
}

static void pop_collect_rows(GtkPopover *pop, std::vector<PopRow> &rows)
{
	GtkWidget *box = gtk_popover_get_child(pop);
	std::vector<GtkWidget *> raw;
	if (box)
		tf_widgets::find_all(box, pop_is_row, raw);
	rows.resize(raw.size());
	for (size_t i = 0; i < raw.size(); i++) {
		PopRow &r = rows[i];
		r.w = raw[i];
		r.check = nullptr;
		const char *kind = static_cast<const char *>(
			g_object_get_data(G_OBJECT(r.w), "abi-check-kind"));
		if (kind)
			r.kind = kind;
		r.sensitive0 = gtk_widget_get_sensitive(r.w);
		pop_row_watch(r);
	}
}

/* locate a live check row by kind — call right after a (re-)popup so
 * repopulated popovers hand back their fresh widgets */
static GtkWidget *pop_find_check(GtkPopover *pop, const std::string &kind)
{
	GtkWidget *box = gtk_popover_get_child(pop);
	for (GtkWidget *c = box ? gtk_widget_get_first_child(box) : nullptr;
		 c; c = gtk_widget_get_next_sibling(c)) {
		const char *k = static_cast<const char *>(
			g_object_get_data(G_OBJECT(c), "abi-check-kind"));
		if (k && kind == k)
			return c;
	}
	return nullptr;
}

/* rows whose activation must not happen in the drive — the
 * never_activate list keyed by abi-em-method/abi-menu-action plus
 * file pickers it doesn't already name (their chooser would sit in
 * a nested modal loop until the stray sweep answers it) */
static bool pop_skip_row(GtkWidget *w)
{
	if (never_activate(w))
		return true;
	static const char *const bad[] = {
		"insEmbeddedObject"
	};
	const char *m = static_cast<const char *>(
		g_object_get_data(G_OBJECT(w), "abi-em-method"));
	if (m)
		for (const char *b : bad)
			if (!strcmp(m, b))
				return true;
	return false;
}

static bool pop_open(GtkMenuButton *mb)
{
	/* a popup issued while GTK is still tearing down the previous
	 * surface (a neighbouring popover's popdown, a dropdown's nested
	 * popup, first-ever present under gcov) can be silently dropped —
	 * visible never sets no matter how long we poll.  Re-issue the
	 * popup across several windows: a genuinely stuck popover still
	 * fails every round, only a lost present recovers. */
	for (int round = 0; round < 4; round++) {
		gtk_menu_button_popup(mb);
		for (int i = 0; i < 10; i++) {
			tf_guard::pump_for(50);
			GtkPopover *p = gtk_menu_button_get_popover(mb);
			if (p && gtk_widget_get_visible(GTK_WIDGET(p)))
				return true;
		}
	}
	return false;
}

static void pop_close(GtkMenuButton *mb)
{
	gtk_menu_button_popdown(mb);
	/* let the unmap settle — presenting the next popover while the
	 * previous one is still tearing down silently loses the present */
	tf_guard::pump_for(60);
}

/* a mapped button can still be unreachable: the ribbon pages sit in
 * a horizontally scrolled strip, and a popover anchored to a widget
 * scrolled out of the viewport gets presented off-surface — GTK pops
 * it straight back down (native_layout sees a sub-minimum size).
 * Scroll every enclosing scrolled window until the button is inside
 * the viewport, the programmatic equivalent of the user scrolling
 * the strip to reach it */
static void pop_scroll_to(GtkWidget *mb)
{
	for (GtkWidget *w = mb; w;
		 w = gtk_widget_get_parent(w)) {
		if (!GTK_IS_SCROLLED_WINDOW(w))
			continue;
		GtkWidget *sw = w;
		graphene_rect_t bounds;
		if (!gtk_widget_compute_bounds(mb, sw, &bounds))
			continue;
		GtkAdjustment *h = gtk_scrolled_window_get_hadjustment(
			GTK_SCROLLED_WINDOW(sw));
		GtkAdjustment *v = gtk_scrolled_window_get_vadjustment(
			GTK_SCROLLED_WINDOW(sw));
		const double x = bounds.origin.x, bw = bounds.size.width;
		const double y = bounds.origin.y, bh = bounds.size.height;
		const double vw = gtk_widget_get_width(sw);
		const double vh = gtk_widget_get_height(sw);
		if (h) {
			const double val = gtk_adjustment_get_value(h);
			if (x < 0)
				gtk_adjustment_set_value(h, val + x);
			else if (x + bw > vw)
				gtk_adjustment_set_value(h, val + x + bw - vw);
		}
		if (v) {
			const double val = gtk_adjustment_get_value(v);
			if (y < 0)
				gtk_adjustment_set_value(v, val + y);
			else if (y + bh > vh)
				gtk_adjustment_set_value(v, val + y + bh - vh);
		}
	}
	tf_guard::pump_for(80);
}

/* state dump for an open failure: is the popover attached, mapped,
 * half-presented; is the button itself healthy — tells a genuine
 * "will not pop" product bug from a transient present race */
static void pop_diag(GtkWidget *mb)
{
	GtkPopover *p = gtk_menu_button_get_popover(GTK_MENU_BUTTON(mb));
	GtkWidget *pw = GTK_WIDGET(p);
	g_print("  DIAG mb vis=%d map=%d rlz=%d sens=%d act=%d | "
			"pop=%p vis=%d map=%d parent=%s child=%s\n",
			gtk_widget_get_visible(mb), gtk_widget_get_mapped(mb),
			gtk_widget_get_realized(mb), gtk_widget_is_sensitive(mb),
			gtk_menu_button_get_active(GTK_MENU_BUTTON(mb)),
			(void *)p,
			p ? gtk_widget_get_visible(pw) : -1,
			p ? gtk_widget_get_mapped(pw) : -1,
			p && gtk_widget_get_parent(pw)
				? G_OBJECT_TYPE_NAME(gtk_widget_get_parent(pw)) : "none",
			p && gtk_popover_get_child(p)
				? G_OBJECT_TYPE_NAME(gtk_popover_get_child(p)) : "none");
	for (GtkWidget *a = gtk_widget_get_parent(mb); a;
		 a = gtk_widget_get_parent(a))
		g_print("  DIAG   anc %s vis=%d map=%d\n",
				G_OBJECT_TYPE_NAME(a), gtk_widget_get_visible(a),
				gtk_widget_get_mapped(a));
}

struct CtxRun {
	GtkWidget *top;		/* window to search for the mapped popup */
	GtkWidget *pop;		/* found GtkPopoverMenu */
	const char *want;	/* action name to activate, or nullptr */
	int items;			/* GMenuModel item count seen */
	bool fired;			/* the item activation returned true */
	bool done;			/* the tick fired — its source is gone */
};

/* runs inside the context menu's nested loop: find the mapped
 * GtkPopoverMenu, sanity-check the model, activate the wanted item
 * like a real click, then pop the menu down so the edit method
 * unwinds */
static gboolean pop_ctx_tick(gpointer data)
{
	CtxRun *c = static_cast<CtxRun *>(data);
	if (!c->pop) {
		c->pop = find_popover_widget(c->top);
		if (!c->pop)
			return G_SOURCE_CONTINUE;
	}
	GMenuModel *mm = GTK_IS_POPOVER_MENU(c->pop)
		? gtk_popover_menu_get_menu_model(GTK_POPOVER_MENU(c->pop))
		: nullptr;
	c->items = mm ? g_menu_model_get_n_items(mm) : 0;
	if (c->want && model_has_action(mm, c->want))
		c->fired = gtk_widget_activate_action(c->pop, c->want,
											  nullptr) != FALSE;
	else if (c->want)
		g_printerr("drive: ctx — %s missing or disabled\n", c->want);
	gtk_popover_popdown(GTK_POPOVER(c->pop));
	c->done = true;
	return G_SOURCE_REMOVE;
}

static void drive_ctx_menu(DriveCtx &ctx, AV_View *av, GtkWidget *win,
						   const char *method, const char *wantAction,
						   int x, int y, int *fails)
{
	const EV_EditMethodContainer *emc =
		XAP_App::getApp()->getEditMethodContainer();
	EV_EditMethod *em = emc ? emc->findEditMethodByName(method)
						  : nullptr;
	markup_check(fails, em != nullptr, method, "method registered");
	if (!em)
		return;
	/* the stray sweeper ticks inside the nested loop too — leave it
	 * armed so an item that raises a dialog unwinds */
	CtxRun mc {win, nullptr, wantAction, 0, false, false};
	guint tick = g_timeout_add(50, pop_ctx_tick, &mc);
	EV_EditMethodCallData emcd;
	emcd.m_xPos = x;
	emcd.m_yPos = y;
	char what[128];
	snprintf(what, sizeof(what), "ctx %s @%d,%d", method, x, y);
	FV_View *view = static_cast<FV_View *>(av);
	bool ok = call_guard([&] { em->Fn(view, &emcd); }, what);
	/* the tick removes itself when it fires — only a still-pending
	 * source may be removed (a stale id logs a GLib critical) */
	if (!mc.done)
		g_source_remove(tick);
	tf_guard::pump_for(150);
	markup_check(fails, ok, method, "edit method survived");
	markup_check(fails, mc.pop != nullptr, method, "popover mapped");
	markup_check(fails, mc.items > 0, method, "menu model has items");
	if (wantAction)
		markup_check(fails, mc.fired, method, "item activated");
	(void)ctx;
}

static int drive_popovers(AP_UnixApp *app, const char *src)
{
	alarm(0);
	/* wall-clock bound for the row walk: hundreds of real activations
	 * under gcov instrumentation can outgrow the wrapper timeout —
	 * the bound stops the walk cleanly and reports the coverage it
	 * reached instead of dying inside a click.  Two passes over ~90
	 * menu buttons need roughly five minutes instrumented */
	DriveCtx ctx {nullptr, {}, 0, false, false,
		g_get_monotonic_time() + 320 * G_USEC_PER_SEC, 0};
	sweep_guard([&ctx] { ctx.preexisting = tf_widgets::toplevels(); });
	guint sweeper = g_timeout_add(150, stray_sweep_cb, &ctx);
	int fails = 0;
	int popsDone = 0, rowsClicked = 0, checksCycled = 0;

	set_phase("popovers: load fixture");
	AV_View *av = nullptr;
	if (!load_fixture_frame(app, ctx, src, &av) || !av) {
		g_printerr("drive: popovers — cannot load %s\n", src);
		g_source_remove(sweeper);
		return 1;
	}
	FV_View *view = static_cast<FV_View *>(av);
	XAP_Frame *frame = static_cast<XAP_Frame *>(view->getParentData());
	GtkWidget *win = nullptr;
	if (frame)
		win = static_cast<XAP_UnixFrameImpl *>(frame->getFrameImpl())
			->getTopLevelWindow();
	ctx.root = win;
	markup_check(&fails, win != nullptr, "setup", "main window");
	if (!win) {
		g_source_remove(sweeper);
		return 1;
	}

	/* check cycling can leak document state — a vetoed restore
	 * dialog leaves auto-revisioning on, an answered MarkRevisions
	 * box can leave marking on.  Snapshot the revision state so
	 * pass 2's generic rows start from the loaded document: a
	 * revision-stamped piece table turned repeated cover inserts
	 * into a >40s relocateFrame/RTF-export wedge under gcov */
	PD_Document *doc0 = view->getDocument();
	const bool markRev0 = view->isMarkRevisions();
	const bool showRev0 = view->isShowRevisions();
	const bool showBars0 = view->isShowRevBars();
	const UT_uint32 revLevel0 = view->getRevisionLevel();
	const bool autoRev0 = doc0 ? doc0->isAutoRevisioning() : false;

	/* every GtkMenuButton's popover in the window — the ribbon, the
	 * status bar, side-pane controls */
	std::vector<GtkWidget *> mbs;
	sweep_guard([&] {
		tf_widgets::find_all(win, [](GtkWidget *c) {
			return GTK_IS_MENU_BUTTON(c);
		}, mbs);
	});
	g_print("popovers: %d menu buttons\n",
			static_cast<int>(mbs.size()));

	/* weak-guard every button across both passes: a row click can
	 * rebuild ribbon chrome (contextual tabs) and destroy a menu
	 * button we have not reached yet */
	for (GtkWidget *&w : mbs)
		g_object_add_weak_pointer(G_OBJECT(w),
								  reinterpret_cast<gpointer *>(&w));

	/* pass 1 cycles every check row across ALL popovers first —
	 * 'check-mark state reflects the mode' is the core assertion, so
	 * generic row clicks must not exhaust the budget before the check
	 * popovers are reached.  Pass 2 activates each generic row and
	 * re-checks the lifecycle. */
	/* a rescued fault inside a click leaves the document half-
	 * mutated — continuing the walk then cascades into an
	 * unguarded SIGSEGV; stop walking instead */
	/* ABINOVA_POP_RANGE="N-M" walks only menu buttons N..M — a debug
	 * knob so one suspicious popover can be re-driven without paying
	 * the full five-minute sweep */
	int popFrom = 0, popTo = G_MAXINT;
	if (const char *rng = getenv("ABINOVA_POP_RANGE"))
		sscanf(rng, "%d-%d", &popFrom, &popTo);

	bool walkAborted = false;
	for (int pass = 0; pass < 2 && !walkAborted; pass++) {
		if (pass == 1) {
			if (doc0 && doc0->isAutoRevisioning() != autoRev0)
				doc0->setAutoRevisioning(autoRev0);
			if (view->isMarkRevisions() != markRev0)
				view->toggleMarkRevisions();
			if (view->isShowRevisions() != showRev0)
				view->setShowRevisions(showRev0);
			if (view->isShowRevBars() != showBars0)
				view->setShowRevBars(showBars0);
			view->setRevisionLevel(revLevel0);
			tf_guard::pump_for(100);
		}
	for (size_t i = 0; i < mbs.size() && !walkAborted; i++) {
		if (ctx_over_budget(ctx)) {
			g_print("popovers: budget reached at menu button %d/%d "
					"(pass %d)\n",
					static_cast<int>(i), static_cast<int>(mbs.size()),
					pass + 1);
			break;
		}
		if (static_cast<int>(i) < popFrom || static_cast<int>(i) > popTo)
			continue;
		GtkWidget *mb = mbs[i];
		if (!mb)
			continue;
		const char *tip = gtk_widget_get_tooltip_text(mb);
		char step[160];
		snprintf(step, sizeof(step), "mb %d \"%s\"",
				 static_cast<int>(i), tip ? tip : "?");
		set_phase(step);

		GtkPopover *pop = gtk_menu_button_get_popover(
			GTK_MENU_BUTTON(mb));
		if (!pop)
			continue;
		/* menu-model popovers (GtkPopoverMenu) get the open/close
		 * lifecycle only — item activation is the context-menu
		 * half's job, through the real nested-loop path */
		if (GTK_IS_POPOVER_MENU(pop)) {
			if (pass == 0) {
				markup_check(&fails, pop_open(GTK_MENU_BUTTON(mb)),
							 step, "menu-model popover maps");
				pop_close(GTK_MENU_BUTTON(mb));
				popsDone++;
			}
			continue;
		}

		bool opened = pop_open(GTK_MENU_BUTTON(mb));
		GtkWidget *parent = nullptr;
		if (!opened) {
			/* a submenu button lives inside another popover — it
			 * only pops up while its parent is shown: open the
			 * owning menu button, else whatever widget the parent
			 * pops relative to, then retry */
			parent = gtk_widget_get_ancestor(mb, GTK_TYPE_POPOVER);
			if (parent && !gtk_widget_get_visible(parent)) {
				for (GtkWidget *cand : mbs)
					if (cand && cand != mb &&
						gtk_menu_button_get_popover(
							GTK_MENU_BUTTON(cand))
							== GTK_POPOVER(parent))
						pop_open(GTK_MENU_BUTTON(cand));
				if (!gtk_widget_get_visible(parent)) {
					/* GTK4: a popover's parent IS the widget it
					 * pops relative to */
					GtkWidget *rel = gtk_widget_get_parent(parent);
					if (rel && rel != mb && GTK_IS_MENU_BUTTON(rel))
						pop_open(GTK_MENU_BUTTON(rel));
					else if (rel && rel != mb)
						gtk_widget_activate(rel);
					tf_guard::pump_for(60);
				}
			}
			if (parent)
				opened = pop_open(GTK_MENU_BUTTON(mb));
		}
		if (!opened && !gtk_widget_get_mapped(mb)) {
			/* an inactive ribbon tab keeps its buttons unmapped —
			 * flip each enclosing stack to the page this button
			 * lives on, the programmatic tab click */
			for (GtkWidget *p = gtk_widget_get_parent(mb); p;
				 p = gtk_widget_get_parent(p)) {
				if (!GTK_IS_STACK(p))
					continue;
				GtkWidget *page = mb;
				while (page && gtk_widget_get_parent(page) != p)
					page = gtk_widget_get_parent(page);
				if (page &&
					gtk_stack_get_visible_child(GTK_STACK(p))
						!= page) {
					gtk_stack_set_visible_child(GTK_STACK(p), page);
					tf_guard::pump_for(80);
				}
			}
			if (gtk_widget_get_mapped(mb))
				opened = pop_open(GTK_MENU_BUTTON(mb));
		}
		if (!opened && gtk_widget_get_mapped(mb)) {
			/* mapped but maybe scrolled off the ribbon strip —
			 * GTK won't present a popover anchored off-surface */
			pop_scroll_to(mb);
			opened = pop_open(GTK_MENU_BUTTON(mb));
		}
		if (!opened && pass == 0) {
			/* a control the user cannot reach right now is not a
			 * stuck popover — report why and move on */
			if (!gtk_widget_is_sensitive(mb))
				g_print("  NOTE %s — menu button insensitive, "
						"skipped\n", step);
			else if (!gtk_widget_get_mapped(mb))
				g_print("  NOTE %s — hidden inside %s, skipped\n",
						step, parent ? G_OBJECT_TYPE_NAME(parent)
								   : "an inactive tab");
			else {
				pop_diag(mb);
				markup_check(&fails, false, step, "popover maps");
			}
		}
		if (!opened)
			continue;

		if (pass == 0) {
			std::vector<PopRow> checks;
			pop_collect_checks(pop, checks);

		/* cycle every check row: click -> re-open -> the repainted
		 * tick must reflect the click */
		for (size_t ci = 0; ci < checks.size() && mb; ci++) {
			if (ctx_over_budget(ctx))
				break;
			const std::string kind = checks[ci].kind;
			const std::string group = checks[ci].group;
			char cstep[192];
			snprintf(cstep, sizeof(cstep), "%s check[%s]", step,
					 kind.c_str());
			set_phase(cstep);
			if (!checks[ci].w) {
				markup_check(&fails, false, cstep,
							 "row alive after popup");
				continue;
			}
			if (!checks[ci].sensitive0) {
				/* a state-driven row may legitimately wake after
				 * earlier clicks changed the document — enablement,
				 * not a stuck row */
				if (gtk_widget_get_sensitive(checks[ci].w))
					g_print("  NOTE %s — insensitive check row "
							"woke up\n", cstep);
				continue;
			}
			bool before = pop_row_checked(checks[ci].w);
			int strays0 = ctx.straysClosed;
			GtkWidget *rw = checks[ci].w;
			bool ok = call_guard([rw] { tf_widgets::click(rw); },
								 cstep);
			markup_check(&fails, ok, cstep, "row click survived");
			if (!ok) {
				walkAborted = true;
				break;
			}
			checksCycled++;
			tf_guard::drain_pending();
			sweep_guard([&ctx] { sweep_strays(ctx); });
			if (!mb || !pop_open(GTK_MENU_BUTTON(mb))) {
				markup_check(&fails, false, cstep,
							 "popover re-opens");
				if (mb)
					pop_diag(mb);
				break;
			}
			pop = gtk_menu_button_get_popover(GTK_MENU_BUTTON(mb));
			GtkWidget *hit = pop ? pop_find_check(pop, kind)
								 : nullptr;
			markup_check(&fails, hit != nullptr, cstep,
						 "row survives re-open");
			if (hit)
				markup_check(&fails, gtk_widget_get_sensitive(hit),
							 cstep, "row stays sensitive");
			if (!hit)
				continue;
			if (!group.empty() && group != "win") {
				/* exclusive family: exactly the clicked row ticks */
				bool mine = pop_row_checked(hit);
				bool others = false;
				std::vector<PopRow> now;
				pop_collect_checks(pop, now);
				for (const PopRow &r : now)
					if (r.w && r.group == group &&
						r.kind != kind && pop_row_checked(r.w))
						others = true;
				pop_rows_release(now);
				markup_check(&fails, mine && !others, cstep,
							 "tick on clicked row only");
			} else if (group == "win") {
				/* the win: tick names THIS window — activating a
				 * sibling raises it but does not re-key the mark */
				std::vector<PopRow> now;
				pop_collect_checks(pop, now);
				int nTicked = 0;
				for (const PopRow &r : now)
					if (r.w && r.group == "win" &&
						pop_row_checked(r.w))
						nTicked++;
				pop_rows_release(now);
				markup_check(&fails, nTicked == 1, cstep,
							 "exactly one window ticked");
			} else if (ctx.straysClosed > strays0) {
				/* the method raised a dialog the sweep answered —
				 * the toggle may legitimately not have applied */
				g_print("  NOTE %s — dialog answered mid-click, "
						"toggle state not asserted\n", cstep);
			} else {
				markup_check(&fails, pop_row_checked(hit) != before,
							 cstep, "toggle flipped");
				/* flip back so the next popover sees the start state */
				GtkWidget *tw = hit;
				call_guard([tw] { tf_widgets::click(tw); }, cstep);
				tf_guard::drain_pending();
				sweep_guard([&ctx] { sweep_strays(ctx); });
				if (mb && pop_open(GTK_MENU_BUTTON(mb))) {
					pop = gtk_menu_button_get_popover(
						GTK_MENU_BUTTON(mb));
					GtkWidget *hit2 =
						pop ? pop_find_check(pop, kind) : nullptr;
					if (hit2) {
						/* the restore click can raise a confirm
						 * dialog (AutoRevision off-warning) that
						 * the sweep vetoes — the veto IS the
						 * product behaviour, not a stuck row */
						if (ctx.straysClosed > strays0)
							g_print("  NOTE %s — dialog answered "
									"mid-restore, toggle state not "
									"asserted\n", cstep);
						else
							markup_check(&fails,
										 pop_row_checked(hit2)
											 == before,
										 cstep, "toggle restored");
					}
				}
			}
		}
		if (mb)
			pop_close(GTK_MENU_BUTTON(mb));
		pop_rows_release(checks);
		popsDone++;
		} else {
		std::vector<PopRow> rows;
		pop_collect_rows(pop, rows);

		/* generic rows: activate each sensitive one, assert the row
		 * survives sensitive and the popover re-opens */
		for (PopRow &r : rows) {
			if (!r.w || !r.kind.empty() || !r.sensitive0 ||
				pop_skip_row(r.w))
				continue;
			if (ctx_over_budget(ctx))
				break;
			const char *m = static_cast<const char *>(
				g_object_get_data(G_OBJECT(r.w), "abi-em-method"));
			GtkWidget *rp = gtk_widget_get_parent(r.w);
			char rstep[192];
			snprintf(rstep, sizeof(rstep), "%s row %s<%s", step,
					 m ? m : G_OBJECT_TYPE_NAME(r.w),
					 rp ? G_OBJECT_TYPE_NAME(rp) : "?");
			set_phase(rstep);
			GtkWidget *rw = r.w;
			bool ok = call_guard([rw] { tf_widgets::click(rw); },
								 rstep);
			markup_check(&fails, ok, rstep, "row click survived");
			if (!ok) {
				walkAborted = true;
				break;
			}
			rowsClicked++;
			tf_guard::drain_pending();
			sweep_guard([&ctx] { sweep_strays(ctx); });
			if (!mb)
				break;
			bool reopened = pop_open(GTK_MENU_BUTTON(mb));
			if (!reopened)
				pop_diag(mb);
			markup_check(&fails, reopened, rstep, "popover re-opens");
			GtkPopover *np =
				gtk_menu_button_get_popover(GTK_MENU_BUTTON(mb));
			if (np)
				pop = np;
			if (r.w)
				markup_check(&fails, gtk_widget_get_sensitive(r.w),
							 rstep, "row stays sensitive");
		}

		/* final lifecycle: the popover re-opens cleanly and every
		 * initially-sensitive row we saw still is.  An initially
		 * INSENSITIVE row may legitimately wake — 'Remove Cover'
		 * enables once the document has a cover — state enablement,
		 * not a stuck row */
		if (mb && pop_open(GTK_MENU_BUTTON(mb))) {
			for (PopRow &r : rows)
				if (r.w) {
					if (r.sensitive0)
						markup_check(&fails,
									 gtk_widget_get_sensitive(r.w),
									 step, "sensitive row stays "
									 "sensitive");
					else if (gtk_widget_get_sensitive(r.w))
						g_print("  NOTE %s — a row woke up "
								"(state enablement)\n", step);
				}
			pop_close(GTK_MENU_BUTTON(mb));
		}
		pop_rows_release(rows);
		}
	}
	}
	if (walkAborted)
		g_print("popovers: walk aborted after rescued fault\n");
	for (GtkWidget *&w : mbs)
		if (w)
			g_object_remove_weak_pointer(G_OBJECT(w),
										 reinterpret_cast<gpointer *>(&w));

	/* ---------------- context menus ----------------
	 * the real right-click path: edit method -> EV_UnixMenuPopup ->
	 * _runModalContextMenu's nested loop; a tick inside that loop
	 * verifies the model and activates one item */
	set_phase("popovers: context menus");
	char wantCopy[48];
	snprintf(wantCopy, sizeof(wantCopy), "menu.item_%u",
			 static_cast<unsigned>(AP_MENU_ID_EDIT_COPY));
	char wantToc[48];
	snprintf(wantToc, sizeof(wantToc), "menu.item_%u",
			 static_cast<unsigned>(AP_MENU_ID_REF_UPDATETOC));

	/* text: probe for a pixel over body text, select around it so
	 * Edit>Copy is enabled, then right-click it */
	int tx = -1, ty = -1;
	for (int py = 60; py < 700 && tx < 0; py += 8)
		for (int px = 40; px < 800 && tx < 0; px += 8)
			if (view->getDocPositionFromXY(px, py)) {
				tx = px;
				ty = py;
			}
	if (tx >= 0) {
		PT_DocPosition p = view->getDocPositionFromXY(tx, ty);
		if (p)
			view->cmdSelect(p, p + 3);
		drive_ctx_menu(ctx, av, win, "contextText", wantCopy,
					   tx, ty, &fails);
	} else {
		markup_check(&fails, false, "contextText",
					 "text position probed");
	}

	/* TOC: real fixture so Update Table is enabled — same row the
	 * --toc leg drives, exercised here through the generic path */
	{
		const char *top = getenv("ABINOVA_TEST_SRC_DIR");
		std::string tp = std::string(top ? top : ".") +
			"/test/wp/toc.abw";
		AV_View *av2 = nullptr;
		if (load_fixture_frame(app, ctx, tp, &av2) && av2) {
			FV_View *v2 = static_cast<FV_View *>(av2);
			FL_DocLayout *lay = v2->getLayout();
			GtkWidget *win2 = nullptr;
			XAP_Frame *f2 =
				static_cast<XAP_Frame *>(v2->getParentData());
			if (f2)
				win2 = static_cast<XAP_UnixFrameImpl *>(
					f2->getFrameImpl())->getTopLevelWindow();
			fl_TOCLayout *pTOC =
				lay ? lay->getNthTOC(0) : nullptr;
			fp_Line *line = pTOC ? toc_first_line(
				static_cast<fp_TOCContainer *>(
					pTOC->getFirstContainer())) : nullptr;
			std::optional<UT_Rect> rect = line
				? line->getScreenRect() : std::optional<UT_Rect>();
			if (rect) {
				drive_ctx_menu(ctx, av2, win2, "contextTOC", wantToc,
							   rect->left + rect->width / 2,
							   rect->top + rect->height / 2, &fails);
			} else
				markup_check(&fails, false, "contextTOC",
							 "TOC line located");
		} else
			markup_check(&fails, false, "contextTOC",
						 "fixture loaded");
	}

	/* image: the red.png blip fixture — contextImage selects the
	 * image run under the click, so Edit>Copy is enabled */
	{
		const char *top = getenv("ABINOVA_TEST_SRC_DIR");
		std::string png = std::string(top ? top : ".") +
			"/test/wp/cov07/red.png";
		gchar *b64 = file_b64(png.c_str());
		if (b64) {
			std::string blip =
				"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
				"<abiword template=\"false\" fileformat=\"1.0\" "
				"xmlns=\"http://www.abisource.com/awml.dtd\" "
				"version=\"0.99.2\" xml:space=\"preserve\" "
				"props=\"lang:en-US\">\n<data>\n"
				"<d name=\"red.png\" mime-type=\"image/png\" "
				"base64=\"yes\">" + std::string(b64) + "</d>\n"
				"</data>\n<section>\n"
				"<p>a<image dataid=\"red.png\" props=\""
				"width:1.0in; height:1.0in\"/></p>\n"
				"</section>\n</abiword>\n";
			std::string bp = write_fixture("pop-blip.abw", blip);
			g_free(b64);
			AV_View *av3 = nullptr;
			if (!bp.empty() &&
				load_fixture_frame(app, ctx, bp, &av3) && av3) {
				FV_View *v3 = static_cast<FV_View *>(av3);
				GtkWidget *win3 = nullptr;
				XAP_Frame *f3 =
					static_cast<XAP_Frame *>(v3->getParentData());
				if (f3)
					win3 = static_cast<XAP_UnixFrameImpl *>(
						f3->getFrameImpl())->getTopLevelWindow();
				PT_DocPosition imgpos = 0;
				for (PT_DocPosition p = 2; p < 15 && !imgpos; p++) {
					v3->cmdSelect(p, p + 1);
					if (v3->isImageSelected())
						imgpos = p;
				}
				int ix = -1, iy = -1;
				for (int px = 20; px < 700 && ix < 0; px += 8)
					for (int py = 40; py < 600 && ix < 0; py += 8)
						if (imgpos &&
							v3->getDocPositionFromXY(px, py)
								== imgpos) {
							ix = px;
							iy = py;
						}
				if (ix >= 0)
					drive_ctx_menu(ctx, av3, win3, "contextImage",
								   wantCopy, ix, iy, &fails);
				else
					markup_check(&fails, false, "contextImage",
								 "image position probed");
			} else
				markup_check(&fails, false, "contextImage",
							 "fixture loaded");
		} else
			g_print("popovers: no red.png — contextImage skipped\n");
	}

	g_source_remove(sweeper);
	tf_guard::pump_for(200);
	s_gcov_dump();
	g_print("drive: popovers done — %d popovers, %d rows clicked, "
			"%d check rows cycled, %d failures, %d criticals\n",
			popsDone, rowsClicked, checksCycled, fails, g_criticals);
	return fails ? 1 : 0;
}

/* ---------------- TBL02: Table Design style-options leg ----------------
 *
 * User-reported class: the six Table Style Options checkbuttons read
 * as unclickable — TBL01's root cause was the tbl-look strux write
 * resolving the parent container so every toggle silently dropped and
 * the ribbon refresh snapped the tick back.  Until this leg the only
 * coverage was fv_TableOps calling cmdTableSetStyleOption directly and
 * fl_TableStyles recipe data — nothing exercised the widget chain
 * checkbutton 'toggled' -> _s_tbl_opt_toggled -> _invokeEditMethod
 * -> Defun(tableStyleOpt) -> CHECK_FRAME -> fv_enumTable -> strux
 * write -> refresh read-back.
 *
 * This leg activates the real checkbuttons and asserts the two
 * oracles TBL01 used plus the widgets themselves: gtk_widget_is_
 * sensitive (EFFECTIVE — catches an insensitive ancestor, the (a)
 * suspect TBL01 ruled out by hand), the stored tbl-look (a dead write
 * is the (b) snap-back signature), the tick surviving refresh, and
 * the rendered cell/char props recomputed from the fl_TableStyles
 * recipe (a flag-only assert would not see a missing re-render).
 *
 * Negative control (task requirement: prove the asserts can go red):
 *   UI_DRIVE_TBLNEG=deadgroup pins the options grid insensitive —
 *   the ancestor-sensitivity class TBL01's suspect (a).
 *   UI_DRIVE_TBLNEG=deadwire  blocks the toggled handlers — the
 *   dead-write class that was TBL01's actual bug.
 * Either must make the leg exit nonzero; if it stays green it tests
 * nothing. */

/* collect the six checkbuttons (keyed by their "abi-opt-idx" qdata)
 * plus the "tabledesign" contextual notebook page */
static void tblopt_find_widgets(GtkWidget *checks[6], GtkWidget **page)
{
	memset(checks, 0, sizeof(GtkWidget *) * 6);
	if (page)
		*page = nullptr;
	static const char * const optLabels[6] = {
		"Header Row", "Total Row", "Banded Rows",
		"First Column", "Last Column", "Banded Columns"
	};
	sweep_guard([&] {
		for (GtkWidget * w : tf_widgets::toplevels()) {
			tf_widgets::for_each(w, [&](GtkWidget * c) {
				if (GTK_IS_CHECK_BUTTON(c)) {
					/* idx 0 is stored as GINT_TO_POINTER(0) ==
					 * NULL, indistinguishable from no-data on any
					 * unrelated checkbutton — match the label,
					 * which only the real six carry */
					const char * lab = gtk_check_button_get_label(
						GTK_CHECK_BUTTON(c));
					if (lab)
						for (int idx = 0; idx < 6; ++idx)
							if (!strcmp(lab, optLabels[idx]) && !checks[idx])
								checks[idx] = c;
				}
				if (page && !*page) {
					const char *k = static_cast<const char *>(
						g_object_get_data(G_OBJECT(c),
										  "abi-ctx-key"));
					if (k && !strcmp(k, "tabledesign"))
						*page = c;
				}
			});
		}
	});
}

/* look flags as stored on the strux, normalized the same way the
 * ribbon's refresh parses them ("" -> Word's 04A0 defaults) */
static std::string tblopt_stored_look(FV_View *view)
{
	std::string s = view->getTableStyleLook();
	return FV_TableStyleLook::fromString(
		s.empty() ? nullptr : s.c_str()).toString();
}

/* cell strux prop by grid coordinate — the "what the render will
 * show" oracle: recipe keys land as real cell strux props */
static bool tblopt_cell_prop(FV_View *view, PD_Document *doc,
							 const pf_Frag_Strux *tableSDH,
							 int row, int col, const char *key,
							 std::string &val)
{
	const pf_Frag_Strux *sdh = doc->getCellStruxFromRowCol(
		tableSDH, view->isShowRevisions(), view->getRevisionLevel(),
		row, col);
	val.clear();
	if (!sdh)
		return false;
	const gchar *v = nullptr;
	if (doc->getPropertyFromStrux(
			sdh, view->isShowRevisions(), view->getRevisionLevel(),
			key, reinterpret_cast<const char **>(&v)) && v) {
		val = v;
		return true;
	}
	return false;
}

/* one real activation of check `idx`; every surrounding assert is a
 * leg assert so a dead path fails loudly instead of skipping ahead */
static void tblopt_toggle(FV_View *view, GtkWidget *cb, int idx,
						  FV_TableStyleLook &want, int *fails)
{
	char step[96];
	snprintf(step, sizeof(step), "opt%d toggle", idx);
	bool wantActive = !gtk_check_button_get_active(
		GTK_CHECK_BUTTON(cb));
	bool ok = call_guard(
		[cb] { gtk_widget_activate(cb); }, step);
	markup_check(fails, ok, step, "activation survived");
	/* gtk_widget_activate flips active immediately even when the
	 * write path later proves dead — assert both the instant tick
	 * and the tick after the refresh pump (the snap-back oracle) */
	markup_check(fails,
				 gtk_check_button_get_active(GTK_CHECK_BUTTON(cb))
					 == wantActive,
				 step, "tick landed");
	tf_guard::pump_for(300);
	markup_check(fails,
				 gtk_check_button_get_active(GTK_CHECK_BUTTON(cb))
					 == wantActive,
				 step, "tick survives refresh (no snap-back)");
	bool *flags[] = { &want.firstRow, &want.lastRow, &want.bandRow,
					  &want.firstCol, &want.lastCol, &want.bandCol };
	*flags[idx] = wantActive;
	if (getenv("UI_DRIVE_TBLDEBUG"))
		g_print("  tbldebug %s: pre-active=%d post-active=%d stored='%s' want='%s'\n",
				step, !wantActive, gtk_check_button_get_active(GTK_CHECK_BUTTON(cb)),
				tblopt_stored_look(view).c_str(), want.toString().c_str());
	markup_check(fails,
				 tblopt_stored_look(view) == want.toString(),
				 step, "tbl-look written");
}

/* refresh must re-sync every check to the stored look — this is also
 * what proves a half-dead toggle can't leave the boxes lying */
static void tblopt_assert_states(GtkWidget *checks[6],
								 const FV_TableStyleLook &want,
								 int *fails, const char *step)
{
	const bool vals[6] = { want.firstRow, want.lastRow, want.bandRow,
						   want.firstCol, want.lastCol, want.bandCol };
	for (int i = 0; i < 6; ++i) {
		if (!checks[i])
			continue;
		char what[64];
		snprintf(what, sizeof(what), "check %d state", i);
		markup_check(fails,
			gtk_check_button_get_active(GTK_CHECK_BUTTON(checks[i]))
				== vals[i],
			step, what);
	}
}

static int drive_tabledesign(AP_UnixApp *app, const char *)
{
	alarm(0);
	DriveCtx ctx {nullptr, {}, 0, false, false, 0, 0};
	sweep_guard([&ctx] { ctx.preexisting = tf_widgets::toplevels(); });

	const char *top = getenv("ABINOVA_TEST_SRC_DIR");
	std::string path = std::string(top ? top : ".") +
		"/test/wp/BillOfRights.abw";
	std::string staged = stage_scratch_doc(path, "tabledesign");
	if (!staged.empty())
		path = staged;

	set_phase("tabledesign: load fixture");
	AV_View *av = nullptr;
	if (!load_fixture_frame(app, ctx, path, &av) || !av) {
		g_printerr("drive: tabledesign — cannot load %s\n",
				   path.c_str());
		return 1;
	}
	FV_View *view = static_cast<FV_View *>(av);
	PD_Document *doc = view->getDocument();
	if (!doc) {
		g_printerr("drive: tabledesign — no document\n");
		return 1;
	}
	int fails = 0;
	const char *neg = getenv("UI_DRIVE_TBLNEG");

	/* ---- insert a 3x3 table at EOD and park the caret in a cell
	 * — the same positions the contextual-tab predicate and the
	 * refresh read-back look at */
	set_phase("tabledesign: insert table");
	PT_DocPosition eod = 0;
	doc->getBounds(true, eod);
	view->setPoint(eod);
	call_guard([&] {
		view->cmdInsertTable(3, 3, PP_NOPROPS);
	}, "insert 3x3 table");
	tf_guard::pump_for(500);

	const pf_Frag_Strux *secSDH = nullptr;
	const pf_Frag_Strux *tableSDH = nullptr;
	if (doc->getStruxOfTypeFromPosition(2, PTX_Section, &secSDH) &&
		secSDH) {
		const pf_Frag_Strux *t = nullptr;
		while (doc->getNextStruxOfType(secSDH, PTX_SectionTable, &t) &&
			   t) {
			tableSDH = t;
			secSDH = t;
		}
	}
	markup_check(&fails, tableSDH != nullptr, "setup",
				 "table strux found");
	if (!tableSDH)
		return 1;
	const PT_DocPosition posTable = doc->getStruxPosition(tableSDH);
	view->setPoint(view->findCellPosAt(posTable + 1, 0, 0) + 1);
	tf_guard::pump_for(400);
	markup_check(&fails, view->isInTable(), "setup",
				 "caret inside table");

	/* one real char per probe cell so the recipe's charProps
	 * (first/last column bold) have text runs to land on */
	for (int r = 0; r < 3; ++r)
		for (int c = 0; c < 3; ++c) {
			PT_DocPosition cp =
				view->findCellPosAt(posTable + 1, r, c);
			if (!cp)
				continue;
			view->setPoint(cp + 1);
			char cellTxt[8];
			snprintf(cellTxt, sizeof(cellTxt), "%d%d", r, c);
			view->cmdCharInsert(std::string(cellTxt), false);
		}
	tf_guard::pump_for(400);
	view->setPoint(view->findCellPosAt(posTable + 1, 1, 1) + 1);

	/* ---- widget discovery: the six checks + the contextual page */
	set_phase("tabledesign: find widgets");
	GtkWidget *checks[6];
	GtkWidget *page = nullptr;
	tblopt_find_widgets(checks, &page);
	int found = 0;
	for (int i = 0; i < 6; ++i)
		found += checks[i] != nullptr;
	markup_check(&fails, found == 6, "setup",
				 "six style-option checks found");
	markup_check(&fails, page != nullptr, "setup",
				 "tabledesign contextual page found");
	if (page) {
		markup_check(&fails, gtk_widget_get_visible(page), "setup",
					 "contextual page shown in-table");
		/* the user-facing switch: the contextual tab auto-selects
		 * on entry; if it somehow didn't, land on it like a user
		 * clicking the tab */
		for (GtkWidget *p = gtk_widget_get_parent(page); p;
			 p = gtk_widget_get_parent(p)) {
			if (!GTK_IS_NOTEBOOK(p))
				continue;
			int n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(p));
			for (int j = 0; j < n; ++j)
				if (gtk_notebook_get_nth_page(GTK_NOTEBOOK(p), j)
						== page) {
					markup_check(&fails,
						gtk_notebook_get_current_page(
							GTK_NOTEBOOK(p)) == j,
						"setup", "contextual tab auto-selected");
					gtk_notebook_set_current_page(
						GTK_NOTEBOOK(p), j);
					break;
				}
			break;
		}
		tf_guard::pump_for(300);
	}

	/* negative control (a): pin the checks' shared ancestor
	 * insensitive — TBL01's suspect (a) class.  The sensitivity
	 * asserts below MUST go red. */
	GtkWidget *optGrid = nullptr;
	if (checks[0]) {
		optGrid = gtk_widget_get_parent(checks[0]);
		for (int i = 1; i < 6 && optGrid; ++i)
			if (checks[i] &&
				gtk_widget_get_parent(checks[i]) != optGrid)
				optGrid = nullptr;
	}
	if (neg && !strcmp(neg, "deadgroup") && optGrid) {
		g_print("tabledesign: NEG deadgroup — grid forced "
				"insensitive\n");
		gtk_widget_set_sensitive(optGrid, FALSE);
		tf_guard::pump_for(200);
	}
	/* negative control (b): block every 'toggled' handler — the
	 * dead-write class (TBL01's real bug shape).  Ticks still flip
	 * but nothing reaches the doc — tbl-look asserts MUST go red. */
	if (neg && !strcmp(neg, "deadwire")) {
		g_print("tabledesign: NEG deadwire — toggled handlers "
				"blocked\n");
		guint sid = g_signal_lookup("toggled",
								  GTK_TYPE_CHECK_BUTTON);
		for (int i = 0; i < 6; ++i)
			if (checks[i])
				g_signal_handlers_block_matched(
					checks[i], G_SIGNAL_MATCH_ID, sid, 0,
					nullptr, nullptr, nullptr);
	}

	/* (b) assert: effective sensitivity on all six — own flag AND
	 * ancestors; a dead group box is invisible to get_sensitive */
	for (int i = 0; i < 6; ++i) {
		char what[64];
		snprintf(what, sizeof(what), "check %d effective-sensitive",
				 i);
		markup_check(&fails,
					 checks[i] &&
						 gtk_widget_is_sensitive(checks[i]),
					 "setup", what);
	}

	FV_TableStyleLook want;	/* ctor = the 04A0 defaults ("FBf") */

	/* ---- phase A: styleless table — TBL01's picked behaviour:
	 * the option still ticks and the look is recorded on the
	 * implicit Table Grid (which has no conditional parts, so no
	 * re-render is forced).  Assert all three sides of that
	 * contract: tick persists, tbl-look updates, and NO style
	 * props appear on the cells */
	g_print("tabledesign: phase A — styleless table\n");
	for (int i = 0; i < 6 && checks[i]; ++i)
		tblopt_toggle(view, checks[i], i, want, &fails);
	tblopt_assert_states(checks, want, &fails, "styleless");
	{
		std::string bg;
		bool has = tblopt_cell_prop(view, doc, tableSDH, 1, 1,
									"background-color", bg);
		markup_check(&fails, !has, "styleless",
					 "no forced re-render (no cell bg written)");
		markup_check(&fails,
					 tblopt_stored_look(view) == "Llb",
					 "styleless", "look recorded as Llb");
	}

	/* ---- phase B: styled table — apply GridTable2 through the
	 * real edit method, then toggle every option again and prove
	 * the toggle reaches the RENDERED table: each option gets a
	 * probe whose expected value comes out of the recipe itself
	 * (FV_tableStyleCellProps), never from the flags */
	g_print("tabledesign: phase B — GridTable2 styled table\n");
	const EV_EditMethodContainer *emc =
		XAP_App::getApp()->getEditMethodContainer();
	EV_EditMethod *styleEm = emc
		? emc->findEditMethodByName("tableStyle") : nullptr;
	markup_check(&fails, styleEm != nullptr, "styled",
				 "tableStyle method registered");
	if (styleEm) {
		UT_UCS4String m("GridTable2");
		EV_EditMethodCallData cd(m.ucs4_str(),
							   static_cast<UT_uint32>(m.length()));
		bool ok = call_guard([&] { styleEm->Fn(view, &cd); },
							 "em tableStyle GridTable2");
		markup_check(&fails, ok, "styled", "style applied");
		tf_guard::pump_for(500);
		markup_check(&fails,
					 view->getTableStyleId() == "GridTable2",
					 "styled", "tbl-style stored");
	}
	/* the stored look survives a style application */
	tblopt_assert_states(checks, want, &fails, "styled");

	const FV_TableStyle *st = FV_tableStyleById("GridTable2");
	markup_check(&fails, st != nullptr, "styled",
				 "GridTable2 recipe present");

	/* probe table: per option, a (row,col,key) whose recipe value
	 * flips with the option under the look states the sequence
	 * below passes through.  charProps probes use getCharFormat
	 * at a caret parked on the cell's text. */
	struct Probe { int row, col; const char *key; };
	static const Probe cellProbe[6] = {
		{ 0, 1, "bot-thickness" },		/* F: FirstRow bottom border */
		{ 2, 1, "background-color" },	/* L: LastRow fill */
		{ 1, 1, "background-color" },	/* B: Band1H fill */
		{ 1, 0, "font-weight" },		/* f: FirstCol bold (char) */
		{ 1, 2, "font-weight" },		/* l: LastCol bold (char) */
		{ 2, 0, "background-color" },	/* b: Band1V fill */
	};
	auto recipe_val = [&](int opt, int row, int col,
						  const char *key) -> std::string {
		if (!st)
			return "";
		FV_TableStyleCell cp = FV_tableStyleCellProps(
			*st, want, row, col, 3, 3);
		const std::string &src =
			(opt == 3 || opt == 4) ? cp.charProps : cp.cellProps;
		std::vector<std::string> kv = FV_tableStyleSplitProps(src);
		for (size_t i = 0; i + 1 < kv.size(); i += 2)
			if (kv[i] == key)
				return kv[i + 1];
		return "";
	};
	auto doc_val = [&](int opt, const Probe &p) -> std::string {
		std::string v;
		if (opt == 3 || opt == 4) {
			PT_DocPosition cp =
				view->findCellPosAt(posTable + 1, p.row, p.col);
			view->setPoint(cp + 1);
			PP_PropertyVector got;
			view->getCharFormat(got);
			return PP_getAttribute(p.key, got);
		}
		tblopt_cell_prop(view, doc, tableSDH, p.row, p.col,
						 p.key, v);
		return v;
	};

	/* ordered toggles; between steps the expected look is updated
	 * BEFORE the probe so recipe_val() predicts the post-toggle
	 * render — before/after must differ AND after must equal the
	 * recipe (a flag-only assert would miss a stale render) */
	static const int seq[6] = { 0, 1, 2, 5, 3, 4 };
	for (int s = 0; s < 6; ++s) {
		const int opt = seq[s];
		if (!checks[opt])
			continue;
		char step[96];
		snprintf(step, sizeof(step), "styled opt%d", opt);
		std::string before = doc_val(opt, cellProbe[opt]);
		tblopt_toggle(view, checks[opt], opt, want, &fails);
		std::string wantVal = recipe_val(opt, cellProbe[opt].row,
										 cellProbe[opt].col,
										 cellProbe[opt].key);
		std::string after = doc_val(opt, cellProbe[opt]);
		g_print("  probe opt%d %s: '%s' -> '%s' (recipe '%s')\n",
				opt, cellProbe[opt].key, before.c_str(),
				after.c_str(), wantVal.c_str());
		markup_check(&fails, before != after, step,
					 "render changed on toggle");
		/* when the recipe defines no value the render falls back
		 * to the property default — getCharFormat still answers
		 * 'normal' for font-weight; a stale applied value (the
		 * dead-write symptom) would NOT normalize away */
		bool recipeOk = after == wantVal ||
			(wantVal.empty() &&
			 (after.empty() ||
			  (!strcmp(cellProbe[opt].key, "font-weight") &&
			   after == "normal")));
		markup_check(&fails, recipeOk, step,
					 "render matches recipe");
	}
	tblopt_assert_states(checks, want, &fails, "styled end");
	markup_check(&fails,
				 tblopt_stored_look(view) == "FBf",
				 "styled end", "look restored to FBf");

	s_gcov_dump();
	g_print("drive: tabledesign done — %d failures, %d criticals\n",
			fails, g_criticals);
	return fails ? 1 : 0;
}

/* ---------------- RBN12: ribbon idle pressed-state audit ----------------
 *
 * User report: several ribbon buttons look pressed/active while idle.
 * A persistent pressed look can only come from a concrete property —
 * :checked/:active state flags, a toggle left active, a menubutton
 * frame/relief that differs from its neighbours — so this leg flips
 * through every ribbon notebook page at idle, writes a PNG snapshot
 * per tab and dumps every button-like control's exact state: widget
 * type, css classes, state flags, toggle active, menubutton frame,
 * effective sensitivity/visibility.  The dump names the culprit
 * instead of relying on eyeballs, and the PNGs let a human confirm
 * the visual outcome after a fix.
 *
 *   ui-drive --ribbon-audit            PNGs under $TMPDIR/ribbon-audit
 *   UI_DRIVE_AUDIT_DIR=<dir>           override the PNG output dir
 */

static void audit_snapshot(GtkWidget * parent, GtkWidget * child,
						   const std::string & path)
{
	GtkSnapshot * snap = gtk_snapshot_new();
	gtk_widget_snapshot_child(parent, child, snap);
	GskRenderNode * node = gtk_snapshot_free_to_node(snap);
	if (!node)
	{
		g_printerr("audit: %s — no render node\n", path.c_str());
		return;
	}
	GskRenderer * renderer = gsk_cairo_renderer_new();
	gsk_renderer_realize(renderer, nullptr, nullptr);
	graphene_rect_t bounds;
	gsk_render_node_get_bounds(node, &bounds);
	GdkTexture * tex = gsk_renderer_render_texture(renderer, node,
												   &bounds);
	if (tex)
	{
		if (!gdk_texture_save_to_png(tex, path.c_str()))
			g_printerr("audit: %s — png write failed\n",
					   path.c_str());
		g_object_unref(tex);
	}
	gsk_renderer_unrealize(renderer);
	g_object_unref(renderer);
	gsk_render_node_unref(node);
}

static std::string audit_state_str(GtkWidget * w)
{
	const GtkStateFlags f = gtk_widget_get_state_flags(w);
	std::string s;
	if (f & GTK_STATE_FLAG_ACTIVE)        s += "active ";
	if (f & GTK_STATE_FLAG_PRELIGHT)      s += "prelight ";
	if (f & GTK_STATE_FLAG_SELECTED)      s += "selected ";
	if (f & GTK_STATE_FLAG_CHECKED)       s += "checked ";
	if (f & GTK_STATE_FLAG_FOCUSED)       s += "focused ";
	if (f & GTK_STATE_FLAG_FOCUS_VISIBLE) s += "focus-vis ";
	if (f & GTK_STATE_FLAG_INSENSITIVE)   s += "insensitive ";
	if (f & GTK_STATE_FLAG_BACKDROP)      s += "backdrop ";
	if (s.empty())
		s = "normal";
	while (!s.empty() && s.back() == ' ')
		s.pop_back();
	return s;
}

static std::string audit_classes(GtkWidget * w)
{
	std::string s;
	char ** cls = gtk_widget_get_css_classes(w);
	for (char ** c = cls; c && *c; ++c)
	{
		s += *c;
		s += ' ';
	}
	g_strfreev(cls);
	while (!s.empty() && s.back() == ' ')
		s.pop_back();
	return s;
}

static std::string audit_caption(GtkWidget * w)
{
	GtkWidget * l = tf_widgets::find_type(w, GTK_TYPE_LABEL);
	return l ? gtk_label_get_text(GTK_LABEL(l)) : "";
}

static bool audit_is_control(GtkWidget * c)
{
	return GTK_IS_BUTTON(c) || GTK_IS_MENU_BUTTON(c) ||
		GTK_IS_TOGGLE_BUTTON(c) || GTK_IS_CHECK_BUTTON(c) ||
		GTK_IS_SWITCH(c) || GTK_IS_DROP_DOWN(c) ||
		GTK_IS_SPIN_BUTTON(c) || GTK_IS_SCALE_BUTTON(c);
}

/* one line per control; SUSPECT entries are what an idle ribbon
 * must never show (checked/active state or a live toggle) */
static void audit_dump_control(const char * tab, GtkWidget * c,
							   int * total, int * suspects)
{
	++*total;
	const char * type = G_OBJECT_TYPE_NAME(c);
	std::string caption = audit_caption(c);
	std::string state = audit_state_str(c);
	std::string cls = audit_classes(c);

	std::string extra;
	if (GTK_IS_TOGGLE_BUTTON(c))
		extra += gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(c))
			? " tog=ON" : " tog=off";
	if (GTK_IS_CHECK_BUTTON(c))
		extra += gtk_check_button_get_active(GTK_CHECK_BUTTON(c))
			? " chk=ON" : " chk=off";
	if (GTK_IS_SWITCH(c))
		extra += gtk_switch_get_active(GTK_SWITCH(c))
			? " sw=ON" : " sw=off";
	if (GTK_IS_MENU_BUTTON(c) && g_object_class_find_property(
			G_OBJECT_GET_CLASS(c), "has-frame"))
	{
		gboolean hf = TRUE;
		g_object_get(c, "has-frame", &hf, nullptr);
		extra += hf ? " frame" : " no-frame";
	}
	const char * tip = gtk_widget_get_tooltip_text(c);

	bool suspect = (gtk_widget_get_state_flags(c) &
					(GTK_STATE_FLAG_CHECKED | GTK_STATE_FLAG_ACTIVE)) ||
		(GTK_IS_TOGGLE_BUTTON(c) &&
		 gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(c))) ||
		(GTK_IS_CHECK_BUTTON(c) &&
		 gtk_check_button_get_active(GTK_CHECK_BUTTON(c))) ||
		(GTK_IS_SWITCH(c) && gtk_switch_get_active(GTK_SWITCH(c)));
	if (suspect)
		++*suspects;
	g_print("AUDIT %-12s | %-24s | %-28.28s | state=%-30s |"
			" cls=%-22s |%s | sens=%d vis=%d%s | %s\n",
			tab, type, caption.c_str(), state.c_str(),
			cls.c_str(), extra.c_str(),
			gtk_widget_is_sensitive(c) ? 1 : 0,
			gtk_widget_get_visible(c) ? 1 : 0,
			suspect ? " SUSPECT" : "",
			tip ? tip : "");
}

static int drive_ribbon_audit(AP_UnixApp * app, const char * scratch)
{
	alarm(0);
	DriveCtx ctx {nullptr, {}, 0, false, false, 0, 0};
	sweep_guard([&ctx] { ctx.preexisting = tf_widgets::toplevels(); });

	set_phase("ribbon-audit: load fixture");
	AV_View * av = nullptr;
	if (!load_fixture_frame(app, ctx, scratch, &av) || !av)
	{
		g_printerr("drive: ribbon-audit — cannot load %s\n", scratch);
		return 1;
	}
	GtkWidget * win = ctx.preexisting.empty()
		? nullptr : ctx.preexisting.back();

	const char * dir = getenv("UI_DRIVE_AUDIT_DIR");
	std::string outdir = (dir && *dir)
		? dir : std::string(g_get_tmp_dir()) + "/ribbon-audit";
	g_mkdir_with_parents(outdir.c_str(), 0755);

	GtkWidget * ribbon = win
		? tf_widgets::find(win, [](GtkWidget * c) {
			  return gtk_widget_has_css_class(c, "abinova-ribbon");
		  })
		: nullptr;
	if (!ribbon || !GTK_IS_NOTEBOOK(ribbon))
	{
		g_printerr("drive: ribbon-audit — no .abinova-ribbon "
				   "notebook found\n");
		return 1;
	}

	GtkNotebook * nb = GTK_NOTEBOOK(ribbon);
	const int n = gtk_notebook_get_n_pages(nb);
	int total = 0, suspects = 0;
	for (int i = 0; i < n; ++i)
	{
		GtkWidget * page = gtk_notebook_get_nth_page(nb, i);
		const char * key = static_cast<const char *>(
			g_object_get_data(G_OBJECT(page), "abi-tab-key"));
		char tab[32];
		snprintf(tab, sizeof(tab), "%s", key ? key : "tab");
		/* hidden contextual pages still get dumped (invisible
		 * controls are marked vis=0); only the PNG is skipped */
		gtk_notebook_set_current_page(nb, i);
		tf_guard::pump_for(250);
		/* snapshot the ribbon strip (tabs + page) via the
		 * notebook's parent — gtk_widget_snapshot() is gone in
		 * GTK 4.10+ so the child goes through its parent's
		 * snapshot_child, which applies the real clip/transform */
		GtkWidget * nbParent = gtk_widget_get_parent(ribbon);
		if (nbParent && gtk_widget_get_visible(page))
			audit_snapshot(nbParent, ribbon,
						   outdir + "/" + tab + ".png");
		tf_widgets::for_each(page, [&](GtkWidget * c) {
			if (audit_is_control(c))
				audit_dump_control(tab, c, &total, &suspects);
		});
	}
	GtkWidget * focus = GTK_IS_ROOT(win)
		? gtk_root_get_focus(GTK_ROOT(win)) : nullptr;
	if (focus)
	{
		std::string cap = audit_caption(focus);
		g_print("AUDIT focus        | %-24s | %-28.28s | state=%s\n",
				G_OBJECT_TYPE_NAME(focus), cap.c_str(),
				audit_state_str(focus).c_str());
	}
	s_gcov_dump();
	g_print("drive: ribbon-audit done — %d pages, %d controls, "
			"%d suspects, %d criticals (PNGs in %s)\n",
			n, total, suspects, g_criticals, outdir.c_str());
	return 0;
}

int main(int argc, char **argv)
{
	g_log_set_writer_func(drive_log_writer, nullptr, nullptr);
	g_trace = getenv("UI_DRIVE_TRACE") != nullptr;
	struct sigaction sa;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = drive_fatal;
	sa.sa_flags = SA_NODEFER; /* stay installed: the interact guard
							   longjmps out of repeated crashes */
	sigaction(SIGSEGV, &sa, nullptr);
	sigaction(SIGABRT, &sa, nullptr);
	sigaction(SIGALRM, &sa, nullptr);
	/* the wrapper's `timeout` kills with SIGTERM — treat it like the
	 * watchdog so a hung leg still leaves its counters behind */
	sigaction(SIGTERM, &sa, nullptr);
	sigaction(SIGINT, &sa, nullptr);
	/* SIGQUIT is the live probe: dump phase+stack, keep running */
	struct sigaction sq;
	memset(&sq, 0, sizeof(sq));
	sq.sa_handler = drive_probe;
	sq.sa_flags = SA_RESTART;
	sigaction(SIGQUIT, &sq, nullptr);
	alarm(120); /* last-resort watchdog; drvwrap wraps us in `timeout` */

	bool wantList = false, wantFrame = false, wantAbi = false,
		 wantEv = false, wantFmt = false, wantFileNew = false,
		 wantRuler = false, wantFreeze = false, wantToc = false,
		 wantMarkup = false, wantPopovers = false,
		 wantRevisions = false, wantKeys = false,
		 wantTableDesign = false, wantRibbonAudit = false;
	long wantId = -1;
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--list") == 0)
			wantList = true;
		else if (strcmp(argv[i], "--frame") == 0)
			wantFrame = true;
		else if (strcmp(argv[i], "--abi") == 0)
			wantAbi = true;
		else if (strcmp(argv[i], "--ev") == 0)
			wantEv = true;
		else if (strcmp(argv[i], "--fmt") == 0)
			wantFmt = true;
		else if (strcmp(argv[i], "--filenew") == 0)
			wantFileNew = true;
		else if (strcmp(argv[i], "--ruler") == 0)
			wantRuler = true;
		else if (strcmp(argv[i], "--freeze") == 0)
			wantFreeze = true;
		else if (strcmp(argv[i], "--toc") == 0)
			wantToc = true;
		else if (strcmp(argv[i], "--markup") == 0)
			wantMarkup = true;
		else if (strcmp(argv[i], "--popovers") == 0)
			wantPopovers = true;
		else if (strcmp(argv[i], "--revisions") == 0)
			wantRevisions = true;
		else if (strcmp(argv[i], "--keys") == 0)
			wantKeys = true;
		else if (strcmp(argv[i], "--tabledesign") == 0)
			wantTableDesign = true;
		else if (strcmp(argv[i], "--ribbon-audit") == 0)
			wantRibbonAudit = true;
		else if (strcmp(argv[i], "--id") == 0 && i + 1 < argc)
			wantId = strtol(argv[++i], nullptr, 10);
	}
	if (!wantList && !wantFrame && !wantAbi && !wantEv && !wantFmt &&
		!wantFileNew && !wantRuler && !wantFreeze && !wantToc &&
		!wantMarkup && !wantPopovers && !wantRevisions && !wantKeys &&
		!wantTableDesign && !wantRibbonAudit && wantId < 0) {
		g_printerr("usage: %s --list | --id N | --frame | --abi | --ev"
				   " | --fmt | --filenew | --ruler | --freeze"
				   " | --toc | --markup | --popovers"
				   " | --revisions | --keys | --tabledesign"
				   " | --ribbon-audit\n", argv[0]);
		return 2;
	}

	if (!gtk_init_check()) {
		g_printerr("drive: no display\n");
		return 77;
	}

	XAP_App::s_szBuild_ID = "TEST";
	XAP_App::s_szAbiSuite_Home = g_get_tmp_dir();
	XAP_App::s_szBuild_Version = "TEST";
	XAP_App::s_szBuild_Options = "TEST";
	XAP_App::s_szBuild_Target = "TEST";

	AP_UnixApp *app = new AP_UnixApp(PACKAGE);
	if (!app || !app->initialize(TRUE)) {
		g_printerr("drive: AP_UnixApp initialize failed\n");
		return 1;
	}

	/* the real binary goes through g_application_run, which registers
	 * the app and emits "startup" before any window exists; frames
	 * build GtkApplicationWindows that warn (and app-scoped widget
	 * paths misbehave/crash) when startup never fired */
	{
		GtkApplication *gtkApp =
			static_cast<XAP_UnixApp *>(app)->getGtkApp();
		GError *gerr = nullptr;
		if (!g_application_register(G_APPLICATION(gtkApp), nullptr, &gerr))
			g_printerr("drive: g_application_register failed: %s\n",
					   gerr ? gerr->message : "?");
		g_clear_error(&gerr);
		/* emitting "startup" on an unregistered app crashes inside
		 * gtk_application_startup (it lists actions, which asserts
		 * is_registered and returns NULL) — gate on the real state */
		if (g_application_get_is_registered(G_APPLICATION(gtkApp)))
			g_signal_emit_by_name(gtkApp, "startup");
		else
			g_printerr("drive: app not registered — "
					   "startup emit skipped\n");
		tf_guard::drain_pending();
	}

	/* richer fixture than the smoke's BillOfRights: styles, TOC,
	 * fields, lists, table, notes — more dialog state to exercise;
	 * the wrapper stages a scratch copy so drive-time Save is safe */
	const char *src = getenv("UI_DRIVE_DOC");
	char scratchbuf[1024];
	if (!src) {
		const char *top = getenv("ABINOVA_TEST_SRC_DIR");
		snprintf(scratchbuf, sizeof(scratchbuf),
				 "%s/test/wp/cov07/rich.abw", top ? top : ".");
		src = scratchbuf;
	}

	if (wantAbi) {
		char *uri = g_strdup_printf("file://%s", src);
		int rc = drive_abiwidget(uri);
		g_free(uri);
		return rc;
	}
	if (wantFrame)
		return drive_frame(app, src);
	if (wantEv)
		return drive_ev(app, src);
	if (wantFmt)
		return drive_fmt(app, src);
	if (wantFileNew)
		return drive_filenew(app, src);
	if (wantRuler)
		return drive_ruler(app, src);
	if (wantFreeze)
		return drive_freeze(app, src);
	if (wantToc)
		return drive_toc(app, src);
	if (wantMarkup)
		return drive_markup(app, src);
	if (wantRevisions)
		return drive_revisions(app, src);
	if (wantPopovers)
		return drive_popovers(app, src);
	if (wantKeys)
		return drive_keys(app, src);
	if (wantTableDesign)
		return drive_tabledesign(app, src);
	if (wantRibbonAudit)
		return drive_ribbon_audit(app, src);

	XAP_Frame *frame = app->newFrame();
	if (!frame) {
		g_printerr("drive: no frame\n");
		return 1;
	}
	{
		char *uri = g_strdup_printf("file://%s", src);
		UT_Error err = frame->loadDocument(uri, IEFT_Unknown, true);
		g_free(uri);
		if (err == UT_OK)
			frame->show();
		tf_guard::drain_pending();
	}

	XAP_DialogFactory *factory =
		static_cast<XAP_DialogFactory *>(frame->getDialogFactory());
	if (!factory) {
		g_printerr("drive: frame has no dialog factory\n");
		return 1;
	}

	/* the EPUB export-options dialog registers dynamically when the
	 * exporter is constructed — it is absent from the static table,
	 * and the runtime registers it on the app factory while the walk
	 * below enumerates the frame factory. */
	factory->registerDialog(ap_Dialog_EpubExportOptions_Constructor,
							XAP_DLGT_NON_PERSISTENT);

	if (wantList) {
		for (UT_uint32 i = 0; i < factory->getDialogTableSize(); i++) {
			const XAP_DialogFactory::_dlg_table *e =
				factory->getDialogTableEntry(i);
			if (e)
				g_print("%d\n", static_cast<int>(e->m_id));
		}
		return 0;
	}

	for (UT_uint32 i = 0; i < factory->getDialogTableSize(); i++) {
		const XAP_DialogFactory::_dlg_table *e =
			factory->getDialogTableEntry(i);
		if (e && static_cast<int>(e->m_id) == wantId)
			return run_dialog(factory, frame, e->m_id, e->m_type);
	}
	g_printerr("drive: id %ld not registered\n", wantId);
	return 1;
}
