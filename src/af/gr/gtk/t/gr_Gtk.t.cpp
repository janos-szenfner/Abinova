/* AbiSource Application Framework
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

/* unit tests for the display-free parts of af/gr/gtk: the GdkPixbuf
 * raster image (buffer round-trip, transparency probing, DrawingML
 * blip effects), the librsvg vector image, the cairo print graphics,
 * the null-widget paths of GR_UnixCairoGraphics, and the math/media
 * embed managers.  Everything here runs on in-memory cairo surfaces
 * and GdkPixbufs -- no display or widget realization is needed. */

#include <string.h>

#include <cairo.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>

#include "tf_test.h"

#include "xap_App.h"

#include "ev_EditBits.h"
#include "gr_CairoImage.h"
#include "gr_CairoNullGraphics.h"
#include "gr_CairoPrintGraphics.h"
#include "gr_GtkChartManager.h"
#include "gr_GtkMathManager.h"
#include "gr_GtkMediaManager.h"
#include "gr_UnixCairoGraphics.h"
#include "gr_UnixImage.h"
#include "pd_Document.h"
#include "ut_debugmsg.h"

#define TFSUITE "core.af.gr.gtk"

/* TFAssertSilence (assert silencer) and tf_null_graphics() come from
 * ev_Tables.t.cpp / gr_Primitives.t.cpp, included earlier in this TU. */

namespace {

/* a solid 4x4 RGBA pixel block: all opaque except px (1,1) */
static GdkPixbuf * tf_pixbuf(bool hasAlpha)
{
	GdkPixbuf * px = gdk_pixbuf_new(GDK_COLORSPACE_RGB, hasAlpha, 8, 4, 4);
	if (!px)
		return nullptr;
	gdk_pixbuf_fill(px, 0x3366ccff);
	if (hasAlpha) {
		guchar * p = gdk_pixbuf_get_pixels(px)
			+ gdk_pixbuf_get_rowstride(px) * 1 + 4 * 1;
		p[0] = p[1] = p[2] = p[3] = 0; /* fully transparent pixel */
	}
	return px;
}

/* owns the pixbuf it is handed */
static UT_ByteBufPtr tf_png_bytes(GdkPixbuf * px)
{
	gchar * buf = nullptr;
	gsize len = 0;
	UT_ByteBufPtr pBB;
	if (gdk_pixbuf_save_to_buffer(px, &buf, &len, "png", nullptr, nullptr)) {
		pBB.reset(new UT_ByteBuf);
		pBB->append(reinterpret_cast<const UT_Byte *>(buf), static_cast<UT_uint32>(len));
	}
	g_free(buf);
	g_object_unref(px);
	return pBB;
}

static PD_Document * tf_doc(void)
{
	PD_Document * doc = new PD_Document;
	doc->newDocument();
	return doc;
}

static UT_ConstByteBufPtr tf_bytes(const char * s)
{
	UT_ByteBuf * b = new UT_ByteBuf;
	b->append(reinterpret_cast<const UT_Byte *>(s), static_cast<UT_uint32>(strlen(s)));
	return UT_ConstByteBufPtr(b);
}

} /* anonymous namespace */

/* ------------------------------------------------------------------ */
/* GR_UnixImage                                                        */
/* ------------------------------------------------------------------ */

TFTEST_MAIN("GR_UnixImage basics")
{
	/* no image loaded: every accessor has a clean empty answer */
	GR_UnixImage empty(nullptr); /* default-name ctor branch */
	TFPASS(empty.getType() == GR_Image::GRT_Raster);
	TFPASS(empty.getData() == nullptr);
	TFPASS(!empty.hasAlpha());
	TFPASS(empty.rowStride() == 0);

	UT_ConstByteBufPtr bb;
	TFPASS(!empty.convertToBuffer(bb)); /* no pixels -> false */
	TFPASS(bb == nullptr);
	TFPASS(!empty.saveToPNG("/tmp/tf-empty.png"));

	empty.scale(-1, 10);   /* non-positive size is ignored */
	empty.scale(10, -1);
	empty.scale(10, 10);   /* no image: still a no-op */

	/* image-type ctor remembers its tag */
	GR_UnixImage vec(nullptr, GR_Image::GRT_Vector);
	TFPASS(vec.getType() == GR_Image::GRT_Vector);

	GR_UnixImage named("MyName", GR_Image::GRT_Unknown);
	TFPASS(named.getType() == GR_Image::GRT_Unknown);
	UT_String nm;
	named.getName(nm);
	TFPASS(nm == "MyName");
}

TFTEST_MAIN("GR_UnixImage buffer round-trip")
{
	UT_ByteBufPtr png = tf_png_bytes(tf_pixbuf(false));
	TFPASS(png && png->getLength() > 0);

	GR_UnixImage img("loaded");
	TFPASS(img.convertFromBuffer(png, "image/png", 4, 4));
	TFPASS(img.getData() != nullptr);
	TFPASS(gdk_pixbuf_get_width(img.getData()) == 4);
	TFPASS(img.getDisplayWidth() == 4 && img.getDisplayHeight() == 4);

	/* the loaded image serialises back out as PNG */
	UT_ConstByteBufPtr out;
	TFPASS(img.convertToBuffer(out));
	TFPASS(out && out->getLength() > 0);

	GR_UnixImage img2("loaded2");
	TFPASS(img2.convertFromBuffer(out, "image/png", 8, 8));
	TFPASS(img2.getDisplayWidth() == 8);

	/* saveToPNG failure reports false */
	TFPASS(img.saveToPNG("/tmp/tf-unix-image.png"));
	TFPASS(!img.saveToPNG("/nonexistent-dir/tf-x.png"));
}

TFTEST_MAIN("GR_UnixImage malformed buffers")
{
	GR_UnixImage img("bad");

	/* empty buffer: the loader closes cleanly but yields no pixbuf */
	UT_ByteBuf * empty = new UT_ByteBuf;
	UT_ConstByteBufPtr pEmpty(empty);
	TFPASS(!img.convertFromBuffer(pEmpty, "image/png", 4, 4));
	TFPASS(img.getData() == nullptr);

	/* garbage that is not an image at all: write or close fails */
	GR_UnixImage img2("bad2");
	UT_ConstByteBufPtr pBad = tf_bytes("this is not an image at all");
	TFPASS(!img2.convertFromBuffer(pBad, "image/png", 4, 4));
	TFPASS(img2.getData() == nullptr);
}

TFTEST_MAIN("GR_UnixImage transparency")
{
	GR_UnixImage img("alpha");
	img.setData(tf_pixbuf(true));
	img.setDisplaySize(4, 4);

	TFPASS(img.hasAlpha());
	TFPASS(img.rowStride() >= 16);

	/* opaque pixel -> not transparent; the zeroed pixel is */
	TFPASS(!img.isTransparentAt(0, 0));
	TFPASS(img.isTransparentAt(1, 1));
	/* out-of-range probes are refused */
	TFPASS(!img.isTransparentAt(-1, 0));
	TFPASS(!img.isTransparentAt(4, 0));
	TFPASS(!img.isTransparentAt(0, 4));

	/* RGB pixels have no alpha to probe */
	GR_UnixImage flat("flat");
	flat.setData(tf_pixbuf(false));
	TFPASS(!flat.hasAlpha());
	TFPASS(!flat.isTransparentAt(0, 0));
}

TFTEST_MAIN("GR_UnixImage crop + cairoSetSource")
{
	GR_Graphics * nullg = tf_null_graphics();

	GR_UnixImage img("src");
	img.setData(tf_pixbuf(false));
	img.setDisplaySize(4, 4);

	/* createImageSegment() routes through makeSubimage() and crops */
	UT_Rect half(0, 0, 1000, 1000);
	GR_Image * seg = img.createImageSegment(nullg, half);
	TFPASS(seg != nullptr);
	delete seg;

	/* cairoSetSource on a real cairo context paints the pixbuf */
	cairo_surface_t * sf =
		cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 8, 8);
	cairo_t * cr = cairo_create(sf);
	img.cairoSetSource(cr);
	cairo_paint(cr);
	cairo_destroy(cr);
	cairo_surface_destroy(sf);

	/* scaleImageTo() converts the logical rect through the graphics */
	UT_Rect r(0, 0, 500, 700);
	img.scaleImageTo(nullg, r);
	TFPASS(img.getDisplayWidth() == nullg->tdu(500));
	TFPASS(img.getDisplayHeight() == nullg->tdu(700));
}

TFTEST_MAIN("GR_UnixImage blip effects")
{
	GR_UnixImage img("fx");
	img.setData(tf_pixbuf(false));

	/* an all-default effect set is a no-op */
	GR_BlipEffects none;
	img.applyBlipEffects(none);
	TFPASS(!img.hasAlpha());

	/* luminance with negative brightness walks the dark branch */
	GR_BlipEffects dark;
	dark.lum = true;
	dark.lumBright = -0.4;
	dark.lumContrast = 0.0;
	img.applyBlipEffects(dark);

	/* alphaMod on an opaque image adds the channel first */
	GR_BlipEffects fade;
	fade.alphaMod = 0.5;
	img.applyBlipEffects(fade);
	TFPASS(img.hasAlpha());
	TFPASS(img.isTransparentAt(0, 0) == false); /* 50% alpha, not 0 */

	/* grayscale + duotone together */
	GR_BlipEffects duo;
	duo.grayscale = true;
	duo.duotone = true;
	duo.duoLo = UT_RGBColor(0, 0, 0);
	duo.duoHi = UT_RGBColor(255, 255, 255);
	img.applyBlipEffects(duo);
}

/* ------------------------------------------------------------------ */
/* GR_RSVGVectorImage                                                  */
/* ------------------------------------------------------------------ */

static const char * const tf_svg =
	"<svg xmlns='http://www.w3.org/2000/svg' width='8' height='8'>"
	"<rect width='8' height='8' fill='#3366cc'/></svg>";

TFTEST_MAIN("GR_RSVGVectorImage")
{
	GR_RSVGVectorImage img(nullptr); /* default "SVGImage" name */
	UT_String nm;
	img.getName(nm);
	TFPASS(nm == "SVGImage");

	/* malformed input is refused */
	UT_ConstByteBufPtr bad = tf_bytes("<svg><bogus</svg>");
	TFPASS(!img.convertFromBuffer(bad, "image/svg+xml", -1, -1));

	/* a real SVG loads and reports its intrinsic size */
	UT_ConstByteBufPtr svg = tf_bytes(tf_svg);
	TFPASS(img.convertFromBuffer(svg, "image/svg+xml", -1, -1));
	TFPASS(img.getDisplayWidth() == 8);
	TFPASS(img.getDisplayHeight() == 8);
	TFPASS(img.hasAlpha());

	/* the raw bytes round-trip back out */
	UT_ConstByteBufPtr out;
	TFPASS(img.convertToBuffer(out));
	TFPASS(out && out->getLength() == strlen(tf_svg));

	/* paint into a real cairo surface and probe a pixel */
	cairo_surface_t * sf =
		cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 8, 8);
	cairo_t * cr = cairo_create(sf);
	img.cairoSetSource(cr);
	cairo_paint(cr);
	cairo_destroy(cr);
	cairo_surface_destroy(sf);

	/* transparency probing renders the image on demand */
	TFPASS(!img.isTransparentAt(4, 4)); /* solid fill */
	TFPASS(!img.isTransparentAt(-1, 0));

	/* scale + segment on a null graphics */
	GR_Graphics * nullg = tf_null_graphics();
	UT_Rect rec(0, 0, 400, 400);
	img.scaleImageTo(nullg, rec);
	TFPASS(img.getDisplayWidth() == nullg->tdu(400));
	GR_Image * seg = img.createImageSegment(nullg, rec);
	TFPASS(seg != nullptr);
	delete seg;
}

/* ------------------------------------------------------------------ */
/* GR_CairoPrintGraphics                                               */
/* ------------------------------------------------------------------ */

TFTEST_MAIN("GR_CairoPrintGraphics")
{
	cairo_surface_t * sf =
		cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 64, 64);
	cairo_t * cr = cairo_create(sf);

	GR_CairoPrintGraphics pg(cr, 300);
	TFPASS(pg.getClassId() == GRID_UNIX_PANGO_PRINT);
	TFPASS(GR_CairoPrintGraphics::s_getClassId() == GRID_UNIX_PANGO_PRINT);
	TFPASS(!strcmp(GR_CairoPrintGraphics::graphicsDescriptor(),
				 "Unix Cairo Print"));
	TFPASS(pg.getCapability() == GRCAP_PRINTER_ONLY);
	TFPASS(pg.canQuickPrint());

	/* print graphics live on paper only */
	TFPASS(!pg.queryProperties(GR_Graphics::DGP_SCREEN));
	TFPASS(!pg.queryProperties(GR_Graphics::DGP_OPAQUEOVERLAY));
	TFPASS(pg.queryProperties(GR_Graphics::DGP_PAPER));

	/* the resolution ratio must stay finite and positive */
	TFPASS(pg.getResolutionRatio() == 1.0);
	pg.setResolutionRatio(2.0);
	TFPASS(pg.getResolutionRatio() == 2.0);
	pg.setResolutionRatio(0.0);
	TFPASS(pg.getResolutionRatio() == 1.0);
	pg.setResolutionRatio(-3.0);
	TFPASS(pg.getResolutionRatio() == 1.0);

	/* page lifecycle drives cairo_show_page */
	TFPASS(pg.startPrint());
	TFPASS(pg.startPage("p1", 1, true, 100, 100));
	TFPASS(pg.startPage("p2", 2, false, 100, 100));
	TFPASS(pg.endPrint());

	/* screen-widget operations assert-not-reached on a print
	 * graphics; exercise the fallbacks with asserts silenced */
	{
		TFAssertSilence quiet;
		pg.setCursor(GR_Graphics::GR_CURSOR_DEFAULT);
		TFPASS(pg.getCursor() == GR_Graphics::GR_CURSOR_INVALID);
		TFPASS(pg.getGUIFont() == nullptr);
		pg.queueDraw(nullptr);
		pg.scroll(1, 1);
		pg.scroll(0, 0, 1, 1, 2, 2);
		UT_Rect r(0, 0, 10, 10);
		TFPASS(pg.genImageFromRectangle(r) == nullptr);
		pg.saveRectangle(r, 0);
		pg.restoreRectangle(0);
		pg.setPageSize("A4", 0, 0);
	}

	/* ~GR_CairoPrintGraphics() destroys m_cr — only the surface
	 * remains ours */
	cairo_surface_destroy(sf);
}

/* ------------------------------------------------------------------ */
/* GR_UnixCairoGraphics with no widget                                 */
/* ------------------------------------------------------------------ */

TFTEST_MAIN("GR_UnixCairoGraphics null widget")
{
	GR_UnixCairoAllocInfo ai(static_cast<GtkWidget *>(nullptr));
	GR_Graphics * pG = GR_UnixCairoGraphics::graphicsAllocator(ai);
	TFPASS(pG != nullptr);
	GR_UnixCairoGraphics * g = static_cast<GR_UnixCairoGraphics *>(pG);

	TFPASS(g->getClassId() == GRID_UNIX_PANGO);
	TFPASS(!strcmp(GR_UnixCairoGraphics::graphicsDescriptor(),
				 "Unix Cairo Pango"));
	TFPASS(g->getWidget() == nullptr);
	TFPASS(g->getWindow() == nullptr);

	/* without a widget no property can be satisfied by a window */
	TFPASS(!g->queryProperties(GR_Graphics::DGP_SCREEN));
	TFPASS(!g->queryProperties(GR_Graphics::DGP_OPAQUEOVERLAY));
	TFPASS(!g->queryProperties(GR_Graphics::DGP_PAPER));

	/* 3D theme colors: the two slots needing a widget report false,
	 * the rest fall through to the cairo base table */
	UT_RGBColor c;
	TFPASS(!g->getColor3D(GR_Graphics::CLR3D_Background, c));
	TFPASS(!g->getColor3D(GR_Graphics::CLR3D_Highlight, c));
	g->getColor3D(GR_Graphics::CLR3D_Foreground, c);

	/* fillRect on a 3D slot with no cairo context exits early */
	{
		UT_Rect r(0, 0, 10, 10);
		g->fillRect(GR_Graphics::CLR3D_Background, 0, 0, 10, 10);
		g->fillRect(GR_Graphics::CLR3D_Highlight, r.left, r.top,
					r.width, r.height);
	}

	/* a screenshot needs the widget's render node */
	UT_Rect shot(0, 0, 100, 100);
	TFPASS(g->genImageFromRectangle(shot) == nullptr);

	/* beginFrame creates a backing surface with no widget around;
	 * endFrame blits it into the supplied gtk cairo context */
	cairo_t * frame = g->beginFrame();
	TFPASS(frame != nullptr);
	cairo_surface_t * target =
		cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 16, 16);
	cairo_t * gtkCr = cairo_create(target);
	g->endFrame(gtkCr);
	cairo_destroy(gtkCr);
	cairo_surface_destroy(target);

	/* queueing invalidations is a no-op without a widget (the guard
	 * asserts first) */
	{
		TFAssertSilence quiet;
		g->queueDraw(nullptr);
		g->flush();
	}

	/* init3dColors() needs a live GTK display for donor-widget style
	 * queries — untestable headless. The 3D override table itself is
	 * display-free. */
	g->override3DColor(GR_Graphics::CLR3D_Foreground,
					 UT_RGBColor(9, 9, 9));
	UT_RGBColor fg;
	TFPASS(!g->getColor3D(GR_Graphics::CLR3D_Foreground, fg));

	/* cursor names resolve statically */
	TFPASS(!strcmp(GR_UnixCairoGraphics::_getCursor(
					 GR_Graphics::GR_CURSOR_DEFAULT), "default"));
	TFPASS(!strcmp(GR_UnixCairoGraphics::_getCursor(
					 GR_Graphics::GR_CURSOR_IBEAM), "text"));

	/* the GUI font resolves through pango without a widget */
	GR_Font * gui = g->getGUIFont();
	TFPASS(gui != nullptr);

	/* createNewImage dispatches on the requested type */
	UT_ByteBufPtr png = tf_png_bytes(tf_pixbuf(false));
	GR_Image * ri = g->createNewImage("r.png", png, "image/png", 4, 4,
									GR_Image::GRT_Raster);
	TFPASS(ri != nullptr && ri->getType() == GR_Image::GRT_Raster);
	delete ri;

	UT_ConstByteBufPtr svg = tf_bytes(tf_svg);
	GR_Image * vi = g->createNewImage("v.svg", svg, "image/svg+xml",
									8, 8, GR_Image::GRT_Vector);
	TFPASS(vi != nullptr && vi->getType() == GR_Image::GRT_Vector);
	delete vi;

	delete g;
}

/* ------------------------------------------------------------------ */
/* GR_GtkMathManager                                                   */
/* ------------------------------------------------------------------ */

TFTEST_MAIN("GR_GtkMathManager")
{
	GR_UnixCairoAllocInfo ai(static_cast<GtkWidget *>(nullptr));
	GR_Graphics * pG = GR_UnixCairoGraphics::graphicsAllocator(ai);
	GR_GtkMathManager mgr(pG);

	/* factory + identity */
	GR_EmbedManager * clone = mgr.create(pG);
	TFPASS(clone != nullptr);
	delete clone;
	TFPASS(!strcmp(mgr.getObjectType(), "mathml"));
	TFPASS(!strcmp(mgr.getMimeType(), "application/mathml+xml"));
	TFPASS(!strcmp(mgr.getMimeTypeDescription(), "MathML Equation"));
	TFPASS(!strcmp(mgr.getMimeTypeSuffix(), ".mml"));
	TFPASS(!mgr.isDefault());
	TFPASS(mgr.isEdittable(0));
	TFPASS(mgr.getContextualMenu() == EV_EMC_MATH);

	/* bad uids are a clean miss everywhere */
	TFPASS(mgr.getWidth(-1) == 0);
	TFPASS(mgr.getAscent(99) == 0);
	TFPASS(mgr.getDescent(99) == 0);
	TFPASS(!mgr.setFont(7, nullptr));
	mgr.setColor(-3, UT_RGBColor(0, 0, 0));
	mgr.setDefaultFontSize(-1, 12);
	mgr.setRun(-1, nullptr);
	mgr.initializeEmbedView(-1);
	mgr.releaseEmbedView(-1);
	mgr.updateData(-1, 0);
	mgr.loadEmbedData(-1);

	PD_Document * doc = tf_doc();
	UT_sint32 uid = mgr.makeEmbedView(doc, 7, "MathLatexU");
	TFPASS(uid >= 0);

	/* LatexMath<suffix> is the fallback source for MathLatex<uuid> */
	std::string mime = "text/x-latex";
	TFPASS(doc->createDataItem("LatexMathU", false,
							   tf_bytes("x+1"), mime, nullptr));
	mgr.loadEmbedData(uid);

	mgr.setColor(uid, UT_RGBColor(64, 64, 64));
	TFPASS(mgr.setFont(uid, nullptr)); /* null font keeps the family */
	mgr.setDefaultFontSize(uid, 24);
	mgr.setDefaultFontSize(uid, 999); /* rejected, still relayouts */
	mgr.setDisplayMode(uid, ABI_DISPLAY_INLINE);
	mgr.setDisplayMode(uid, ABI_DISPLAY_BLOCK);

	TFPASS(mgr.getWidth(uid) > 0);
	TFPASS(mgr.getAscent(uid) > 0);
	TFPASS(mgr.getDescent(uid) >= 0);

	/* render() early-outs on degenerate rects, then really paints */
	UT_Rect empty(0, 0, 0, 0);
	mgr.render(uid, empty);
	GR_UnixCairoGraphics * ug = static_cast<GR_UnixCairoGraphics *>(pG);
	cairo_t * frame = ug->beginFrame();
	UT_Rect rec(0, 0, 2000, 800);
	mgr.render(uid, rec);
	ug->endFrame(frame);

	/* the snapshot lands in the document as an SVG data item; a
	 * second identical snapshot is skipped */
	mgr.makeSnapShot(uid, rec);
	UT_ConstByteBufPtr snap;
	TFPASS(doc->getDataItemDataByName("snapshot-svg-MathLatexU", snap,
									nullptr, nullptr));
	TFPASS(snap && snap->getLength() > 0);
	mgr.makeSnapShot(uid, rec); /* unchanged -> skip write */

	/* a mathml data id goes through parseMathML instead */
	UT_sint32 uid2 = mgr.makeEmbedView(doc, 8, "mml2");
	std::string mmlMime = "application/mathml+xml";
	TFPASS(doc->createDataItem("mml2", false,
							   tf_bytes("<math><mi>a</mi></math>"),
							   mmlMime, nullptr));
	mgr.loadEmbedData(uid2);
	TFPASS(mgr.getWidth(uid2) > 0);

	/* a data id with no matching item still lays out cleanly */
	UT_sint32 uid3 = mgr.makeEmbedView(doc, 9, "missing");
	mgr.loadEmbedData(uid3);
	TFPASS(mgr.getWidth(uid3) >= 0);

	/* modify is dialog-driven -> false; convert turns latex into
	 * mathml; updateData just re-tags the api */
	TFPASS(!mgr.modify(uid));
	UT_ByteBufPtr to(new UT_ByteBuf);
	TFPASS(mgr.convert(0, tf_bytes("x^2"), to));
	TFPASS(to->getLength() > 0);
	TFPASS(to->getPointer(0)[0] == '<');
	TFPASS(!mgr.convert(0, nullptr, to));
	UT_ByteBufPtr toEmpty(new UT_ByteBuf);
	TFPASS(!mgr.convert(0, tf_bytes(""), toEmpty));
	mgr.updateData(uid, 42);

	mgr.releaseEmbedView(uid);
	mgr.setRun(uid, nullptr); /* released slot is a clean miss */

	doc->unref();
	delete pG;
}


/* ------------------------------------------------------------------ */
/* GR_Chart / GR_GtkChartManager                                      */
/* ------------------------------------------------------------------ */

static const char * const tf_chart_xml =
	"<c:chartSpace xmlns:c=\"http://schemas.openxmlformats.org/drawingml/2006/chart\" "
	"xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\">"
	"<c:chart>"
	"<c:title><c:tx><c:rich><a:p><a:r><a:t>Quarterly sales</a:t></a:r></a:p>"
	"</c:rich></c:tx></c:title>"
	"<c:plotArea><c:barChart>"
	"<c:barDir val=\"col\"/><c:grouping val=\"clustered\"/>"
	"<c:dLbls><c:showVal val=\"1\"/></c:dLbls>"
	"<c:ser><c:idx val=\"2\"/><c:order val=\"0\"/>"
	"<c:tx><c:strRef><c:strCache><c:pt idx=\"0\"><c:v>North</c:v></c:pt>"
	"</c:strCache></c:strRef></c:tx>"
	"<c:cat><c:strLit><c:pt idx=\"0\"><c:v>Q1</c:v></c:pt>"
	"<c:pt idx=\"1\"><c:v>Q2</c:v></c:pt>"
	"<c:pt idx=\"2\"><c:v>Q3</c:v></c:pt></c:strLit></c:cat>"
	"<c:val><c:numLit><c:pt idx=\"0\"><c:v>4</c:v></c:pt>"
	"<c:pt idx=\"1\"><c:v>7</c:v></c:pt>"
	"<c:pt idx=\"2\"><c:v>5</c:v></c:pt></c:numLit></c:val>"
	"</c:ser>"
	"<c:ser><c:idx val=\"0\"/><c:order val=\"1\"/>"
	"<c:tx><c:strRef><c:strCache><c:pt idx=\"0\"><c:v>South</c:v></c:pt>"
	"</c:strCache></c:strRef></c:tx>"
	"<c:cat><c:strLit><c:pt idx=\"0\"><c:v>Q1</c:v></c:pt>"
	"<c:pt idx=\"1\"><c:v>Q2</c:v></c:pt>"
	"<c:pt idx=\"2\"><c:v>Q3</c:v></c:pt></c:strLit></c:cat>"
	"<c:val><c:numRef><c:numCache>"
	"<c:pt idx=\"0\"><c:v>2</c:v></c:pt>"
	"<c:pt idx=\"1\"><c:v>3</c:v></c:pt>"
	"<c:pt idx=\"2\"><c:v>6</c:v></c:pt>"
	"</c:numCache></c:numRef></c:val>"
	"</c:ser>"
	"</c:barChart></c:plotArea>"
	"<c:legend><c:legendPos val=\"r\"/></c:legend>"
	"</c:chart></c:chartSpace>";

static unsigned tf_count_colored_pixels(cairo_surface_t * sf)
{
	cairo_surface_flush(sf);
	unsigned count = 0;
	int w = cairo_image_surface_get_width(sf);
	int h = cairo_image_surface_get_height(sf);
	int stride = cairo_image_surface_get_stride(sf);
	const unsigned char * data = cairo_image_surface_get_data(sf);
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x)
		{
			const unsigned char * px = data + y * stride + x * 4;
			/* CAIRO_FORMAT_ARGB32 is native-endian B,G,R,A here */
			if ((px[2] > px[1] + 20 && px[2] > px[0] + 20) ||
				(px[1] > px[2] + 20 && px[1] > px[0] + 20) ||
				(px[0] > px[2] + 20 && px[0] > px[1] + 20))
				++count;
		}
	return count;
}

TFTEST_MAIN("GR_Chart parses cached literals")
{
	GR_Chart chart;
	TFPASS(chart.parse(tf_chart_xml, strlen(tf_chart_xml)));
	TFPASS(chart.type == GR_ChartType::Bar);
	TFPASS(chart.isSupported());
	TFPASS(!chart.barHorizontal);
	TFPASS(chart.grouping == "clustered");
	TFPASS(chart.title == "Quarterly sales");
	TFPASS(chart.hasLegend);
	TFPASS(chart.legendPos == "r");
	TFPASSEQ(chart.series.size(), 2u);
	TFPASS(chart.series[0].name == "North");
	TFPASSEQ(chart.series[0].idx, 2);
	TFPASSEQ(chart.series[0].categories.size(), 3u);
	TFPASS(chart.series[0].categories[1] == "Q2");
	TFPASSEQ(chart.series[0].values.size(), 3u);
	TFPASS(chart.series[0].values[0] == 4.0);
	TFPASS(chart.series[0].values[1] == 7.0);
	TFPASS(chart.series[0].showValueLabels);
	TFPASS(chart.series[1].name == "South");
	TFPASS(chart.series[1].values[2] == 6.0);

	/* a series without its own colour takes the accent its c:idx picks,
	 * not its position in the file */
	TFPASS(GR_Chart::colorForSeries(chart.series[0], 0) == "A5A5A5");
	TFPASS(GR_Chart::colorForSeries(chart.series[1], 1) == "4472C4");

	const char * radar =
		"<c:chartSpace xmlns:c=\"http://schemas.openxmlformats.org/drawingml/2006/chart\">"
		"<c:chart><c:title><c:tx><c:rich><a:p xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\">"
		"<a:r><a:t>Radar title</a:t></a:r></a:p></c:rich></c:tx></c:title>"
		"<c:plotArea><c:radarChart><c:ser>"
		"<c:val><c:numLit><c:pt idx=\"0\"><c:v>1</c:v></c:pt></c:numLit></c:val>"
		"</c:ser></c:radarChart></c:plotArea></c:chart></c:chartSpace>";
	GR_Chart unsupported;
	TFPASS(!unsupported.parse(radar, strlen(radar)));
	TFPASS(unsupported.type == GR_ChartType::Unsupported);
	TFPASS(!unsupported.isSupported());
	TFPASS(unsupported.title == "Radar title");
	TFPASS(unsupported.hasData());

	TFPASS(!chart.parse("<not-xml", 8));
}

TFTEST_MAIN("GR_Chart serialize round-trips the model")
{
	GR_Chart chart;
	chart.type = GR_ChartType::Bar;
	chart.title = "Revenue <&> growth";
	chart.grouping = "stacked";
	chart.hasLegend = true;
	chart.legendPos = "b";
	GR_ChartSeries s1;
	s1.idx = 0;
	s1.order = 0;
	s1.name = "North";
	s1.categories = {"Q1", "Q2", "Q3"};
	s1.values = {10.0, 13.5, 16.0};
	s1.color = "4472C4";
	GR_ChartSeries s2;
	s2.idx = 1;
	s2.order = 1;
	s2.name = "South";
	s2.categories = {"Q1", "Q2", "Q3"};
	s2.values = {14.0, 11.25, 18.0};
	chart.series = {s1, s2};

	std::string xml = chart.serialize();
	TFPASS(!xml.empty());
	TFPASS(xml.find("c:barChart") != std::string::npos);
	TFPASS(xml.find("c:strLit") != std::string::npos);
	TFPASS(xml.find("c:numLit") != std::string::npos);
	TFPASS(xml.find("strRef") == std::string::npos);
	TFPASS(xml.find("numRef") == std::string::npos);
	TFPASS(xml.find("Revenue &lt;&amp;&gt; growth") != std::string::npos);

	GR_Chart back;
	TFPASS(back.parse(xml.c_str(), xml.size()));
	TFPASS(back.type == GR_ChartType::Bar);
	TFPASS(back.grouping == "stacked");
	TFPASS(back.title == "Revenue <&> growth");
	TFPASS(back.hasLegend);
	TFPASS(back.legendPos == "b");
	TFPASSEQ(back.series.size(), 2u);
	TFPASS(back.series[0].name == "North");
	TFPASS(back.series[0].color == "4472C4");
	TFPASSEQ(back.series[0].categories.size(), 3u);
	TFPASS(back.series[0].categories[2] == "Q3");
	TFPASSEQ(back.series[0].values.size(), 3u);
	TFPASS(back.series[0].values[1] == 13.5);
	TFPASS(back.series[1].name == "South");
	TFPASS(back.series[1].values[2] == 18.0);

	/* horizontal bars, pie point colors, scatter x/y and line grouping */
	chart.barHorizontal = true;
	xml = chart.serialize();
	TFPASS(back.parse(xml.c_str(), xml.size()));
	TFPASS(back.barHorizontal);

	GR_Chart pie;
	pie.type = GR_ChartType::Pie;
	pie.title = "Share";
	GR_ChartSeries ps;
	ps.name = "split";
	ps.categories = {"a", "b", "c"};
	ps.values = {30.0, 50.0, 20.0};
	ps.pointColors[1] = "FF0000";
	pie.series = {ps};
	xml = pie.serialize();
	TFPASS(!xml.empty());
	TFPASS(xml.find("c:pieChart") != std::string::npos);
	TFPASS(xml.find("c:dPt") != std::string::npos);
	TFPASS(back.parse(xml.c_str(), xml.size()));
	TFPASS(back.type == GR_ChartType::Pie);
	TFPASS(back.series[0].pointColors.count(1) == 1);
	TFPASS(back.series[0].pointColors[1] == "FF0000");
	TFPASS(back.series[0].values[1] == 50.0);

	GR_Chart sc;
	sc.type = GR_ChartType::Scatter;
	GR_ChartSeries ss;
	ss.name = "xy";
	ss.xValues = {1.0, 2.0, 3.0};
	ss.values = {4.0, 5.5, 6.0};
	sc.series = {ss};
	xml = sc.serialize();
	TFPASS(!xml.empty());
	TFPASS(xml.find("c:xVal") != std::string::npos);
	TFPASS(xml.find("c:yVal") != std::string::npos);
	TFPASS(back.parse(xml.c_str(), xml.size()));
	TFPASS(back.type == GR_ChartType::Scatter);
	TFPASSEQ(back.series[0].xValues.size(), 3u);
	TFPASS(back.series[0].xValues[2] == 3.0);
	TFPASS(back.series[0].values[1] == 5.5);

	/* clustered is a bar-only grouping: a line chart must not emit it */
	GR_Chart line;
	line.type = GR_ChartType::Line;
	line.series = {ss};
	xml = line.serialize();
	TFPASS(!xml.empty());
	TFPASS(xml.find("clustered") == std::string::npos);
	TFPASS(back.parse(xml.c_str(), xml.size()));
	TFPASS(back.type == GR_ChartType::Line);

	/* unsupported and empty types do not serialize */
	GR_Chart none;
	TFPASS(none.serialize().empty());
	GR_Chart radar;
	radar.type = GR_ChartType::Unsupported;
	radar.series = {ss};
	TFPASS(radar.serialize().empty());
}

TFTEST_MAIN("GR_Chart source text round-trips the model")
{
	GR_Chart chart;
	chart.type = GR_ChartType::Bar;
	chart.title = "Revenue";
	chart.grouping = "clustered";
	chart.hasLegend = true;
	chart.legendPos = "b";
	chart.barHorizontal = true;
	GR_ChartSeries s1;
	s1.name = "North";
	s1.categories = {"Q1", "Q2", "Q3"};
	s1.values = {10.0, 13.5, 16.0};
	s1.color = "4472C4";
	chart.series = {s1};

	std::string src = chart.toSourceText();
	TFPASS(src.find("type: bar") != std::string::npos);
	TFPASS(src.find("horizontal: yes") != std::string::npos);
	TFPASS(src.find("title: Revenue") != std::string::npos);
	TFPASS(src.find("legend: bottom") != std::string::npos);
	TFPASS(src.find("categories: Q1, Q2, Q3") != std::string::npos);
	TFPASS(src.find("series: North: 10, 13.5, 16") != std::string::npos);
	TFPASS(src.find("series-color: 4472C4") != std::string::npos);
	/* clustered is the bar default and is not written out */
	TFPASS(src.find("grouping") == std::string::npos);

	GR_Chart back;
	TFPASS(back.parseSourceText(src));
	TFPASS(back.type == GR_ChartType::Bar);
	TFPASS(back.barHorizontal);
	TFPASS(back.title == "Revenue");
	TFPASS(back.legendPos == "b");
	TFPASSEQ(back.series.size(), 1u);
	TFPASS(back.series[0].name == "North");
	TFPASS(back.series[0].color == "4472C4");
	TFPASSEQ(back.series[0].values.size(), 3u);
	TFPASS(back.series[0].values[1] == 13.5);
	TFPASSEQ(back.series[0].categories.size(), 3u);
	TFPASS(back.series[0].categories[0] == "Q1");

	/* the source form feeds straight into the XML serializer */
	std::string xml = back.serialize();
	TFPASS(!xml.empty());
	GR_Chart rt;
	TFPASS(rt.parse(xml.c_str(), xml.size()));
	TFPASS(rt.series[0].values[2] == 16.0);
	TFPASS(rt.barHorizontal);

	/* scatter x values survive the pipe form; point colors survive */
	GR_Chart pie;
	pie.type = GR_ChartType::Pie;
	GR_ChartSeries ps;
	ps.name = "split";
	ps.values = {30.0, 50.0, 20.0};
	ps.pointColors[1] = "FF0000";
	pie.series = {ps};
	src = pie.toSourceText();
	TFPASS(src.find("point-color: 1 FF0000") != std::string::npos);
	TFPASS(back.parseSourceText(src));
	TFPASS(back.series[0].pointColors.count(1) == 1);

	std::string scat =
		"type: scatter\n"
		"series: xy: 4, 5.5, 6 | 1, 2, 3\n";
	TFPASS(back.parseSourceText(scat));
	TFPASS(back.type == GR_ChartType::Scatter);
	TFPASSEQ(back.series[0].xValues.size(), 3u);
	TFPASS(back.series[0].xValues[2] == 3.0);
	TFPASS(back.series[0].values[1] == 5.5);

	/* legend off and missing data are handled */
	TFPASS(back.parseSourceText("type: line\nlegend: off\nseries: s: 1, 2\n"));
	TFPASS(!back.hasLegend);
	TFPASS(back.type == GR_ChartType::Line);
	TFPASS(!back.parseSourceText("type: bar\ntitle: no data\n"));
	TFPASS(!back.parseSourceText(""));
}

TFTEST_MAIN("GR_Chart ODF serialize round-trips the model")
{
	GR_Chart chart;
	chart.type = GR_ChartType::Bar;
	chart.title = "Regional Sales";
	chart.hasLegend = true;
	chart.legendPos = "r";
	GR_ChartSeries s1;
	s1.name = "North";
	s1.categories = {"Q1", "Q2", "Q3"};
	s1.values = {10.0, 12.0, 16.0};
	GR_ChartSeries s2;
	s2.name = "South";
	s2.categories = {"Q1", "Q2", "Q3"};
	s2.values = {14.0, 11.0, 18.0};
	chart.series = {s1, s2};

	std::string xml = chart.serializeODF();
	TFPASS(!xml.empty());
	TFPASS(xml.find("chart:class=\"chart:bar\"") != std::string::npos);
	TFPASS(xml.find("local-table") != std::string::npos);
	/* the sectioned table structure LibreOffice's data provider needs */
	TFPASS(xml.find("table:table-header-columns") != std::string::npos);
	TFPASS(xml.find("table:table-header-rows") != std::string::npos);
	TFPASS(xml.find("table:table-rows") != std::string::npos);
	TFPASS(xml.find("chart:data-source-has-labels=\"both\"") != std::string::npos);
	TFPASS(xml.find("$B$2:.$B$4") != std::string::npos);
	TFPASS(xml.find("$C$2:.$C$4") != std::string::npos);

	/* the XML must be well-formed and reparse to the same model */
	GR_Chart back;
	TFPASS(back.parse(xml.c_str(), xml.size()));
	TFPASS(back.type == GR_ChartType::Bar);
	TFPASS(back.title == "Regional Sales");
	TFPASSEQ(back.series.size(), 2u);
	TFPASS(back.series[0].name == "North");
	TFPASSEQ(back.series[0].values.size(), 3u);
	TFPASS(back.series[0].values[0] == 10.0);
	TFPASS(back.series[0].values[2] == 16.0);
	TFPASS(back.series[1].name == "South");
	TFPASS(back.series[1].values[1] == 11.0);
	TFPASSEQ(back.series[0].categories.size(), 3u);
	TFPASS(back.series[0].categories[0] == "Q1");
	TFPASS(back.series[0].categories[2] == "Q3");

	/* scatter uses row-only labels and per-series domain columns */
	GR_Chart sc;
	sc.type = GR_ChartType::Scatter;
	GR_ChartSeries ss;
	ss.name = "xy";
	ss.xValues = {1.0, 2.0, 3.0};
	ss.values = {4.0, 5.5, 6.0};
	sc.series = {ss};
	xml = sc.serializeODF();
	TFPASS(!xml.empty());
	TFPASS(xml.find("chart:data-source-has-labels=\"row\"") != std::string::npos);
	TFPASS(xml.find("chart:domain") != std::string::npos);
	back.clear();
	TFPASS(back.parse(xml.c_str(), xml.size()));
	TFPASS(back.type == GR_ChartType::Scatter);
	TFPASSEQ(back.series[0].xValues.size(), 3u);
	TFPASS(back.series[0].xValues[1] == 2.0);
	TFPASS(back.series[0].values[2] == 6.0);

	/* unsupported and empty types do not serialize */
	GR_Chart none;
	TFPASS(none.serializeODF().empty());
}

TFTEST_MAIN("GR_Chart parses sectioned ODF tables")
{
	/* LibreOffice-written chart objects nest rows inside
	 * table:table-header-rows/table:table-rows sections rather than
	 * as direct table children — the parser must see through both */
	const char * const sectioned =
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
		"<office:document-content"
		" xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
		" xmlns:chart=\"urn:oasis:names:tc:opendocument:xmlns:chart:1.0\""
		" xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\""
		" xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\""
		" office:version=\"1.2\"><office:body><office:chart>"
		"<chart:chart chart:class=\"chart:bar\">"
		"<chart:title><text:p>Sectioned</text:p></chart:title>"
		"<chart:plot-area chart:data-source-has-labels=\"both\">"
		"<chart:axis chart:dimension=\"x\" chart:name=\"primary-x\">"
		"<chart:categories table:cell-range-address=\"local-table.$A$2:.$A$3\"/>"
		"</chart:axis>"
		"<chart:axis chart:dimension=\"y\" chart:name=\"primary-y\"/>"
		"<chart:series chart:class=\"chart:bar\""
		" chart:values-cell-range-address=\"local-table.$B$2:.$B$3\""
		" chart:label-cell-address=\"local-table.$B$1\"/>"
		"</chart:plot-area>"
		"<table:table table:name=\"local-table\">"
		"<table:table-header-columns><table:table-column/></table:table-header-columns>"
		"<table:table-columns><table:table-column/></table:table-columns>"
		"<table:table-header-rows><table:table-row>"
		"<table:table-cell office:value-type=\"string\"><text:p></text:p></table:table-cell>"
		"<table:table-cell office:value-type=\"string\"><text:p>North</text:p></table:table-cell>"
		"</table:table-row></table:table-header-rows>"
		"<table:table-rows>"
		"<table:table-row>"
		"<table:table-cell office:value-type=\"string\"><text:p>Q1</text:p></table:table-cell>"
		"<table:table-cell office:value-type=\"float\" office:value=\"10\"><text:p>10</text:p></table:table-cell>"
		"</table:table-row>"
		"<table:table-row>"
		"<table:table-cell office:value-type=\"string\"><text:p>Q2</text:p></table:table-cell>"
		"<table:table-cell office:value-type=\"float\" office:value=\"25\"><text:p>25</text:p></table:table-cell>"
		"</table:table-row>"
		"</table:table-rows>"
		"</table:table></chart:chart></office:chart></office:body>"
		"</office:document-content>";
	GR_Chart chart;
	TFPASS(chart.parse(sectioned, strlen(sectioned)));
	TFPASS(chart.type == GR_ChartType::Bar);
	TFPASS(chart.title == "Sectioned");
	TFPASSEQ(chart.series.size(), 1u);
	TFPASS(chart.series[0].name == "North");
	TFPASSEQ(chart.series[0].values.size(), 2u);
	TFPASS(chart.series[0].values[0] == 10.0);
	TFPASS(chart.series[0].values[1] == 25.0);
	TFPASSEQ(chart.series[0].categories.size(), 2u);
	TFPASS(chart.series[0].categories[0] == "Q1");
	TFPASS(chart.series[0].categories[1] == "Q2");
}

TFTEST_MAIN("GR_Chart renders cached bar data")
{
	GR_Chart chart;
	TFPASS(chart.parse(tf_chart_xml, strlen(tf_chart_xml)));
	cairo_surface_t * sf =
		cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 360, 220);
	cairo_t * cr = cairo_create(sf);
	cairo_set_source_rgb(cr, 1, 1, 1);
	cairo_paint(cr);
	chart.render(cr, 360, 220, "sans", 9);
	cairo_destroy(cr);
	TFPASS(tf_count_colored_pixels(sf) > 100);
	cairo_surface_destroy(sf);

	/* unsupported types still draw their placeholder rather than nothing */
	const char * stock =
		"<c:chartSpace xmlns:c=\"http://schemas.openxmlformats.org/drawingml/2006/chart\">"
		"<c:chart><c:plotArea><c:stockChart><c:ser>"
		"<c:val><c:numLit><c:pt idx=\"0\"><c:v>1</c:v></c:pt></c:numLit></c:val>"
		"</c:ser></c:stockChart></c:plotArea></c:chart></c:chartSpace>";
	GR_Chart unsupported;
	unsupported.parse(stock, strlen(stock));
	sf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 240, 140);
	cr = cairo_create(sf);
	unsupported.render(cr, 240, 140, "sans", 9);
	cairo_destroy(cr);
	cairo_surface_flush(sf);
	const unsigned char * data = cairo_image_surface_get_data(sf);
	bool dark = false;
	for (int i = 0, n = cairo_image_surface_get_stride(sf) *
		 cairo_image_surface_get_height(sf); i + 2 < n; i += 4)
		if (data[i] < 150 || data[i + 1] < 150 || data[i + 2] < 150)
		{
			dark = true;
			break;
		}
	TFPASS(dark);
	cairo_surface_destroy(sf);
}

TFTEST_MAIN("GR_GtkChartManager")
{
	GR_UnixCairoAllocInfo ai(static_cast<GtkWidget *>(nullptr));
	GR_Graphics * pG = GR_UnixCairoGraphics::graphicsAllocator(ai);
	GR_GtkChartManager mgr(pG);

	GR_EmbedManager * clone = mgr.create(pG);
	TFPASS(clone != nullptr);
	delete clone;
	TFPASS(!strcmp(mgr.getObjectType(), "chart"));
	TFPASS(!strcmp(mgr.getMimeType(),
				 "application/vnd.openxmlformats-officedocument.drawingml.chart+xml"));
	TFPASS(!strcmp(mgr.getMimeTypeDescription(), "DrawingML chart"));
	TFPASS(!strcmp(mgr.getMimeTypeSuffix(), ".xml"));
	TFPASS(!mgr.isDefault());
	TFPASS(!mgr.isEdittable(0));
	TFPASS(mgr.getContextualMenu() == EV_EMC_EMBED);

	TFPASS(mgr.getWidth(-1) == 0);
	TFPASS(mgr.getAscent(99) == 0);
	mgr.setColor(-1, UT_RGBColor(0, 0, 0));
	TFPASS(!mgr.setFont(-1, nullptr));
	mgr.setDefaultFontSize(-1, 12);
	mgr.setRun(-1, nullptr);
	mgr.initializeEmbedView(-1);
	mgr.updateData(-1, 0);
	mgr.loadEmbedData(-1);

	PD_Document * doc = tf_doc();
	UT_sint32 uid = mgr.makeEmbedView(doc, 11, "chart1");
	TFPASS(uid >= 0);
	std::string mime = mgr.getMimeType();
	TFPASS(doc->createDataItem("chart1", false, tf_bytes(tf_chart_xml),
							 mime, nullptr));
	mgr.loadEmbedData(uid);
	const GR_Chart * parsed = mgr.chart(uid);
	TFPASS(parsed != nullptr);
	TFPASS(parsed->type == GR_ChartType::Bar);
	TFPASS(parsed->series.size() == 2);
	TFPASS(mgr.getWidth(uid) == 5 * UT_LAYOUT_RESOLUTION);
	TFPASS(mgr.getAscent(uid) == 3 * UT_LAYOUT_RESOLUTION);
	TFPASS(mgr.getDescent(uid) == 0);
	/* setFont deliberately reports no font resize so positioned chart
	 * frames keep their explicit width/height extents (W-a87aabb8) */
	TFPASS(!mgr.setFont(uid, nullptr));
	mgr.setDefaultFontSize(uid, 12);

	UT_Rect empty(0, 0, 0, 0);
	mgr.render(uid, empty);
	GR_UnixCairoGraphics * ug = static_cast<GR_UnixCairoGraphics *>(pG);
	cairo_t * frame = ug->beginFrame();
	UT_Rect rec(0, 3 * UT_LAYOUT_RESOLUTION, 5 * UT_LAYOUT_RESOLUTION,
				3 * UT_LAYOUT_RESOLUTION);
	mgr.render(uid, rec);
	ug->endFrame(frame);

	mgr.makeSnapShot(uid, rec);
	UT_ConstByteBufPtr snap;
	TFPASS(doc->getDataItemDataByName("snapshot-svg-chart1", snap,
									nullptr, nullptr));
	TFPASS(snap && snap->getLength() > 0);
	mgr.makeSnapShot(uid, rec);
	TFPASS(!mgr.modify(uid));
	mgr.updateData(uid, 12);
	mgr.releaseEmbedView(uid);
	mgr.setRun(uid, nullptr);

	doc->unref();
	delete pG;
}

/* ------------------------------------------------------------------ */
/* GR_GtkMediaManager                                                  */
/* ------------------------------------------------------------------ */

TFTEST_MAIN("GR_GtkMediaManager")
{
	GR_UnixCairoAllocInfo ai(static_cast<GtkWidget *>(nullptr));
	GR_Graphics * pG = GR_UnixCairoGraphics::graphicsAllocator(ai);

	GR_GtkMediaManager mgr(pG, "media");
	TFPASS(!strcmp(mgr.getObjectType(), "media"));
	TFPASS(!strcmp(mgr.getMimeType(), "application/octet-stream"));
	TFPASS(!strcmp(mgr.getMimeTypeDescription(), "Embedded media"));
	TFPASS(!strcmp(mgr.getMimeTypeSuffix(), ".bin"));
	TFPASS(!mgr.isDefault());
	TFPASS(mgr.isEdittable(0));
	TFPASS(mgr.isResizeable(0));

	GR_EmbedManager * clone = mgr.create(pG);
	TFPASS(clone != nullptr);
	delete clone;

	/* uid bounds */
	mgr.setRun(-1, nullptr);
	mgr.setRun(0, nullptr); /* no items yet -> clean miss */
	TFPASS(!mgr.modify(0));

	PD_Document * doc = tf_doc();

	/* a view with no data id cannot be modified */
	UT_sint32 uid = mgr.makeEmbedView(doc, 3, nullptr);
	TFPASS(uid >= 0);
	TFPASS(!mgr.modify(uid)); /* empty dataID -> early out */
	mgr.setRun(uid, nullptr);

	/* a view naming a data item the document does not have fails
	 * before any temp file is written */
	UT_sint32 uid2 = mgr.makeEmbedView(doc, 4, "no-such-item");
	TFPASS(!mgr.modify(uid2));

	mgr.releaseEmbedView(uid);
	mgr.releaseEmbedView(uid2);
	mgr.releaseEmbedView(uid);  /* released twice -> clean miss */

	doc->unref();
	delete pG;
}
