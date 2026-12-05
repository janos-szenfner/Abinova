/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; indent-tabs-mode: t -*- */
/* Abinova
 * Copyright (C) 2004-2006 Tomas Frydrych <dr.tomas@yahoo.co.uk>
 * Copyright (C) 2009-2016 Hubert Figuiere
 * Copyright (C) 2025-2026 Abinova contributors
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

#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include <set>
#include <vector>

#include "ut_bytebuf.h"
#include "ut_path.h"
#include "ut_string_class.h"

#include "gr_UnixCairoGraphics.h"
#include "gr_CairoImage.h"
#include "gr_Painter.h"
#include "gr_UnixImage.h"

#include "xap_App.h"
#include "xap_EncodingManager.h"
#include "xap_GtkStyle.h"

/* cap on one embedded-font payload — real embedded fonts top out in
 * the tens of MB and the bytes are handed to FreeType, so bound them */
#define GR_MAX_EMBEDDED_FONT_SIZE (64u * 1024u * 1024u)

/* temp files carrying registered embedded fonts must outlive the
 * document (fontconfig lazily re-reads them) — unlink at process exit */
static std::vector<std::string> * s_embeddedFontPaths()
{
	static std::vector<std::string> * v = new std::vector<std::string>();
	return v;
}

static void s_unlinkEmbeddedFonts()
{
	for (auto & p : *s_embeddedFontPaths())
		g_unlink(p.c_str());
	s_embeddedFontPaths()->clear();
}

static unsigned int s_embeddedFontSerial = 0;

unsigned int GR_embeddedFontSerial(void)
{
	return s_embeddedFontSerial;
}

void GR_bumpEmbeddedFontSerial(void)
{
	s_embeddedFontSerial++;
}

std::string GR_registerEmbeddedFont(const UT_Byte * data, size_t len,
									const std::string & declaredName)
{
	if (!data || len < 64 || len > GR_MAX_EMBEDDED_FONT_SIZE)
		return "";
	/* sfnt scalers: 0x00010000 (TTF), OTTO (CFF/OTF), true, typ1,
	 * ttcf (TrueType collection) */
	if (memcmp(data, "\x00\x01\x00\x00", 4) &&
		memcmp(data, "OTTO", 4) && memcmp(data, "true", 4) &&
		memcmp(data, "typ1", 4) && memcmp(data, "ttcf", 4))
		return "";

	/* let FreeType vet the payload and report the real family name(s)
	 * instead of trusting tag bytes alone */
	std::set<std::string> faces;	/* case-folded family names */
	std::string primary;
	FT_Library ft = nullptr;
	if (FT_Init_FreeType(&ft) == 0)
	{
		for (FT_Long idx = 0; idx < 16; idx++)
		{
			FT_Face face = nullptr;
			if (FT_New_Memory_Face(ft, data,
								   static_cast<FT_Long>(len), idx, &face))
				break;
			FT_Long numFaces = face->num_faces;
			if (face->family_name && face->family_name[0])
			{
				std::string fam(face->family_name);
				if (primary.empty())
					primary = fam;
				for (auto & c : fam)
					c = g_ascii_tolower(c);
				faces.insert(fam);
			}
			FT_Done_Face(face);
			if (idx + 1 >= numFaces)
				break;
		}
		FT_Done_FreeType(ft);
	}
	if (faces.empty())
		return "";

	/* fontconfig works on files, so spill the payload to a tmp file */
	std::string path = UT_createTmpFile("abinova-efont-", ".ttf");
	if (path.empty() ||
		!g_file_set_contents(path.c_str(),
							 reinterpret_cast<const gchar *>(data),
							 static_cast<gssize>(len), nullptr))
		return "";
	s_embeddedFontPaths()->push_back(path);
	static bool cleanupHooked = false;
	if (!cleanupHooked)
	{
		cleanupHooked = true;
		atexit(s_unlinkEmbeddedFonts);
	}

	FcConfig * cfg = FcConfigGetCurrent();
	if (!cfg)
	{
		FcInit();
		cfg = FcConfigGetCurrent();
	}
	if (!cfg || !FcConfigAppFontAddFile(
			cfg, reinterpret_cast<const FcChar8 *>(path.c_str())))
		return "";

	/* every live PangoFcFontMap snapshots the config's font sets the
	 * first time it resolves a font; bump the serial so graphics can
	 * refresh stale maps on their next use */
	GR_bumpEmbeddedFontSerial();

	return primary;
}

GR_UnixCairoGraphicsBase::~GR_UnixCairoGraphicsBase()
{
}

/*!
 * Create a new image from the Raster rgba byte buffer defined by pBB.
 * The dimensions of iWidth and iHeight are in logical units but the image
 * doesn't scale if the resolution or zoom changes. Instead you must create
 * a new image.
 */
GR_Image* GR_UnixCairoGraphicsBase::createNewImage (const char* pszName,
													const UT_ConstByteBufPtr & pBB,
                                                    const std::string& mimetype,
													UT_sint32 iWidth,
													UT_sint32 iHeight,
													GR_Image::GRType iType)
{
	GR_Image* pImg = nullptr;

	if (iType == GR_Image::GRT_Raster) {
		pImg = new GR_UnixImage(pszName);
		pImg->convertFromBuffer(pBB, mimetype, tdu(iWidth), tdu(iHeight));
	} else if (iType == GR_Image::GRT_Vector) {
		pImg = new GR_RSVGVectorImage(pszName);
		pImg->convertFromBuffer(pBB, mimetype, tdu(iWidth), tdu(iHeight));
	} else {
		UT_ASSERT(UT_SHOULD_NOT_HAPPEN);
	}

   	return pImg;
}

GR_UnixCairoGraphicsBase::GR_UnixCairoGraphicsBase()
	: GR_CairoGraphics()
{
}

GR_UnixCairoGraphicsBase::GR_UnixCairoGraphicsBase(cairo_t *cr, UT_uint32 iDeviceResolution)
	: GR_CairoGraphics(cr, iDeviceResolution)
{
}

GR_UnixCairoGraphics::GR_UnixCairoGraphics(GtkWidget * win)
	: GR_UnixCairoGraphicsBase(),
	  m_backSurface(nullptr),
	  m_frameCr(nullptr),
	  m_backW(0),
	  m_backH(0),
	  m_backScale(1),
	  m_CairoCreated(false),
	  m_Painting(false),
	  m_Signal(0),
	  m_Widget(win),
	  m_styleBg(nullptr),
	  m_styleHighlight(nullptr)
{
	m_cr = nullptr;
	if (m_Widget) {
		_initWidget();
	}
	if (_getWindow())
	{
		setCursor(GR_CURSOR_DEFAULT);	
	}
}

/* weak-ref notify: nulls a GtkWidget* slot through its own type
 * (avoids the gpointer* alias pun g_object_add_weak_pointer requires) */
static void s_widget_weak_notify(gpointer data, GObject * /*where_dead*/)
{
	*static_cast<GtkWidget **>(data) = nullptr;
}

GR_UnixCairoGraphics::~GR_UnixCairoGraphics()
{
	/* m_cr may still point at a cairo_t borrowed from a GtkDrawingArea
	 * draw callback (setCairo) which GTK already finalized; the base
	 * destructor would destroy it a second time and trip cairo's
	 * refcount assert.  Only contexts created on our own backing
	 * surface are ours to free. */
	if (m_CairoCreated && m_cr) {
		cairo_destroy (m_cr);
	}
	m_cr = nullptr;
	if (m_Widget) {
		if (m_Signal) {
			g_signal_handler_disconnect (G_OBJECT (m_Widget), m_Signal);
		}
		g_object_weak_unref (G_OBJECT (m_Widget),
							 s_widget_weak_notify, &m_Widget);
	}
	if (m_backSurface) {
		cairo_surface_destroy (m_backSurface);
	}
	if (m_styleBg) {
		g_object_unref(m_styleBg);
	}
	if (m_styleHighlight) {
		g_object_unref(m_styleHighlight);
	}
}

GdkSurface * GR_UnixCairoGraphics::_getWindow(void) const
{
	if (!m_Widget) {
		return nullptr;
	}
	GtkNative *native = gtk_widget_get_native (m_Widget);
	return native ? gtk_native_get_surface (native) : nullptr;
}


GR_Graphics *   GR_UnixCairoGraphics::graphicsAllocator(GR_AllocInfo& info)
{
	UT_return_val_if_fail(info.getType() == GRID_UNIX, nullptr);
	xxx_UT_DEBUGMSG(("GR_CairoGraphics::graphicsAllocator\n"));

//	UT_return_val_if_fail(!info.isPrinterGraphics(), nullptr);
	GR_UnixCairoAllocInfo &AI = static_cast<GR_UnixCairoAllocInfo&>(info);

	return new GR_UnixCairoGraphics(AI.m_win);
}

inline UT_RGBColor _convertGdkRGBA(const GdkRGBA &c)
{
	UT_RGBColor color;
	color.m_red = static_cast<unsigned char>(c.red * 255);
	color.m_grn = static_cast<unsigned char>(c.green * 255);
	color.m_blu = static_cast<unsigned char>(c.blue * 255);
	return color;
}

void GR_UnixCairoGraphics::widget_resize(GtkDrawingArea* /*area*/, int /*width*/, int /*height*/, GR_UnixCairoGraphics* me)
{
	UT_return_if_fail(me);
	me->m_clipRectDirty = TRUE;
}

void GR_UnixCairoGraphics::_initWidget()
{
	UT_return_if_fail(m_Widget);
	if (GTK_IS_DRAWING_AREA(m_Widget)) {
		m_Signal = g_signal_connect(G_OBJECT(m_Widget), "resize", G_CALLBACK(widget_resize), this);
	}
	/* GTK4 removed the ::destroy signal; a weak ref nulls m_Widget
	 * when the widget is finalized */
	g_object_weak_ref (G_OBJECT (m_Widget),
					   s_widget_weak_notify, &m_Widget);
}

#define COLOR_MIX 0.67   //COLOR_MIX should be between 0 and 1
#define SQUARE(A) (A)*(A)
void GR_UnixCairoGraphics::init3dColors(GtkWidget* w)
{
	if (m_styleBg) {
		g_object_unref(m_styleBg);
	}
	g_type_ensure(GTK_TYPE_BUTTON);
	m_styleBg = XAP_GtkStyle_get_style(nullptr, "GtkButton"); // "button"
	// guess colours
	// WHITE
	GdkRGBA rgba2;
	rgba2.red = 1.;
	rgba2.green = 1.;
	rgba2.blue = 1.;
	rgba2.alpha = 1;
	// this is the colour used notably for the the ruler.
	// Gray-ish in adwaita, black in Dark theme
	m_3dColors[CLR3D_Background] = _convertGdkRGBA(rgba2);

	// this is white in Adwaita, and black in a dark theme.
	GdkRGBA rgba1;
	if (m_styleHighlight) {
		g_object_unref(m_styleHighlight);
	}
	m_styleHighlight = XAP_GtkStyle_get_style(nullptr, "textview.view");
	gtk_widget_get_color(XAP_GtkStyle_get_widget("textview.view", GTK_STATE_FLAG_NORMAL), &rgba1);
	m_3dColors[CLR3D_Highlight] = _convertGdkRGBA(rgba1);

	// guess colours.
	// BLACK
	rgba1.red = 0.;
	rgba1.green = 0.;
	rgba1.blue = 0.;
	rgba1.alpha = 1;

	GdkRGBA rgba_;
	rgba_.alpha = 1.;   // we don't really care, abiword does not use transparency
	rgba_.red = static_cast<float>(rgba1.red*COLOR_MIX + rgba2.red*(1.-COLOR_MIX));
	rgba_.green = static_cast<float>(rgba1.green*COLOR_MIX + rgba2.green*(1.-COLOR_MIX));
	rgba_.blue = static_cast<float>(rgba1.blue*COLOR_MIX + rgba2.blue*(1.-COLOR_MIX));
	m_3dColors[CLR3D_BevelUp]    = _convertGdkRGBA(rgba_);

	rgba_.red = static_cast<float>(rgba1.red*(1.-COLOR_MIX) + rgba2.red*COLOR_MIX);
	rgba_.green = static_cast<float>(rgba1.green*(1.-COLOR_MIX) + rgba2.green*COLOR_MIX);
	rgba_.blue = static_cast<float>(rgba1.blue*(1.-COLOR_MIX) + rgba2.blue*COLOR_MIX);
	m_3dColors[CLR3D_BevelDown]  = _convertGdkRGBA(rgba_);


	/* Foreground text color: query the real widget when we have one.
	 * Detached donor widgets are not part of a toplevel hierarchy, so
	 * in GTK4 their style context resolves to white and ruler/label
	 * foregrounds paint invisibly on the light 3D background. */
	if (w)
	{
		gtk_widget_get_color(w, &rgba2);
	}
	else
	{
		g_type_ensure(GTK_TYPE_LABEL);
		gtk_widget_get_color(XAP_GtkStyle_get_widget("GtkLabel.view", GTK_STATE_FLAG_NORMAL), &rgba2); // "label.view"
	}
	m_3dColors[CLR3D_Foreground]	= _convertGdkRGBA(rgba2);

	m_bHave3DColors = true;
}
#undef COLOR_MIX
#undef SQUARE

void GR_UnixCairoGraphics::override3DColor(GR_Color3D name, const UT_RGBColor & color)
{
	UT_ASSERT(name < COUNT_3D_COLORS);
	m_3dColors[name] = color;
}

GR_Font * GR_UnixCairoGraphics::getGUIFont(void)
{
	if (!m_pPFontGUI)
	{
		PangoContext* context = m_Widget ? gtk_widget_get_pango_context(m_Widget) : nullptr;
		const PangoFontDescription* fontDesc = context ? pango_context_get_font_description(context) : nullptr;
		const char *guiFontName = fontDesc ? pango_font_description_get_family(fontDesc) : nullptr;

		if (!guiFontName)
			guiFontName = "'Times New Roman'";

		std::string s = XAP_EncodingManager::get_instance()->getLanguageISOName();

		const char * pCountry
			= XAP_EncodingManager::get_instance()->getLanguageISOTerritory();

		if(pCountry)
		{
			s += "-";
			s += pCountry;
		}

		m_pPFontGUI = new GR_PangoFont(guiFontName, 11.0, this, s.c_str(), true);
		UT_ASSERT(m_pPFontGUI);
	}

	return m_pPFontGUI;
}

const char* GR_UnixCairoGraphics::_getCursor(GR_Graphics::Cursor c)
{
	const char* cursor_name;

	switch (c)
	{
	default:
		UT_ASSERT(UT_NOT_IMPLEMENTED);
		/*FALLTHRU*/
	case GR_CURSOR_DEFAULT:
		cursor_name = "default";
		break;

	case GR_CURSOR_IBEAM:
		cursor_name = "text";
		break;

	//I have changed the shape of the arrow so get a consistent
	//behaviour in the bidi build; I think the new arrow is better
	//for the purpose anyway

	case GR_CURSOR_RIGHTARROW:
		cursor_name = "default"; //XXX GDK_ARROW;
		break;

	case GR_CURSOR_LEFTARROW:
		cursor_name = "default"; //XXX GDK_LEFT_PTR;
		break;

	case GR_CURSOR_IMAGE:
		cursor_name = "move";
		break;

	case GR_CURSOR_IMAGESIZE_NW:
		cursor_name = "nw-resize";
		break;

	case GR_CURSOR_IMAGESIZE_N:
		cursor_name = "n-resize";
		break;

	case GR_CURSOR_IMAGESIZE_NE:
		cursor_name = "ne-resize";
		break;

	case GR_CURSOR_IMAGESIZE_E:
		cursor_name = "e-resize";
		break;

	case GR_CURSOR_IMAGESIZE_SE:
		cursor_name = "se-resize";
		break;

	case GR_CURSOR_IMAGESIZE_S:
		cursor_name = "s-resize";
		break;

	case GR_CURSOR_IMAGESIZE_SW:
		cursor_name = "sw-resize";
		break;

	case GR_CURSOR_IMAGESIZE_W:
		cursor_name = "w-resize";
		break;

	case GR_CURSOR_LEFTRIGHT:
		cursor_name = "col-resize";
		break;

	case GR_CURSOR_UPDOWN:
		cursor_name = "row-resize";
		break;

	case GR_CURSOR_EXCHANGE:
		cursor_name = "default"; // XXX no equivalent
		break;

	case GR_CURSOR_GRAB:
		cursor_name = "grab";
		break;

	case GR_CURSOR_LINK:
		cursor_name = "alias";
		break;

	case GR_CURSOR_WAIT:
		cursor_name = "wait";
		break;

	case GR_CURSOR_HLINE_DRAG:
		cursor_name = "col-resize";
		break;

	case GR_CURSOR_VLINE_DRAG:
		cursor_name = "row-resize";
		break;

	case GR_CURSOR_CROSSHAIR:
		cursor_name = "crosshair";
		break;

	case GR_CURSOR_DOWNARROW:
		cursor_name = "s-resize"; // not sure
		break;

	case GR_CURSOR_DRAGTEXT:
		cursor_name = "grabbing";
		break;

	case GR_CURSOR_COPYTEXT:
		cursor_name = "copy";
		break;
	}

	return cursor_name;
}

void GR_UnixCairoGraphics::setCursor(GR_Graphics::Cursor c)
{
	if (m_cursor == c)
		return;
	const char* cursor_name = _getCursor(c);
	m_cursor = c;
	xxx_UT_DEBUGMSG(("cursor set to %d	gdk %s \n", c, cursor_name));
	if (m_Widget) {
		gtk_widget_set_cursor_from_name(m_Widget, cursor_name);
	}
}


void GR_UnixCairoGraphics::scroll(UT_sint32 dx, UT_sint32 dy)
{
	UT_sint32 oldDY = tdu(getPrevYOffset());
	UT_sint32 oldDX = tdu(getPrevXOffset());
	
	UT_sint32 newY = getPrevYOffset() + dy;
	UT_sint32 newX = getPrevXOffset() + dx;
	UT_sint32 ddx = -(tdu(newX) - oldDX);
	UT_sint32 ddy = -(tdu(newY) - oldDY);
	setPrevYOffset(newY);
	setPrevXOffset(newX);
	if(ddx == 0 && ddy == 0)
	{
		return;
	}

	disableAllCarets();

	/* GTK4 removed gdk_surface_scroll(); there is no server-side blit to
	 * optimize scrolling with. Just schedule a full repaint. */
	if (m_Widget) {
		gtk_widget_queue_draw (m_Widget);
	}
	enableAllCarets();
}

void GR_UnixCairoGraphics::scroll(UT_sint32 x_dest, UT_sint32 y_dest,
						  UT_sint32 x_src, UT_sint32 y_src,
						  G_GNUC_UNUSED UT_sint32 width, G_GNUC_UNUSED UT_sint32 height)
{
	scroll(x_src - x_dest, y_src - y_dest);
}

void GR_UnixCairoGraphics::_resetClip(void)
{
	
	cairo_reset_clip (m_cr);
	xxx_UT_DEBUGMSG(("Reset clip in gtk cairo \n"));
}

/*!
 * Take a screenshot of the graphics and convert it to an image.
 */
GR_Image * GR_UnixCairoGraphics::genImageFromRectangle(const UT_Rect &rec)
{
	UT_sint32 idx = _tduX(rec.left);
	UT_sint32 idy = _tduY(rec.top);
	UT_sint32 idw = _tduR(rec.width);
	UT_sint32 idh = _tduR(rec.height);
	UT_return_val_if_fail (idw > 0 && idh > 0 && idx >= 0, nullptr);
	UT_return_val_if_fail (m_Widget, nullptr);

	/* GTK4: snapshot the widget into a render node, rasterize it into a
	 * texture with the native renderer, then read the pixels back into
	 * a GdkPixbuf covering the requested rectangle.
	 * (gtk_snapshot_free_to_paintable can return a GtkRenderNodePaintable,
	 * which is not a GdkTexture — casting it anyway crashed downloads.) */
	int widget_w = gtk_widget_get_width (m_Widget);
	int widget_h = gtk_widget_get_height (m_Widget);
	UT_return_val_if_fail (widget_w > 0 && widget_h > 0, nullptr);

	/* Render the snapshot at the surface's device scale so the
	 * returned image is native-resolution on HiDPI screens rather
	 * than an upscaled logical-pixel capture. */
	int scale = MAX(1, gtk_widget_get_scale_factor (m_Widget));
	GdkPaintable *wp = gtk_widget_paintable_new (m_Widget);
	GtkSnapshot *snapshot = gtk_snapshot_new ();
	if (scale > 1)
		gtk_snapshot_scale (snapshot, static_cast<float>(scale), static_cast<float>(scale));
	gdk_paintable_snapshot (wp, snapshot, widget_w, widget_h);
	g_object_unref (wp);
	GskRenderNode *node = gtk_snapshot_free_to_node (snapshot);
	if (!node) {
		return nullptr;
	}
	GskRenderer *renderer =
		gtk_native_get_renderer (gtk_widget_get_native (m_Widget));
	if (!renderer) {
		gsk_render_node_unref (node);
		return nullptr;
	}
	GdkTexture *texture = gsk_renderer_render_texture (renderer, node, nullptr);
	gsk_render_node_unref (node);
	if (!texture) {
		return nullptr;
	}

	int tw = gdk_texture_get_width (texture);
	int th = gdk_texture_get_height (texture);
	GdkPixbuf *full = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, tw, th);
	if (full) {
		gdk_texture_download (texture,
							  gdk_pixbuf_get_pixels (full),
							  gdk_pixbuf_get_rowstride (full));
	}
	g_object_unref (texture);
	UT_return_val_if_fail(full, nullptr);

	GdkPixbuf * pix = gdk_pixbuf_new_subpixbuf (full, idx * scale,
											  idy * scale,
											  idw * scale, idh * scale);
	g_object_unref (full);
	UT_return_val_if_fail(pix, nullptr);

	GR_UnixImage * pImg = new GR_UnixImage("ScreenShot");
	pImg->setData(pix);
	pImg->setDisplaySize(idw,idh);
	return pImg;
}

void GR_UnixCairoGraphics::ensureBackSurface()
{
	int w = m_Widget ? MAX(1, gtk_widget_get_width (m_Widget)) : 1;
	int h = m_Widget ? MAX(1, gtk_widget_get_height (m_Widget)) : 1;
	/* HiDPI: rasterize at the output device resolution, not the
	 * logical widget size. gtk_widget_get_scale_factor() reports the
	 * toplevel surface's integer scale (2 on a macOS Retina monitor);
	 * giving the backing surface a matching cairo device scale keeps
	 * every painter in logical coordinates, and endFrame()'s
	 * cairo_set_source_surface() then maps the pixels 1:1 onto the
	 * display. Tracked per-call so dragging the window to a monitor
	 * with a different scale recreates the surface. */
	int scale = m_Widget ? MAX(1, gtk_widget_get_scale_factor (m_Widget)) : 1;
	if (m_backSurface && w == m_backW && h == m_backH &&
		scale == m_backScale)
		return;
	if (m_backSurface)
		cairo_surface_destroy (m_backSurface);
	m_backSurface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32,
												w * scale, h * scale);
	cairo_surface_set_device_scale (m_backSurface, scale, scale);
	m_backW = w;
	m_backH = h;
	m_backScale = scale;
	m_clipRectDirty = TRUE;
}

cairo_t * GR_UnixCairoGraphics::beginFrame()
{
	/* Called at the top of the widget's draw callback: subsequent
	 * painting goes to the persistent backing surface, which is then
	 * blitted to GTK's cairo_t in endFrame(). */
	ensureBackSurface();
	m_frameCr = cairo_create (m_backSurface);
	m_cr = m_frameCr;
	return m_frameCr;
}

void GR_UnixCairoGraphics::endFrame(cairo_t *gtkCr)
{
	if (m_frameCr)
	{
		cairo_destroy (m_frameCr);
		m_frameCr = nullptr;
	}
	m_cr = nullptr;
	if (gtkCr && m_backSurface)
	{
		cairo_save (gtkCr);
		cairo_set_source_surface (gtkCr, m_backSurface, 0, 0);
		cairo_paint (gtkCr);
		cairo_restore (gtkCr);
	}
}

void GR_UnixCairoGraphics::_beginPaint()
{
	UT_ASSERT(m_Painting == false);
	GR_CairoGraphics::_beginPaint();

	if (m_cr == nullptr)
	{
		/* Paint requested outside the draw callback (e.g. the caret):
		 * target the persistent backing surface so read-backs like
		 * saveRectangle() see real pixels. The widget's redraw path
		 * picks the change up via queueDraw()/flush(). */
		UT_ASSERT(m_Widget);
		ensureBackSurface();
		m_cr = cairo_create (m_backSurface);
		m_CairoCreated = true;
	}

	UT_ASSERT(m_cr);
	m_Painting = true;
	_initCairo();
}

void GR_UnixCairoGraphics::_endPaint()
{
	if (m_CairoCreated)
	{
		cairo_destroy (m_cr);
	}
	m_cr = nullptr;

	m_Painting = false;
	m_CairoCreated = false;

	GR_CairoGraphics::_endPaint();
}

void GR_UnixCairoGraphics::queueDraw(const UT_Rect* clip)
{
	UT_ASSERT(m_Widget);
	if (!m_Widget)
		return;

	/* GTK4 removed gtk_widget_queue_draw_area/region: only
	 * full-widget invalidation is available. */
	UT_UNUSED(clip);
	gtk_widget_queue_draw(m_Widget);
}

void GR_UnixCairoGraphics::flush(void)
{

	if (m_Widget) {
		gtk_widget_queue_draw(m_Widget);
	}
	
/*
	if(m_cr)
	{
		cairo_surface_flush(cairo_get_target(m_cr));
	}
*/
}

bool GR_UnixCairoGraphics::queryProperties(GR_Graphics::Properties gp) const
{
	switch (gp)
	{
		case DGP_SCREEN:
		case DGP_OPAQUEOVERLAY:
			return _getWindow() != nullptr;
		case DGP_PAPER:
			return false;
		default:
			UT_ASSERT(0);
			return false;
	}
}

bool GR_UnixCairoGraphics::getColor3D(GR_Color3D name, UT_RGBColor &color)
{
	switch(name) {
	case GR_Graphics::CLR3D_Background:
	case GR_Graphics::CLR3D_Highlight:
		return false;

	default:
		return GR_CairoGraphics::getColor3D(name, color);
	}
}

/**
 * This is an override that will use the GtkStyle code to actually render
 * directly.
 */
void GR_UnixCairoGraphics::fillRect(GR_Color3D c, UT_sint32 x, UT_sint32 y,
                                    UT_sint32 w, UT_sint32 h)
{
	switch(c) {
	case GR_Graphics::CLR3D_Background:
	case GR_Graphics::CLR3D_Highlight:
	{
		if (m_cr == nullptr) {
			return;
		}
		_setProps();
		cairo_save (m_cr);

		GtkStyleContext *context = nullptr;
		switch(c) {
		case GR_Graphics::CLR3D_Background:
			context = m_styleBg;
			break;
		case GR_Graphics::CLR3D_Highlight:
			context = m_styleHighlight;
			break;
		default:
			UT_ASSERT(0);
			return;
		}
		if (context == nullptr) {
			cairo_restore (m_cr);
			return;
		}
		gtk_render_background (context, m_cr, tdu(x), tdu(y), tdu(w), tdu(h));
		gtk_render_frame (context, m_cr, tdu(x), tdu(y), tdu(w), tdu(h));
		cairo_restore (m_cr);
		break;
	}
	default:
		GR_CairoGraphics::fillRect(c, x, y, w, h);
		return;
	}
}
