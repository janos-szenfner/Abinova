/* Abinova
 * Copyright (C) 2026 Abinova contributors
 *
 * DrawingML chart cached-data model and Cairo renderer.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#pragma once

#include <cairo.h>
#include <map>
#include <string>
#include <vector>
#include "ut_types.h"

enum class GR_ChartType {
	None,
	Bar,
	Line,
	Pie,
	Scatter,
	Area,
	Unsupported
};

struct ABI_EXPORT GR_ChartSeries
{
	int idx = 0;
	int order = 0;
	std::string name;
	std::vector<std::string> categories;
	std::vector<double> values;
	std::vector<double> xValues;
	std::map<int, std::string> pointColors;
	std::string color;
	bool showValueLabels = false;
};

class ABI_EXPORT GR_Chart
{
public:
	GR_Chart();

	bool parse(const char * xml, size_t len);
	void clear();

	/*! Serialize the model as a DrawingML chart part using pure
	 *  c:strLit/c:numLit literals (no workbook references), so the chart
	 *  is self-contained and re-parses to the same model. Returns an
	 *  empty string for unsupported or empty chart types. */
	std::string serialize() const;

	/*! Serialize the model as an ODF chart subdocument (the inverse of
	 *  the ODF parser): office:document-content with chart:chart, the
	 *  plot-area series ranges and the cached local-table. Scatter x
	 *  values become per-series domain columns; bar/line/pie/area use a
	 *  shared category column. Returns an empty string for unsupported
	 *  or empty chart types. */
	std::string serializeODF() const;

	/*! Human-editable line-based source form of the chart model — the
	 *  chart equivalent of editing an equation as its LaTeX source.
	 *  One key per line: type/horizontal/title/grouping/legend/
	 *  categories, then one "series: name: v1, v2, v3" line per series
	 *  (scatter x values after a pipe), optionally followed by
	 *  series-color/point-color lines applying to the most recent
	 *  series.  Commas separate values and cannot be escaped. */
	std::string toSourceText() const;
	/*! Parse the source form back into the model, replacing the
	 *  current contents.  Returns false when no usable series data
	 *  is present; unknown keys are ignored so newer files stay
	 *  readable. */
	bool parseSourceText(const std::string & text);

	bool hasData() const;
	bool isSupported() const;
	const char * typeName() const;

	GR_ChartType type = GR_ChartType::None;
	std::string sourceType;
	std::string title;
	std::vector<GR_ChartSeries> series;
	bool barHorizontal = false;
	std::string grouping = "clustered";
	bool hasLegend = false;
	std::string legendPos = "r";

	/*! Render into the current cairo context in a width x height rectangle
	 *  at the origin. width/height and fontSize use the same units. */
	void render(cairo_t * cr, double width, double height,
	            const char * family, double fontSize) const;

	static bool chartElementSupported(const std::string & name);
	static std::string colorForSeries(const GR_ChartSeries & ser, int fallbackIndex);
	static std::string colorForPiePoint(const GR_ChartSeries & ser, int point);
};
