/* Abinova
 * Copyright (C) 2026 Abinova contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include "gr_Chart.h"

#include "ut_xml.h"

#include <libxml/parser.h>
#include <libxml/tree.h>

#include <algorithm>
#include <limits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <glib.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace {

constexpr int kMaxChartPoints = 10000;

bool is_elem(xmlNodePtr n, const char * name)
{
	return n && n->type == XML_ELEMENT_NODE &&
		!strcmp(reinterpret_cast<const char *>(n->name), name);
}

xmlNodePtr child(xmlNodePtr n, const char * name)
{
	if (!n)
		return nullptr;
	for (xmlNodePtr c = n->children; c; c = c->next)
		if (is_elem(c, name))
			return c;
	return nullptr;
}

std::string prop(xmlNodePtr n, const char * name)
{
	if (!n)
		return "";
	xmlChar * v = xmlGetProp(n, reinterpret_cast<const xmlChar *>(name));
	if (!v)
		return "";
	std::string out(reinterpret_cast<const char *>(v));
	xmlFree(v);
	return out;
}

std::string content(xmlNodePtr n)
{
	if (!n)
		return "";
	xmlChar * v = xmlNodeGetContent(n);
	if (!v)
		return "";
	std::string out(reinterpret_cast<const char *>(v));
	xmlFree(v);
	return out;
}

int int_prop(xmlNodePtr n, const char * name, int fallback = 0)
{
	std::string v = prop(n, name);
	return v.empty() ? fallback : atoi(v.c_str());
}

bool on_off(xmlNodePtr n, bool fallback)
{
	if (!n)
		return fallback;
	std::string v = prop(n, "val");
	if (v.empty())
		return true;
	return v == "1" || v == "true" || v == "on";
}

bool ends_with(const std::string & s, const char * tail)
{
	size_t tl = strlen(tail);
	return s.size() >= tl && s.compare(s.size() - tl, tl, tail) == 0;
}

void append_texts(xmlNodePtr n, std::string & out)
{
	if (!n)
		return;
	if (n->type == XML_ELEMENT_NODE &&
		!strcmp(reinterpret_cast<const char *>(n->name), "t"))
	{
		std::string t = content(n);
		if (!t.empty())
		{
			if (!out.empty())
				out += " ";
			out += t;
		}
	}
	for (xmlNodePtr c = n->children; c; c = c->next)
		append_texts(c, out);
}

void assign_text_point(std::vector<std::string> & out, int idx,
					   const std::string & value)
{
	if (idx < 0 || idx >= kMaxChartPoints)
		return;
	if (out.size() <= static_cast<size_t>(idx))
		out.resize(static_cast<size_t>(idx) + 1);
	out[static_cast<size_t>(idx)] = value;
}

void assign_num_point(std::vector<double> & out, int idx,
					  const std::string & value)
{
	if (idx < 0 || idx >= kMaxChartPoints)
		return;
	if (out.size() <= static_cast<size_t>(idx))
		out.resize(static_cast<size_t>(idx) + 1, NAN);
	char * end = nullptr;
	double v = g_ascii_strtod(value.c_str(), &end);
	out[static_cast<size_t>(idx)] = (end && end != value.c_str()) ? v : NAN;
}

void parse_point_container(xmlNodePtr parent, std::vector<std::string> & out)
{
	if (!parent)
		return;
	for (xmlNodePtr n = parent->children; n; n = n->next)
	{
		if (!n || n->type != XML_ELEMENT_NODE)
			continue;
		const char * nm = reinterpret_cast<const char *>(n->name);
		if (!strcmp(nm, "pt"))
		{
			int idx = int_prop(n, "idx", -1);
			xmlNodePtr v = child(n, "v");
			assign_text_point(out, idx, content(v));
		}
		else if (!strcmp(nm, "strLit") || !strcmp(nm, "strCache") ||
				 !strcmp(nm, "numLit") || !strcmp(nm, "numCache") ||
				 !strcmp(nm, "multiLvlStrCache"))
		{
			parse_point_container(n, out);
		}
		else if (!strcmp(nm, "strRef") || !strcmp(nm, "numRef") ||
				 !strcmp(nm, "multiLvlStrRef"))
		{
			parse_point_container(n, out);
		}
	}
}

void parse_num_points(xmlNodePtr parent, std::vector<double> & out)
{
	std::vector<std::string> text;
	parse_point_container(parent, text);
	for (size_t i = 0; i < text.size(); ++i)
		assign_num_point(out, static_cast<int>(i), text[i]);
}

std::string first_point_text(xmlNodePtr parent)
{
	std::vector<std::string> vals;
	parse_point_container(parent, vals);
	for (const auto & v : vals)
		if (!v.empty())
			return v;
	if (xmlNodePtr v = child(parent, "v"))
		return content(v);
	return "";
}

std::string scheme_color(const std::string & val)
{
	static const std::map<std::string, std::string> colors = {
		{"accent1", "4472C4"}, {"accent2", "ED7C31"},
		{"accent3", "A5A5A5"}, {"accent4", "FFC000"},
		{"accent5", "5B9BD5"}, {"accent6", "70AD47"},
		{"dk1", "000000"}, {"lt1", "FFFFFF"},
		{"dk2", "44546A"}, {"lt2", "E7E6E6"},
		{"tx1", "000000"}, {"tx2", "44546A"},
		{"bg1", "FFFFFF"}, {"bg2", "E7E6E6"}
	};
	auto it = colors.find(val);
	return it == colors.end() ? "" : it->second;
}

std::string fill_color(xmlNodePtr spPr)
{
	if (!spPr)
		return "";
	xmlNodePtr fill = child(spPr, "solidFill");
	if (!fill)
		return "";
	for (xmlNodePtr c = fill->children; c; c = c->next)
	{
		if (is_elem(c, "srgbClr"))
			return prop(c, "val");
		if (is_elem(c, "schemeClr"))
			return scheme_color(prop(c, "val"));
		if (is_elem(c, "prstClr"))
		{
			std::string v = prop(c, "val");
			if (v == "black") return "000000";
			if (v == "white") return "FFFFFF";
			if (v == "red") return "FF0000";
			if (v == "green") return "008000";
			if (v == "blue") return "0000FF";
			if (v == "yellow") return "FFFF00";
			if (v == "gray" || v == "grey") return "808080";
		}
	}
	return "";
}

bool valid_color(const std::string & s)
{
	if (s.size() != 6)
		return false;
	for (char c : s)
		if (!g_ascii_isxdigit(c))
			return false;
	return true;
}

void set_hex(cairo_t * cr, const std::string & hex, double alpha = 1.0)
{
	unsigned int rgb = 0x808080;
	if (valid_color(hex))
		sscanf(hex.c_str(), "%06x", &rgb);
	cairo_set_source_rgba(cr,
		((rgb >> 16) & 0xff) / 255.0,
		((rgb >> 8) & 0xff) / 255.0,
		(rgb & 0xff) / 255.0, alpha);
}

const char * palette(int idx)
{
	static const char * colors[] = {
		"4472C4", "ED7C31", "A5A5A5", "FFC000", "5B9BD5", "70AD47",
		"264478", "9E480E", "636363", "997300", "255E91", "43682B"
	};
	if (idx < 0)
		idx = 0;
	return colors[idx % static_cast<int>(sizeof(colors) / sizeof(colors[0]))];
}

std::string fmt_num(double v)
{
	if (!std::isfinite(v))
		return "";
	char buf[64];
	snprintf(buf, sizeof(buf), "%.6g", v);
	return buf;
}

double text_width(cairo_t * cr, const std::string & s)
{
	cairo_text_extents_t ex;
	cairo_text_extents(cr, s.c_str(), &ex);
	return ex.x_advance;
}

void draw_text(cairo_t * cr, double x, double y, const std::string & s,
			   int align = 0)
{
	if (s.empty())
		return;
	cairo_text_extents_t ex;
	cairo_text_extents(cr, s.c_str(), &ex);
	double xx = x;
	if (align == 1)
		xx -= ex.x_advance / 2.0;
	else if (align == 2)
		xx -= ex.x_advance;
	cairo_move_to(cr, xx, y);
	cairo_show_text(cr, s.c_str());
}

void nice_scale(double minv, double maxv, double & lo, double & hi)
{
	if (!std::isfinite(minv) || !std::isfinite(maxv))
	{
		lo = 0.0;
		hi = 1.0;
		return;
	}
	if (minv > 0.0)
		minv = 0.0;
	if (maxv < 0.0)
		maxv = 0.0;
	if (minv == maxv)
	{
		minv -= 1.0;
		maxv += 1.0;
	}
	double span = maxv - minv;
	double rough = span / 5.0;
	double mag = pow(10.0, floor(log10(rough)));
	double step = mag;
	if (rough / mag >= 5.0)
		step = 5.0 * mag;
	else if (rough / mag >= 2.0)
		step = 2.0 * mag;
	lo = floor(minv / step) * step;
	hi = ceil(maxv / step) * step;
	if (hi == lo)
		hi = lo + step;
}

const char * kOdfOfficeNs = "urn:oasis:names:tc:opendocument:xmlns:office:1.0";
const char * kOdfChartNs = "urn:oasis:names:tc:opendocument:xmlns:chart:1.0";
const char * kOdfTableNs = "urn:oasis:names:tc:opendocument:xmlns:table:1.0";

std::string ns_prop(xmlNodePtr n, const char * nsuri, const char * name)
{
	if (!n)
		return "";
	xmlChar * v = xmlGetNsProp(n, reinterpret_cast<const xmlChar *>(name),
							 reinterpret_cast<const xmlChar *>(nsuri));
	if (!v)
		return "";
	std::string out(reinterpret_cast<const char *>(v));
	xmlFree(v);
	return out;
}

bool is_ns_elem(xmlNodePtr n, const char * name, const char * nsuri)
{
	return n && n->type == XML_ELEMENT_NODE && n->ns && n->ns->href &&
		!strcmp(reinterpret_cast<const char *>(n->name), name) &&
		!strcmp(reinterpret_cast<const char *>(n->ns->href), nsuri);
}

std::string trim_copy(const std::string & in)
{
	size_t b = in.find_first_not_of(" \t\r\n");
	if (b == std::string::npos)
		return "";
	size_t e = in.find_last_not_of(" \t\r\n");
	return in.substr(b, e - b + 1);
}

xmlNodePtr find_chart_element(xmlNodePtr n)
{
	for (; n; n = n->next)
	{
		if (is_ns_elem(n, "chart", kOdfChartNs))
			return n;
		if (xmlNodePtr hit = find_chart_element(n->children))
			return hit;
	}
	return nullptr;
}

struct OdfCell
{
	std::string text;
	double value = NAN;
	bool numeric = false;
};

using OdfTable = std::vector<std::vector<OdfCell>>;

int repeat_count(xmlNodePtr n, int fallback = 1)
{
	std::string v = ns_prop(n, kOdfTableNs, "number-columns-repeated");
	if (v.empty())
		v = ns_prop(n, kOdfTableNs, "number-rows-repeated");
	int r = v.empty() ? fallback : atoi(v.c_str());
	return std::max(1, std::min(r, 1024));
}

void read_odf_rows(xmlNodePtr container, OdfTable & out)
{
	for (xmlNodePtr rowNode = container->children; rowNode; rowNode = rowNode->next)
	{
		if (is_ns_elem(rowNode, "table-header-rows", kOdfTableNs) ||
			is_ns_elem(rowNode, "table-rows", kOdfTableNs))
		{
			read_odf_rows(rowNode, out);
			continue;
		}
		if (!is_ns_elem(rowNode, "table-row", kOdfTableNs))
			continue;
		std::vector<OdfCell> row;
		for (xmlNodePtr cellNode = rowNode->children; cellNode;
			 cellNode = cellNode->next)
		{
			bool covered = is_ns_elem(cellNode, "covered-table-cell", kOdfTableNs);
			if (!covered && !is_ns_elem(cellNode, "table-cell", kOdfTableNs))
				continue;
			OdfCell cell;
			if (!covered)
			{
				cell.text = trim_copy(content(cellNode));
				std::string vt = ns_prop(cellNode, kOdfOfficeNs, "value-type");
				std::string vv = ns_prop(cellNode, kOdfOfficeNs, "value");
				if (!vv.empty() && (vt == "float" || vt == "currency" ||
								 vt == "percentage"))
				{
					char * end = nullptr;
					double d = g_ascii_strtod(vv.c_str(), &end);
					if (end && end != vv.c_str())
					{
						cell.value = d;
						cell.numeric = true;
					}
				}
			}
			int rep = repeat_count(cellNode);
			for (int i = 0; i < rep && row.size() < 1024; ++i)
				row.push_back(cell);
		}
		int rowRep = repeat_count(rowNode);
		for (int i = 0; i < rowRep && out.size() < kMaxChartPoints; ++i)
			out.push_back(row);
	}
}

void read_odf_table(xmlNodePtr table, OdfTable & out)
{
	if (table)
		read_odf_rows(table, out);
}

bool parse_cell_refs(const std::string & range, int & c0, int & r0,
					 int & c1, int & r1)
{
	std::vector<std::pair<int, int>> refs;
	for (size_t i = 0; i < range.size(); ++i)
	{
		if (!g_ascii_isalpha(range[i]))
			continue;
		size_t j = i;
		int col = 0;
		int letters = 0;
		while (j < range.size() && g_ascii_isalpha(range[j]))
		{
			col = col * 26 + (g_ascii_toupper(range[j]) - 'A' + 1);
			++j;
			++letters;
		}
		if (!letters || letters > 3)
			continue;
		if (j < range.size() && range[j] == '$')
			++j;
		size_t digits = j;
		int row = 0;
		while (j < range.size() && g_ascii_isdigit(range[j]))
		{
			row = row * 10 + (range[j] - '0');
			++j;
		}
		if (j == digits || row <= 0)
			continue;
		refs.push_back({col - 1, row - 1});
		i = j;
		if (refs.size() == 2)
			break;
	}
	if (refs.empty())
		return false;
	c0 = refs[0].first;
	r0 = refs[0].second;
	c1 = refs.size() > 1 ? refs[1].first : c0;
	r1 = refs.size() > 1 ? refs[1].second : r0;
	if (c1 < c0) std::swap(c0, c1);
	if (r1 < r0) std::swap(r0, r1);
	return true;
}

std::vector<OdfCell> extract_odf_range(const OdfTable & table,
									   const std::string & range)
{
	std::vector<OdfCell> out;
	int c0, r0, c1, r1;
	if (!parse_cell_refs(range, c0, r0, c1, r1))
		return out;
	for (int r = r0; r <= r1 && r < static_cast<int>(table.size()); ++r)
	{
		if (r < 0)
			continue;
		const auto & row = table[static_cast<size_t>(r)];
		for (int c = c0; c <= c1 && c < static_cast<int>(row.size()); ++c)
		{
			if (c >= 0)
				out.push_back(row[static_cast<size_t>(c)]);
		}
	}
	return out;
}

std::string first_range_text(const OdfTable & table, const std::string & range)
{
	for (const OdfCell & cell : extract_odf_range(table, range))
		if (!cell.text.empty())
			return cell.text;
	return "";
}

std::vector<double> range_numbers(const OdfTable & table,
								  const std::string & range)
{
	std::vector<double> out;
	for (const OdfCell & cell : extract_odf_range(table, range))
		out.push_back(cell.numeric ? cell.value : NAN);
	return out;
}

std::vector<std::string> range_strings(const OdfTable & table,
									   const std::string & range)
{
	std::vector<std::string> out;
	for (const OdfCell & cell : extract_odf_range(table, range))
		out.push_back(cell.text);
	return out;
}

bool parse_odf_chart(xmlDocPtr doc, GR_Chart & out)
{
	xmlNodePtr root = xmlDocGetRootElement(doc);
	xmlNodePtr chartNode = find_chart_element(root ? root->children : nullptr);
	if (!chartNode)
		chartNode = is_ns_elem(root, "chart", kOdfChartNs) ? root : nullptr;
	if (!chartNode)
		return false;

	std::string cls = ns_prop(chartNode, kOdfChartNs, "class");
	if (cls.empty())
		cls = "chart:bar";
	out.sourceType = cls;
	if (cls == "chart:bar")
		out.type = GR_ChartType::Bar;
	else if (cls == "chart:line")
		out.type = GR_ChartType::Line;
	else if (cls == "chart:circle")
		out.type = GR_ChartType::Pie;
	else if (cls == "chart:scatter")
		out.type = GR_ChartType::Scatter;
	else if (cls == "chart:area")
		out.type = GR_ChartType::Area;
	else
		out.type = GR_ChartType::Unsupported;

	xmlNodePtr plot = nullptr;
	xmlNodePtr tableNode = nullptr;
	for (xmlNodePtr c = chartNode->children; c; c = c->next)
	{
		if (is_ns_elem(c, "plot-area", kOdfChartNs) && !plot)
			plot = c;
		else if (is_ns_elem(c, "table", kOdfTableNs) && !tableNode)
			tableNode = c;
		else if (is_ns_elem(c, "title", kOdfChartNs))
			out.title = trim_copy(content(c));
		else if (is_ns_elem(c, "legend", kOdfChartNs))
		{
			out.hasLegend = true;
			std::string lp = ns_prop(c, kOdfChartNs, "legend-position");
			if (lp == "start") out.legendPos = "l";
			else if (lp == "top") out.legendPos = "t";
			else if (lp == "bottom") out.legendPos = "b";
			else out.legendPos = "r";
		}
	}
	if (!plot)
		return false;

	OdfTable table;
	read_odf_table(tableNode, table);
	std::vector<std::string> sharedCategories;
	for (xmlNodePtr c = plot->children; c; c = c->next)
	{
		if (!is_ns_elem(c, "axis", kOdfChartNs) ||
			ns_prop(c, kOdfChartNs, "dimension") != "x")
			continue;
		for (xmlNodePtr a = c->children; a; a = a->next)
			if (is_ns_elem(a, "categories", kOdfChartNs))
			{
				sharedCategories = range_strings(table,
					ns_prop(a, kOdfTableNs, "cell-range-address"));
				break;
			}
		if (!sharedCategories.empty())
			break;
	}

	for (xmlNodePtr sn = plot->children; sn; sn = sn->next)
	{
		if (!is_ns_elem(sn, "series", kOdfChartNs))
			continue;
		GR_ChartSeries ser;
		ser.idx = static_cast<int>(out.series.size());
		ser.order = ser.idx;
		ser.name = first_range_text(table,
			ns_prop(sn, kOdfChartNs, "label-cell-address"));
		ser.values = range_numbers(table,
			ns_prop(sn, kOdfChartNs, "values-cell-range-address"));
		ser.categories = sharedCategories;
		for (xmlNodePtr d = sn->children; d; d = d->next)
		{
			if (!is_ns_elem(d, "domain", kOdfChartNs))
				continue;
			std::vector<double> dom = range_numbers(table,
				ns_prop(d, kOdfTableNs, "cell-range-address"));
			if (out.type == GR_ChartType::Scatter && ser.xValues.empty())
				ser.xValues = dom;
		}
		out.series.push_back(ser);
	}
	return out.type != GR_ChartType::Unsupported;
}

void chart_type_words(std::string & out)
{
	for (size_t i = 0; i < out.size(); ++i)
	{
		if (i && g_ascii_isupper(out[i]))
		{
			out.insert(i, " ");
			++i;
		}
	}
	if (ends_with(out, "Chart"))
		out.resize(out.size() - 5);
	for (auto & c : out)
		c = static_cast<char>(g_ascii_tolower(c));
}

} // anonymous namespace

GR_Chart::GR_Chart() = default;

bool GR_Chart::chartElementSupported(const std::string & name)
{
	return name == "barChart" || name == "lineChart" ||
		name == "pieChart" || name == "scatterChart" ||
		name == "areaChart";
}

void GR_Chart::clear()
{
	type = GR_ChartType::None;
	sourceType.clear();
	title.clear();
	series.clear();
	barHorizontal = false;
	grouping = "clustered";
	hasLegend = false;
	legendPos = "r";
}

bool GR_Chart::parse(const char * xml, size_t len)
{
	clear();
	if (!xml || !len)
		return false;

	UT_XML_UntrustedParseScope untrusted;
	xmlDocPtr doc = xmlReadMemory(xml, static_cast<int>(len), "chart.xml",
								nullptr, XML_PARSE_NONET | XML_PARSE_NOERROR |
								XML_PARSE_NOWARNING);
	if (!doc)
		return false;
	xmlNodePtr root = xmlDocGetRootElement(doc);
	if (!is_elem(root, "chartSpace"))
	{
		if (is_ns_elem(root, "document", kOdfOfficeNs) ||
			is_ns_elem(root, "document-content", kOdfOfficeNs))
		{
			bool ok = parse_odf_chart(doc, *this);
			xmlFreeDoc(doc);
			return ok;
		}
		xmlFreeDoc(doc);
		return false;
	}
	xmlNodePtr chart = child(root, "chart");
	xmlNodePtr plot = chart ? child(chart, "plotArea") : nullptr;
	if (!plot)
	{
		xmlFreeDoc(doc);
		return false;
	}

	xmlNodePtr firstChart = nullptr;
	xmlNodePtr firstSupported = nullptr;
	for (xmlNodePtr n = plot->children; n; n = n->next)
	{
		if (!n || n->type != XML_ELEMENT_NODE)
			continue;
		std::string nm(reinterpret_cast<const char *>(n->name));
		if (!ends_with(nm, "Chart"))
			continue;
		if (!firstChart)
			firstChart = n;
		if (!firstSupported && chartElementSupported(nm))
			firstSupported = n;
	}
	xmlNodePtr use = firstSupported ? firstSupported : firstChart;
	if (!use)
	{
		xmlFreeDoc(doc);
		return false;
	}

	sourceType = reinterpret_cast<const char *>(use->name);
	bool supported = chartElementSupported(sourceType);
	if (sourceType == "barChart")
		type = GR_ChartType::Bar;
	else if (sourceType == "lineChart")
		type = GR_ChartType::Line;
	else if (sourceType == "pieChart")
		type = GR_ChartType::Pie;
	else if (sourceType == "scatterChart")
		type = GR_ChartType::Scatter;
	else if (sourceType == "areaChart")
		type = GR_ChartType::Area;
	else
		type = GR_ChartType::Unsupported;

	if (xmlNodePtr bd = child(use, "barDir"))
		barHorizontal = prop(bd, "val") == "bar";
	if (xmlNodePtr gr = child(use, "grouping"))
		grouping = prop(gr, "val");
	bool chartShowVals = false;
	if (xmlNodePtr dl = child(use, "dLbls"))
		chartShowVals = on_off(child(dl, "showVal"), false);

	for (xmlNodePtr sn = use->children; sn; sn = sn->next)
	{
		if (!is_elem(sn, "ser"))
			continue;
		GR_ChartSeries ser;
		ser.idx = int_prop(child(sn, "idx"), "val", static_cast<int>(series.size()));
		ser.order = int_prop(child(sn, "order"), "val", ser.idx);
		if (xmlNodePtr tx = child(sn, "tx"))
			ser.name = first_point_text(tx);
		if (xmlNodePtr cat = child(sn, "cat"))
			parse_point_container(cat, ser.categories);
		if (xmlNodePtr val = child(sn, "val"))
			parse_num_points(val, ser.values);
		if (xmlNodePtr xval = child(sn, "xVal"))
			parse_num_points(xval, ser.xValues);
		if (xmlNodePtr yval = child(sn, "yVal"))
			parse_num_points(yval, ser.values);
		ser.showValueLabels = chartShowVals;
		if (xmlNodePtr dl = child(sn, "dLbls"))
			ser.showValueLabels = on_off(child(dl, "showVal"), chartShowVals);
		if (xmlNodePtr sp = child(sn, "spPr"))
			ser.color = fill_color(sp);
		for (xmlNodePtr dp = sn->children; dp; dp = dp->next)
		{
			if (!is_elem(dp, "dPt"))
				continue;
			int pidx = int_prop(child(dp, "idx"), "val", -1);
			if (pidx >= 0 && pidx < kMaxChartPoints)
			{
				std::string c = fill_color(child(dp, "spPr"));
				if (!c.empty())
					ser.pointColors[pidx] = c;
			}
		}
		series.push_back(ser);
	}

	if (xmlNodePtr t = child(chart, "title"))
		append_texts(t, title);
	if (xmlNodePtr legend = child(chart, "legend"))
	{
		hasLegend = true;
		if (xmlNodePtr lp = child(legend, "legendPos"))
			legendPos = prop(lp, "val");
	}

	xmlFreeDoc(doc);
	return supported;
}

bool GR_Chart::hasData() const
{
	for (const auto & ser : series)
		for (double v : ser.values)
			if (std::isfinite(v))
				return true;
	return false;
}

bool GR_Chart::isSupported() const
{
	return type != GR_ChartType::Unsupported && type != GR_ChartType::None;
}

const char * GR_Chart::typeName() const
{
	if (!sourceType.empty())
		return sourceType.c_str();
	switch (type)
	{
	case GR_ChartType::Bar: return "bar chart";
	case GR_ChartType::Line: return "line chart";
	case GR_ChartType::Pie: return "pie chart";
	case GR_ChartType::Scatter: return "scatter chart";
	case GR_ChartType::Area: return "area chart";
	case GR_ChartType::Unsupported: return "unsupported chart";
	case GR_ChartType::None: break;
	}
	return "chart";
}

namespace {

void append_xml_escaped(std::string & out, const std::string & in)
{
	for (char c : in)
	{
		switch (c)
		{
		case '&': out += "&amp;"; break;
		case '<': out += "&lt;"; break;
		case '>': out += "&gt;"; break;
		case '"': out += "&quot;"; break;
		case '\'': out += "&apos;"; break;
		default: out += c; break;
		}
	}
}

void append_str_lit(std::string & out, const char * container,
					const std::vector<std::string> & vals)
{
	out += "<";
	out += container;
	out += "><c:strLit><c:ptCount val=\"";
	out += std::to_string(vals.size());
	out += "\"/>";
	for (size_t i = 0; i < vals.size(); ++i)
	{
		if (vals[i].empty())
			continue;
		out += "<c:pt idx=\"";
		out += std::to_string(i);
		out += "\"><c:v>";
		append_xml_escaped(out, vals[i]);
		out += "</c:v></c:pt>";
	}
	out += "</c:strLit></";
	out += container;
	out += ">";
}

void append_num_lit(std::string & out, const char * container,
					const std::vector<double> & vals)
{
	out += "<";
	out += container;
	out += "><c:numLit><c:ptCount val=\"";
	out += std::to_string(vals.size());
	out += "\"/>";
	for (size_t i = 0; i < vals.size(); ++i)
	{
		if (!std::isfinite(vals[i]))
			continue;
		out += "<c:pt idx=\"";
		out += std::to_string(i);
		out += "\"><c:v>";
		out += fmt_num(vals[i]);
		out += "</c:v></c:pt>";
	}
	out += "</c:numLit></";
	out += container;
	out += ">";
}

} // anonymous namespace

std::string GR_Chart::serialize() const
{
	const char * elem = nullptr;
	switch (type)
	{
	case GR_ChartType::Bar: elem = "c:barChart"; break;
	case GR_ChartType::Line: elem = "c:lineChart"; break;
	case GR_ChartType::Pie: elem = "c:pieChart"; break;
	case GR_ChartType::Scatter: elem = "c:scatterChart"; break;
	case GR_ChartType::Area: elem = "c:areaChart"; break;
	default: break;
	}
	if (!elem)
		return "";

	std::string out =
		"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
		"<c:chartSpace "
		"xmlns:c=\"http://schemas.openxmlformats.org/drawingml/2006/chart\" "
		"xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" "
		"xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
		"<c:chart>";
	if (!title.empty())
	{
		out += "<c:title><c:tx><c:rich><a:bodyPr/><a:p><a:r><a:t>";
		append_xml_escaped(out, title);
		out += "</a:t></a:r></a:p></c:rich></c:tx></c:title>";
	}
	out += "<c:plotArea><c:layout/><";
	out += elem;
	out += ">";
	if (type == GR_ChartType::Bar)
	{
		out += "<c:barDir val=\"";
		out += barHorizontal ? "bar" : "col";
		out += "\"/>";
	}
	if (type == GR_ChartType::Bar || type == GR_ChartType::Line ||
		type == GR_ChartType::Area)
	{
		/* the grouping vocabulary is type-dependent: clustered is only
		 * valid for bar charts, standard is the line/area default */
		std::string grp = grouping;
		const char * dflt = type == GR_ChartType::Bar ? "clustered" : "standard";
		if (grp != "clustered" && grp != "stacked" &&
			grp != "percentStacked" && grp != "standard")
			grp = dflt;
		if (type != GR_ChartType::Bar && grp == "clustered")
			grp = "standard";
		if (!grp.empty() && grp != dflt)
		{
			out += "<c:grouping val=\"";
			append_xml_escaped(out, grp);
			out += "\"/>";
		}
	}
	if (type == GR_ChartType::Scatter)
		out += "<c:scatterStyle val=\"marker\"/>";

	bool anyLabels = false;
	for (const auto & ser : series)
		if (ser.showValueLabels)
			anyLabels = true;
	if (anyLabels)
		out += "<c:dLbls><c:showVal val=\"1\"/></c:dLbls>";

	for (size_t i = 0; i < series.size(); ++i)
	{
		const GR_ChartSeries & ser = series[i];
		int sidx = ser.idx >= 0 ? ser.idx : static_cast<int>(i);
		out += "<c:ser><c:idx val=\"";
		out += std::to_string(sidx);
		out += "\"/><c:order val=\"";
		out += std::to_string(ser.order);
		out += "\"/>";
		if (!ser.name.empty())
		{
			out += "<c:tx><c:v>";
			append_xml_escaped(out, ser.name);
			out += "</c:v></c:tx>";
		}
		if (valid_color(ser.color))
		{
			out += "<c:spPr><a:solidFill><a:srgbClr val=\"";
			out += ser.color;
			out += "\"/></a:solidFill></c:spPr>";
		}
		for (const auto & pc : ser.pointColors)
		{
			if (!valid_color(pc.second))
				continue;
			out += "<c:dPt><c:idx val=\"";
			out += std::to_string(pc.first);
			out += "\"/><c:spPr><a:solidFill><a:srgbClr val=\"";
			out += pc.second;
			out += "\"/></a:solidFill></c:spPr></c:dPt>";
		}
		if (type == GR_ChartType::Scatter)
		{
			if (!ser.xValues.empty())
				append_num_lit(out, "c:xVal", ser.xValues);
			if (!ser.values.empty())
				append_num_lit(out, "c:yVal", ser.values);
		}
		else
		{
			if (!ser.categories.empty())
				append_str_lit(out, "c:cat", ser.categories);
			if (!ser.values.empty())
				append_num_lit(out, "c:val", ser.values);
		}
		out += "</c:ser>";
	}
	out += "</";
	out += elem;
	out += "></c:plotArea>";
	if (hasLegend)
	{
		out += "<c:legend><c:legendPos val=\"";
		out += legendPos.empty() ? "r" : legendPos;
		out += "\"/><c:overlay val=\"0\"/></c:legend>";
	}
	out += "</c:chart></c:chartSpace>";
	return out;
}

namespace {

std::vector<std::string> split_csv(const std::string & in)
{
	std::vector<std::string> out;
	size_t start = 0;
	while (start <= in.size())
	{
		size_t hit = in.find(',', start);
		std::string tok = hit == std::string::npos
			? in.substr(start) : in.substr(start, hit - start);
		out.push_back(trim_copy(tok));
		if (hit == std::string::npos)
			break;
		start = hit + 1;
	}
	return out;
}

std::vector<double> parse_csv_nums(const std::string & in)
{
	std::vector<double> out;
	for (const std::string & tok : split_csv(in))
	{
		if (tok.empty())
		{
			out.push_back(NAN);
			continue;
		}
		char * end = nullptr;
		double v = g_ascii_strtod(tok.c_str(), &end);
		out.push_back(end && end != tok.c_str() ? v : NAN);
	}
	return out;
}

void append_csv_nums(std::string & out, const std::vector<double> & vals)
{
	for (size_t i = 0; i < vals.size(); ++i)
	{
		if (i)
			out += ", ";
		if (std::isfinite(vals[i]))
			out += fmt_num(vals[i]);
	}
}

} // anonymous namespace


namespace {

void append_odf_cell_string(std::string & out, const std::string & text)
{
	out += "<table:table-cell office:value-type=\"string\"><text:p>";
	append_xml_escaped(out, text);
	out += "</text:p></table:table-cell>";
}

void append_odf_cell_number(std::string & out, double value)
{
	out += "<table:table-cell office:value-type=\"float\" office:value=\"";
	char numbuf[64];
	g_ascii_formatd(numbuf, sizeof(numbuf), "%.10g", value);
	out += numbuf;
	out += "\"><text:p>";
	out += numbuf;
	out += "</text:p></table:table-cell>";
}

std::string odf_col_letters(int col)
{
	std::string out;
	int c = col + 1;
	while (c > 0)
	{
		out.insert(out.begin(), static_cast<char>('A' + (c - 1) % 26));
		c = (c - 1) / 26;
	}
	return out;
}

std::string odf_range(int col, int row0, int row1)
{
	std::string colL = odf_col_letters(col);
	return "local-table.$" + colL + "$" + std::to_string(row0 + 1) +
		":.$" + colL + "$" + std::to_string(row1 + 1);
}

std::string odf_cell_ref(int col, int row)
{
	return "local-table.$" + odf_col_letters(col) + "$" +
		std::to_string(row + 1);
}

} // namespace

/*! ODF chart subdocument serialization — the inverse of the cached
 *  table parser. Layout: row 0 holds series labels, column 0 holds
 *  shared categories (or scatter x values), series values fill the
 *  remaining columns. Scatter series get a per-series x column pair so
 *  uneven x values survive; other types share the category column. */
std::string GR_Chart::serializeODF() const
{
	const char * cls = nullptr;
	switch (type)
	{
	case GR_ChartType::Bar: cls = "chart:bar"; break;
	case GR_ChartType::Line: cls = "chart:line"; break;
	case GR_ChartType::Pie: cls = "chart:circle"; break;
	case GR_ChartType::Scatter: cls = "chart:scatter"; break;
	case GR_ChartType::Area: cls = "chart:area"; break;
	default: break;
	}
	if (!cls || series.empty())
		return "";

	const bool scatter = type == GR_ChartType::Scatter;
	/* table geometry: non-scatter uses col0=categories then one column
	 * per series; scatter uses x/y column pairs per series */
	const int cols = scatter
		? static_cast<int>(series.size()) * 2
		: 1 + static_cast<int>(series.size());
	size_t rows = 1;
	if (!scatter)
	{
		for (const GR_ChartSeries & ser : series)
		{
			rows = std::max(rows, 1 + ser.values.size());
			rows = std::max(rows, 1 + ser.categories.size());
		}
	}
	else
	{
		for (const GR_ChartSeries & ser : series)
		{
			rows = std::max(rows, 1 + ser.values.size());
			rows = std::max(rows, 1 + ser.xValues.size());
		}
	}

	std::string out =
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<office:document-content"
		" xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
		" xmlns:chart=\"urn:oasis:names:tc:opendocument:xmlns:chart:1.0\""
		" xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\""
		" xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\""
		" xmlns:svg=\"urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0\""
		" xmlns:xlink=\"http://www.w3.org/1999/xlink\""
		" office:version=\"1.2\">"
		"<office:body><office:chart>"
		"<chart:chart chart:class=\"";
	out += cls;
	out += "\">";
	if (!title.empty())
	{
		out += "<chart:title><text:p>";
		append_xml_escaped(out, title);
		out += "</text:p></chart:title>";
	}
	if (hasLegend)
	{
		out += "<chart:legend chart:legend-position=\"";
		if (legendPos == "l") out += "start";
		else if (legendPos == "t") out += "top";
		else if (legendPos == "b") out += "bottom";
		else out += "end";
		out += "\"/>";
	}
	/* non-scatter: column A holds category labels ("both"); scatter x
	 * columns are numeric domains, so only the header row is labels */
	out += "<chart:plot-area chart:data-source-has-labels=\"";
	out += scatter ? "row" : "both";
	out += "\">";
	if (!scatter)
	{
		out += "<chart:axis chart:dimension=\"x\" chart:name=\"primary-x\">"
			"<chart:categories table:cell-range-address=\"";
		out += odf_range(0, 1, static_cast<int>(rows - 1));
		out += "\"/></chart:axis>";
		out += "<chart:axis chart:dimension=\"y\" chart:name=\"primary-y\"/>";
	}
	else
	{
		out += "<chart:axis chart:dimension=\"x\" chart:name=\"primary-x\"/>"
			"<chart:axis chart:dimension=\"y\" chart:name=\"primary-y\"/>";
	}

	int si = 0;
	for (const GR_ChartSeries & ser : series)
	{
		const int valCol = scatter ? si * 2 + 1 : 1 + si;
		out += "<chart:series chart:class=\"";
		out += cls;
		out += "\" chart:values-cell-range-address=\"";
		out += odf_range(valCol, 1, static_cast<int>(rows - 1));
		out += "\" chart:label-cell-address=\"";
		out += odf_cell_ref(valCol, 0);
		out += "\">";
		if (scatter)
		{
			out += "<chart:domain table:cell-range-address=\"";
			out += odf_range(si * 2, 1, static_cast<int>(rows - 1));
			out += "\"/>";
		}
		out += "</chart:series>";
		++si;
	}
	out += "</chart:plot-area>";

	/* LibreOffice's data provider only resolves series labels and
	 * single-series ranges reliably when the local table uses the
	 * sectioned row/column structure it writes itself. */
	out += "<table:table table:name=\"local-table\">";
	if (!scatter)
	{
		out += "<table:table-header-columns><table:table-column/>"
			"</table:table-header-columns>";
		out += "<table:table-columns><table:table-column table:number-columns-repeated=\"";
		out += std::to_string(cols - 1);
		out += "\"/></table:table-columns>";
	}
	else
	{
		out += "<table:table-columns><table:table-column table:number-columns-repeated=\"";
		out += std::to_string(cols);
		out += "\"/></table:table-columns>";
	}

	/* header row: labels */
	out += "<table:table-header-rows><table:table-row>";
	if (!scatter)
		append_odf_cell_string(out, "");
	si = 0;
	for (const GR_ChartSeries & ser : series)
	{
		if (scatter)
			append_odf_cell_string(out, "");
		append_odf_cell_string(out, ser.name);
		++si;
	}
	out += "</table:table-row></table:table-header-rows>";
	out += "<table:table-rows>";

	const std::vector<std::string> & cats = series[0].categories;
	for (size_t r = 1; r < rows; ++r)
	{
		out += "<table:table-row>";
		const size_t di = r - 1;
		if (!scatter)
		{
			append_odf_cell_string(out,
				di < cats.size() ? cats[di] : "");
			for (const GR_ChartSeries & ser : series)
			{
				if (di < ser.values.size() && !std::isnan(ser.values[di]))
					append_odf_cell_number(out, ser.values[di]);
				else
					append_odf_cell_string(out, "");
			}
		}
		else
		{
			for (const GR_ChartSeries & ser : series)
			{
				double xv = std::numeric_limits<double>::quiet_NaN();
				if (di < ser.xValues.size())
					xv = ser.xValues[di];
				else if (di < ser.categories.size())
				{
					/* degenerate sources put numeric x data in the
					 * category slot instead of xVal */
					char * end = nullptr;
					double d = g_ascii_strtod(ser.categories[di].c_str(), &end);
					if (end && end != ser.categories[di].c_str() && *end == '\0')
						xv = d;
				}
				if (!std::isnan(xv))
					append_odf_cell_number(out, xv);
				else
					append_odf_cell_string(out, "");
				if (di < ser.values.size() && !std::isnan(ser.values[di]))
					append_odf_cell_number(out, ser.values[di]);
				else
					append_odf_cell_string(out, "");
			}
		}
		out += "</table:table-row>";
	}
	out += "</table:table-rows></table:table></chart:chart></office:chart></office:body>"
		"</office:document-content>";
	return out;
}

std::string GR_Chart::toSourceText() const
{
	std::string out = "type: ";
	switch (type)
	{
	case GR_ChartType::Bar: out += "bar"; break;
	case GR_ChartType::Line: out += "line"; break;
	case GR_ChartType::Pie: out += "pie"; break;
	case GR_ChartType::Scatter: out += "scatter"; break;
	case GR_ChartType::Area: out += "area"; break;
	default: out += "bar"; break;
	}
	out += "\n";
	if (barHorizontal)
		out += "horizontal: yes\n";
	if (!title.empty())
	{
		out += "title: ";
		out += title;
		out += "\n";
	}
	const char * dflt = type == GR_ChartType::Bar ? "clustered" : "standard";
	if (!grouping.empty() && grouping != dflt)
	{
		out += "grouping: ";
		out += grouping;
		out += "\n";
	}
	out += "legend: ";
	out += hasLegend ? (legendPos == "l" ? "left" : legendPos == "t" ? "top" :
		legendPos == "b" ? "bottom" : "right") : "off";
	out += "\n";

	/* shared category labels come from the first series that has any */
	for (const auto & ser : series)
	{
		if (ser.categories.empty())
			continue;
		out += "categories:";
		for (size_t i = 0; i < ser.categories.size(); ++i)
		{
			out += i ? ", " : " ";
			out += ser.categories[i];
		}
		out += "\n";
		break;
	}

	for (const auto & ser : series)
	{
		out += "series: ";
		out += ser.name;
		out += ":";
		if (!ser.values.empty())
		{
			out += " ";
			append_csv_nums(out, ser.values);
		}
		if (!ser.xValues.empty())
		{
			out += " | ";
			append_csv_nums(out, ser.xValues);
		}
		out += "\n";
		if (valid_color(ser.color))
		{
			out += "series-color: ";
			out += ser.color;
			out += "\n";
		}
		for (const auto & pc : ser.pointColors)
		{
			if (!valid_color(pc.second))
				continue;
			out += "point-color: ";
			out += std::to_string(pc.first);
			out += " ";
			out += pc.second;
			out += "\n";
		}
	}
	return out;
}

bool GR_Chart::parseSourceText(const std::string & text)
{
	GR_Chart next;
	next.type = GR_ChartType::Bar;
	next.hasLegend = true;
	std::vector<std::string> cats;
	GR_ChartSeries * last = nullptr;

	size_t start = 0;
	while (start <= text.size())
	{
		size_t nl = text.find('\n', start);
		std::string line = trim_copy(nl == std::string::npos
			? text.substr(start) : text.substr(start, nl - start));
		start = nl == std::string::npos ? text.size() + 1 : nl + 1;
		if (line.empty() || line[0] == '#')
			continue;
		size_t colon = line.find(':');
		if (colon == std::string::npos)
			continue;
		std::string key = trim_copy(line.substr(0, colon));
		std::string val = trim_copy(line.substr(colon + 1));

		if (key == "type")
		{
			if (val == "line") next.type = GR_ChartType::Line;
			else if (val == "pie") next.type = GR_ChartType::Pie;
			else if (val == "scatter") next.type = GR_ChartType::Scatter;
			else if (val == "area") next.type = GR_ChartType::Area;
			else next.type = GR_ChartType::Bar;
		}
		else if (key == "horizontal")
			next.barHorizontal = val == "yes" || val == "true" || val == "1";
		else if (key == "title")
			next.title = val;
		else if (key == "grouping")
			next.grouping = val;
		else if (key == "legend")
		{
			if (val == "off" || val == "none" || val == "no")
				next.hasLegend = false;
			else
			{
				next.hasLegend = true;
				if (val == "left") next.legendPos = "l";
				else if (val == "top") next.legendPos = "t";
				else if (val == "bottom") next.legendPos = "b";
				else next.legendPos = "r";
			}
		}
		else if (key == "categories")
			cats = split_csv(val);
		else if (key == "series")
		{
			GR_ChartSeries ser;
			ser.idx = static_cast<int>(next.series.size());
			ser.order = ser.idx;
			/* the series name is everything up to the next colon —
			 * values may not contain colons */
			size_t c2 = val.find(':');
			std::string nums = val;
			if (c2 != std::string::npos)
			{
				ser.name = trim_copy(val.substr(0, c2));
				nums = trim_copy(val.substr(c2 + 1));
			}
			size_t pipe = nums.find('|');
			if (pipe != std::string::npos)
			{
				ser.values = parse_csv_nums(nums.substr(0, pipe));
				ser.xValues = parse_csv_nums(nums.substr(pipe + 1));
			}
			else
				ser.values = parse_csv_nums(nums);
			next.series.push_back(ser);
			last = &next.series.back();
		}
		else if (key == "series-color" && last)
		{
			if (valid_color(val))
				last->color = val;
		}
		else if (key == "point-color" && last)
		{
			size_t sp = val.find(' ');
			if (sp != std::string::npos)
			{
				int idx = atoi(val.substr(0, sp).c_str());
				std::string c = trim_copy(val.substr(sp + 1));
				if (idx >= 0 && valid_color(c))
					last->pointColors[idx] = c;
			}
		}
	}

	bool usable = false;
	for (auto & ser : next.series)
	{
		if (!cats.empty() && ser.categories.empty() &&
			next.type != GR_ChartType::Scatter)
			ser.categories = cats;
		for (double v : ser.values)
			if (std::isfinite(v))
				usable = true;
	}
	if (!usable)
		return false;
	*this = next;
	return true;
}

std::string GR_Chart::colorForSeries(const GR_ChartSeries & ser, int fallbackIndex)
{
	if (valid_color(ser.color))
		return ser.color;
	return palette(ser.idx >= 0 ? ser.idx : fallbackIndex);
}

std::string GR_Chart::colorForPiePoint(const GR_ChartSeries & ser, int point)
{
	auto it = ser.pointColors.find(point);
	if (it != ser.pointColors.end() && valid_color(it->second))
		return it->second;
	return palette(point);
}

void GR_Chart::render(cairo_t * cr, double width, double height,
					  const char * family, double fontSize) const
{
	if (!cr || width <= 4.0 || height <= 4.0)
		return;
	if (!family || !*family)
		family = "sans";
	if (fontSize <= 4.0)
		fontSize = 8.0;

	cairo_save(cr);
	cairo_rectangle(cr, 0, 0, width, height);
	cairo_clip(cr);
	cairo_set_source_rgb(cr, 1, 1, 1);
	cairo_rectangle(cr, 0, 0, width, height);
	cairo_fill(cr);
	cairo_set_source_rgb(cr, 0.78, 0.78, 0.78);
	cairo_set_line_width(cr, 1.0);
	cairo_rectangle(cr, 0.5, 0.5, width - 1.0, height - 1.0);
	cairo_stroke(cr);

	cairo_select_font_face(cr, family, CAIRO_FONT_SLANT_NORMAL,
						 CAIRO_FONT_WEIGHT_NORMAL);
	cairo_set_font_size(cr, fontSize);
	cairo_set_source_rgb(cr, 0.12, 0.12, 0.12);

	double top = fontSize * 0.7;
	if (!title.empty())
	{
		draw_text(cr, width / 2.0, top + fontSize * 0.85, title, 1);
		top += fontSize * 1.8;
	}

	if (!isSupported() || !hasData())
	{
		std::string tn = sourceType.empty() ? "chart" : sourceType;
		chart_type_words(tn);
		draw_text(cr, width / 2.0, height / 2.0 - fontSize * 0.3,
				  "Chart type not supported", 1);
		cairo_set_source_rgb(cr, 0.35, 0.35, 0.35);
		draw_text(cr, width / 2.0, height / 2.0 + fontSize * 1.2,
				  tn, 1);
		cairo_restore(cr);
		return;
	}

	/* legend sizing: pie legends are categories; other charts are series */
	std::vector<std::pair<std::string, std::string>> legend;
	if (hasLegend)
	{
		if (type == GR_ChartType::Pie && !series.empty())
		{
			const GR_ChartSeries & ser = series.front();
			for (size_t i = 0; i < ser.values.size(); ++i)
			{
				if (!std::isfinite(ser.values[i]) || ser.values[i] <= 0.0)
					continue;
				std::string nm = i < ser.categories.size() &&
					!ser.categories[i].empty() ? ser.categories[i] :
					"Item " + std::to_string(i + 1);
				legend.push_back({nm, colorForPiePoint(ser, static_cast<int>(i))});
			}
		}
		else
		{
			for (size_t i = 0; i < series.size(); ++i)
			{
				std::string nm = series[i].name.empty() ?
					"Series " + std::to_string(i + 1) : series[i].name;
				legend.push_back({nm, colorForSeries(series[i], static_cast<int>(i))});
			}
		}
	}
	double legW = 0.0, legH = 0.0;
	if (!legend.empty())
	{
		for (const auto & e : legend)
			legW = std::max(legW, text_width(cr, e.first));
		legW += fontSize * 2.2;
		legW = std::min(legW, width * 0.35);
		legH = legend.size() * fontSize * 1.35 + fontSize * 0.5;
	}
	bool legRight = hasLegend && legendPos != "l" && legendPos != "t" &&
		legendPos != "b";
	bool legLeft = hasLegend && legendPos == "l";
	bool legTop = hasLegend && legendPos == "t" || legendPos == "tr";
	bool legBottom = hasLegend && legendPos == "b";

	double x0 = fontSize * 0.8;
	double x1 = width - fontSize * 0.8;
	double y0 = top;
	double y1 = height - fontSize * 0.7;
	if (legRight)
		x1 -= legW + fontSize * 0.5;
	if (legLeft)
		x0 += legW + fontSize * 0.5;
	if (legTop)
		y0 += legH + fontSize * 0.4;
	if (legBottom)
		y1 -= legH + fontSize * 0.4;

	auto draw_legend = [&]() {
		if (legend.empty())
			return;
		double lx = legLeft ? fontSize * 0.8 : x1 + fontSize * 0.8;
		double ly = y0 + fontSize * 0.8;
		if (legRight || legLeft)
		{
			ly = y0 + (y1 - y0 - legH) / 2.0 + fontSize;
		}
		else
		{
			lx = x0 + fontSize * 0.5;
			ly = legTop ? y0 - legH + fontSize * 0.2
						 : y1 + fontSize * 1.1;
		}
		for (size_t i = 0; i < legend.size(); ++i)
		{
			double yy = ly + i * fontSize * 1.35;
			set_hex(cr, legend[i].second);
			cairo_rectangle(cr, lx, yy - fontSize * 0.65,
							fontSize * 0.8, fontSize * 0.8);
			cairo_fill(cr);
			cairo_set_source_rgb(cr, 0.12, 0.12, 0.12);
			draw_text(cr, lx + fontSize * 1.1, yy, legend[i].first, 0);
		}
	};

	if (type == GR_ChartType::Pie)
	{
		double px = x0, py = y0, pw = x1 - x0, ph = y1 - y0;
		const GR_ChartSeries & ser = series.front();
		double total = 0.0;
		for (double v : ser.values)
			if (std::isfinite(v) && v > 0.0)
				total += v;
		if (total > 0.0 && pw > 8.0 && ph > 8.0)
		{
			double cx = px + pw / 2.0;
			double cy = py + ph / 2.0;
			double r = std::max(2.0, std::min(pw, ph) * 0.43);
			double a0 = -M_PI / 2.0;
			for (size_t i = 0; i < ser.values.size(); ++i)
			{
				double v = ser.values[i];
				if (!std::isfinite(v) || v <= 0.0)
					continue;
				double sweep = v / total * 2.0 * M_PI;
				set_hex(cr, colorForPiePoint(ser, static_cast<int>(i)));
				cairo_move_to(cr, cx, cy);
				cairo_arc(cr, cx, cy, r, a0, a0 + sweep);
				cairo_close_path(cr);
				cairo_fill_preserve(cr);
				cairo_set_source_rgb(cr, 1, 1, 1);
				cairo_set_line_width(cr, 1.0);
				cairo_stroke(cr);
				if (ser.showValueLabels)
				{
					double am = a0 + sweep / 2.0;
					double tx = cx + cos(am) * r * 1.15;
					double ty = cy + sin(am) * r * 1.15 + fontSize * 0.3;
					cairo_set_source_rgb(cr, 0.12, 0.12, 0.12);
					draw_text(cr, tx, ty, fmt_num(v), 1);
				}
				a0 += sweep;
			}
		}
		draw_legend();
		cairo_restore(cr);
		return;
	}

	/* Cartesian charts */
	size_t ncat = 1;
	for (const auto & ser : series)
		ncat = std::max(ncat, std::max(ser.categories.size(), ser.values.size()));
	if (type == GR_ChartType::Scatter)
		for (const auto & ser : series)
			ncat = std::max(ncat, std::max(ser.xValues.size(), ser.values.size()));
	ncat = std::min<size_t>(ncat, kMaxChartPoints);

	double left = x0 + fontSize * 4.2;
	double right = x1 - fontSize * 0.8;
	double topPlot = y0 + fontSize * 0.5;
	double bottom = y1 - fontSize * 2.0;
	if (barHorizontal)
	{
		left = x0 + fontSize * 5.2;
		bottom = y1 - fontSize * 2.0;
	}
	double pw = right - left;
	double ph = bottom - topPlot;
	if (pw < 8.0 || ph < 8.0)
	{
		draw_legend();
		cairo_restore(cr);
		return;
	}

	double minv = 0.0, maxv = 0.0;
	bool have = false;
	if (type == GR_ChartType::Scatter)
	{
		for (const auto & ser : series)
			for (double v : ser.xValues)
				if (std::isfinite(v))
				{
					minv = have ? std::min(minv, v) : v;
					maxv = have ? std::max(maxv, v) : v;
					have = true;
				}
	}
	else if ((type == GR_ChartType::Bar || type == GR_ChartType::Area) &&
			 grouping == "stacked")
	{
		for (size_t i = 0; i < ncat; ++i)
		{
			double pos = 0.0, neg = 0.0;
			for (const auto & ser : series)
				if (i < ser.values.size() && std::isfinite(ser.values[i]))
				{
					if (ser.values[i] >= 0.0) pos += ser.values[i];
					else neg += ser.values[i];
				}
			minv = have ? std::min(minv, neg) : neg;
			maxv = have ? std::max(maxv, pos) : pos;
			have = true;
		}
	}
	else
	{
		for (const auto & ser : series)
			for (double v : ser.values)
				if (std::isfinite(v))
				{
					minv = have ? std::min(minv, v) : v;
					maxv = have ? std::max(maxv, v) : v;
					have = true;
				}
	}
	double slo = 0.0, shi = 1.0;
	nice_scale(minv, maxv, slo, shi);

	double yminv = 0.0, ymaxv = 0.0;
	bool yhave = false;
	if (type == GR_ChartType::Scatter)
	{
		for (const auto & ser : series)
			for (double v : ser.values)
				if (std::isfinite(v))
				{
					yminv = yhave ? std::min(yminv, v) : v;
					ymaxv = yhave ? std::max(ymaxv, v) : v;
					yhave = true;
				}
	}
	double xlo = slo, xhi = shi;
	double ylo = slo, yhi = shi;
	if (type == GR_ChartType::Scatter)
	{
		nice_scale(minv, maxv, xlo, xhi);
		nice_scale(yminv, ymaxv, ylo, yhi);
	}

	auto xv = [&](double v) { return left + (v - xlo) / (xhi - xlo) * pw; };
	auto yv = [&](double v) { return bottom - (v - ylo) / (yhi - ylo) * ph; };
	auto xcat = [&](size_t i) {
		return ncat <= 1 ? left + pw / 2.0 : left + (i + 0.5) * pw / ncat;
	};
	auto ycat = [&](size_t i) {
		return ncat <= 1 ? topPlot + ph / 2.0 : topPlot + (i + 0.5) * ph / ncat;
	};

	/* grid, axes and tick labels */
	cairo_set_line_width(cr, 0.8);
	for (int i = 0; i <= 5; ++i)
	{
		double val = ylo + (yhi - ylo) * i / 5.0;
		double yy = yv(val);
		cairo_set_source_rgb(cr, 0.88, 0.88, 0.88);
		cairo_move_to(cr, left, yy);
		cairo_line_to(cr, right, yy);
		cairo_stroke(cr);
		cairo_set_source_rgb(cr, 0.35, 0.35, 0.35);
		draw_text(cr, left - fontSize * 0.4, yy + fontSize * 0.3,
				  fmt_num(val), 2);
	}
	cairo_set_source_rgb(cr, 0.35, 0.35, 0.35);
	cairo_set_line_width(cr, 1.0);
	cairo_move_to(cr, left, topPlot);
	cairo_line_to(cr, left, bottom);
	cairo_line_to(cr, right, bottom);
	cairo_stroke(cr);

	/* category labels */
	const GR_ChartSeries * catser = nullptr;
	for (const auto & ser : series)
		if (!ser.categories.empty())
		{
			catser = &ser;
			break;
		}
	if (catser && type != GR_ChartType::Scatter)
	{
		cairo_set_source_rgb(cr, 0.25, 0.25, 0.25);
		for (size_t i = 0; i < ncat && i < catser->categories.size(); ++i)
		{
			const std::string & nm = catser->categories[i];
			if (nm.empty())
				continue;
			if (barHorizontal)
				draw_text(cr, left - fontSize * 0.4, ycat(i) + fontSize * 0.3,
						  nm, 2);
			else
				draw_text(cr, xcat(i), bottom + fontSize * 1.25, nm, 1);
		}
	}

	auto point_pos = [&](const GR_ChartSeries & ser, size_t i,
						 double & xx, double & yy) -> bool {
		if (i >= ser.values.size() || !std::isfinite(ser.values[i]))
			return false;
		if (type == GR_ChartType::Scatter)
		{
			double x = i < ser.xValues.size() && std::isfinite(ser.xValues[i]) ?
				ser.xValues[i] : static_cast<double>(i + 1);
			xx = xv(x);
		}
		else
			xx = xcat(i);
		yy = yv(ser.values[i]);
		return true;
	};

	if (type == GR_ChartType::Bar)
	{
		bool stacked = grouping == "stacked" || grouping == "percentStacked";
		double slot = (barHorizontal ? ph : pw) / ncat;
		double usable = slot * 0.68;
		size_t ns = std::max<size_t>(series.size(), 1);
		std::vector<double> accPos(ncat, 0.0), accNeg(ncat, 0.0);
		for (size_t si = 0; si < series.size(); ++si)
		{
			const GR_ChartSeries & ser = series[si];
			set_hex(cr, colorForSeries(ser, static_cast<int>(si)));
			for (size_t i = 0; i < ncat && i < ser.values.size(); ++i)
			{
				double v = ser.values[i];
				if (!std::isfinite(v))
					continue;
				double base = 0.0, val = v;
				if (stacked)
				{
					base = v >= 0.0 ? accPos[i] : accNeg[i];
					val = base + v;
					if (v >= 0.0) accPos[i] = val; else accNeg[i] = val;
				}
				double bw = stacked ? usable : usable / ns;
				double off = stacked ? -usable / 2.0 :
					-usable / 2.0 + si * bw;
				if (!barHorizontal)
				{
					double cx0 = xcat(i) + off;
					double ya = yv(base), yb = yv(val);
					cairo_rectangle(cr, cx0, std::min(ya, yb), bw,
									std::max(0.8, fabs(ya - yb)));
					cairo_fill(cr);
					if (ser.showValueLabels)
					{
						cairo_set_source_rgb(cr, 0.12, 0.12, 0.12);
						draw_text(cr, cx0 + bw / 2.0,
								  std::min(ya, yb) - fontSize * 0.25,
								  fmt_num(v), 1);
						set_hex(cr, colorForSeries(ser, static_cast<int>(si)));
					}
				}
				else
				{
					double cy0 = ycat(i) + off;
					double xa = xv(base), xb = xv(val);
					cairo_rectangle(cr, std::min(xa, xb), cy0,
									std::max(0.8, fabs(xa - xb)), bw);
					cairo_fill(cr);
					if (ser.showValueLabels)
					{
						cairo_set_source_rgb(cr, 0.12, 0.12, 0.12);
						draw_text(cr, std::max(xa, xb) + fontSize * 0.35,
								  cy0 + bw * 0.65, fmt_num(v), 0);
						set_hex(cr, colorForSeries(ser, static_cast<int>(si)));
					}
				}
			}
		}
	}
	else if (type == GR_ChartType::Line || type == GR_ChartType::Scatter ||
			 type == GR_ChartType::Area)
	{
		for (size_t si = 0; si < series.size(); ++si)
		{
			const GR_ChartSeries & ser = series[si];
			std::string col = colorForSeries(ser, static_cast<int>(si));
			std::vector<std::pair<double, double>> pts;
			size_t lim = std::min<size_t>(ser.values.size(), ncat);
			if (type == GR_ChartType::Scatter)
				lim = ser.values.size();
			for (size_t i = 0; i < lim; ++i)
			{
				double xx = 0.0, yy = 0.0;
				if (point_pos(ser, i, xx, yy))
					pts.push_back({xx, yy});
			}
			if (pts.empty())
				continue;
			if (type == GR_ChartType::Area)
			{
				set_hex(cr, col, 0.35);
				double zero = yv(0.0);
				cairo_move_to(cr, pts.front().first, zero);
				for (const auto & p : pts)
					cairo_line_to(cr, p.first, p.second);
				cairo_line_to(cr, pts.back().first, zero);
				cairo_close_path(cr);
				cairo_fill(cr);
			}
			if (type != GR_ChartType::Scatter)
			{
				set_hex(cr, col);
				cairo_set_line_width(cr, 2.0);
				bool open = false;
				for (size_t i = 0; i < lim; ++i)
				{
					double xx = 0.0, yy = 0.0;
					if (!point_pos(ser, i, xx, yy))
					{
						open = false;
						continue;
					}
					if (!open)
					{
						cairo_move_to(cr, xx, yy);
						open = true;
					}
					else
						cairo_line_to(cr, xx, yy);
				}
				cairo_stroke(cr);
			}
			set_hex(cr, col);
			for (const auto & p : pts)
			{
				cairo_arc(cr, p.first, p.second, 2.4, 0, 2 * M_PI);
				cairo_fill(cr);
			}
			if (ser.showValueLabels)
			{
				cairo_set_source_rgb(cr, 0.12, 0.12, 0.12);
				for (size_t i = 0, pi = 0; i < lim; ++i)
				{
					double xx = 0.0, yy = 0.0;
					if (!point_pos(ser, i, xx, yy))
						continue;
					(void)pi++;
					draw_text(cr, xx, yy - fontSize * 0.45,
							  fmt_num(ser.values[i]), 1);
				}
			}
		}
	}

	draw_legend();
	cairo_restore(cr);
}
