/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; -*- */

/* AbiSource Program Utilities
 * Copyright (C) 2025-2026 Abinova contributors
 *
 * Icon shapes adapted from wordcraft's crates/ui-egui/src/icons.rs
 * (https://github.com/storytold/wordcraft, MIT OR Apache-2.0) —
 * original artwork drawn in code on a 20x20 grid, two colours.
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
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ap_UnixGlyphIcons.h"
#include "ut_assert.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

/* ---------------- pen vocabulary (20x20 grid) ---------------- */

struct _GlyphPen
{
	cairo_t *cr;
	double	  s;		/* min(w,h)/20 */
	double	  ox, oy;	/* top-left of the centered grid */
	GdkRGBA	  fg;		/* line colour - theme text colour */
	GdkRGBA	  ac;		/* accent colour - theme accent or blue */
	double	  lw;		/* stroke width in grid units */
};

static void _pen_pt(const _GlyphPen & p, double x, double y,
					double *px, double *py)
{
	*px = p.ox + x * p.s;
	*py = p.oy + y * p.s;
}

static void _pen_color(cairo_t *cr, const GdkRGBA &c)
{
	cairo_set_source_rgba(cr, c.red, c.green, c.blue, c.alpha);
}

/* open polyline, stroked */
static void _pen_line_c(const _GlyphPen & p, const double *pts, int n,
						const GdkRGBA &c)
{
	double x, y;
	_pen_pt(p, pts[0], pts[1], &x, &y);
	cairo_move_to(p.cr, x, y);
	for (int i = 1; i < n; i++)
	{
		_pen_pt(p, pts[i * 2], pts[i * 2 + 1], &x, &y);
		cairo_line_to(p.cr, x, y);
	}
	_pen_color(p.cr, c);
	cairo_set_line_width(p.cr, p.lw * p.s);
	cairo_set_line_cap(p.cr, CAIRO_LINE_CAP_ROUND);
	cairo_set_line_join(p.cr, CAIRO_LINE_JOIN_ROUND);
	cairo_stroke(p.cr);
}

#define _pen_line(p, pts) \
	_pen_line_c((p), (pts), G_N_ELEMENTS(pts) / 2, (p)->fg)

/* closed outline, stroked */
static void _pen_closed(const _GlyphPen & p, const double *pts, int n,
						const GdkRGBA &c)
{
	double x, y;
	_pen_pt(p, pts[0], pts[1], &x, &y);
	cairo_move_to(p.cr, x, y);
	for (int i = 1; i < n; i++)
	{
		_pen_pt(p, pts[i * 2], pts[i * 2 + 1], &x, &y);
		cairo_line_to(p.cr, x, y);
	}
	cairo_close_path(p.cr);
	_pen_color(p.cr, c);
	cairo_set_line_width(p.cr, p.lw * p.s);
	cairo_set_line_join(p.cr, CAIRO_LINE_JOIN_ROUND);
	cairo_stroke(p.cr);
}

/* convex polygon, filled */
static void _pen_fill(const _GlyphPen & p, const double *pts, int n,
					  const GdkRGBA &c)
{
	double x, y;
	_pen_pt(p, pts[0], pts[1], &x, &y);
	cairo_move_to(p.cr, x, y);
	for (int i = 1; i < n; i++)
	{
		_pen_pt(p, pts[i * 2], pts[i * 2 + 1], &x, &y);
		cairo_line_to(p.cr, x, y);
	}
	cairo_close_path(p.cr);
	_pen_color(p.cr, c);
	cairo_fill(p.cr);
}

static void _pen_rect(const _GlyphPen & p, double x0, double y0,
					  double x1, double y1, const GdkRGBA &c)
{
	double xa, ya, xb, yb;
	_pen_pt(p, x0, y0, &xa, &ya);
	_pen_pt(p, x1, y1, &xb, &yb);
	cairo_rectangle(p.cr, xa, ya, xb - xa, yb - ya);
	_pen_color(p.cr, c);
	cairo_set_line_width(p.cr, p.lw * p.s);
	cairo_set_line_join(p.cr, CAIRO_LINE_JOIN_ROUND);
	cairo_stroke(p.cr);
}

static void _pen_frect(const _GlyphPen & p, double x0, double y0,
					   double x1, double y1, const GdkRGBA &c)
{
	double xa, ya, xb, yb;
	_pen_pt(p, x0, y0, &xa, &ya);
	_pen_pt(p, x1, y1, &xb, &yb);
	cairo_rectangle(p.cr, xa, ya, xb - xa, yb - ya);
	_pen_color(p.cr, c);
	cairo_fill(p.cr);
}

static void _pen_circle(const _GlyphPen & p, double x, double y, double r,
						const GdkRGBA &c)
{
	double px, py;
	_pen_pt(p, x, y, &px, &py);
	cairo_arc(p.cr, px, py, r * p.s, 0.0, 2.0 * G_PI);
	_pen_color(p.cr, c);
	cairo_set_line_width(p.cr, p.lw * p.s);
	cairo_stroke(p.cr);
}

static void _pen_fcircle(const _GlyphPen & p, double x, double y, double r,
						 const GdkRGBA &c)
{
	double px, py;
	_pen_pt(p, x, y, &px, &py);
	cairo_arc(p.cr, px, py, r * p.s, 0.0, 2.0 * G_PI);
	_pen_color(p.cr, c);
	cairo_fill(p.cr);
}

/* partial arc, stroked */
static void _pen_arc(const _GlyphPen & p, double x, double y, double r,
					 double a0, double a1, const GdkRGBA &c)
{
	double px, py;
	_pen_pt(p, x, y, &px, &py);
	cairo_arc(p.cr, px, py, r * p.s, a0, a1);
	_pen_color(p.cr, c);
	cairo_set_line_width(p.cr, p.lw * p.s);
	cairo_set_line_cap(p.cr, CAIRO_LINE_CAP_ROUND);
	cairo_stroke(p.cr);
}

/* centered text (the toy font API is fine for a glyph or two) */
static void _pen_text(const _GlyphPen & p, double x, double y, double size,
					  const char *text, const GdkRGBA &c, gboolean bold)
{
	cairo_select_font_face(p.cr, "sans",
						   CAIRO_FONT_SLANT_NORMAL,
						   bold ? CAIRO_FONT_WEIGHT_BOLD
								: CAIRO_FONT_WEIGHT_NORMAL);
	cairo_set_font_size(p.cr, size * p.s);
	cairo_text_extents_t ext;
	cairo_text_extents(p.cr, text, &ext);
	double px, py;
	_pen_pt(p, x, y, &px, &py);
	cairo_move_to(p.cr,
				  px - ext.x_bearing - ext.width / 2.0,
				  py - ext.y_bearing - ext.height / 2.0);
	_pen_color(p.cr, c);
	cairo_show_text(p.cr, text);
}

static void _pen_text_i(const _GlyphPen & p, double x, double y, double size,
						const char *text, const GdkRGBA &c)
{
	cairo_select_font_face(p.cr, "sans",
						   CAIRO_FONT_SLANT_ITALIC,
						   CAIRO_FONT_WEIGHT_NORMAL);
	cairo_set_font_size(p.cr, size * p.s);
	cairo_text_extents_t ext;
	cairo_text_extents(p.cr, text, &ext);
	double px, py;
	_pen_pt(p, x, y, &px, &py);
	cairo_move_to(p.cr,
				  px - ext.x_bearing - ext.width / 2.0,
				  py - ext.y_bearing - ext.height / 2.0);
	_pen_color(p.cr, c);
	cairo_show_text(p.cr, text);
}

/* horizontal paragraph lines */
static void _pen_lines(const _GlyphPen & p, double x0, double x1,
					   const double *ys, int n)
{
	for (int i = 0; i < n; i++)
	{
		const double l[] = { x0, ys[i], x1, ys[i] };
		_pen_line_c(p, l, 2, p.fg);
	}
}

/* page outline with folded corner */
static void _pen_page(const _GlyphPen & p, double x0, double y0,
					  double x1, double y1)
{
	const double o[] = { x0, y0, x1 - 4.0, y0, x1, y0 + 4.0, x1, y1, x0, y1 };
	_pen_closed(p, o, 5, p.fg);
	const double f[] = { x1 - 4.0, y0, x1 - 4.0, y0 + 4.0, x1, y0 + 4.0 };
	_pen_line_c(p, f, 3, p.fg);
}

/* fixed semantic colours (same picks as wordcraft) */
static const GdkRGBA _YELLOW = { static_cast<float>(0xF2 / 255.0), static_cast<float>(0xC8 / 255.0), static_cast<float>(0x11 / 255.0), 1.0 };
static const GdkRGBA _GREEN  = { static_cast<float>(0x2E / 255.0), static_cast<float>(0x8B / 255.0), static_cast<float>(0x57 / 255.0), 1.0 };
static const GdkRGBA _RED    = { static_cast<float>(0xD1 / 255.0), static_cast<float>(0x3B / 255.0), static_cast<float>(0x3B / 255.0), 1.0 };
static const GdkRGBA _ORANGE = { static_cast<float>(0xE0 / 255.0), static_cast<float>(0x7B / 255.0), static_cast<float>(0x1F / 255.0), 1.0 };

/* ---------------- icon shapes ---------------- */

static void _g_undo(const _GlyphPen & p)
{
	const double a[] = { 5.0, 8.0, 13.0, 8.0 };
	_pen_line_c(p, a, 2, p.fg);
	_pen_arc(p, 13.0, 12.5, 4.5, -G_PI / 2.0, G_PI / 2.0, p.fg);
	const double b[] = { 13.0, 17.0, 8.0, 17.0 };
	_pen_line_c(p, b, 2, p.fg);
	const double h[] = { 2.5, 8.0, 6.5, 4.5, 6.5, 11.5 };
	_pen_fill(p, h, 3, p.ac);
}

static void _g_redo(const _GlyphPen & p)
{
	const double a[] = { 15.0, 8.0, 7.0, 8.0 };
	_pen_line_c(p, a, 2, p.fg);
	_pen_arc(p, 7.0, 12.5, 4.5, G_PI / 2.0, 3.0 * G_PI / 2.0, p.fg);
	const double b[] = { 7.0, 17.0, 12.0, 17.0 };
	_pen_line_c(p, b, 2, p.fg);
	const double h[] = { 17.5, 8.0, 13.5, 4.5, 13.5, 11.5 };
	_pen_fill(p, h, 3, p.ac);
}

/* show/hide formatting marks — the pilcrow, like wordcraft's "pilcrow" */
static void _g_showpara(const _GlyphPen & p)
{
	_pen_text(p, 10.0, 10.5, 15.0, "\xc2\xb6", p.fg, FALSE);
}

/* small down triangle — wordcraft's "dropdown", used instead of the
 * theme's arrow inside menu/split buttons (its size varies per
 * platform: oversized on macOS) */
static void _g_dropdown(const _GlyphPen & p)
{
	const double t[] = { 5.5, 8.0, 14.5, 8.0, 10.0, 13.5 };
	_pen_fill(p, t, 3, p.fg);
}

static void _g_find(const _GlyphPen & p)
{
	_pen_circle(p, 8.5, 8.5, 5.0, p.fg);
	const double h[] = { 12.0, 12.0, 16.5, 16.5 };
	_pen_line_c(p, h, 2, p.ac);
}

static void _g_replace(const _GlyphPen & p)
{
	_pen_text(p, 6.0, 6.0, 8.0, "ab", p.fg, FALSE);
	_pen_text(p, 13.0, 15.0, 8.0, "ac", p.ac, FALSE);
	const double a[] = { 13.0, 3.5, 16.0, 3.5, 16.0, 8.5 };
	_pen_line_c(p, a, 3, p.fg);
	const double h[] = { 14.5, 7.0, 16.0, 8.5, 17.5, 7.0 };
	_pen_line_c(p, h, 3, p.fg);
}

static void _g_select_all(const _GlyphPen & p)
{
	/* selection frame + a cursor arrow picking it */
	_pen_rect(p, 2.5, 2.5, 17.5, 17.5, p.ac);
	const double a[] = { 5.0, 3.0, 5.0, 16.0, 14.0, 12.0 };
	_pen_fill(p, a, 3, p.fg);
	const double b[] = { 8.0, 13.0, 10.5, 18.0, 12.5, 17.0, 10.0, 12.0 };
	_pen_fill(p, b, 4, p.fg);
}

static void _g_goto(const _GlyphPen & p)
{
	/* text lines with an arrow landing on the middle one */
	const double ys[] = { 4.0, 8.0, 12.0, 16.0 };
	_pen_lines(p, 3.0, 11.0, ys, 4);
	const double a[] = { 12.5, 10.0, 18.0, 10.0 };
	_pen_line_c(p, a, 2, p.ac);
	const double h[] = { 15.5, 7.5, 18.0, 10.0, 15.5, 12.5 };
	_pen_line_c(p, h, 3, p.ac);
}

static void _g_save(const _GlyphPen & p)
{
	const double o[] = { 3.0, 3.0, 14.0, 3.0, 17.0, 6.0, 17.0, 17.0, 3.0, 17.0 };
	_pen_closed(p, o, 5, p.fg);
	_pen_frect(p, 6.0, 3.0, 13.0, 7.5, p.ac);
	_pen_rect(p, 6.0, 11.0, 14.0, 17.0, p.fg);
}

static void _g_open(const _GlyphPen & p)
{
	const double top[] = { 2.5, 5.0, 7.5, 5.0, 9.0, 6.5, 15.5, 6.5, 15.5, 9.0 };
	_pen_closed(p, top, 5, p.fg);
	const double l[] = { 2.5, 5.0, 2.5, 16.0 };
	_pen_line_c(p, l, 2, p.fg);
	const double flap[] = { 2.5, 16.0, 5.0, 9.0, 18.0, 9.0, 15.5, 16.0 };
	_pen_closed(p, flap, 4, p.ac);
}

static void _g_new(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 16.0, 18.0);
	const double v[] = { 10.0, 7.0, 10.0, 13.0 };
	_pen_line_c(p, v, 2, p.ac);
	const double h[] = { 7.0, 10.0, 13.0, 10.0 };
	_pen_line_c(p, h, 2, p.ac);
}

static void _g_print(const _GlyphPen & p)
{
	_pen_rect(p, 6.0, 2.5, 14.0, 7.0, p.fg);
	_pen_rect(p, 2.5, 7.0, 17.5, 14.0, p.fg);
	const double sheet[] = { 6.0, 11.5, 14.0, 11.5, 14.0, 17.5, 6.0, 17.5 };
	_pen_closed(p, sheet, 4, p.ac);
	_pen_fcircle(p, 15.0, 9.5, 0.8, p.fg);
}

static void _g_cut(const _GlyphPen & p)
{
	_pen_circle(p, 6.0, 15.0, 2.5, p.fg);
	_pen_circle(p, 14.0, 15.0, 2.5, p.fg);
	const double a[] = { 7.5, 13.0, 14.0, 3.0 };
	_pen_line_c(p, a, 2, p.fg);
	const double b[] = { 12.5, 13.0, 6.0, 3.0 };
	_pen_line_c(p, b, 2, p.fg);
}

static void _g_copy(const _GlyphPen & p)
{
	_pen_rect(p, 3.5, 3.0, 12.5, 14.0, p.fg);
	_pen_rect(p, 7.5, 6.5, 16.5, 17.5, p.ac);
}

static void _g_paste(const _GlyphPen & p)
{
	_pen_rect(p, 4.0, 3.5, 14.0, 17.0, p.fg);
	_pen_frect(p, 7.0, 2.0, 11.0, 5.0, p.ac);
	GdkRGBA tint = p.ac;
	tint.alpha = static_cast<float>(0.18);
	_pen_frect(p, 9.0, 8.0, 17.5, 18.5, tint);
	_pen_rect(p, 9.0, 8.0, 17.5, 18.5, p.ac);
	const double ys[] = { 11.0, 13.5, 16.0 };
	for (int i = 0; i < 3; i++)
	{
		const double l[] = { 10.8, ys[i], 15.8, ys[i] };
		_pen_line_c(p, l, 2, p.fg);
	}
}

static void _g_spelling(const _GlyphPen & p)
{
	_pen_text(p, 8.0, 7.0, 9.0, "abc", p.fg, TRUE);
	const double chk[] = { 5.0, 13.0, 8.5, 16.5, 16.0, 9.0 };
	_pen_line_c(p, chk, 3, _GREEN);
}

static void _g_bold(const _GlyphPen & p)
{
	_pen_text(p, 10.0, 10.5, 15.0, "B", p.fg, TRUE);
}

static void _g_italic(const _GlyphPen & p)
{
	_pen_text_i(p, 10.0, 10.5, 15.0, "I", p.fg);
}

static void _g_underline(const _GlyphPen & p)
{
	_pen_text(p, 10.0, 9.0, 14.0, "U", p.fg, FALSE);
	const double u[] = { 5.0, 17.0, 15.0, 17.0 };
	_pen_line_c(p, u, 2, p.fg);
}

static void _g_strike(const _GlyphPen & p)
{
	_pen_text(p, 10.0, 10.0, 12.0, "ab", p.fg, FALSE);
	const double s[] = { 3.0, 10.5, 17.0, 10.5 };
	_pen_line_c(p, s, 2, p.fg);
}

static void _g_align(const _GlyphPen & p, int which)
{
	const double ys0[] = { 4.0, 10.0, 16.0 };
	_pen_lines(p, 3.0, 17.0, ys0, 3);
	const double ys1[] = { 7.0, 13.0 };
	double x1 = which == 1 ? 14.0 : which == 2 ? 17.0 : 12.0;
	double x0 = which == 2 ? 8.0 : which == 1 ? 6.0 : 3.0;
	for (int i = 0; i < 2; i++)
	{
		const double l[] = { x0, ys1[i], x1, ys1[i] };
		_pen_line_c(p, l, 2, p.fg);
	}
}

static void _g_justify(const _GlyphPen & p)
{
	const double ys[] = { 4.0, 7.0, 10.0, 13.0, 16.0 };
	_pen_lines(p, 3.0, 17.0, ys, 5);
}

static void _g_indent(const _GlyphPen & p, gboolean more)
{
	const double ys[] = { 7.0, 10.0, 13.0 };
	for (int i = 0; i < 3; i++)
	{
		const double l[] = { 9.0, ys[i], 17.0, ys[i] };
		_pen_line_c(p, l, 2, p.fg);
	}
	const double top[] = { 3.0, 3.5, 17.0, 3.5 };
	const double bot[] = { 3.0, 16.5, 17.0, 16.5 };
	_pen_line_c(p, top, 2, p.fg);
	_pen_line_c(p, bot, 2, p.fg);
	if (more)
	{
		const double a[] = { 3.0, 7.0, 3.0, 13.0, 6.5, 10.0 };
		_pen_fill(p, a, 3, p.ac);
	}
	else
	{
		const double a[] = { 6.5, 7.0, 6.5, 13.0, 3.0, 10.0 };
		_pen_fill(p, a, 3, p.ac);
	}
}

static void _g_zoom(const _GlyphPen & p, gboolean in)
{
	_pen_circle(p, 8.5, 8.5, 5.5, p.fg);
	const double h[] = { 12.5, 12.5, 17.5, 17.5 };
	_pen_line_c(p, h, 2, p.ac);
	const double minus[] = { 6.0, 8.5, 11.0, 8.5 };
	_pen_line_c(p, minus, 2, p.fg);
	if (in)
	{
		const double plus[] = { 8.5, 6.0, 8.5, 11.0 };
		_pen_line_c(p, plus, 2, p.fg);
	}
}

static void _g_picture(const _GlyphPen & p)
{
	_pen_rect(p, 2.5, 4.0, 17.5, 16.0, p.fg);
	const double m1[] = { 4.0, 14.5, 8.5, 8.0, 12.0, 14.5 };
	_pen_fill(p, m1, 3, p.ac);
	const double m2[] = { 9.5, 14.5, 13.0, 10.0, 16.0, 14.5 };
	_pen_fill(p, m2, 3, _GREEN);
	_pen_fcircle(p, 13.5, 7.0, 1.5, _YELLOW);
}

static void _g_table(const _GlyphPen & p)
{
	_pen_frect(p, 3.0, 3.0, 17.0, 7.0, p.ac);
	_pen_rect(p, 3.0, 3.0, 17.0, 17.0, p.fg);
	const double r1[] = { 3.0, 7.0, 17.0, 7.0 };
	const double r2[] = { 3.0, 12.0, 17.0, 12.0 };
	const double c1[] = { 8.0, 3.0, 8.0, 17.0 };
	const double c2[] = { 12.5, 3.0, 12.5, 17.0 };
	_pen_line_c(p, r1, 2, p.fg);
	_pen_line_c(p, r2, 2, p.fg);
	_pen_line_c(p, c1, 2, p.fg);
	_pen_line_c(p, c2, 2, p.fg);
}

/* ---- Design tab icons (wordcraft's design.* set) ---- */

/* themes: four coloured squares */
static void _g_design_themes(const _GlyphPen & p)
{
	_pen_frect(p, 3.0, 3.0, 10.0, 10.0, p.ac);
	_pen_frect(p, 10.0, 3.0, 17.0, 10.0, _ORANGE);
	_pen_frect(p, 3.0, 10.0, 10.0, 17.0, _GREEN);
	_pen_frect(p, 10.0, 10.0, 17.0, 17.0, _YELLOW);
}

/* theme colours: three filled circles */
static void _g_design_themecolors(const _GlyphPen & p)
{
	_pen_fcircle(p, 7.0, 7.5, 3.5, _RED);
	_pen_fcircle(p, 13.0, 7.5, 3.5, p.ac);
	_pen_fcircle(p, 10.0, 13.0, 3.5, _GREEN);
}

/* theme fonts: "Aa" in accent */
static void _g_design_themefonts(const _GlyphPen & p)
{
	_pen_text(p, 10.0, 10.0, 13.0, "Aa", p.ac, FALSE);
}

/* style sets: accent "A" with a set-mark stroke */
static void _g_design_stylesets(const _GlyphPen & p)
{
	_pen_text(p, 10.0, 10.0, 14.0, "A", p.ac, FALSE);
	const double chk[] = { 13.0, 15.0, 17.0, 11.0 };
	_pen_line_c(p, chk, 2, p.fg);
}

/* paragraph spacing: text lines with an up/down arrow on the left */
static void _g_design_paraspacing(const _GlyphPen & p)
{
	const double ys[] = { 5.0, 9.0, 13.0, 17.0 };
	_pen_lines(p, 6.5, 17.0, ys, 4);
	const double shaft[] = { 3.0, 5.5, 3.0, 14.5 };
	_pen_line_c(p, shaft, 2, p.ac);
	const double up[] = { 1.2, 6.5, 3.0, 4.5, 4.8, 6.5 };
	_pen_line_c(p, up, 3, p.ac);
	const double dn[] = { 1.2, 13.5, 3.0, 15.5, 4.8, 13.5 };
	_pen_line_c(p, dn, 3, p.ac);
}

/* watermark: page with a washed-out bold "W" */
static void _g_design_watermark(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 16.0, 18.0);
	GdkRGBA dim = p.ac;
	dim.alpha = static_cast<float>(0.6);
	_pen_text(p, 10.0, 11.0, 7.0, "W", dim, TRUE);
}

/* page colour: page with a tinted fill block */
static void _g_design_pagecolor(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 16.0, 18.0);
	GdkRGBA tint = p.ac;
	tint.alpha = 0.5;
	_pen_frect(p, 5.0, 9.0, 15.0, 17.0, tint);
}

/* page borders: page with an accent inner frame */
static void _g_design_pageborders(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 16.0, 18.0);
	_pen_rect(p, 6.0, 6.5, 14.0, 15.5, p.ac);
}

/* set as default: a single green check stroke (wordcraft setDefault) */
static void _g_design_setdefault(const _GlyphPen & p)
{
	const double chk[] = { 4.0, 10.5, 8.5, 15.0, 16.5, 5.0 };
	_pen_line_c(p, chk, 3, _GREEN);
}

/* ---- Picture Format tab icons ---- */

/* corrections: picture with a half-tone sun badge */
static void _g_pic_corrections(const _GlyphPen & p)
{
	_pen_rect(p, 2.5, 5.0, 14.0, 15.0, p.fg);
	const double m[] = { 4.0, 13.5, 6.5, 10.0, 9.0, 13.5 };
	_pen_fill(p, m, 3, p.ac);
	_pen_circle(p, 14.0, 6.0, 3.2, _YELLOW);
	_pen_line_c(p, (const double[]){ 14.0, 1.5, 14.0, 2.5,
									 10.5, 6.0, 9.5, 6.0 }, 2, _YELLOW);
}

/* color modes: picture half-filled gray + tint */
static void _g_pic_color(const _GlyphPen & p)
{
	_pen_rect(p, 2.5, 4.0, 17.5, 16.0, p.fg);
	const double m[] = { 4.0, 14.0, 8.0, 8.5, 11.5, 14.0 };
	_pen_fill(p, m, 3, p.ac);
	_pen_fcircle(p, 13.0, 7.0, 1.5, _YELLOW);
	_pen_fcircle(p, 16.0, 13.0, 2.6, _RED);
	_pen_fcircle(p, 14.0, 16.0, 2.2, p.ac);
}

/* compress: picture with inward arrows */
static void _g_pic_compress(const _GlyphPen & p)
{
	_pen_rect(p, 3.5, 4.5, 16.5, 15.5, p.fg);
	_pen_line_c(p, (const double[]){ 4.5, 6.5, 7.5, 9.5,
									 15.5, 13.5, 12.5, 10.5 }, 2, p.ac);
	_pen_line_c(p, (const double[]){ 4.5, 9.5, 4.5, 6.5, 7.5, 6.5,
									 15.5, 10.5, 15.5, 13.5, 12.5, 13.5 }, 3, p.ac);
}

/* crop: corner ticks */
static void _g_pic_crop(const _GlyphPen & p)
{
	_pen_line_c(p, (const double[]){ 5.0, 2.0, 5.0, 13.0, 16.0, 13.0,
									 15.0, 18.0, 15.0, 7.0, 4.0, 7.0 }, 3, p.fg);
	_pen_line_c(p, (const double[]){ 9.0, 5.0, 9.0, 10.0, 12.0, 10.0 }, 2, p.ac);
}

/* rotate: circular arrow */
static void _g_pic_rotate(const _GlyphPen & p)
{
	_pen_arc(p, 10.0, 10.0, 6.0, 0.6, 4.9, p.fg);
	const double ar[] = { 15.2, 11.0, 17.5, 7.5, 13.0, 7.5 };
	_pen_fill(p, ar, 3, p.ac);
}

/* alt text: tag shape with "alt" */
static void _g_pic_alttext(const _GlyphPen & p)
{
	const double tag[] = { 4.0, 4.0, 12.0, 4.0, 18.0, 10.0, 12.0, 16.0, 4.0, 16.0 };
	_pen_closed(p, tag, 5, p.fg);
	_pen_text(p, 8.5, 11.5, 7.0, "a", p.ac, TRUE);
}

/* ---- Shape Format tab icons ---- */

/* shape fill: paint swatch with a droplet and a swatch bar
 * (wordcraft "shading") */
static void _g_shape_fill(const _GlyphPen & p)
{
	const double d[] = { 4.0, 9.0, 10.0, 3.0, 16.0, 9.0, 10.0, 15.0 };
	_pen_closed(p, d, 4, p.fg);
	_pen_fcircle(p, 16.5, 13.5, 1.6, p.ac);
	_pen_frect(p, 2.0, 16.5, 18.0, 19.0, _YELLOW);
}

/* shape outline: pencil drawing a stroke (wordcraft "pen") */
static void _g_shape_outline(const _GlyphPen & p)
{
	const double pen[] = { 4.0, 16.0, 14.0, 6.0, 16.0, 8.0,
						   6.0, 18.0, 3.5, 18.5, 4.0, 16.0 };
	_pen_closed(p, pen, 6, p.fg);
	const double tip[] = { 14.0, 6.0, 15.5, 4.5, 17.5, 6.5, 16.0, 8.0 };
	_pen_fill(p, tip, 4, p.ac);
}

/* shape effects: a square casting a soft shadow (wordcraft
 * "shapeEffects") */
static void _g_shape_effects(const _GlyphPen & p)
{
	for (int k = 2; k >= 0; k--)
	{
		GdkRGBA dim = { 0.0f, 0.0f, 0.0f,
						static_cast<float>(30.0f + (2 - k) * 20.0f) / 255.0f };
		_pen_frect(p, 7.0 - k, 7.0 - k, 18.0 + k, 18.0 + k, dim);
	}
	_pen_frect(p, 3.0, 3.0, 14.0, 14.0, p.ac);
	_pen_rect(p, 3.0, 3.0, 14.0, 14.0, p.fg);
}

/* text direction: glyph plus a vertical arrow (wordcraft
 * "textDirection") */
static void _g_shape_textdir(const _GlyphPen & p)
{
	_pen_text(p, 9.0, 10.0, 10.0, "A", p.fg, FALSE);
	const double v[] = { 15.5, 4.0, 15.5, 16.0 };
	_pen_line_c(p, v, 2, p.ac);
	const double ar[] = { 13.5, 14.0, 15.5, 16.0, 17.5, 14.0 };
	_pen_line_c(p, ar, 3, p.ac);
}

/* align text: box with centered lines and up/down arrows
 * (wordcraft "alignText") */
static void _g_shape_aligntext(const _GlyphPen & p)
{
	_pen_rect(p, 3.0, 2.5, 17.0, 17.5, p.fg);
	const double ys[] = { 9.0, 11.5 };
	_pen_lines(p, 5.5, 11.0, ys, 2);
	const double v[] = { 14.0, 5.0, 14.0, 15.0 };
	_pen_line_c(p, v, 2, p.ac);
	const double up[] = { 12.5, 6.5, 14.0, 5.0, 15.5, 6.5 };
	_pen_line_c(p, up, 3, p.ac);
	const double dn[] = { 12.5, 13.5, 14.0, 15.0, 15.5, 13.5 };
	_pen_line_c(p, dn, 3, p.ac);
}

/* ---- Draw tab icons (wordcraft Draw section) ---- */

/* select: cursor arrow — wordcraft "select" */
static void _g_draw_select(const _GlyphPen & p)
{
	const double a[] = { 5.0, 3.0, 5.0, 16.0, 14.0, 12.0 };
	_pen_fill(p, a, 3, p.fg);
	const double b[] = { 8.0, 13.0, 10.5, 18.0, 12.5, 17.0, 10.0, 12.0 };
	_pen_fill(p, b, 4, p.fg);
}

/* lasso: an irregular selection loop with its tail —
 * wordcraft "lasso" */
static void _g_draw_lasso_shape(const _GlyphPen & p)
{
	const double loop[] = { 4.0, 7.0, 9.0, 3.0, 16.0, 5.0,
							16.0, 11.0, 10.0, 13.0, 4.0, 11.0 };
	_pen_closed(p, loop, 6, p.fg);
	const double tail[] = { 6.0, 12.5, 5.0, 17.5 };
	_pen_line_c(p, tail, 2, p.ac);
}

static void _g_draw_lasso(const _GlyphPen & p)
{
	_g_draw_lasso_shape(p);
}

/* lasso delete: the lasso crossed out */
static void _g_draw_lassodelete(const _GlyphPen & p)
{
	_g_draw_lasso_shape(p);
	const double x1[] = { 13.0, 15.0, 17.5, 19.5 };
	_pen_line_c(p, x1, 2, p.ac);
	const double x2[] = { 17.5, 15.0, 13.0, 19.5 };
	_pen_line_c(p, x2, 2, p.ac);
}

/* eraser — wordcraft "eraser" */
static void _g_draw_eraser(const _GlyphPen & p)
{
	const double body[] = { 3.0, 13.0, 11.0, 5.0, 17.0, 11.0,
							11.0, 17.0, 7.0, 17.0 };
	_pen_closed(p, body, 5, p.fg);
	const double pink[] = { 3.0, 13.0, 7.0, 9.0, 13.0, 15.0,
							11.0, 17.0, 7.0, 17.0 };
	_pen_fill(p, pink, 5, p.ac);
}

/* pen — wordcraft "pen"/"pencil": nib stroke with an accent tip */
static void _g_draw_pen_nib(const _GlyphPen & p)
{
	const double pen[] = { 4.0, 16.0, 14.0, 6.0, 16.0, 8.0,
						   6.0, 18.0, 3.5, 18.5, 4.0, 16.0 };
	_pen_closed(p, pen, 6, p.fg);
	const double tip[] = { 14.0, 6.0, 15.5, 4.5, 17.5, 6.5, 16.0, 8.0 };
	_pen_fill(p, tip, 4, p.ac);
}

static void _g_draw_pen(const _GlyphPen & p)    { _g_draw_pen_nib(p); }
static void _g_draw_pencil(const _GlyphPen & p) { _g_draw_pen_nib(p); }

/* highlighter: a broad accent stroke with a fg tip */
static void _g_draw_highlighter(const _GlyphPen & p)
{
	const double mark[] = { 5.0, 15.0, 13.0, 7.0, 15.0, 9.0, 7.0, 17.0 };
	_pen_fill(p, mark, 4, p.ac);
	const double tip[] = { 13.0, 7.0, 15.0, 9.0, 17.0, 7.0, 15.0, 5.0 };
	_pen_fill(p, tip, 4, p.fg);
}

/* hide ink — wordcraft "hideInk": squiggle struck through */
static void _g_draw_hideink(const _GlyphPen & p)
{
	const double sq[] = { 3.0, 13.0, 6.0, 8.0, 9.0, 13.0, 12.0, 8.0 };
	_pen_line_c(p, sq, 4, p.ac);
	const double bar[] = { 3.0, 3.0, 17.0, 17.0 };
	_pen_line_c(p, bar, 2, p.fg);
}

/* ---- Developer tab icons (wordcraft Developer › Controls) ---- */

/* content control: a field frame holding text — wordcraft
 * "ccRichText" */
static void _g_ctl_contentcontrol(const _GlyphPen & p)
{
	_pen_rect(p, 2.5, 5.0, 17.5, 15.0, p.ac);
	_pen_text(p, 7.5, 10.0, 8.0, "A", p.fg, TRUE);
	_pen_text(p, 13.0, 10.5, 7.0, "a", p.fg, FALSE);
}

/* control properties: the info badge — wordcraft "properties" */
static void _g_info_badge(const _GlyphPen & p)
{
	_pen_circle(p, 10.0, 10.0, 7.0, p.fg);
	const double i[] = { 10.0, 9.0, 10.0, 14.5 };
	_pen_line_c(p, i, 2, p.ac);
	_pen_fcircle(p, 10.0, 6.3, 1.0, p.ac);
}

static void _g_ctl_props(const _GlyphPen & p) { _g_info_badge(p); }

/* design mode: set-square ruler — wordcraft "designMode" */
static void _g_ctl_designmode(const _GlyphPen & p)
{
	const double sq[] = { 4.0, 16.0, 16.0, 16.0, 4.0, 4.0, 4.0, 16.0 };
	_pen_line_c(p, sq, 4, p.fg);
	const double d[] = { 4.0, 12.0, 8.0, 16.0 };
	_pen_line_c(p, d, 2, p.ac);
	const double n[] = { 7.0, 13.0, 7.0, 12.0 };
	_pen_line_c(p, n, 2, p.fg);
}

/* remove: a control frame crossed out */
static void _g_ctl_remove(const _GlyphPen & p)
{
	_pen_rect(p, 2.5, 5.0, 17.5, 15.0, p.ac);
	const double x1[] = { 6.0, 7.5, 14.0, 14.5 };
	_pen_line_c(p, x1, 2, p.fg);
	const double x2[] = { 14.0, 7.5, 6.0, 14.5 };
	_pen_line_c(p, x2, 2, p.fg);
}

/* ---- View icons ---- */

/* focus mode: four corner brackets around a text line —
 * wordcraft "focus" */
static void _g_view_focusmode(const _GlyphPen & p)
{
	const double tl[] = { 3.0, 7.0, 3.0, 3.0, 7.0, 3.0 };
	_pen_line_c(p, tl, 3, p.fg);
	const double tr[] = { 13.0, 3.0, 17.0, 3.0, 17.0, 7.0 };
	_pen_line_c(p, tr, 3, p.fg);
	const double br[] = { 17.0, 13.0, 17.0, 17.0, 13.0, 17.0 };
	_pen_line_c(p, br, 3, p.fg);
	const double bl[] = { 7.0, 17.0, 3.0, 17.0, 3.0, 13.0 };
	_pen_line_c(p, bl, 3, p.fg);
	const double ys[] = { 8.5, 11.5 };
	_pen_lines(p, 7.0, 13.0, ys, 2);
}

/* read mode: open book, left leaf fg right leaf ac —
 * wordcraft "readMode" */
static void _g_view_readmode(const _GlyphPen & p)
{
	const double l[] = { 2.0, 4.0, 9.5, 5.0, 9.5, 17.0, 2.0, 16.0 };
	_pen_closed(p, l, 4, p.fg);
	const double r[] = { 18.0, 4.0, 10.5, 5.0, 10.5, 17.0, 18.0, 16.0 };
	_pen_closed(p, r, 4, p.ac);
}

/* format/styles pane: split panel with a glyph — wordcraft
 * "stylesPane" */
static void _g_view_fmtpane(const _GlyphPen & p)
{
	_pen_rect(p, 3.0, 3.0, 17.0, 17.0, p.fg);
	const double dv[] = { 11.0, 3.0, 11.0, 17.0 };
	_pen_line_c(p, dv, 2, p.fg);
	_pen_text(p, 7.0, 10.0, 8.0, "A", p.ac, FALSE);
}

/* fullscreen: a screen with arrows to its corners —
 * wordcraft "fullScreen" */
static void _g_view_fullscreen(const _GlyphPen & p)
{
	_pen_rect(p, 2.0, 3.5, 18.0, 16.5, p.fg);
	const double tl[] = { 5.0, 8.5, 5.0, 6.0, 7.5, 6.0 };
	_pen_line_c(p, tl, 3, p.ac);
	const double tr[] = { 12.5, 6.0, 15.0, 6.0, 15.0, 8.5 };
	_pen_line_c(p, tr, 3, p.ac);
	const double br[] = { 15.0, 11.5, 15.0, 14.0, 12.5, 14.0 };
	_pen_line_c(p, br, 3, p.ac);
	const double bl[] = { 7.5, 14.0, 5.0, 14.0, 5.0, 11.5 };
	_pen_line_c(p, bl, 3, p.ac);
}

/* ---- File / chrome icons ---- */

/* document template: page with a band + style mark —
 * wordcraft "documentTemplate" */
static void _g_doc_template(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 16.0, 18.0);
	_pen_frect(p, 6.0, 5.0, 11.5, 7.0, p.ac);
	_pen_text(p, 10.0, 13.0, 8.0, "A", p.ac, FALSE);
}

/* page setup: a page with a settings band */
static void _g_page_setup(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 16.0, 18.0);
	const double ys[] = { 6.0, 9.0, 12.0 };
	_pen_lines(p, 6.0, 12.0, ys, 3);
	_pen_frect(p, 5.0, 14.5, 15.0, 16.5, p.ac);
}

/* print preview: printer with a magnifier */
static void _g_print_preview(const _GlyphPen & p)
{
	_pen_rect(p, 5.0, 2.5, 12.0, 6.5, p.fg);
	_pen_rect(p, 2.5, 6.5, 15.5, 13.0, p.fg);
	const double sh[] = { 5.0, 10.5, 12.0, 10.5, 12.0, 15.5, 5.0, 15.5 };
	_pen_closed(p, sh, 4, p.ac);
	_pen_circle(p, 14.5, 14.5, 3.0, p.fg);
	const double h[] = { 16.6, 16.6, 19.0, 19.0 };
	_pen_line_c(p, h, 2, p.fg);
}

/* open recent: folder with a clock */
static void _g_open_recent(const _GlyphPen & p)
{
	const double top[] = { 2.0, 5.0, 7.0, 5.0, 8.5, 6.5, 13.5, 6.5, 13.5, 9.0 };
	_pen_closed(p, top, 5, p.fg);
	const double flap[] = { 2.0, 16.0, 4.5, 9.0, 13.5, 9.0, 11.5, 16.0 };
	_pen_closed(p, flap, 4, p.ac);
	_pen_circle(p, 14.5, 13.5, 4.2, p.fg);
	const double hh[] = { 14.5, 13.5, 14.5, 11.0, 16.5, 13.5 };
	_pen_line_c(p, hh, 3, p.fg);
}

/* revert: page with a turning arrow */
static void _g_doc_revert(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 14.0, 16.0);
	_pen_arc(p, 13.0, 13.0, 4.0, G_PI / 2.0, 3.0 * G_PI / 2.0, p.ac);
	const double h[] = { 9.0, 9.0, 9.0, 5.5, 12.0, 7.5 };
	_pen_fill(p, h, 3, p.ac);
}

/* window close: a simple X */
static void _g_window_close(const _GlyphPen & p)
{
	const double x1[] = { 5.0, 5.0, 15.0, 15.0 };
	_pen_line_c(p, x1, 2, p.fg);
	const double x2[] = { 15.0, 5.0, 5.0, 15.0 };
	_pen_line_c(p, x2, 2, p.fg);
}

/* find location (inspect doc): a map pin */
static void _g_find_location(const _GlyphPen & p)
{
	const double pin[] = { 10.0, 17.5, 4.5, 9.0, 4.5, 4.5,
						   15.5, 4.5, 15.5, 9.0, 10.0, 17.5 };
	_pen_fill(p, pin, 6, p.ac);
	_pen_circle(p, 10.0, 7.5, 3.0, p.fg);
	_pen_fcircle(p, 10.0, 7.5, 1.2, p.fg);
}

/* gear wheel (options / system prefs) — wordcraft "options" */
static void _g_gear(const _GlyphPen & p)
{
	for (int k = 0; k < 8; ++k)
	{
		const double t = k * G_PI / 4.0;
		const double c1 = t - 0.28, c2 = t + 0.28;
		const double r1 = 5.0, r2 = 8.2;
		const double spoke[] = {
			10.0 + r1 * cos(c1), 10.0 + r1 * sin(c1),
			10.0 + r2 * cos(t - 0.17), 10.0 + r2 * sin(t - 0.17),
			10.0 + r2 * cos(t + 0.17), 10.0 + r2 * sin(t + 0.17),
			10.0 + r1 * cos(c2), 10.0 + r1 * sin(c2) };
		(void)c1; (void)c2;
		_pen_fill(p, spoke, 4, p.fg);
	}
	_pen_circle(p, 10.0, 10.0, 5.5, p.fg);
	_pen_circle(p, 10.0, 10.0, 2.2, p.ac);
}

/* text editor (RDF editor): a page being written on */
static void _g_text_editor(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 15.0, 17.0);
	const double ys[] = { 6.5, 9.5 };
	_pen_lines(p, 6.0, 12.0, ys, 2);
	const double pn[] = { 7.0, 14.5, 12.5, 9.0 };
	_pen_line_c(p, pn, 2, p.ac);
}

/* application exit: a door with an arrow leaving */
static void _g_app_exit(const _GlyphPen & p)
{
	_pen_rect(p, 3.0, 3.0, 11.0, 17.0, p.fg);
	const double ar[] = { 8.0, 10.0, 17.5, 10.0 };
	_pen_line_c(p, ar, 2, p.ac);
	const double hh[] = { 15.0, 7.5, 17.5, 10.0, 15.0, 12.5 };
	_pen_line_c(p, hh, 3, p.ac);
}

/* system search: magnifier */
static void _g_sys_search(const _GlyphPen & p)
{
	_pen_circle(p, 9.0, 9.0, 5.0, p.fg);
	const double h[] = { 12.5, 12.5, 17.0, 17.0 };
	_pen_line_c(p, h, 2, p.ac);
}

/* update available: circular arrow */
static void _g_update_avail(const _GlyphPen & p)
{
	_pen_arc(p, 10.0, 10.0, 6.0, -0.6, 4.4, p.fg);
	const double h1[] = { 15.6, 6.5, 16.5, 11.0, 12.5, 9.0 };
	_pen_fill(p, h1, 3, p.ac);
	_pen_fcircle(p, 10.0, 10.0, 1.8, p.ac);
}

/* help contents: ring with a question mark — wordcraft "help" */
static void _g_help_contents(const _GlyphPen & p)
{
	_pen_circle(p, 10.0, 10.0, 7.0, p.fg);
	_pen_text(p, 10.0, 10.0, 10.0, "?", p.ac, TRUE);
}

/* help about: ring with an i */
static void _g_help_about(const _GlyphPen & p)
{
	_pen_circle(p, 10.0, 10.0, 7.0, p.fg);
	const double i[] = { 10.0, 9.0, 10.0, 14.0 };
	_pen_line_c(p, i, 2, p.ac);
	_pen_fcircle(p, 10.0, 6.2, 1.0, p.ac);
}

/* warning: triangle with a bang */
static void _g_dialog_warning(const _GlyphPen & p)
{
	const double tri[] = { 10.0, 2.5, 17.5, 16.5, 2.5, 16.5 };
	_pen_closed(p, tri, 3, p.fg);
	const double b[] = { 10.0, 7.0, 10.0, 11.5 };
	_pen_line_c(p, b, 2, p.ac);
	_pen_fcircle(p, 10.0, 14.0, 0.9, p.ac);
}

/* color preferences: a palette dot circle */
static void _g_pref_color(const _GlyphPen & p)
{
	_pen_circle(p, 10.0, 10.0, 7.0, p.fg);
	_pen_fcircle(p, 10.0, 6.5, 1.2, p.ac);
	_pen_fcircle(p, 13.5, 10.0, 1.2, p.ac);
	_pen_fcircle(p, 10.0, 13.5, 1.2, p.ac);
	_pen_fcircle(p, 6.5, 10.0, 1.2, p.ac);
}

/* wallpaper: landscape picture */
static void _g_pref_wallpaper(const _GlyphPen & p)
{
	_pen_rect(p, 3.0, 4.5, 17.0, 15.5, p.fg);
	const double mtn[] = { 4.0, 13.0, 8.0, 7.5, 11.0, 11.0,
						   13.0, 8.5, 16.0, 13.0 };
	_pen_line_c(p, mtn, 5, p.ac);
	_pen_fcircle(p, 13.5, 7.0, 1.2, p.ac);
}

/* sidebar: a panel with a filled side column */
static void _g_sidebar(const _GlyphPen & p)
{
	_pen_rect(p, 3.0, 3.0, 17.0, 17.0, p.fg);
	_pen_frect(p, 12.0, 3.0, 17.0, 17.0, p.ac);
}

/* font preferences: A + small square */
static void _g_pref_font(const _GlyphPen & p)
{
	_pen_text(p, 8.5, 10.5, 13.0, "A", p.fg, FALSE);
	_pen_frect(p, 13.5, 13.5, 17.5, 17.5, p.ac);
}

/* clear: a page crossed out */
static void _g_edit_clear(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 16.0, 18.0);
	const double x1[] = { 6.5, 6.5, 13.5, 13.5 };
	_pen_line_c(p, x1, 2, p.ac);
	const double x2[] = { 13.5, 6.5, 6.5, 13.5 };
	_pen_line_c(p, x2, 2, p.ac);
}

/* new window: two overlapping windows */
static void _g_window_new(const _GlyphPen & p)
{
	_pen_rect(p, 3.0, 6.0, 13.0, 16.5, p.fg);
	_pen_rect(p, 7.0, 3.5, 17.0, 12.0, p.ac);
}

/* paragraph borders: framed square */
static void _g_fmt_borders(const _GlyphPen & p)
{
	_pen_rect(p, 3.0, 3.0, 17.0, 17.0, p.fg);
	const double ys[] = { 8.0, 12.0 };
	_pen_lines(p, 6.0, 14.0, ys, 2);
	_pen_frect(p, 3.0, 3.0, 17.0, 5.0, p.ac);
}

/* sort ascending: A>Z with a down arrow */
static void _g_sort_asc(const _GlyphPen & p)
{
	_pen_text(p, 7.0, 7.0, 7.0, "A", p.fg, FALSE);
	_pen_text(p, 7.0, 14.5, 7.0, "Z", p.fg, FALSE);
	const double v[] = { 15.0, 4.0, 15.0, 16.0 };
	_pen_line_c(p, v, 2, p.ac);
	const double h[] = { 13.0, 13.0, 15.0, 16.0, 17.0, 13.0 };
	_pen_line_c(p, h, 3, p.ac);
}

/* ---- remaining toolbar (tb_*) icons, wordcraft shapes ---- */

/* format painter: paint roller */
static void _g_tb_paint(const _GlyphPen & p)
{
	_pen_rect(p, 3.0, 4.0, 15.0, 8.0, p.fg);
	const double s[] = { 9.0, 8.0, 9.0, 11.0 };
	_pen_line_c(p, s, 2, p.fg);
	_pen_frect(p, 7.0, 11.0, 11.0, 17.0, p.ac);
}

/* N text columns */
static void _g_tb_cols(const _GlyphPen & p, int n)
{
	const double ys[] = { 4.0, 7.0, 10.0, 13.0, 16.0 };
	for (int i = 0; i < n; ++i)
		_pen_lines(p, 2.5 + i * (15.0 / n), 2.5 + (i + 1) * (15.0 / n) - 2.0,
				   ys, 5);
}
static void _g_tb_1col(const _GlyphPen & p) { _g_tb_cols(p, 1); }
static void _g_tb_2col(const _GlyphPen & p) { _g_tb_cols(p, 2); }
static void _g_tb_3col(const _GlyphPen & p) { _g_tb_cols(p, 3); }

/* bullets/numbers/dashed lists — wordcraft bullets/numbering */
static void _g_tb_bullets(const _GlyphPen & p)
{
	const double ys[] = { 5.0, 10.0, 15.0 };
	for (int i = 0; i < 3; ++i)
	{
		_pen_fcircle(p, 4.0, ys[i], 1.4, i == 0 ? p.ac : p.fg);
		const double l[] = { 7.5, ys[i], 17.0, ys[i] };
		_pen_line_c(p, l, 2, p.fg);
	}
}
static void _g_tb_numbers(const _GlyphPen & p)
{
	static const char *d[] = { "1", "2", "3" };
	const double ys[] = { 5.0, 10.0, 15.0 };
	for (int i = 0; i < 3; ++i)
	{
		_pen_text(p, 4.0, ys[i], 6.0, d[i], i == 0 ? p.ac : p.fg, TRUE);
		const double l[] = { 7.5, ys[i], 17.0, ys[i] };
		_pen_line_c(p, l, 2, p.fg);
	}
}
static void _g_tb_dashed(const _GlyphPen & p)
{
	const double ys[] = { 5.0, 10.0, 15.0 };
	for (int i = 0; i < 3; ++i)
	{
		const double dh[] = { 3.0, ys[i], 6.0, ys[i] };
		_pen_line_c(p, dh, 2, i == 0 ? p.ac : p.fg);
		const double l[] = { 8.0, ys[i], 17.0, ys[i] };
		_pen_line_c(p, l, 2, p.fg);
	}
}

/* highlight/font color — wordcraft highlight/fontcolor */
static void _g_tb_textbg(const _GlyphPen & p)
{
	const double mk[] = { 5.0, 12.0, 11.0, 4.0, 14.0, 7.0, 8.0, 15.0 };
	_pen_fill(p, mk, 4, p.fg);
	const double tb[] = { 5.0, 12.0, 3.5, 15.0, 8.0, 15.0 };
	_pen_line_c(p, tb, 3, p.fg);
	_pen_frect(p, 2.0, 16.5, 18.0, 19.0, p.ac);
}
static void _g_tb_textfg(const _GlyphPen & p)
{
	_pen_text(p, 10.0, 9.0, 14.0, "A", p.fg, FALSE);
	_pen_frect(p, 2.0, 16.5, 18.0, 19.0, p.ac);
}

/* generic table + badge variants (add/delete row/col, merge/split) */
static void _g_tb_table_base(const _GlyphPen & p)
{
	_pen_rect(p, 3.0, 4.0, 15.0, 14.0, p.fg);
	const double h[] = { 3.0, 9.0, 15.0, 9.0 };
	_pen_line_c(p, h, 2, p.fg);
	const double v[] = { 9.0, 4.0, 9.0, 14.0 };
	_pen_line_c(p, v, 2, p.fg);
}
static void _g_tb_badge(const _GlyphPen & p, gboolean plus, double x, double y)
{
	_pen_circle(p, x, y, 3.0, p.ac);
	if (plus)
	{
		const double pv[] = { x, y - 1.7, x, y + 1.7 };
		const double ph[] = { x - 1.7, y, x + 1.7, y };
		_pen_line_c(p, pv, 2, p.fg); _pen_line_c(p, ph, 2, p.fg);
	}
	else
	{
		const double a[] = { x - 1.5, y - 1.5, x + 1.5, y + 1.5 };
		const double b[] = { x + 1.5, y - 1.5, x - 1.5, y + 1.5 };
		_pen_line_c(p, a, 2, p.fg); _pen_line_c(p, b, 2, p.fg);
	}
}
static void _g_tb_addrow(const _GlyphPen & p)    { _g_tb_table_base(p); _g_tb_badge(p, TRUE, 14.5, 15.5); }
static void _g_tb_addcol(const _GlyphPen & p)    { _g_tb_table_base(p); _g_tb_badge(p, TRUE, 14.5, 5.0); }
static void _g_tb_delrow(const _GlyphPen & p)    { _g_tb_table_base(p); _g_tb_badge(p, FALSE, 14.5, 15.5); }
static void _g_tb_delcol(const _GlyphPen & p)    { _g_tb_table_base(p); _g_tb_badge(p, FALSE, 14.5, 5.0); }
static void _g_tb_merge(const _GlyphPen & p)
{
	_pen_rect(p, 3.0, 5.0, 17.0, 15.0, p.fg);
	const double m[] = { 5.0, 10.0, 15.0, 10.0 };
	_pen_line_c(p, m, 2, p.ac);
}
static void _g_tb_split(const _GlyphPen & p)
{
	_pen_rect(p, 3.0, 5.0, 17.0, 15.0, p.fg);
	const double v[] = { 10.0, 5.0, 10.0, 15.0 };
	_pen_line_c(p, v, 2, p.ac);
}

/* hyperlink: two interlocking loops — wordcraft "link" */
static void _g_tb_hyperlink(const _GlyphPen & p)
{
	_pen_arc(p, 7.5, 10.0, 4.0, G_PI / 2.0, 3.0 * G_PI / 2.0, p.fg);
	_pen_arc(p, 12.5, 10.0, 4.0, -G_PI / 2.0, G_PI / 2.0, p.ac);
	const double m[] = { 7.5, 10.0, 12.5, 10.0 };
	_pen_line_c(p, m, 2, p.ac);
}

/* anchor: a bookmark flag */
static void _g_tb_anchor(const _GlyphPen & p)
{
	const double f[] = { 6.0, 3.0, 14.0, 3.0, 14.0, 17.0,
						 10.0, 13.0, 6.0, 17.0 };
	_pen_closed(p, f, 5, p.fg);
	_pen_frect(p, 6.0, 3.0, 14.0, 6.5, p.ac);
}

/* overline: A with a bar above */
static void _g_tb_overline(const _GlyphPen & p)
{
	const double o[] = { 4.0, 3.5, 16.0, 3.5 };
	_pen_line_c(p, o, 2, p.ac);
	_pen_text(p, 10.0, 11.5, 13.0, "A", p.fg, FALSE);
}

/* super/subscript — wordcraft superscript/subscript */
static void _g_tb_sup(const _GlyphPen & p)
{
	_pen_text(p, 8.0, 11.0, 13.0, "x", p.fg, FALSE);
	_pen_text(p, 15.0, 5.0, 8.0, "2", p.ac, TRUE);
}
static void _g_tb_sub(const _GlyphPen & p)
{
	_pen_text(p, 8.0, 9.0, 13.0, "x", p.fg, FALSE);
	_pen_text(p, 15.0, 14.5, 8.0, "2", p.ac, TRUE);
}

/* omega symbol */
static void _g_tb_symbol(const _GlyphPen & p)
{
	_pen_text(p, 10.0, 10.0, 17.0, "\xce\xa9", p.fg, FALSE);
}

/* para spacing before: lines with a gap marker */
static void _g_tb_para0(const _GlyphPen & p)
{
	const double ys[] = { 10.0, 13.0, 16.0 };
	_pen_lines(p, 3.0, 15.0, ys, 3);
	const double z[] = { 4.0, 5.5, 14.0, 5.5 };
	_pen_line_c(p, z, 2, p.ac);
}
static void _g_tb_para12(const _GlyphPen & p)
{
	const double ys[] = { 10.0, 13.0, 16.0 };
	_pen_lines(p, 3.0, 15.0, ys, 3);
	_pen_frect(p, 3.0, 4.5, 15.0, 6.5, p.ac);
}

/* line spacing variants: lines + up/down arrow */
static void _g_tb_spacing(const _GlyphPen & p, int lines)
{
	const double ys[] = { 5.0, 10.0, 15.0 };
	const double v[] = { 15.5, 4.0, 15.5, 16.0 };
	const double up[] = { 13.5, 6.5, 15.5, 4.0, 17.5, 6.5 };
	const double dn[] = { 13.5, 13.5, 15.5, 16.0, 17.5, 13.5 };
	for (int i = 0; i < lines; ++i)
	{
		const double l[] = { 3.0, ys[i], 11.0, ys[i] };
		_pen_line_c(p, l, 2, p.fg);
	}
	_pen_line_c(p, v, 2, p.ac);
	_pen_line_c(p, up, 3, p.ac);
	_pen_line_c(p, dn, 3, p.ac);
}
static void _g_tb_sp1(const _GlyphPen & p) { _g_tb_spacing(p, 1); }
static void _g_tb_sp15(const _GlyphPen & p) { _g_tb_spacing(p, 2); }
static void _g_tb_sp2(const _GlyphPen & p) { _g_tb_spacing(p, 3); }

/* text direction — wordcraft textLtr/textRtl */
static void _g_tb_dir_ltr(const _GlyphPen & p)
{
	const double y1[] = { 4.0, 8.0 };
	_pen_lines(p, 3.0, 14.0, y1, 2);
	const double y2[] = { 12.0 };
	_pen_lines(p, 3.0, 10.0, y2, 1);
	const double ar[] = { 3.0, 16.5, 16.5, 16.5 };
	_pen_line_c(p, ar, 2, p.ac);
	const double hd[] = { 13.5, 14.0, 16.5, 16.5, 13.5, 19.0 };
	_pen_line_c(p, hd, 3, p.ac);
}
static void _g_tb_dir_rtl(const _GlyphPen & p)
{
	const double y1[] = { 4.0, 8.0 };
	_pen_lines(p, 6.0, 17.0, y1, 2);
	const double y2[] = { 12.0 };
	_pen_lines(p, 10.0, 17.0, y2, 1);
	const double ar[] = { 17.0, 16.5, 3.5, 16.5 };
	_pen_line_c(p, ar, 2, p.ac);
	const double hd[] = { 6.5, 14.0, 3.5, 16.5, 6.5, 19.0 };
	_pen_line_c(p, hd, 3, p.ac);
}

/* header/footer — wordcraft header/footer/remove variants */
static void _g_tb_header(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 16.0, 18.0);
	_pen_frect(p, 5.5, 5.0, 14.5, 7.5, p.ac);
	const double ys[] = { 11.0, 13.5 };
	_pen_lines(p, 6.0, 14.0, ys, 2);
}
static void _g_tb_footer(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 16.0, 18.0);
	const double ys[] = { 6.5, 9.0 };
	_pen_lines(p, 6.0, 14.0, ys, 2);
	_pen_frect(p, 5.5, 13.0, 14.5, 15.5, p.ac);
}
static void _g_tb_rmheader(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 16.0, 18.0);
	const double ys[] = { 11.0, 13.5 };
	_pen_lines(p, 6.0, 14.0, ys, 2);
	const double x1[] = { 5.5, 5.0, 14.5, 8.0 };
	_pen_line_c(p, x1, 2, p.ac);
	const double x2[] = { 14.5, 5.0, 5.5, 8.0 };
	_pen_line_c(p, x2, 2, p.ac);
}
static void _g_tb_rmfooter(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 16.0, 18.0);
	const double ys[] = { 6.5, 9.0 };
	_pen_lines(p, 6.0, 14.0, ys, 2);
	const double x1[] = { 5.5, 13.0, 14.5, 16.0 };
	_pen_line_c(p, x1, 2, p.ac);
	const double x2[] = { 14.5, 13.0, 5.5, 16.0 };
	_pen_line_c(p, x2, 2, p.ac);
}

/* revision family: marked-up page variants */
static void _g_tb_rev_page(const _GlyphPen & p)
{
	_pen_page(p, 4.0, 2.0, 16.0, 18.0);
	const double ys[] = { 7.0, 10.0, 13.0 };
	_pen_lines(p, 6.0, 13.0, ys, 3);
}
static void _g_tb_revnew(const _GlyphPen & p)
{
	_g_tb_rev_page(p); _g_tb_badge(p, TRUE, 15.0, 15.0);
}
static void _g_tb_revsel(const _GlyphPen & p)
{
	_g_tb_rev_page(p); _pen_circle(p, 14.0, 13.0, 3.5, p.ac);
}
static void _g_tb_revshow(const _GlyphPen & p)
{
	_g_tb_rev_page(p);
	const double ch[] = { 11.0, 15.0, 13.5, 17.5, 18.0, 12.5 };
	_pen_line_c(p, ch, 3, p.ac);
}
static void _g_tb_revprev(const _GlyphPen & p)
{
	_g_tb_rev_page(p);
	const double a[] = { 16.0, 11.0, 16.0, 17.0 };
	_pen_line_c(p, a, 2, p.ac);
	const double h[] = { 14.0, 13.5, 16.0, 11.0, 18.0, 13.5 };
	_pen_line_c(p, h, 3, p.ac);
}
static void _g_tb_revnext(const _GlyphPen & p)
{
	_g_tb_rev_page(p);
	const double a[] = { 16.0, 9.0, 16.0, 15.0 };
	_pen_line_c(p, a, 2, p.ac);
	const double h[] = { 14.0, 12.5, 16.0, 15.0, 18.0, 12.5 };
	_pen_line_c(p, h, 3, p.ac);
}

/* semantic-item tags: labelled lozenge variants */
static void _g_tb_semtag(const _GlyphPen & p)
{
	const double t[] = { 3.0, 6.0, 12.0, 6.0, 17.0, 10.0,
						 12.0, 14.0, 3.0, 14.0 };
	_pen_closed(p, t, 5, p.fg);
	_pen_fcircle(p, 6.0, 10.0, 1.3, p.ac);
}
static void _g_tb_semthis(const _GlyphPen & p) { _g_tb_semtag(p); }
static void _g_tb_semnext(const _GlyphPen & p)
{
	_g_tb_semtag(p);
	const double a[] = { 14.0, 15.5, 17.5, 17.5, 14.0, 19.5 };
	_pen_line_c(p, a, 3, p.ac);
}
static void _g_tb_semprev(const _GlyphPen & p)
{
	_g_tb_semtag(p);
	const double a[] = { 6.0, 15.5, 2.5, 17.5, 6.0, 19.5 };
	_pen_line_c(p, a, 3, p.ac);
}
static void _g_tb_semedit(const _GlyphPen & p)
{
	_g_tb_semtag(p);
	const double pn[] = { 11.0, 17.0, 16.0, 12.0 };
	_pen_line_c(p, pn, 2, p.ac);
}
static void _g_tb_semapply(const _GlyphPen & p)
{
	_g_tb_semtag(p);
	const double ch[] = { 11.5, 15.5, 14.0, 18.0, 18.5, 12.5 };
	_pen_line_c(p, ch, 3, p.ac);
}

/* ---------------- name table ---------------- */

typedef void (*_GlyphDraw)(const _GlyphPen &);

struct _GlyphEntry
{
	const char *name;
	_GlyphDraw  draw;
};

static void _g_align_left(const _GlyphPen & p)   { _g_align(p, 0); }
static void _g_align_center(const _GlyphPen & p) { _g_align(p, 1); }
static void _g_align_right(const _GlyphPen & p)  { _g_align(p, 2); }
static void _g_indent_more(const _GlyphPen & p)  { _g_indent(p, TRUE); }
static void _g_indent_less(const _GlyphPen & p)  { _g_indent(p, FALSE); }
static void _g_zoom_in(const _GlyphPen & p)      { _g_zoom(p, TRUE); }
static void _g_zoom_out(const _GlyphPen & p)     { _g_zoom(p, FALSE); }

static const _GlyphEntry _glyphs[] =
{
	{ "edit-undo",					_g_undo },
	{ "edit-redo",					_g_redo },
	{ "tb_view_showpara",			_g_showpara },
	{ "pan-down",					_g_dropdown },
	{ "edit-find",					_g_find },
	{ "edit-find-replace",			_g_replace },
	{ "edit-select-all",			_g_select_all },
	{ "go-jump",					_g_goto },
	{ "document-save",				_g_save },
	{ "document-save-as",			_g_save },
	{ "document-open",				_g_open },
	{ "document-new",				_g_new },
	{ "document-print",				_g_print },
	{ "edit-cut",					_g_cut },
	{ "edit-copy",					_g_copy },
	{ "edit-paste",					_g_paste },
	{ "tools-check-spelling",		_g_spelling },
	{ "format-text-bold",			_g_bold },
	{ "format-text-italic",			_g_italic },
	{ "format-text-underline",		_g_underline },
	{ "format-text-strikethrough",	_g_strike },
	{ "format-justify-left",		_g_align_left },
	{ "format-justify-center",		_g_align_center },
	{ "format-justify-right",		_g_align_right },
	{ "format-justify-fill",		_g_justify },
	{ "format-indent-more",			_g_indent_more },
	{ "format-indent-less",			_g_indent_less },
	{ "zoom-in",					_g_zoom_in },
	{ "zoom-out",					_g_zoom_out },
	{ "insert-image",				_g_picture },
	{ "insert-table",				_g_table },
	{ "abinova-design-themes",		_g_design_themes },
	{ "abinova-design-themecolors",	_g_design_themecolors },
	{ "abinova-design-themefonts",	_g_design_themefonts },
	{ "abinova-design-stylesets",	_g_design_stylesets },
	{ "abinova-design-paraspacing",	_g_design_paraspacing },
	{ "abinova-design-watermark",	_g_design_watermark },
	{ "abinova-design-pagecolor",	_g_design_pagecolor },
	{ "abinova-design-pageborders",	_g_design_pageborders },
	{ "abinova-design-setdefault",	_g_design_setdefault },
	{ "abinova-picture-corrections",	_g_pic_corrections },
	{ "abinova-picture-color",		_g_pic_color },
	{ "abinova-picture-compress",	_g_pic_compress },
	{ "abinova-picture-crop",		_g_pic_crop },
	{ "abinova-picture-rotate",	_g_pic_rotate },
	{ "abinova-picture-alttext",	_g_pic_alttext },
	{ "abinova-shape-fill",		_g_shape_fill },
	{ "abinova-shape-outline",	_g_shape_outline },
	{ "abinova-shape-effects",	_g_shape_effects },
	{ "abinova-shape-textdir",	_g_shape_textdir },
	{ "abinova-shape-aligntext",_g_shape_aligntext },
	{ "abinova-draw-select",	_g_draw_select },
	{ "abinova-draw-lasso",		_g_draw_lasso },
	{ "abinova-draw-lassodelete",	_g_draw_lassodelete },
	{ "abinova-draw-eraser",	_g_draw_eraser },
	{ "abinova-draw-pen",		_g_draw_pen },
	{ "abinova-draw-pencil",	_g_draw_pencil },
	{ "abinova-draw-highlighter",	_g_draw_highlighter },
	{ "abinova-draw-hideink",	_g_draw_hideink },
	{ "abinova-ctl-contentcontrol",	_g_ctl_contentcontrol },
	{ "abinova-ctl-props",		_g_ctl_props },
	{ "abinova-ctl-designmode",	_g_ctl_designmode },
	{ "abinova-ctl-remove",		_g_ctl_remove },
	{ "abinova-view-focusmode",	_g_view_focusmode },
	{ "abinova-view-readmode",	_g_view_readmode },
	{ "abinova-view-fmtpane",	_g_view_fmtpane },
	{ "x-office-document-template",	_g_doc_template },
	{ "document-page-setup",	_g_page_setup },
	{ "document-print-preview",	_g_print_preview },
	{ "document-open-recent",	_g_open_recent },
	{ "document-revert",		_g_doc_revert },
	{ "window-close",		_g_window_close },
	{ "dialog-information",		_g_info_badge },
	{ "find-location",		_g_find_location },
	{ "preferences-system",		_g_gear },
	{ "accessories-text-editor",	_g_text_editor },
	{ "application-exit",		_g_app_exit },
	{ "system-search",		_g_sys_search },
	{ "software-update-available",	_g_update_avail },
	{ "help-contents",		_g_help_contents },
	{ "help-about",			_g_help_about },
	{ "dialog-warning",		_g_dialog_warning },
	{ "preferences-color",		_g_pref_color },
	{ "preferences-desktop-wallpaper",	_g_pref_wallpaper },
	{ "sidebar-show",		_g_sidebar },
	{ "preferences-desktop-font",	_g_pref_font },
	{ "edit-clear",			_g_edit_clear },
	{ "window-new",			_g_window_new },
	{ "tb_fmt_borders",		_g_fmt_borders },
	{ "view-sort-ascending",	_g_sort_asc },
	{ "view-fullscreen",		_g_view_fullscreen },
	{ "tb_stock_paint",		_g_tb_paint },
	{ "tb_1column",			_g_tb_1col },
	{ "tb_2column",			_g_tb_2col },
	{ "tb_3column",			_g_tb_3col },
	{ "tb_insert_graphic",		_g_picture },
	{ "tb_lists_bullets",		_g_tb_bullets },
	{ "tb_lists_numbers",		_g_tb_numbers },
	{ "tb_lists_dashed",		_g_tb_dashed },
	{ "tb_text_bgcolor",		_g_tb_textbg },
	{ "tb_text_fgcolor",		_g_tb_textfg },
	{ "tb_insert_table",		_g_table },
	{ "tb_add_row",			_g_tb_addrow },
	{ "tb_add_column",		_g_tb_addcol },
	{ "tb_delete_row",		_g_tb_delrow },
	{ "tb_delete_column",		_g_tb_delcol },
	{ "tb_merge_cells",		_g_tb_merge },
	{ "tb_split_cells",		_g_tb_split },
	{ "tb_hyperlink",		_g_tb_hyperlink },
	{ "tb_anchor",			_g_tb_anchor },
	{ "tb_text_overline",		_g_tb_overline },
	{ "tb_text_superscript",	_g_tb_sup },
	{ "tb_text_subscript",		_g_tb_sub },
	{ "tb_symbol",			_g_tb_symbol },
	{ "tb_para_0before",		_g_tb_para0 },
	{ "tb_para_12before",		_g_tb_para12 },
	{ "tb_line_single_space",	_g_tb_sp1 },
	{ "tb_line_middle_space",	_g_tb_sp15 },
	{ "tb_line_double_space",	_g_tb_sp2 },
	{ "tb_text_direction_ltr",	_g_tb_dir_ltr },
	{ "tb_text_direction_rtl",	_g_tb_dir_rtl },
	{ "tb_text_dom_direction_rtl",	_g_tb_dir_rtl },
	{ "tb_edit_editheader",		_g_tb_header },
	{ "tb_edit_editfooter",		_g_tb_footer },
	{ "tb_edit_removeheader",	_g_tb_rmheader },
	{ "tb_edit_removefooter",	_g_tb_rmfooter },
	{ "tb_revision_new",		_g_tb_revnew },
	{ "tb_revision_select",		_g_tb_revsel },
	{ "tb_revision_show_final",	_g_tb_revshow },
	{ "tb_revision_find_prev",	_g_tb_revprev },
	{ "tb_revision_find_next",	_g_tb_revnext },
	{ "tb_semitem_this",		_g_tb_semthis },
	{ "tb_semitem_next",		_g_tb_semnext },
	{ "tb_semitem_prev",		_g_tb_semprev },
	{ "tb_semitem_edit",		_g_tb_semedit },
	{ "tb_semitem_stylesheet_apply",	_g_tb_semapply },
	{ nullptr, nullptr }
};

/* strip a -symbolic suffix so the theme-agnostic name hits the table */
static _GlyphDraw
_glyph_draw_for(const gchar *icon_name)
{
	if (!icon_name || !*icon_name)
		return nullptr;
	char name[64];
	g_strlcpy(name, icon_name, sizeof(name));
	char *suf = strstr(name, "-symbolic");
	if (suf && suf[9] == '\0')
		*suf = '\0';
	for (const _GlyphEntry *e = _glyphs; e->name; e++)
		if (0 == strcmp(e->name, name))
			return e->draw;
	return nullptr;
}

gboolean
abi_glyph_icon_has(const gchar *icon_name)
{
	return _glyph_draw_for(icon_name) != nullptr;
}

gboolean
abi_glyph_icons_forced(void)
{
	static int forced = -1;
	if (forced < 0)
		forced = g_getenv("ABINOVA_GLYPH_ICONS") &&
				 *g_getenv("ABINOVA_GLYPH_ICONS") != '0' ? 1 : 0;
	return forced == 1;
}

static void
_pen_init(_GlyphPen & p, cairo_t *cr, double w, double h,
		  const GdkRGBA &fg, const GdkRGBA &ac)
{
	p.cr = cr;
	p.s = MIN(w, h) / 20.0;
	p.ox = (w - 20.0 * p.s) / 2.0;
	p.oy = (h - 20.0 * p.s) / 2.0;
	p.fg = fg;
	p.ac = ac;
	p.lw = 1.25;
}

void
abi_glyph_icon_paint(const gchar *icon_name, cairo_t *cr,
					 double w, double h,
					 const GdkRGBA &fg, const GdkRGBA &ac)
{
	_GlyphDraw draw = _glyph_draw_for(icon_name);
	UT_return_if_fail(draw);
	_GlyphPen p;
	_pen_init(p, cr, w, h, fg, ac);
	draw(p);
}

/* ---------------- widget ---------------- */

struct _GlyphAreaCtx
{
	char		 name[64];
	GtkWidget	*area;
};

static void
_glyph_area_draw(GtkDrawingArea *area, cairo_t *cr,
				 int w, int h, gpointer data)
{
	_GlyphAreaCtx *ctx = static_cast<_GlyphAreaCtx *>(data);
	UT_return_if_fail(ctx);

	GdkRGBA fg;
	gtk_widget_get_color(GTK_WIDGET(area), &fg);
	const GdkRGBA ac { static_cast<float>(0.2), static_cast<float>(0.45), static_cast<float>(0.9), 1.0 };

	_GlyphPen p;
	_pen_init(p, cr, w, h, fg, ac);
	_GlyphDraw draw = _glyph_draw_for(ctx->name);
	if (draw)
		draw(p);
}

GtkWidget *
abi_glyph_icon_widget(const gchar *icon_name, int pixel_size)
{
	_GlyphDraw draw = _glyph_draw_for(icon_name);
	if (!draw)
		return nullptr;

	_GlyphAreaCtx *ctx = new _GlyphAreaCtx;
	g_strlcpy(ctx->name, icon_name, sizeof(ctx->name));

	GtkWidget *area = gtk_drawing_area_new();
	gtk_widget_set_size_request(area, pixel_size, pixel_size);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), _glyph_area_draw,
								   ctx, [](gpointer d) {
		delete static_cast<_GlyphAreaCtx *>(d);
	});
	return area;
}

/* ---------------- GIcon for menus ---------------- */

static GdkRGBA _BLACK = { static_cast<float>(0.16), static_cast<float>(0.16), static_cast<float>(0.16), 1.0 };

/* Render to PNG bytes and wrap as a GBytesIcon so GMenuModel icons work
 * for names no theme provides.  The foreground can't follow a widget
 * here - a neutral dark-grey keeps menus readable in either mode. */
GIcon *
abi_glyph_icon_gicon(const gchar *icon_name, int pixel_size)
{
	_GlyphDraw draw = _glyph_draw_for(icon_name);
	if (!draw)
		return nullptr;

	cairo_surface_t *surface =
		cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
								   pixel_size, pixel_size);
	cairo_t *cr = cairo_create(surface);
	GdkRGBA ac { static_cast<float>(0.2), static_cast<float>(0.45), static_cast<float>(0.9), 1.0 };
	abi_glyph_icon_paint(icon_name, cr, pixel_size, pixel_size, _BLACK, ac);
	cairo_destroy(cr);

	GBytes *png = nullptr;
	{
		GByteArray *ba = g_byte_array_new();
		cairo_surface_write_to_png_stream(
			surface,
			[](void *ud, const unsigned char *d, unsigned int len) {
				g_byte_array_append(static_cast<GByteArray *>(ud), d, len);
				return CAIRO_STATUS_SUCCESS;
			},
			ba);
		png = g_byte_array_free_to_bytes(ba);
	}
	cairo_surface_destroy(surface);
	GIcon *icon = g_bytes_icon_new(png);
	g_bytes_unref(png);
	return icon;
}
