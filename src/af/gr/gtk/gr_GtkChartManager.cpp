/* Abinova
 * Copyright (C) 2026 Abinova contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include "gr_GtkChartManager.h"

#include "gr_CairoGraphics.h"
#include "xad_Document.h"
#include "ut_assert.h"
#include "ut_bytebuf.h"
#include "ut_units.h"

#include <cairo-svg.h>
#include <cmath>
#include <cstring>

GR_GtkChartManager::GR_GtkChartManager(GR_Graphics * pG)
	: GR_EmbedManager(pG)
	, m_pDoc(nullptr)
{
}

GR_GtkChartManager::~GR_GtkChartManager()
{
	for (UT_sint32 i = 0; i < m_items.size(); ++i)
		delete m_items[i];
}

GR_EmbedManager * GR_GtkChartManager::create(GR_Graphics * pG)
{
	return new GR_GtkChartManager(pG);
}

const char * GR_GtkChartManager::getObjectType(void) const
{
	return "chart";
}

const char * GR_GtkChartManager::getMimeType(void) const
{
	return "application/vnd.openxmlformats-officedocument.drawingml.chart+xml";
}

const char * GR_GtkChartManager::getMimeTypeDescription(void) const
{
	return "DrawingML chart";
}

const char * GR_GtkChartManager::getMimeTypeSuffix(void) const
{
	return ".xml";
}

bool GR_GtkChartManager::isDefault(void)
{
	return false;
}

bool GR_GtkChartManager::isEdittable(UT_sint32 /*uid*/)
{
	return false;
}

EV_EditMouseContext GR_GtkChartManager::getContextualMenu(void) const
{
	return EV_EMC_EMBED;
}

GR_GtkChartManager::ChartItem * GR_GtkChartManager::_item(UT_sint32 uid)
{
	if (uid < 0 || uid >= m_items.size())
		return nullptr;
	return m_items[uid];
}

const GR_GtkChartManager::ChartItem * GR_GtkChartManager::_item(UT_sint32 uid) const
{
	if (uid < 0 || uid >= m_items.size())
		return nullptr;
	return m_items[uid];
}

const GR_Chart * GR_GtkChartManager::chart(UT_sint32 uid) const
{
	const ChartItem * it = _item(uid);
	return it ? &it->chart : nullptr;
}

UT_sint32 GR_GtkChartManager::makeEmbedView(AD_Document * pDoc, UT_uint32 api,
											 const char * szDataID)
{
	UT_sint32 uid = GR_EmbedManager::makeEmbedView(pDoc, api, szDataID);
	ChartItem * it = new ChartItem;
	it->api = api;
	if (szDataID)
		it->dataID = szDataID;
	m_pDoc = pDoc;
	m_items.push_back(it);
	return uid;
}

void GR_GtkChartManager::releaseEmbedView(UT_sint32 uid)
{
	ChartItem * it = _item(uid);
	if (it)
	{
		delete it;
		m_items[uid] = nullptr;
	}
	GR_EmbedManager::releaseEmbedView(uid);
}

void GR_GtkChartManager::initializeEmbedView(UT_sint32 /*uid*/)
{
}

void GR_GtkChartManager::setRun(UT_sint32 uid, fp_Run * run)
{
	ChartItem * it = _item(uid);
	if (it)
		it->run = run;
}

void GR_GtkChartManager::loadEmbedData(UT_sint32 uid)
{
	ChartItem * it = _item(uid);
	UT_return_if_fail(it);
	UT_return_if_fail(m_pDoc);
	it->chart.clear();
	UT_ConstByteBufPtr pBuf;
	if (!it->dataID.empty() &&
		m_pDoc->getDataItemDataByName(it->dataID.c_str(), pBuf,
									  nullptr, nullptr) &&
		pBuf && pBuf->getLength() > 0)
	{
		it->chart.parse(reinterpret_cast<const char *>(pBuf->getPointer(0)),
						pBuf->getLength());
	}
}

void GR_GtkChartManager::setColor(UT_sint32 /*uid*/, const UT_RGBColor & /*c*/)
{
	/* charts own their palette */
}

bool GR_GtkChartManager::setFont(UT_sint32 uid, const GR_Font * pFont)
{
	ChartItem * it = _item(uid);
	UT_return_val_if_fail(it, false);
	if (pFont && pFont->getFamily() && *pFont->getFamily())
		it->family = pFont->getFamily();
	/* The font affects only chart-label rendering, not the embed's
	 * layout metrics. Returning true here makes fp_EmbedRun treat the
	 * object as font-resized and ignore explicit width/height frame
	 * extents. */
	return false;
}

void GR_GtkChartManager::setDefaultFontSize(UT_sint32 uid, UT_sint32 iSize)
{
	ChartItem * it = _item(uid);
	UT_return_if_fail(it);
	if (iSize > 5 && iSize < 72)
		it->baseSizePt = iSize * 0.75;
}

static UT_sint32 s_chart_lu(double inches)
{
	return static_cast<UT_sint32>(lrint(inches * UT_LAYOUT_RESOLUTION));
}

UT_sint32 GR_GtkChartManager::getWidth(UT_sint32 uid)
{
	UT_return_val_if_fail(_item(uid), 0);
	return s_chart_lu(5.0);
}

UT_sint32 GR_GtkChartManager::getAscent(UT_sint32 uid)
{
	UT_return_val_if_fail(_item(uid), 0);
	return s_chart_lu(3.0);
}

UT_sint32 GR_GtkChartManager::getDescent(UT_sint32 uid)
{
	UT_return_val_if_fail(_item(uid), 0);
	return 0;
}

void GR_GtkChartManager::render(UT_sint32 uid, UT_Rect & rec)
{
	ChartItem * it = _item(uid);
	UT_return_if_fail(it);
	if (rec.width <= 0 || rec.height <= 0)
		return;
	GR_CairoGraphics * pUGG = static_cast<GR_CairoGraphics *>(getGraphics());
	UT_return_if_fail(pUGG);
	bool ownPaint = (pUGG->getPaintCount() == 0);
	if (ownPaint)
		pUGG->beginPaint();
	cairo_t * cr = pUGG->getCairo();
	if (cr)
	{
		cairo_save(cr);
		double x = pUGG->tdu(rec.left);
		double y = pUGG->tdu(rec.top - rec.height);
		double w = pUGG->tdu(rec.width);
		double h = pUGG->tdu(rec.height);
		double fs = pUGG->tdu(static_cast<UT_sint32>(
			lrint(it->baseSizePt * UT_LAYOUT_RESOLUTION / 72.0)));
		cairo_translate(cr, x, y);
		it->chart.render(cr, w, h, it->family.c_str(), fs);
		cairo_restore(cr);
	}
	if (ownPaint)
		pUGG->endPaint();
}

static cairo_status_t s_chart_svg_write(void * buf, const unsigned char * data,
										unsigned int length)
{
	UT_ByteBuf * b = static_cast<UT_ByteBuf *>(buf);
	return b->append(data, length) ? CAIRO_STATUS_SUCCESS
								   : CAIRO_STATUS_WRITE_ERROR;
}

void GR_GtkChartManager::makeSnapShot(UT_sint32 uid, UT_Rect & rec)
{
	ChartItem * it = _item(uid);
	UT_return_if_fail(it);
	UT_return_if_fail(m_pDoc);
	if (it->dataID.empty() || rec.width <= 0 || rec.height <= 0)
		return;
	double w = rec.width * 72.0 / UT_LAYOUT_RESOLUTION;
	double h = rec.height * 72.0 / UT_LAYOUT_RESOLUTION;
	UT_ByteBufPtr pBuf(new UT_ByteBuf);
	cairo_surface_t * sf = cairo_svg_surface_create_for_stream(
		reinterpret_cast<cairo_write_func_t>(s_chart_svg_write), pBuf.get(), w, h);
	cairo_t * cr = cairo_create(sf);
	it->chart.render(cr, w, h, it->family.c_str(), it->baseSizePt);
	cairo_destroy(cr);
	cairo_surface_finish(sf);
	cairo_surface_destroy(sf);
	if (!pBuf->getLength())
		return;

	UT_UTF8String sID = "snapshot-svg-";
	sID += it->dataID.c_str();
	std::string mime = "image/svg+xml";
	if (it->hasSnap)
	{
		UT_ConstByteBufPtr pOld;
		if (m_pDoc->getDataItemDataByName(sID.utf8_str(), pOld,
										nullptr, nullptr) &&
			pOld && pOld->getLength() == pBuf->getLength() &&
			pOld->getLength() > 0 &&
			!memcmp(pOld->getPointer(0), pBuf->getPointer(0), pBuf->getLength()))
			return;
		if (!m_pDoc->replaceDataItem(sID.utf8_str(), UT_ConstByteBufPtr(pBuf)))
			it->hasSnap = false;
	}
	else
	{
		if (m_pDoc->createDataItem(sID.utf8_str(), false,
								   UT_ConstByteBufPtr(pBuf), mime, nullptr))
			it->hasSnap = true;
	}
}

bool GR_GtkChartManager::modify(UT_sint32 /*uid*/)
{
	return false;
}

void GR_GtkChartManager::updateData(UT_sint32 uid, UT_sint32 api)
{
	ChartItem * it = _item(uid);
	UT_return_if_fail(it);
	it->api = api;
}
