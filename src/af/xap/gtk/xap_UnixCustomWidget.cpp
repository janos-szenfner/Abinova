/* AbiSource Application Framework
 * Copyright (C) 2010 Patrik Fimml
 * Copyright (C) 2021 Hubert Figuière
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

#include "ut_assert.h"
#include "ut_misc.h"
#include "gr_UnixCairoGraphics.h"
#include "xap_UnixCustomWidget.h"

void XAP_UnixCustomWidget::_fe::draw(GtkDrawingArea * /*area*/, cairo_t *cr,
									 int /*width*/, int /*height*/, gpointer data)
{
	XAP_UnixCustomWidget *self = static_cast<XAP_UnixCustomWidget*>(data);
	self->m_cr = cr;
	double x1, y1, x2, y2;
	cairo_clip_extents(cr, &x1, &y1, &x2, &y2);

	UT_Rect r(static_cast<UT_sint32>(x1), static_cast<UT_sint32>(y1), static_cast<UT_sint32>(x2 - x1), static_cast<UT_sint32>(y2 - y1));
	/* Painting goes to the graphics' backing surface; endFrame()
	 * composites it onto GTK's cairo, same as the document view. */
	GR_UnixCairoGraphics *pG =
		static_cast<GR_UnixCairoGraphics*>(self->getGraphics());
	if (!pG)
		return;
	pG->beginFrame();
	self->drawImmediate(&r);
	pG->endFrame(cr);
}
