/* Abinova
 * Copyright (C) 2026 Abinova contributors
 *
 * Built-in DrawingML chart renderer.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#pragma once

#include <string>
#include <vector>
#include "gr_Chart.h"
#include "gr_EmbedManager.h"
#include "ut_string_class.h"
#include "ut_vector.h"

class AD_Document;
class fp_Run;

class ABI_EXPORT GR_GtkChartManager : public GR_EmbedManager
{
public:
	GR_GtkChartManager(GR_Graphics * pG);
	virtual ~GR_GtkChartManager();

	virtual GR_EmbedManager * create(GR_Graphics * pG) override;
	virtual const char *   getObjectType(void) const override;
	virtual const char *   getMimeType(void) const override;
	virtual const char *   getMimeTypeDescription(void) const override;
	virtual const char *   getMimeTypeSuffix(void) const override;
	virtual UT_sint32      makeEmbedView(AD_Document * pDoc, UT_uint32 api,
	                                     const char * szDataID) override;
	virtual void           loadEmbedData(UT_sint32 uid) override;
	virtual void           releaseEmbedView(UT_sint32 uid) override;
	virtual void           initializeEmbedView(UT_sint32 uid) override;
	virtual void           setColor(UT_sint32 uid, const UT_RGBColor & c) override;
	virtual bool           setFont(UT_sint32 uid, const GR_Font * pFont) override;
	virtual void           setDefaultFontSize(UT_sint32 uid, UT_sint32 iSize) override;
	virtual UT_sint32      getWidth(UT_sint32 uid) override;
	virtual UT_sint32      getAscent(UT_sint32 uid) override;
	virtual UT_sint32      getDescent(UT_sint32 uid) override;
	virtual void           render(UT_sint32 uid, UT_Rect & rec) override;
	virtual void           makeSnapShot(UT_sint32 uid, UT_Rect & rec) override;
	virtual bool           isDefault(void) override;
	virtual bool           isEdittable(UT_sint32 uid) override;
	virtual bool           modify(UT_sint32 uid) override;
	virtual void           updateData(UT_sint32 uid, UT_sint32 api) override;
	virtual void           setRun(UT_sint32 uid, fp_Run * run) override;
	virtual EV_EditMouseContext getContextualMenu(void) const override;

	const GR_Chart * chart(UT_sint32 uid) const;

private:
	struct ChartItem {
		GR_Chart chart;
		double      baseSizePt = 9.0;
		bool        hasSnap = false;
		std::string family;
		std::string dataID;
		UT_uint32   api = 0;
		fp_Run *    run = nullptr;
	};

	ChartItem *         _item(UT_sint32 uid);
	const ChartItem *   _item(UT_sint32 uid) const;
	std::vector<ChartItem *> m_items;
	AD_Document *       m_pDoc;
};
