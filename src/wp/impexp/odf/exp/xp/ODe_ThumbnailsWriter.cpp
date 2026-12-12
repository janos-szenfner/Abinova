/* AbiSource
 *
 * Copyright (C) 2012 Tanya Guza <tanya.guza@gmail.com>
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


#include "ODe_ThumbnailsWriter.h"

// Internal includes
#include "ODe_Common.h"

// Abiword includes
#include "ut_types.h"
#include "ut_string_class.h"
#include "ut_std_string.h"
#include "pd_Document.h"
#include "xap_App.h"
#include "xap_Frame.h"
#include "fv_View.h"
#include "fl_DocLayout.h"
#include "gr_Graphics.h"
#include "gr_Painter.h"
#include "ut_raii.h"
#include "gr_CairoPrintGraphics.h"
#include "gr_DrawArgs.h"

#include <cairo.h>
#include <algorithm>

namespace
{

struct PngBuffer
{
	std::string bytes;
};

cairo_status_t pngStreamWrite(void *closure, const unsigned char *data,
							  unsigned int length)
{
	PngBuffer *buf = static_cast<PngBuffer *>(closure);
	buf->bytes.append(reinterpret_cast<const char *>(data), length);
	return CAIRO_STATUS_SUCCESS;
}

/* Render the document's first page into PNG bytes. A parallel print
 * layout is built over a cairo image surface exactly like the PDF
 * export does, so no frame, window or screen is needed — headless
 * conversions get the same real thumbnail as interactive saves. The
 * full-resolution page is rasterized at 72 dpi first and only then
 * downscaled, so the drawing code is never disturbed by an unusual
 * device transform. Returns false when the document has no page to
 * render; the caller then still writes the (empty) member rather
 * than fail the whole export. */
bool renderFirstPagePng(PD_Document *pDoc, std::string &pngBytes)
{
	if (!pDoc)
		return false;

	const double widthIn = pDoc->m_docPageSize.Width(DIM_IN);
	const double heightIn = pDoc->m_docPageSize.Height(DIM_IN);
	if (widthIn <= 0.0 || heightIn <= 0.0)
		return false;

	const int dpi = 72;
	const int pageW = static_cast<int>(widthIn * dpi + 0.5);
	const int pageH = static_cast<int>(heightIn * dpi + 0.5);
	if (pageW <= 0 || pageH <= 0)
		return false;

	cairo_surface_t *full = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
													   pageW, pageH);
	if (cairo_surface_status(full) != CAIRO_STATUS_SUCCESS)
	{
		cairo_surface_destroy(full);
		return false;
	}

	cairo_t *cr = cairo_create(full);
	/* white base: the paper is drawn by the page itself, but area the
	 * page does not cover must not stay transparent */
	cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
	cairo_paint(cr);

	bool rendered = false;
	{
		GR_CairoPrintGraphics graphics(cr, dpi);
		/* the graphics destructor destroys the cairo context it
		 * borrowed, so cr must not be used or destroyed past this
		 * scope */
		FL_DocLayout *pDocLayout = new FL_DocLayout(pDoc, &graphics);
		FV_View *pPrintView = new FV_View(XAP_App::getApp(), nullptr,
										  pDocLayout);
		pPrintView->getLayout()->fillLayouts();
		pPrintView->getLayout()->formatAll();
		pPrintView->getLayout()->recalculateTOCFields();

		if (pDocLayout->countPages() > 0 &&
			graphics.startPrint() &&
			graphics.startPage("thumbnail", 1, true, pageW, pageH))
		{
			dg_DrawArgs da;
			da.pG = &graphics;
			graphics.m_iRasterPosition = 0;
			pPrintView->drawPage(0, &da);
			rendered = true;
		}
		graphics.endPrint();

		DELETEP(pPrintView);
		DELETEP(pDocLayout);
	}
	cr = nullptr;
	cairo_surface_flush(full);

	if (!rendered)
	{
		cairo_surface_destroy(full);
		return false;
	}

	/* downscale to fit a 256 px box, preserving aspect */
	const double scale = std::min(256.0 / pageW, 256.0 / pageH);
	const int thumbW = std::max(1, static_cast<int>(pageW * scale + 0.5));
	const int thumbH = std::max(1, static_cast<int>(pageH * scale + 0.5));

	cairo_surface_t *thumb = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
														thumbW, thumbH);
	cairo_t *tcr = cairo_create(thumb);
	cairo_scale(tcr, scale, scale);
	cairo_set_source_surface(tcr, full, 0, 0);
	cairo_pattern_set_filter(cairo_get_source(tcr), CAIRO_FILTER_BILINEAR);
	cairo_paint(tcr);
	cairo_destroy(tcr);
	cairo_surface_destroy(full);

	PngBuffer buf;
	cairo_status_t st = cairo_surface_write_to_png_stream(thumb,
														  pngStreamWrite, &buf);
	cairo_surface_destroy(thumb);
	if (st != CAIRO_STATUS_SUCCESS || buf.bytes.empty())
		return false;

	pngBytes.swap(buf.bytes);
	return true;
}

}

bool ODe_ThumbnailsWriter::writeThumbnails(PD_Document* pDoc, GsfOutfile* oo) {

	UT_GsfOutputPtr thumbnailsDir(gsf_outfile_new_child (oo, "Thumbnails", TRUE));
	if(!thumbnailsDir){
		return false;
	}

	UT_GsfOutputPtr thumbnail(gsf_outfile_new_child(GSF_OUTFILE(thumbnailsDir.get()),
			 "thumbnail.png", FALSE));
	if(!thumbnail){
		return false;
	}


    std::string pngBytes;
    if (renderFirstPagePng(pDoc, pngBytes) && !pngBytes.empty())
    {
		gsf_output_write(thumbnail.get(), pngBytes.size(),
				reinterpret_cast<const guint8 *>(pngBytes.data()));
    }
    /* when rendering fails the member stays empty — still valid for
     * the zip and the manifest, and no worse than before */

	return true;
}
