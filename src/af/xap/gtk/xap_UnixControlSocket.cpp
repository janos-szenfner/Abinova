/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; -*- */

/* Abinova: a word processor
 *
 * Copyright (C) 2024 Abinova contributors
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
 */

#include <gtk/gtk.h>
#include <gio/gio.h>
#include <glib/gstdio.h>
#include <cairo.h>
#include <gsk/gsk.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <vector>

#include "xap_UnixControlSocket.h"
#include "xap_GtkUtils.h"
#include "xap_App.h"
#include "xap_Frame.h"
#include "xap_UnixFrameImpl.h"
#include "ev_EditMethod.h"
#include "fv_View.h"
#include "pd_Document.h"
#include "ap_FmtInspect.h"
#include "ap_DocInspect.h"
#include "ap_EditMethods.h"
#include "ie_types.h"
#include "ie_exp.h"
#include "pt_PieceTable.h"
#include "pp_AttrProp.h"
#include "ut_string.h"
#include "ut_string_class.h"
#include "ut_Thesaurus.h"
#include "ut_path.h"
#include "ut_go_file.h"

#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#endif

/*****************************************************************/
/* wire format                                                    */
/*****************************************************************/

/* pull "name":"value" out of our small request lines.  Handles
 * \" and \\ escapes; good enough for the flat, self-produced
 * protocol — hostile-but-well-formed JSON elsewhere in the line
 * just yields no match */
static bool _json_str(const std::string & j, const char * name,
					  std::string & out)
{
	std::string pat = "\"";
	pat += name;
	pat += "\"";
	size_t at = j.find(pat);
	if (at == std::string::npos)
		return false;
	at = j.find(':', at + pat.size());
	if (at == std::string::npos)
		return false;
	++at;
	while (at < j.size() &&
		   (j[at] == ' ' || j[at] == '\t'))
		++at;
	if (at >= j.size() || j[at] != '"')
		return false;
	++at;
	out.clear();
	for (; at < j.size() && j[at] != '"'; ++at)
	{
		if (j[at] == '\\' && at + 1 < j.size())
		{
			++at;
			switch (j[at])
			{
				case 'n':	out += '\n'; break;
				case 't':	out += '\t'; break;
				case 'r':	out += '\r'; break;
				default:	out += j[at]; break;
			}
		}
		else
			out += j[at];
	}
	return true;
}

static bool _json_num(const std::string & j, const char * name,
					  long & out)
{
	std::string pat = "\"";
	pat += name;
	pat += "\"";
	size_t at = j.find(pat);
	if (at == std::string::npos)
		return false;
	at = j.find(':', at + pat.size());
	if (at == std::string::npos)
		return false;
	++at;
	while (at < j.size() &&
		   (j[at] == ' ' || j[at] == '\t'))
		++at;
	char * e = nullptr;
	out = strtol(j.c_str() + at, &e, 10);
	return e != j.c_str() + at;
}

static bool _json_bool(const std::string & j, const char * name)
{
	std::string pat = "\"";
	pat += name;
	pat += "\"";
	size_t at = j.find(pat);
	if (at == std::string::npos)
		return false;
	at = j.find(':', at + pat.size());
	if (at == std::string::npos)
		return false;
	++at;
	while (at < j.size() &&
		   (j[at] == ' ' || j[at] == '\t'))
		++at;
	return j.compare(at, 4, "true") == 0;
}

static std::string _json_escape(const std::string & s)
{
	std::string o;
	for (char c : s)
	{
		switch (c)
		{
			case '"':	o += "\\\""; break;
			case '\\':	o += "\\\\"; break;
			case '\n':	o += "\\n"; break;
			case '\r':	o += "\\r"; break;
			case '\t':	o += "\\t"; break;
			default:
				/* other C0 controls (form feeds, vertical tabs in
				 * document text) are invalid raw in JSON — escape */
				if (static_cast<unsigned char>(c) < 0x20)
				{
					char esc[8];
					g_snprintf(esc, sizeof(esc), "\\u%04x", c);
					o += esc;
				}
				else
					o += c;
		}
	}
	return o;
}

/*****************************************************************/
/* server state                                                   */
/*****************************************************************/

struct _ControlState
{
	XAP_App *			app = nullptr;
	GSocketService *	service = nullptr;
	std::string			key;
	std::string			key_path;
};

static _ControlState s_ctl;

struct _Conn
{
	GSocketConnection *		conn = nullptr;
	/* raw input stream — reads arrive in bounded chunks so a client
	 * that never sends a newline can't grow a receive buffer
	 * without limit */
	GInputStream *			in = nullptr;
	/* borrowed from conn — valid until conn is released */
	GOutputStream *			out = nullptr;
	/* cancelled on teardown so an in-flight read callback can tell
	 * the connection is dead before it touches freed state */
	GCancellable *			cancellable = nullptr;
	/* bytes not yet terminated by '\n' */
	std::string				buf;
	/* set by the "auth" method or any request that carried a
	 * correct top-level key — requests after it may omit the key */
	bool					authed = false;
	bool					closing = false;
	/* one for the session plus one per in-flight read — a teardown
	 * (auth timeout, close-after-reply) drops the session ref while
	 * the pending read keeps the object alive until its callback
	 * runs */
	int						refs = 1;
	/* closes an unauthenticated connection after 30 s */
	guint					auth_timer = 0;
};

static void _conn_ref(_Conn * c)
{
	++c->refs;
}

static void _conn_unref(_Conn * c)
{
	if (--c->refs == 0)
		delete c;
}

static void _conn_close(_Conn * c)
{
	if (!c || c->closing)
		return;
	c->closing = true;
	if (c->auth_timer)
	{
		g_source_remove(c->auth_timer);
		c->auth_timer = 0;
	}
	g_cancellable_cancel(c->cancellable);
	g_clear_object(&c->in);
	/* out is borrowed from conn — null it before the stream goes
	 * away so a late _conn_send can never write to freed memory */
	c->out = nullptr;
	if (c->conn)
	{
		g_io_stream_close(G_IO_STREAM(c->conn),
						  nullptr, nullptr);
		g_clear_object(&c->conn);
	}
	g_clear_object(&c->cancellable);
	_conn_unref(c);
}

static void _conn_send(_Conn * c, long id, const char * result,
					   const char * err)
{
	std::string r = "{\"id\":";
	char num[32];
	g_snprintf(num, sizeof(num), "%ld", id);
	r += num;
	if (err)
	{
		r += ",\"error\":{\"message\":\"";
		r += _json_escape(err);
		r += "\"}";
	}
	else
	{
		r += ",\"result\":";
		r += result ? result : "true";
	}
	r += "}\n";
	/* write_all: a short write would truncate the reply stream and
	 * desync every response after it */
	if (c->out)
		g_output_stream_write_all(c->out, r.data(), r.size(),
								  nullptr, nullptr, nullptr);
}

/*****************************************************************/
/* automation path roots                                          */
/*****************************************************************/

static std::vector<std::string> s_roots_read;
static std::vector<std::string> s_roots_write;

/* realpath() without the POSIX header: the MSVCRT/UCRT headers
 * mingw builds against do not declare it. On Windows, canonicalize
 * textually when the target exists — junction chasing would need a
 * handle walk, and both confinement sides pass through this same
 * transform so textual canonicalization is consistent. */
static gchar * s_realpath(const char * path)
{
#ifdef G_OS_WIN32
	if (!g_file_test(path, G_FILE_TEST_EXISTS))
		return nullptr;
	return g_canonicalize_filename(path, nullptr);
#else
	return realpath(path, nullptr);
#endif
}

/* resolve through symlinks as far as the filesystem allows:
 * realpath() when the path exists, else realpath of the deepest
 * existing ancestor with the remaining components re-appended
 * (the case for a write target that does not exist yet) */
static std::string _resolve_path(const std::string & p)
{
	std::string cur = p;
	std::string tail;
	for (int depth = 0; depth < 64; ++depth)
	{
		gchar * real = s_realpath(cur.c_str());
		if (real)
		{
			std::string out = real;
			free(real);
			if (!tail.empty())
				out += "/" + tail;
			return out;
		}
		gchar * dir = g_path_get_dirname(cur.c_str());
		gchar * base = g_path_get_basename(cur.c_str());
		if (!dir || std::string(dir) == cur || !base)
		{
			g_free(dir);
			g_free(base);
			break;
		}
		tail = tail.empty()
			? std::string(base)
			: std::string(base) + "/" + tail;
		cur = dir;
		g_free(dir);
		g_free(base);
	}
	gchar * can = g_canonicalize_filename(p.c_str(), nullptr);
	std::string out = can ? can : p;
	g_free(can);
	return out;
}

void abi_automation_add_root(bool write, const char * path)
{
	if (!path || !*path)
		return;
	std::vector<std::string> & roots =
		write ? s_roots_write : s_roots_read;
	roots.push_back(_resolve_path(path));
}

bool abi_automation_path_allowed(bool write, const char * path)
{
	const std::vector<std::string> & roots =
		write ? s_roots_write : s_roots_read;
	if (roots.empty())
		return true;
	if (!path || !*path)
		return false;
	std::string p = path;
	/* MRU/control data can arrive as a file:// URI */
	if (p.compare(0, 7, "file://") == 0)
		p = p.substr(7);
	const std::string rp = _resolve_path(p);
	for (const std::string & root : roots)
	{
		if (rp == root)
			return true;
		if (rp.size() > root.size() &&
			rp.compare(0, root.size(), root) == 0 &&
			rp[root.size()] == '/')
			return true;
	}
	return false;
}

/*****************************************************************/
/* methods                                                        */
/*****************************************************************/

static XAP_Frame * _first_frame()
{
	XAP_App * app = s_ctl.app;
	if (!app)
		return nullptr;
	XAP_Frame * f = app->getLastFocussedFrame();
	if (f)
		return f;
	return app->getFrameCount() > 0 ? app->getFrame(0) : nullptr;
}

/* edit methods whose params.data is a filesystem path — confined
 * by the automation roots when those are configured */
static bool _cmd_reads_path(const char * cmd)
{
	/* attachTemplate only stores the path, but updateStyles with an
	 * empty params.data reads it back as the template source — the
	 * path must be confined at store time or the read check on
	 * updateStyles is bypassable */
	static const char * const kRead[] = {
		"attachTemplate", "compareDocuments", "openRecent",
		"updateStyles"
	};
	for (const char * n : kRead)
		if (!strcmp(cmd, n))
			return true;
	return false;
}

/* the path a command's params.data reads, when it isn't the whole
 * payload (pageWatermark takes "image <path>" - every other spec
 * reads nothing) */
static const char * _cmd_embedded_read_path(const char * cmd,
											const char * data)
{
	if (!strcmp(cmd, "pageWatermark") &&
		!strncmp(data, "image ", 6))
		return data + 6;
	return nullptr;
}

static bool _cmd_writes_path(const char * cmd)
{
	static const char * const kWrite[] = {
		"fileSave", "fileSaveAs", "fileExport", "fileSaveImage",
		"fileSaveAsWeb", "fileSaveTemplate"
	};
	for (const char * n : kWrite)
		if (!strcmp(cmd, n))
			return true;
	return false;
}

static bool _exec_named_emcd(const std::string & cmd,
							 EV_EditMethodCallData & emcd,
							 bool hasData, std::string & err);

static bool _exec_named(const std::string & cmd,
						const std::string & data, std::string & err)
{
	if (!data.empty())
	{
		if (_cmd_reads_path(cmd.c_str()) &&
			!abi_automation_path_allowed(false, data.c_str()))
		{
			err = "params.data outside automation-read-root";
			return false;
		}
		if (_cmd_writes_path(cmd.c_str()) &&
			!abi_automation_path_allowed(true, data.c_str()))
		{
			err = "params.data outside automation-write-root";
			return false;
		}
		const char * embed =
			_cmd_embedded_read_path(cmd.c_str(), data.c_str());
		if (embed && !abi_automation_path_allowed(false, embed))
		{
			err = "params.data outside automation-read-root";
			return false;
		}
	}
	EV_EditMethodCallData emcd(
		static_cast<const char *>(data.c_str()),
		static_cast<UT_uint32>(data.size()));
	return _exec_named_emcd(cmd, emcd, !data.empty(), err);
}

/* shared tail of the _exec_named* frontends: method lookup, view and
 * busy checks, then the actual Fn() call.  hasData stands in for a
 * params.data presence check for calldata the caller built itself. */
static bool _exec_named_emcd(const std::string & cmd,
							 EV_EditMethodCallData & emcd,
							 bool hasData, std::string & err)
{
	EV_EditMethodContainer * emc =
		s_ctl.app ? s_ctl.app->getEditMethodContainer() : nullptr;
	EV_EditMethod * em =
		emc ? emc->findEditMethodByName(cmd.c_str()) : nullptr;
	if (!em)
	{
		err = "unknown command: " + cmd;
		return false;
	}
	XAP_Frame * f = _first_frame();
	AV_View * view = f ? f->getCurrentView() : nullptr;
	const EV_EditMethodType t = em->getType();
	if (!view && !(t & EV_EMT_APP_METHOD))
	{
		err = "no view for document command";
		return false;
	}
	if ((t & EV_EMT_REQUIREDATA) && !hasData)
	{
		err = "command requires params.data";
		return false;
	}
	/* Control-channel commands are not "frequent events": while the
	 * frame is still busy (document loading, layout filling,
	 * insertion point not placed yet), edit methods drop out through
	 * CHECK_FRAME — which returns true, making a silently discarded
	 * command indistinguishable from a successful one.  Pump the
	 * main context until the frame is ready instead. */
	if (view && ap_editMethods_frameBusy())
	{
		GMainContext * mc = g_main_context_default();
		const gint64 deadline =
			g_get_monotonic_time() + 15 * G_TIME_SPAN_SECOND;
		while (ap_editMethods_frameBusy() &&
			   g_get_monotonic_time() < deadline)
			g_main_context_iteration(mc, true);
	}
	const bool ok = em->Fn(view, &emcd);
	if (!ok)
	{
		err = "command returned false";
		return false;
	}
	return true;
}

static bool _m_engine_execute(const std::string & j, std::string & err)
{
	std::string cmd;
	if (!_json_str(j, "command", cmd) || cmd.empty())
	{
		err = "missing params.command";
		return false;
	}
	std::string data;
	_json_str(j, "data", data);
	return _exec_named(cmd, data, err);
}

static GtkWidget * _frame_window(XAP_Frame * f)
{
	if (!f)
		return nullptr;
	XAP_UnixFrameImpl * impl =
		static_cast<XAP_UnixFrameImpl *>(f->getFrameImpl());
	return impl ? impl->getTopLevelWindow() : nullptr;
}

static bool _m_widget_png(GtkWidget * wid, const std::string & path,
						  std::string & out, std::string & err)
{
	const int w = gtk_widget_get_width(wid);
	const int h = gtk_widget_get_height(wid);
	if (w <= 0 || h <= 0)
	{
		err = "widget not mapped";
		return false;
	}

	/* a toplevel has no parent to snapshot through — the widget
	 * paintable renders the widget plus its subtree itself.
	 * An in-flight invalidate can leave the first snapshot empty;
	 * retry once */
	GskRenderNode * node = nullptr;
	for (int tries = 0; tries < 2 && !node; ++tries)
	{
		GtkSnapshot * snap = gtk_snapshot_new();
		GdkPaintable * paintable = gtk_widget_paintable_new(wid);
		gdk_paintable_snapshot(paintable, snap, w, h);
		g_object_unref(paintable);
		node = gtk_snapshot_free_to_node(snap);
	}
	if (!node)
	{
		err = "snapshot produced no render node";
		return false;
	}
	/* run the node through the window's own renderer — plain
	 * gsk_render_node_draw into a fresh cairo surface comes out
	 * empty under headless X11 */
	GtkNative * nat = gtk_widget_get_native(wid);
	GskRenderer * renderer = nat ? gtk_native_get_renderer(nat) : nullptr;
	if (!renderer)
	{
		gsk_render_node_unref(node);
		err = "no renderer";
		return false;
	}
	const graphene_rect_t vp =
		GRAPHENE_RECT_INIT(0.f, 0.f, (float) w, (float) h);
	GdkTexture * tex =
		gsk_renderer_render_texture(renderer, node, &vp);
	gsk_render_node_unref(node);
	if (!tex)
	{
		err = "render to texture failed";
		return false;
	}
	cairo_surface_t * surf = cairo_image_surface_create(
		CAIRO_FORMAT_ARGB32, w, h);
	gdk_texture_download(tex, cairo_image_surface_get_data(surf),
						 cairo_image_surface_get_stride(surf));
	g_object_unref(tex);
	cairo_surface_mark_dirty(surf);
	/* texture rows are premultiplied BGRA — swap to cairo's
	 * premultiplied BGRA on little-endian X11 (identical layout) */
	const cairo_status_t st =
		cairo_surface_write_to_png(surf, path.c_str());
	cairo_surface_destroy(surf);
	if (st != CAIRO_STATUS_SUCCESS)
	{
		err = "png write failed";
		return false;
	}
	out = "{\"path\":\"" + _json_escape(path) +
		  "\",\"width\":" + std::to_string(w) +
		  ",\"height\":" + std::to_string(h) + "}";
	return true;
}

static bool _m_screenshot(const std::string & j, std::string & out,
						  std::string & err)
{
	std::string path;
	if (!_json_str(j, "path", path) || path.empty())
	{
		err = "missing params.path";
		return false;
	}
	if (!abi_automation_path_allowed(true, path.c_str()))
	{
		err = "params.path outside automation-write-root";
		return false;
	}
	GtkWidget * win = _frame_window(_first_frame());
	if (!win)
	{
		err = "frame has no window";
		return false;
	}
	return _m_widget_png(win, path, out, err);
}

static bool _m_engine_commands(std::string & out, std::string & err)
{
	EV_EditMethodContainer * emc =
		s_ctl.app ? s_ctl.app->getEditMethodContainer() : nullptr;
	if (!emc)
	{
		err = "no edit method container";
		return false;
	}
	out = "{\"commands\":[";
	const UT_uint32 n = emc->countEditMethods();
	for (UT_uint32 i = 0; i < n; ++i)
	{
		EV_EditMethod * em = emc->getNthEditMethod(i);
		if (!em)
			continue;
		const char * name = em->getName();
		const char * desc = em->getDescription();
		if (i)
			out += ',';
		out += "{\"name\":\"";
		out += _json_escape(name ? name : "");
		out += "\",\"description\":\"";
		out += _json_escape(desc ? desc : "");
		out += "\"}";
	}
	out += "]}";
	return true;
}

static FV_View * _first_view()
{
	XAP_Frame * f = _first_frame();
	return f ? static_cast<FV_View *>(f->getCurrentView()) : nullptr;
}

static bool _m_doc_text(std::string & out, std::string & err)
{
	FV_View * view = _first_view();
	if (!view)
	{
		err = "no view";
		return false;
	}
	PT_DocPosition posEOD = 0;
	view->getEditableBounds(true, posEOD);
	UT_UCS4Char * buf = posEOD > 0
		? view->getTextBetweenPos(0, posEOD) : nullptr;
	std::string text;
	if (buf)
	{
		text = UT_UTF8String(UT_UCS4String(buf)).utf8_str();
		delete[] buf;
	}
	out = "{\"text\":\"" + _json_escape(text) +
		  "\",\"length\":" + std::to_string(posEOD) + "}";
	return true;
}

static bool _m_doc_inspect(std::string & out, std::string & err)
{
	FV_View * view = _first_view();
	XAP_Frame * f = _first_frame();
	if (!view || !f)
	{
		err = "no view";
		return false;
	}
	const FV_DocCount c = view->countWords();
	const char * name = f->getFilename();
	const PT_DocPosition point = view->getPoint();
	const PT_DocPosition anchor = view->getSelectionAnchor();
	char num[80];
	out = "{";
	out += "\"file\":\"";
	out += _json_escape(name ? name : "");
	out += "\",\"dirty\":";
	out += f->isDirty() ? "true" : "false";
	g_snprintf(num, sizeof(num), "%u", (unsigned) point);
	out += ",\"point\":";  out += num;
	g_snprintf(num, sizeof(num), "%u", (unsigned) anchor);
	out += ",\"anchor\":"; out += num;
	g_snprintf(num, sizeof(num), "%u", (unsigned) c.word);
	out += ",\"words\":";  out += num;
	g_snprintf(num, sizeof(num), "%u", (unsigned) c.para);
	out += ",\"paras\":";  out += num;
	g_snprintf(num, sizeof(num), "%u", (unsigned) c.ch_no);
	out += ",\"chars\":";  out += num;
	g_snprintf(num, sizeof(num), "%u", (unsigned) c.page);
	out += ",\"pages\":";  out += num;
	PD_Document * doc = static_cast<PD_Document *>(f->getCurrentDoc());
	std::string sTemplate;
	if (doc && doc->getMetaDataProp("attached-template", sTemplate))
	{
		out += ",\"attachedTemplate\":\"";
		out += _json_escape(sTemplate.c_str());
		out += "\"";
	}
	out += "}";
	return true;
}

/* Reveal Formatting report at the caret — the same sectioned text the
 * docked Formatting pane shows (stylesInspect) */
static bool _m_doc_fmtinspect(std::string & out, std::string & err)
{
	FV_View * view = _first_view();
	if (!view)
	{
		err = "no view";
		return false;
	}
	std::vector<AP_FmtReportSection> secs;
	AP_FmtInspect::buildReport(view, secs);
	out = "{\"report\":\"" + _json_escape(AP_FmtInspect::toText(secs)) +
		  "\"}";
	return true;
}

/* Outline view state: mode, show-level filter, and every top-level
 * outline item with its level/hidden/collapsed flags and first text
 * chars — the W57 outline view's introspection surface. */
static bool _m_doc_outline(std::string & out, std::string & err)
{
	FV_View * view = _first_view();
	if (!view)
	{
		err = "no view";
		return false;
	}
	out = "{\"mode\":";
	out += std::to_string(static_cast<int>(view->getViewMode()));
	out += ",\"showLevel\":";
	out += std::to_string(static_cast<int>(view->getOutlineShowLevel()));
	out += ",\"items\":[";
	std::vector<FV_View::FV_OutlineItem> items;
	view->getOutlineItems(items);
	for (size_t i = 0; i < items.size(); ++i)
	{
		fl_ContainerLayout * pL = items[i].pL;
		if (i)
			out += ',';
		out += "{\"level\":";
		out += std::to_string(items[i].iLevel);
		out += ",\"type\":";
		out += std::to_string(static_cast<int>(pL->getContainerType()));
		out += ",\"hidden\":";
		out += (pL->isHidden() != FP_VISIBLE) ? "true" : "false";
		out += ",\"collapsed\":";
		out += view->isOutlineCollapsed(pL) ? "true" : "false";
		if (pL->getContainerType() == FL_CONTAINER_BLOCK)
		{
			fl_BlockLayout * pBL =
				static_cast<fl_BlockLayout *>(pL);
			UT_GrowBuf gb;
			if (pBL->getBlockBuf(&gb) && gb.getLength() > 0)
			{
				UT_UCS4String u(
					reinterpret_cast<const UT_UCS4Char *>(
						gb.getPointer(0)),
					gb.getLength());
				UT_UTF8String t(u.utf8_str());
				out += ",\"text\":\"";
				out += _json_escape(t.utf8_str());
				out += "\"";
			}
		}
		out += "}";
	}
	out += "]}";
	return true;
}

/* Document Inspector report — the same sectioned text the
 * fileInspectDoc dialog summarizes (W12) */
static bool _m_doc_privacyinspect(std::string & out, std::string & err)
{
	FV_View * view = _first_view();
	if (!view || !view->getDocument())
	{
		err = "no view";
		return false;
	}
	AP_PrivacyReport rep;
	AP_DocInspect::inspect(view->getDocument(), rep);
	out = "{\"report\":\"" + _json_escape(AP_DocInspect::toText(rep)) +
		  "\"}";
	return true;
}

/* run one autosave cycle synchronously — the timer path otherwise
 * waits out the configured period in minutes, which would make the
 * recovery machinery untestable from automation.  Reports the
 * recovery path and whether it exists afterwards */
static bool _m_doc_autosave(std::string & out, std::string & err)
{
	XAP_Frame * f = _first_frame();
	if (!f)
	{
		err = "no frame";
		return false;
	}
	f->autosaveTick();
	std::string path = f->makeBackupName();
	out = "{\"path\":\"" + _json_escape(path) +
		  "\",\"exists\":" +
		  std::string(!path.empty() && UT_isRegularFile(path.c_str())
						  ? "true" : "false") +
		  ",\"dirty\":" +
		  std::string(f->isDirty() ? "true" : "false") + "}";
	return true;
}

/* thesaurus lookup, headless-testable twin of the docked pane:
 * params.word (optional, default = word at the caret), params.lang
 * (optional override of the caret language tag); params.replace
 * swaps the caret word for that term and reports the result */
static bool _m_doc_thesaurus(const std::string & j, std::string & out,
							 std::string & err)
{
	FV_View * view = _first_view();
	if (!view)
	{
		err = "no view";
		return false;
	}
	std::string replace;
	const bool wantReplace =
		_json_str(j, "replace", replace) && !replace.empty();
	std::string word;
	if (!wantReplace)
	{
		if (!_json_str(j, "word", word) || word.empty())
		{
			UT_UCS4String w;
			if (view->getThesaurusWord(w) && w.length())
				word = w.utf8_str();
		}
	}
	else
	{
		UT_UCS4String w;
		if (view->getThesaurusWord(w) && w.length())
			word = w.utf8_str();
	}

	std::string lang;
	if (!_json_str(j, "lang", lang) || lang.empty())
	{
		PP_PropertyVector props;
		if (view->getCharFormat(props))
			lang = PP_getAttribute("lang", props);
		if (lang.empty())
			lang = "en_US";
	}
	XAP_App * app = XAP_App::getApp();
	std::string dir = app
		? app->getAbiSuiteLibDir() + std::string("/thesaurus")
		: std::string();
	const UT_Thesaurus * thes = UT_Thesaurus::forLanguage(
		lang.c_str(), dir.empty() ? nullptr : dir.c_str());

	out = "{\"word\":\"" + _json_escape(word) +
		  "\",\"lang\":\"" + _json_escape(lang) +
		  "\",\"available\":" + std::string(thes ? "true" : "false");
	if (wantReplace)
	{
		UT_UCS4String u(replace);
		const bool ok = view->replaceThesaurusWord(u.ucs4_str(),
												 static_cast<UT_uint32>(u.length()));
		out += ",\"replaced\":" + std::string(ok ? "true" : "false");
		out += "}";
		return true;
	}
	out += ",\"meanings\":[";
	if (thes && !word.empty())
	{
		std::vector<UT_Thesaurus::Meaning> meanings;
		thes->lookup(word.c_str(), meanings);
		bool firstM = true;
		for (const UT_Thesaurus::Meaning & m : meanings)
		{
			if (!firstM)
				out += ',';
			firstM = false;
			out += "{\"pos\":\"" + _json_escape(m.pos) +
				   "\",\"synonyms\":[";
			for (size_t i = 0; i < m.synonyms.size(); ++i)
			{
				if (i)
					out += ',';
				out += "\"" + _json_escape(m.synonyms[i]) + "\"";
			}
			out += "],\"antonyms\":[";
			for (size_t i = 0; i < m.antonyms.size(); ++i)
			{
				if (i)
					out += ',';
				out += "\"" + _json_escape(m.antonyms[i]) + "\"";
			}
			out += "]}";
		}
	}
	out += "]}";
	return true;
}

/* which side-deck pane is showing — "" when the deck is hidden;
 * only the panes reachable through the xp FrameImpl API are
 * reported (styles/objects/icons have no xp getter yet) */
static bool _m_ui_sidepane(std::string & out, std::string & err)
{
	XAP_Frame * f = _first_frame();
	if (!f || !f->getFrameImpl())
	{
		err = "no frame";
		return false;
	}
	XAP_FrameImpl * impl = f->getFrameImpl();
	const char * pane = "";
	if (impl->isCommentsPaneVisible())
		pane = "comments";
	else if (impl->isNavPaneVisible())
		pane = "navigation";
	else if (impl->isClipPaneVisible())
		pane = "clipboard";
	else if (impl->isFmtPaneVisible())
		pane = "formatting";
	else if (impl->isThesaurusPaneVisible())
		pane = "thesaurus";
	out = "{\"pane\":\"" + _json_escape(pane) + "\"}";
	return true;
}

/* which backstage page is showing — "" when the File view is
 * closed; mirrors ui.sidepane for the top-level stack */
static bool _m_ui_backstage(std::string & out, std::string & err)
{
	XAP_Frame * f = _first_frame();
	if (!f || !f->getFrameImpl())
	{
		err = "no frame";
		return false;
	}
	XAP_FrameImpl * impl = f->getFrameImpl();
	out = "{\"open\":" +
		std::string(impl->isBackstageVisible() ? "true" : "false") +
		",\"page\":\"" + _json_escape(impl->backstagePage()) + "\"}";
	return true;
}

/* dialog-free save: params.path is the target file; honours the
 * automation write root when configured.  params.password (optional)
 * applies a save password for exporters that support encryption */
static bool _m_file_save(const std::string & j, std::string & err)
{
	std::string path;
	if (!_json_str(j, "path", path) || path.empty())
	{
		err = "missing params.path";
		return false;
	}
	if (!abi_automation_path_allowed(true, path.c_str()))
	{
		err = "params.path outside automation-write-root";
		return false;
	}
	FV_View * view = _first_view();
	if (!view)
	{
		err = "no view";
		return false;
	}
	std::string pw;
	if (_json_str(j, "password", pw) && !pw.empty())
	{
		XAP_Frame * f = _first_frame();
		PD_Document * doc =
			f ? static_cast<PD_Document *>(f->getCurrentDoc()) : nullptr;
		if (doc)
			doc->setSavePassword(pw);
	}
	/* resolve the exporter from the suffix — IEFT_Unknown does not
	 * infer a format and constructExporter fails with it */
	const char * dot = strrchr(path.c_str(), '.');
	IEFileType ft = IE_Exp::fileTypeForSuffix(dot ? dot : "");
	if (ft == IEFT_Unknown)
		ft = IE_Exp::fileTypeForSuffix(".abw");
	UT_Error e = view->cmdSaveAs(path.c_str(), ft);
	if (e != UT_OK)
	{
		err = "save failed: ";
		err += std::to_string((int) e);
		return false;
	}
	return true;
}

/* closes frames after the reply has been written — closing the
 * last frame exits the app mid-dispatch otherwise.  Routed through
 * the closeWindowX edit method so the full frame lifecycle runs
 * (view teardown, frame removal, app exit on last close) the same
 * as a title-bar close */
struct _CloseJob { std::vector<XAP_Frame *> frames; };

static gboolean _s_close_frames(gpointer data)
{
	_CloseJob * job = static_cast<_CloseJob *>(data);
	XAP_App * app = s_ctl.app;
	EV_EditMethodContainer * emc =
		app ? app->getEditMethodContainer() : nullptr;
	const EV_EditMethod * em =
		emc ? emc->findEditMethodByName("closeWindowX") : nullptr;
	for (XAP_Frame * f : job->frames)
	{
		/* the queued pointers can go stale before the idle runs: a
		 * second app.quit/file.close request or a real window close
		 * may already have freed a frame — only dispatch while it is
		 * still registered with the app */
		bool live = false;
		if (f && em && app)
		{
			for (UT_sint32 i = 0; i < app->getFrameCount(); ++i)
			{
				if (app->getFrame(i) == f)
				{
					live = true;
					break;
				}
			}
		}
		if (live)
			em->Fn(f->getCurrentView(), nullptr);
	}
	delete job;
	return G_SOURCE_REMOVE;
}

static bool _m_file_close(const std::string & j, std::string & err)
{
	XAP_Frame * f = _first_frame();
	if (!f)
	{
		err = "no frame";
		return false;
	}
	const bool force = _json_bool(j, "force");
	if (f->isDirty() && !force)
	{
		err = "document has unsaved changes";
		return false;
	}
	if (force)
	{
		PD_Document * doc = static_cast<PD_Document *>(f->getCurrentDoc());
		if (doc && doc->getPieceTable())
			doc->getPieceTable()->setClean();
	}
	_CloseJob * job = new _CloseJob;
	job->frames.push_back(f);
	g_idle_add(_s_close_frames, job);
	return true;
}

static bool _m_app_quit(const std::string & j, std::string & err)
{
	XAP_App * app = s_ctl.app;
	if (!app)
	{
		err = "no app";
		return false;
	}
	const bool force = _json_bool(j, "force");
	_CloseJob * job = new _CloseJob;
	int dirty = 0;
	for (UT_sint32 i = 0; i < app->getFrameCount(); ++i)
	{
		XAP_Frame * f = app->getFrame(i);
		if (!f)
			continue;
		job->frames.push_back(f);
		if (f->isDirty())
			++dirty;
	}
	if (dirty && !force)
	{
		delete job;
		err = std::to_string(dirty) +
			  " document(s) have unsaved changes";
		return false;
	}
	if (force)
	{
		for (XAP_Frame * f : job->frames)
		{
			PD_Document * doc = static_cast<PD_Document *>(f->getCurrentDoc());
			if (doc && doc->getPieceTable())
				doc->getPieceTable()->setClean();
		}
	}
	g_idle_add(_s_close_frames, job);
	return true;
}

static bool _m_ui_focus(std::string & err)
{
	GtkWidget * win = _frame_window(_first_frame());
	if (!win)
	{
		err = "frame has no window";
		return false;
	}
	gtk_window_present(GTK_WINDOW(win));
	return true;
}

static bool _m_ui_resize(const std::string & j, std::string & err)
{
	long w = 0, h = 0;
	if (!_json_num(j, "width", w) || !_json_num(j, "height", h) ||
		w < 16 || h < 16 || w > 16384 || h > 16384)
	{
		err = "bad width/height (16..16384)";
		return false;
	}
	GtkWidget * win = _frame_window(_first_frame());
	if (!win)
	{
		err = "frame has no window";
		return false;
	}
	gtk_window_unmaximize(GTK_WINDOW(win));
	gtk_window_set_default_size(GTK_WINDOW(win),
								(int) w, (int) h);
	return true;
}

/* the document drawing area, reached without an ap-layer include:
 * largest mapped GtkDrawingArea below the toplevel */
static void _find_drawing_area(GtkWidget * w, GtkWidget ** best,
							   long * best_px)
{
	if (!w)
		return;
	if (GTK_IS_DRAWING_AREA(w))
	{
		const long px = (long) gtk_widget_get_width(w) *
						(long) gtk_widget_get_height(w);
		if (px > *best_px)
		{
			*best_px = px;
			*best = w;
		}
	}
	for (GtkWidget * c = gtk_widget_get_first_child(w); c;
		 c = gtk_widget_get_next_sibling(c))
		_find_drawing_area(c, best, best_px);
}

static bool _m_ui_render(const std::string & j, std::string & out,
						 std::string & err)
{
	std::string path;
	if (!_json_str(j, "path", path) || path.empty())
	{
		err = "missing params.path";
		return false;
	}
	if (!abi_automation_path_allowed(true, path.c_str()))
	{
		err = "params.path outside automation-write-root";
		return false;
	}
	GtkWidget * area = nullptr;
	long px = 0;
	_find_drawing_area(_frame_window(_first_frame()), &area, &px);
	if (!area)
	{
		err = "no document view";
		return false;
	}
	return _m_widget_png(area, path, out, err);
}

static bool _m_ui_text(const std::string & j, std::string & err)
{
	std::string text;
	if (!_json_str(j, "text", text) || text.empty())
	{
		err = "missing params.text";
		return false;
	}
	/* insertData takes UCS-4, and the char* calldata ctor widens
	 * bytes — feeding the wire UTF-8 through it would mojibake
	 * everything past ASCII.  Decode to UCS-4 first. */
	UT_UCS4String u(text.c_str(), static_cast<UT_uint32>(text.size()));
	EV_EditMethodCallData emcd(u.ucs4_str(),
							   static_cast<UT_uint32>(u.length()));
	return _exec_named_emcd("insertData", emcd, u.length() > 0, err);
}

#ifdef GDK_WINDOWING_X11
static Display * _x_display()
{
	GdkDisplay * d = gdk_display_get_default();
	return GDK_IS_X11_DISPLAY(d) ? xap_gdk_x11_display_get_xdisplay(d) : nullptr;
}

static Window _x_frame_window()
{
	GtkWidget * win = _frame_window(_first_frame());
	GdkSurface * s = win ? gtk_native_get_surface(GTK_NATIVE(win))
					   : nullptr;
	return s && GDK_IS_X11_SURFACE(s)
		? xap_gdk_x11_surface_get_xid(s) : 0;
}

static unsigned _x_keysym_for(const char * name)
{
	const guint kv = gdk_keyval_from_name(name);
	if (kv == GDK_KEY_VoidSymbol)
		return 0;
	KeySym ks = XStringToKeysym(gdk_keyval_name(kv));
	return ks ? (unsigned) XKeysymToKeycode(_x_display(), ks) : 0;
}

static bool _m_ui_key(const std::string & j, std::string & err)
{
	/* params.key must be read inside "params" — a bare scan hits the
	 * top-level auth "key" first */
	const size_t pAt = j.find("\"params\"");
	const std::string tail =
		(pAt == std::string::npos) ? j : j.substr(pAt);
	std::string spec;
	if (!_json_str(tail, "key", spec) || spec.empty())
	{
		err = "missing params.key";
		return false;
	}
	Display * dpy = _x_display();
	Window xid = _x_frame_window();
	if (!dpy || !xid)
	{
		err = "ui.key requires the X11 backend";
		return false;
	}
	/* split "ctrl+shift+F5[,k2,k3…]" — commas give a key sequence so
	 * modifiers named in the first segment stay held across the rest
	 * (needed for gestures like Alt+numpad decimal codes); within a
	 * segment '+' separates modifiers from the key they prefix */
	std::vector<unsigned> mods;
	std::vector<unsigned> keys;
	bool firstSeg = true;
	size_t start = 0;
	for (size_t at = 0; at <= spec.size(); ++at)
	{
		if (at != spec.size() && spec[at] != ',')
			continue;
		const std::string seg = spec.substr(start, at - start);
		start = at + 1;
		if (seg.empty())
			continue;
		/* split the segment on '+' — the last part is the key */
		size_t p0 = 0, np = 0;
		std::string parts[8];
		for (size_t q = 0; q <= seg.size() && np < 8; ++q)
		{
			if (q == seg.size() || seg[q] == '+')
			{
				parts[np++] = seg.substr(p0, q - p0);
				p0 = q + 1;
			}
		}
		if (np == 0 || parts[np - 1].empty())
		{
			err = "empty key in: " + seg;
			return false;
		}
		if (firstSeg)
		{
			for (size_t i = 0; i + 1 < np; ++i)
			{
				std::string low = parts[i];
				for (char & ch : low)
					ch = (char) g_ascii_tolower(ch);
				const char * sym = nullptr;
				if (low == "ctrl" || low == "control")
					sym = "Control_L";
				else if (low == "shift")
					sym = "Shift_L";
				else if (low == "alt" || low == "mod1")
					sym = "Alt_L";
				else if (low == "super" || low == "meta" || low == "win")
					sym = "Super_L";
				if (!sym)
				{
					err = "unknown key: " + parts[i];
					return false;
				}
				const unsigned kc = _x_keysym_for(sym);
				if (!kc)
				{
					err = "bad modifier: " + parts[i];
					return false;
				}
				mods.push_back(kc);
			}
		}
		const unsigned kc = _x_keysym_for(parts[np - 1].c_str());
		if (!kc)
		{
			err = "unknown key: " + parts[np - 1];
			return false;
		}
		keys.push_back(kc);
		firstSeg = false;
	}
	/* focus the frame so the synthetic input lands in the app
	 * the same way a real WM-delivered event would */
	XSetInputFocus(dpy, xid, RevertToPointerRoot, CurrentTime);
	for (unsigned m : mods)
		XTestFakeKeyEvent(dpy, m, True, CurrentTime);
	for (unsigned kc : keys)
	{
		XTestFakeKeyEvent(dpy, kc, True, CurrentTime);
		XTestFakeKeyEvent(dpy, kc, False, CurrentTime);
	}
	for (auto it = mods.rbegin(); it != mods.rend(); ++it)
		XTestFakeKeyEvent(dpy, *it, False, CurrentTime);
	XSync(dpy, False);
	return true;
}

static bool _m_ui_click(const std::string & j, std::string & err)
{
	long x = 0, y = 0, button = 1;
	if (!_json_num(j, "x", x) || !_json_num(j, "y", y) ||
		x < 0 || y < 0 || x > 16384 || y > 16384)
	{
		err = "missing/bad params.x,params.y";
		return false;
	}
	_json_num(j, "button", button);
	if (button < 1 || button > 9)
		button = 1;
	const bool dbl = _json_bool(j, "double");
	Display * dpy = _x_display();
	Window xid = _x_frame_window();
	if (!dpy || !xid)
	{
		err = "ui.click requires the X11 backend";
		return false;
	}
	Window root = DefaultRootWindow(dpy), child = 0;
	int rx = 0, ry = 0;
	if (!XTranslateCoordinates(dpy, xid, root,
							   (int) x, (int) y, &rx, &ry, &child))
	{
		err = "coordinate translation failed";
		return false;
	}
	XTestFakeMotionEvent(dpy, -1, rx, ry, CurrentTime);
	/* params.ctrl/shift/alt hold the modifier for the click (needed
	 * to drive modifier-click behaviours like TOC navigation) */
	struct { const char * key; const char * sym; } const kMods[] = {
		{ "ctrl", "Control_L" }, { "shift", "Shift_L" },
		{ "alt", "Alt_L" }, { "meta", "Meta_L" }
	};
	KeyCode mods[G_N_ELEMENTS(kMods)];
	unsigned nMods = 0;
	for (const auto & m : kMods)
	{
		if (_json_bool(j, m.key))
		{
			mods[nMods++] =
				XKeysymToKeycode(dpy, XStringToKeysym(m.sym));
		}
	}
	for (unsigned i = 0; i < nMods; ++i)
		XTestFakeKeyEvent(dpy, mods[i], True, CurrentTime);
	const int clicks = dbl ? 2 : 1;
	for (int i = 0; i < clicks; ++i)
	{
		XTestFakeButtonEvent(dpy, (unsigned) button, True,
							 CurrentTime);
		XSync(dpy, False);
		usleep(20000);
		XTestFakeButtonEvent(dpy, (unsigned) button, False,
							 CurrentTime);
		XSync(dpy, False);
		if (dbl)
			usleep(40000);
	}
	for (unsigned i = 0; i < nMods; ++i)
		XTestFakeKeyEvent(dpy, mods[i], False, CurrentTime);
	XSync(dpy, False);
	return true;
}

/* a pointer drag in frame coordinates: press at x,y, move to x2,y2 in
 * "steps" hops (default 8 — enough motion events for GTK's drag
 * threshold and any mid-drag tracking), release there.  The
 * ctrl/shift/alt modifier params work like ui.click's — e.g. shift
 * keeps a table-width constant during a ruler cell-mark drag. */
static bool _m_ui_drag(const std::string & j, std::string & err)
{
	long x = 0, y = 0, x2 = 0, y2 = 0, button = 1, steps = 8;
	if (!_json_num(j, "x", x) || !_json_num(j, "y", y) ||
		!_json_num(j, "x2", x2) || !_json_num(j, "y2", y2) ||
		x < 0 || y < 0 || x > 16384 || y > 16384 ||
		x2 < 0 || y2 < 0 || x2 > 16384 || y2 > 16384)
	{
		err = "missing/bad params.x,params.y,params.x2,params.y2";
		return false;
	}
	_json_num(j, "button", button);
	if (button < 1 || button > 9)
		button = 1;
	_json_num(j, "steps", steps);
	if (steps < 1)
		steps = 1;
	if (steps > 256)
		steps = 256;
	Display * dpy = _x_display();
	Window xid = _x_frame_window();
	if (!dpy || !xid)
	{
		err = "ui.drag requires the X11 backend";
		return false;
	}
	Window root = DefaultRootWindow(dpy), child = 0;
	int rx = 0, ry = 0, rx2 = 0, ry2 = 0;
	if (!XTranslateCoordinates(dpy, xid, root, (int) x, (int) y, &rx, &ry, &child) ||
		!XTranslateCoordinates(dpy, xid, root, (int) x2, (int) y2, &rx2, &ry2, &child))
	{
		err = "coordinate translation failed";
		return false;
	}
	struct { const char * key; const char * sym; } const kMods[] = {
		{ "ctrl", "Control_L" }, { "shift", "Shift_L" },
		{ "alt", "Alt_L" }, { "meta", "Meta_L" }
	};
	KeyCode mods[G_N_ELEMENTS(kMods)];
	unsigned nMods = 0;
	for (const auto & m : kMods)
	{
		if (_json_bool(j, m.key))
		{
			mods[nMods++] =
				XKeysymToKeycode(dpy, XStringToKeysym(m.sym));
		}
	}
	XTestFakeMotionEvent(dpy, -1, rx, ry, CurrentTime);
	XSync(dpy, False);
	usleep(30000);
	for (unsigned i = 0; i < nMods; ++i)
		XTestFakeKeyEvent(dpy, mods[i], True, CurrentTime);
	XTestFakeButtonEvent(dpy, (unsigned) button, True, CurrentTime);
	XSync(dpy, False);
	usleep(30000);
	for (long s = 1; s <= steps; ++s)
	{
		const int ix = rx + (int) (((long) rx2 - rx) * s / steps);
		const int iy = ry + (int) (((long) ry2 - ry) * s / steps);
		XTestFakeMotionEvent(dpy, -1, ix, iy, CurrentTime);
		XSync(dpy, False);
		usleep(20000);
	}
	usleep(30000);
	XTestFakeButtonEvent(dpy, (unsigned) button, False, CurrentTime);
	XSync(dpy, False);
	for (unsigned i = 0; i < nMods; ++i)
		XTestFakeKeyEvent(dpy, mods[i], False, CurrentTime);
	XSync(dpy, False);
	return true;
}
#else
static bool _m_ui_key(const std::string &, std::string & err)
{
	err = "ui.key requires the X11 backend";
	return false;
}
static bool _m_ui_click(const std::string &, std::string & err)
{
	err = "ui.click requires the X11 backend";
	return false;
}
static bool _m_ui_drag(const std::string &, std::string & err)
{
	err = "ui.drag requires the X11 backend";
	return false;
}
#endif

/* constant-time-ish key compare: early-exit on length lets a
 * loopback client probe the key byte-by-byte otherwise */
static bool _key_match(const std::string & a, const std::string & b)
{
	const size_t n = a.size() > b.size() ? a.size() : b.size();
	unsigned char diff =
		static_cast<unsigned char>(a.size() ^ b.size());
	for (size_t i = 0; i < n; ++i)
	{
		const unsigned char x =
			i < a.size() ? static_cast<unsigned char>(a[i]) : 0;
		const unsigned char y =
			i < b.size() ? static_cast<unsigned char>(b[i]) : 0;
		diff |= static_cast<unsigned char>(x ^ y);
	}
	return diff == 0;
}

/* returns false when the connection must close after the reply:
 * wordcraft-compatible behaviour for auth failures, oversized
 * lines and non-JSON input (so an HTTP probe can't reach the
 * dispatcher) */
static bool _dispatch(_Conn * c, const std::string & line)
{
	long id = 0;
	_json_num(line, "id", id);

	/* anything that isn't a JSON object gets one error reply */
	size_t i = line.find_first_not_of(" \t\r\n");
	if (i == std::string::npos || line[i] != '{')
	{
		_conn_send(c, id, nullptr, "bad request");
		return false;
	}

	std::string method, key;
	_json_str(line, "method", method);
	_json_str(line, "key", key);

	if (method == "auth")
	{
		if (_key_match(key, s_ctl.key))
		{
			c->authed = true;
			if (c->auth_timer)
			{
				g_source_remove(c->auth_timer);
				c->auth_timer = 0;
			}
			_conn_send(c, id, "{}", nullptr);
		}
		else
		{
			_conn_send(c, id, nullptr, "unauthorized");
			return false;
		}
		return true;
	}

	if (!c->authed)
	{
		if (!key.empty() && _key_match(key, s_ctl.key))
			c->authed = true;
		else
		{
			_conn_send(c, id, nullptr, "unauthorized");
			return false;
		}
	}
	if (method.empty())
	{
		_conn_send(c, id, nullptr, "missing method");
		return true;
	}

	std::string err;
	if (method == "ping")
	{
		_conn_send(c, id, "\"pong\"", nullptr);
		return true;
	}
	if (method == "engine.execute")
	{
		if (_m_engine_execute(line, err))
			_conn_send(c, id, "{\"ok\":true}", nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "ui.screenshot")
	{
		std::string out;
		if (_m_screenshot(line, out, err))
			_conn_send(c, id, out.c_str(), nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "engine.commands")
	{
		std::string out;
		if (_m_engine_commands(out, err))
			_conn_send(c, id, out.c_str(), nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "document.text")
	{
		std::string out;
		if (_m_doc_text(out, err))
			_conn_send(c, id, out.c_str(), nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "document.inspect")
	{
		std::string out;
		if (_m_doc_inspect(out, err))
			_conn_send(c, id, out.c_str(), nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "document.formatinspect")
	{
		std::string out;
		if (_m_doc_fmtinspect(out, err))
			_conn_send(c, id, out.c_str(), nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "document.privacyinspect")
	{
		std::string out;
		if (_m_doc_privacyinspect(out, err))
			_conn_send(c, id, out.c_str(), nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "document.outline")
	{
		std::string out;
		if (_m_doc_outline(out, err))
			_conn_send(c, id, out.c_str(), nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "document.autosave")
	{
		std::string out;
		if (_m_doc_autosave(out, err))
			_conn_send(c, id, out.c_str(), nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "document.thesaurus")
	{
		std::string out;
		if (_m_doc_thesaurus(line, out, err))
			_conn_send(c, id, out.c_str(), nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "ui.sidepane")
	{
		std::string out;
		if (_m_ui_sidepane(out, err))
			_conn_send(c, id, out.c_str(), nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "ui.backstage")
	{
		std::string out;
		if (_m_ui_backstage(out, err))
			_conn_send(c, id, out.c_str(), nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "file.save")
	{
		if (_m_file_save(line, err))
			_conn_send(c, id, "{\"ok\":true}", nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "file.close")
	{
		if (_m_file_close(line, err))
			_conn_send(c, id, "{\"closed\":true}", nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "app.quit")
	{
		if (_m_app_quit(line, err))
			_conn_send(c, id, "{\"ok\":true}", nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "ui.focus")
	{
		if (_m_ui_focus(err))
			_conn_send(c, id, "{\"ok\":true}", nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "ui.resize")
	{
		if (_m_ui_resize(line, err))
			_conn_send(c, id, "{\"ok\":true}", nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "ui.render")
	{
		std::string out;
		if (_m_ui_render(line, out, err))
			_conn_send(c, id, out.c_str(), nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "ui.text")
	{
		if (_m_ui_text(line, err))
			_conn_send(c, id, "{\"ok\":true}", nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "ui.key")
	{
		if (_m_ui_key(line, err))
			_conn_send(c, id, "{\"ok\":true}", nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "ui.click")
	{
		if (_m_ui_click(line, err))
			_conn_send(c, id, "{\"ok\":true}", nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	if (method == "ui.drag")
	{
		if (_m_ui_drag(line, err))
			_conn_send(c, id, "{\"ok\":true}", nullptr);
		else
			_conn_send(c, id, nullptr, err.c_str());
		return true;
	}
	_conn_send(c, id, nullptr, "unknown method");
	return true;
}

/*****************************************************************/
/* connection plumbing                                            */
/*****************************************************************/

/* hard cap on one request line — the buffer is checked before a
 * newline arrives, so an endless line can never grow it past this */
static const size_t CTL_MAX_LINE = 1048576;

static void _s_chunk_ready(GObject * src, GAsyncResult * res,
						   gpointer data)
{
	_Conn * c = static_cast<_Conn *>(data);
	/* teardown cancels the pending read; the callback still runs —
	 * bail before touching released state */
	if (c->closing || !c->in)
	{
		_conn_unref(c);
		return;
	}
	GBytes * bytes = g_input_stream_read_bytes_finish(
		G_INPUT_STREAM(src), res, nullptr);
	if (!bytes || !g_bytes_get_size(bytes))
	{
		if (bytes)
			g_bytes_unref(bytes);
		_conn_close(c);
		_conn_unref(c);
		return;
	}
	gsize n = 0;
	const char * p = static_cast<const char *>(
		g_bytes_get_data(bytes, &n));
	c->buf.append(p, n);
	g_bytes_unref(bytes);

	/* dispatch every complete line the chunk carried */
	for (;;)
	{
		size_t eol = c->buf.find('\n');
		if (eol == std::string::npos)
		{
			if (c->buf.size() > CTL_MAX_LINE)
			{
				_conn_send(c, 0, nullptr, "line too long");
				_conn_close(c);
				_conn_unref(c);
				return;
			}
			break;
		}
		std::string line(c->buf, 0, eol);
		c->buf.erase(0, eol + 1);
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line.empty())
			continue;
		if (!_dispatch(c, line) || c->closing)
		{
			_conn_close(c);
			_conn_unref(c);
			return;
		}
	}
	if (c->closing)
	{
		_conn_unref(c);
		return;
	}
	_conn_ref(c);
	g_input_stream_read_bytes_async(
		c->in, 65536, G_PRIORITY_DEFAULT, c->cancellable,
		_s_chunk_ready, c);
	_conn_unref(c);
}

static gboolean _s_auth_timeout(gpointer data)
{
	_Conn * c = static_cast<_Conn *>(data);
	c->auth_timer = 0;
	if (!c->authed)
		_conn_close(c);
	return G_SOURCE_REMOVE;
}

static gboolean _s_incoming(GSocketService * /*svc*/,
							GSocketConnection * conn,
							GObject * /*src*/, gpointer /*data*/)
{
	_Conn * c = new _Conn;
	c->conn = G_SOCKET_CONNECTION(g_object_ref(conn));
	c->in = G_INPUT_STREAM(g_object_ref(
		g_io_stream_get_input_stream(G_IO_STREAM(conn))));
	c->out = g_io_stream_get_output_stream(G_IO_STREAM(conn));
	c->cancellable = g_cancellable_new();
	c->auth_timer = g_timeout_add_seconds(30, _s_auth_timeout, c);
	_conn_ref(c);
	g_input_stream_read_bytes_async(
		c->in, 65536, G_PRIORITY_DEFAULT, c->cancellable,
		_s_chunk_ready, c);
	return G_SOURCE_CONTINUE;
}

static std::string _key_path(int port)
{
	const char * dir = XAP_App::getApp()->getUserPrivateDirectory();
	char name[80];
	g_snprintf(name, sizeof(name), "/control-key.local-%d", port);
	return std::string(dir ? dir : "") + name;
}

bool abi_control_start(XAP_App * pApp, int port)
{
	if (!pApp || s_ctl.service)
		return s_ctl.service != nullptr;
	s_ctl.app = pApp;
	if (port <= 0 || port > 65535)
		return false;

	GError * ge = nullptr;
	GSocketAddress * addr = g_inet_socket_address_new_from_string(
		"127.0.0.1", static_cast<guint16>(port));
	s_ctl.service = g_socket_service_new();
	const bool ok = g_socket_listener_add_address(
		G_SOCKET_LISTENER(s_ctl.service), addr,
		G_SOCKET_TYPE_STREAM, G_SOCKET_PROTOCOL_TCP,
		nullptr, nullptr, &ge);
	g_object_unref(addr);
	if (!ok)
	{
		UT_DEBUGMSG(("control channel: %s\n",
					 ge ? ge->message : "bind failed"));
		if (ge)
			g_error_free(ge);
		g_clear_object(&s_ctl.service);
		return false;
	}

	/* per-instance auth key, next to ribbon.json — real OS entropy;
	 * a PRNG key would be guessable by another local user, and
	 * serving with a predictable key is worse than not serving */
	char key[33];
	unsigned char rnd[16];
	if (!UT_go_random_bytes(rnd, sizeof(rnd)))
	{
		g_clear_object(&s_ctl.service);
		return false;
	}
	for (int i = 0; i < 16; ++i)
		g_snprintf(key + 2 * i, 3, "%02x", rnd[i]);
	s_ctl.key = key;
	s_ctl.key_path = _key_path(port);
	gchar * dir = g_path_get_dirname(s_ctl.key_path.c_str());
	if (!dir || !*dir || g_mkdir_with_parents(dir, 0700) != 0)
	{
		g_free(dir);
		g_clear_object(&s_ctl.service);
		return false;
	}
	g_free(dir);
	/* create the key file 0600 from the start and refuse symlinks —
	 * g_file_set_contents + a later chmod leaves a window where a
	 * permissive umask exposes the key to other local users */
	{
		int kflags = O_WRONLY | O_CREAT | O_TRUNC;
#ifdef O_NOFOLLOW
		kflags |= O_NOFOLLOW;
#endif
		const int kfd = g_open(s_ctl.key_path.c_str(), kflags, 0600);
		bool wrote = false;
		if (kfd >= 0)
		{
			wrote = write(kfd, s_ctl.key.c_str(), s_ctl.key.size()) ==
				static_cast<gssize>(s_ctl.key.size());
			close(kfd);
		}
		if (!wrote)
		{
			if (kfd >= 0)
				g_remove(s_ctl.key_path.c_str());
			g_clear_object(&s_ctl.service);
			return false;
		}
	}
	/* a stale key file must never outlive the session it unlocks */
	atexit(+[] {
		if (!s_ctl.key_path.empty())
			g_remove(s_ctl.key_path.c_str());
	});

	g_signal_connect(s_ctl.service, "incoming",
					 G_CALLBACK(_s_incoming), nullptr);
	g_socket_service_start(s_ctl.service);
	g_message("control channel listening on 127.0.0.1:%d", port);
	return true;
}
