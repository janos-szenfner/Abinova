/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; -*- */
/* Abinova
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

/* TST04 — importer regression fixtures for the landed feature tasks.
 * Each fixture under test/wp/tst04/ pins one feature's observable
 * import behavior by exporting the imported document to .abwn and
 * asserting on the markup (PTO objects, struxes, revision marks,
 * inert change-record attributes).  Regenerate fixtures with
 * tools/mktst04.py (+ mkwpd04.py / mkwpdimg.py for the .wpd ones).
 */

#include "tf_test.h"
#include "pd_Document.h"
#include "ie_exp.h"
#include "ie_imp.h"
#include "ie_types.h"
#include "gr_Chart.h"
#include <cairo.h>

#include <gsf/gsf-output-stdio.h>
#include <gsf/gsf-input-stdio.h>
#include <gsf/gsf-infile-zip.h>

#include <cstring>
#include <string>
#include <vector>

#define TFSUITE "core.wp.impexp.fixtures"

static PD_Document *import_file(const char *rel)
{
	std::string data_file;
	if (!TF_Test::ensure_test_data(rel, data_file))
		return nullptr;

	PD_Document *doc = new PD_Document;
	if (doc->readFromFile(data_file.c_str(), IEFT_Unknown, nullptr) != UT_OK) {
		doc->unref();
		return nullptr;
	}
	return doc;
}

/* export the document to `suffix` format, returning the bytes */
static bool export_mem(PD_Document * doc, const char * suffix,
					   std::vector<unsigned char> & out)
{
	out.clear();
	std::string tmp = std::string("/tmp/ie_fixtures_") +
		std::to_string(::getpid()) + suffix;
	GError * err = nullptr;
	GsfOutput * file = gsf_output_stdio_new(tmp.c_str(), &err);
	bool ok = file &&
		doc->saveAs(file, static_cast<int>(IE_Exp::fileTypeForSuffix(suffix)),
				   false, nullptr) == UT_OK;
	if (file)
		g_object_unref(file);
	if (ok) {
		FILE * fp = fopen(tmp.c_str(), "rb");
		if (fp) {
			fseek(fp, 0, SEEK_END);
			long sz = ftell(fp);
			fseek(fp, 0, SEEK_SET);
			out.resize(sz);
			ok = fread(out.data(), 1, sz, fp) == static_cast<size_t>(sz);
			fclose(fp);
		} else {
			ok = false;
		}
	}
	unlink(tmp.c_str());
	return ok;
}

static bool export_abwn(PD_Document * doc, std::string & out)
{
	std::vector<unsigned char> buf;
	if (!export_mem(doc, ".abwn", buf))
		return false;
	out.assign(reinterpret_cast<const char *>(buf.data()), buf.size());
	return true;
}

/* read one member out of a zip package */
static bool zip_member(const char * zip_path, const char * member,
					   std::string & out)
{
	GError * err = nullptr;
	GsfInput * input = gsf_input_stdio_new(zip_path, &err);
	if (!input)
		return false;
	GsfInfile * zip = gsf_infile_zip_new(input, nullptr);
	g_object_unref(input);
	if (!zip)
		return false;
	/* gsf exposes zip entries hierarchically: word/document.xml is the
	 * child "document.xml" of the "word" directory infile */
	GsfInput * child = GSF_INPUT(zip);
	std::string path(member);
	size_t pos = 0;
	while (true) {
		size_t slash = path.find('/', pos);
		std::string seg = slash == std::string::npos
			? path.substr(pos) : path.substr(pos, slash - pos);
		GsfInput * next =
			gsf_infile_child_by_name(GSF_INFILE(child), seg.c_str());
		if (!GSF_IS_INFILE(next) && slash != std::string::npos)
			next = nullptr;
		if (child != GSF_INPUT(zip))
			g_object_unref(child);
		child = next;
		if (!child || slash == std::string::npos)
			break;
		pos = slash + 1;
	}
	g_object_unref(zip);
	if (!child)
		return false;
	gsf_off_t sz = gsf_input_size(child);
	if (sz <= 0) {
		g_object_unref(child);
		return false;
	}
	std::vector<unsigned char> buf(static_cast<size_t>(sz));
	const guint8 * data = gsf_input_read(child, sz, buf.data());
	bool ok = data != nullptr;
	if (ok)
		out.assign(reinterpret_cast<const char *>(data),
				   static_cast<size_t>(sz));
	g_object_unref(child);
	return ok;
}

/* recursive variant for the hierarchical names gsf synthesizes */
static void zip_walk(GsfInfile * dir, const std::string & prefix,
					 std::vector<std::string> & out)
{
	int n = gsf_infile_num_children(dir);
	for (int i = 0; i < n; ++i)
	{
		GsfInput * c = gsf_infile_child_by_index(dir, i);
		if (!c)
			continue;
		const char * nm = gsf_input_name(c);
		std::string full = prefix + (nm ? nm : "");
		/* gsf zip children report as infiles even when they are plain
		 * files — only true directories have zero size */
		if (GSF_IS_INFILE(c) && gsf_input_size(c) == 0)
			zip_walk(GSF_INFILE(c), full + "/", out);
		else
			out.push_back(full);
		g_object_unref(c);
	}
}

static std::vector<std::string> zip_members(const char * zip_path)
{
	std::vector<std::string> out;
	GError * err = nullptr;
	GsfInput * input = gsf_input_stdio_new(zip_path, &err);
	if (!input)
		return out;
	GsfInfile * zip = gsf_infile_zip_new(input, nullptr);
	g_object_unref(input);
	if (zip)
	{
		zip_walk(zip, "", out);
		g_object_unref(zip);
	}
	return out;
}

static size_t count_of(const std::string & hay, const char * needle)
{
	size_t n = 0, pos = 0;
	std::string s(needle);
	while ((pos = hay.find(s, pos)) != std::string::npos) {
		++n;
		pos += s.size();
	}
	return n;
}

// ------------------------------------------------------------------
// OXML02: w:altChunk grafts the chunk part instead of a dead link
// ------------------------------------------------------------------
TFTEST_MAIN("OXML02 altChunk html grafts chunk text and formatting")
{
	PD_Document *doc = import_file("/test/wp/tst04/o02_altchunk.docx");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("Before chunk") != std::string::npos);
	TFPASS(abwn.find("Chunk grafted") != std::string::npos);
	TFPASS(abwn.find("BOLDCHUNK") != std::string::npos);
	TFPASS(abwn.find("font-weight:bold") != std::string::npos);
	TFPASS(abwn.find("After chunk") != std::string::npos);
	// placeholder props retained for round-trip
	TFPASS(abwn.find("altchunk-path") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// OXML04: rejected mc:Choice drawings fall back to their picture, and
// fallback-less unsupported payloads leave a visible [kind] marker
// ------------------------------------------------------------------
TFTEST_MAIN("OXML04 chart/SmartArt fallbacks and placeholder markers")
{
	PD_Document *doc = import_file("/test/wp/tst04/o04_fallback.docx");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	// the chart payloads import as chart embeds, with the poster as
	// the embedded snapshot image
	TFPASS(abwn.find("<embed ") != std::string::npos);
	TFPASS(abwn.find("embed-type:chart") != std::string::npos);
	// and they carry the part link harvested from the source drawing
	TFPASS(abwn.find("altcontent-part:word/charts/chart1.xml")
		   != std::string::npos);
	// the chart XML payload is preserved as a data item
	TFPASS(abwn.find("mime-type=\"application/vnd.openxmlformats-officedocument.drawingml.chart+xml\"")
		   != std::string::npos);
	// bare SmartArt still produces a visible marker, not silence
	TFPASS(abwn.find("[chart]") == std::string::npos);
	TFPASS(abwn.find("[diagram]") != std::string::npos);
	TFPASS(abwn.find("altcontent-kind:chart") != std::string::npos);
	TFPASS(abwn.find("altcontent-kind:diagram") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// OXML04 round-trip: chart embeds export as c:chart graphicFrames
// with the original chart XML part preserved byte-for-byte
// ------------------------------------------------------------------
TFTEST_MAIN("OXML04 chart docx round-trip preserves chart parts verbatim")
{
	PD_Document *doc = import_file("/test/wp/tst04/o04_fallback.docx");
	TFPASS(doc);
	if (!doc)
		return;
	std::string tmp = std::string("/tmp/ie_fixtures_rt_") +
		std::to_string(::getpid()) + ".docx";
	GError * err = nullptr;
	GsfOutput * file = gsf_output_stdio_new(tmp.c_str(), &err);
	bool ok = file &&
		doc->saveAs(file, static_cast<int>(IE_Exp::fileTypeForSuffix(".docx")),
				   false, nullptr) == UT_OK;
	if (file)
		g_object_unref(file);
	TFPASS(ok);
	if (!ok) {
		unlink(tmp.c_str());
		doc->unref();
		return;
	}
	std::string document, rels, ctypes;
	TFPASS(zip_member(tmp.c_str(), "word/document.xml", document));
	TFPASS(zip_member(tmp.c_str(), "word/_rels/document.xml.rels", rels));
	TFPASS(zip_member(tmp.c_str(), "[Content_Types].xml", ctypes));
	// the drawings are chart graphicFrames bound to chart rels
	TFPASS(count_of(document, "<c:chart r:id=") == 2);
	TFPASS(document.find("drawingml/2006/chart") != std::string::npos);
	TFPASS(count_of(rels, "/relationships/chart") == 2);
	TFPASS(ctypes.find("drawingml.chart+xml") != std::string::npos);
	// the original chart parts survive byte-for-byte under word/charts
	std::string srcdoc;
	TFPASS(TF_Test::ensure_test_data("/test/wp/tst04/o04_fallback.docx", srcdoc));
	std::string srcxml;
	/* ensure_test_data returns a file:// URI; gsf stdio wants the path */
	TFPASS(zip_member(srcdoc.c_str() + 7, "word/charts/chart1.xml", srcxml));
	bool verbatim = false;
	for (int id = 1; id < 60 && !verbatim; ++id)
	{
		std::string member = std::string("word/charts/chart") +
			std::to_string(id) + ".xml";
		std::string out;
		if (zip_member(tmp.c_str(), member.c_str(), out) && out == srcxml)
			verbatim = true;
	}
	TFPASS(verbatim);
	unlink(tmp.c_str());
	doc->unref();
}

// ------------------------------------------------------------------
// OXML09: chart satellite parts — embedded workbook, chart style and
// colors survive the docx round-trip byte-for-byte at their original
// package paths, and the chart part's .rels follows the output name
// ------------------------------------------------------------------
TFTEST_MAIN("OXML09 chart workbook/style/colors round-trip verbatim")
{
	PD_Document *doc = import_file("/test/wp/tst04/o09_chartparts.docx");
	TFPASS(doc);
	if (!doc)
		return;

	// import keeps the manifest tying the satellite parts together
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("chart-manifest") != std::string::npos);

	std::string tmp = std::string("/tmp/ie_fixtures_o09_") +
		std::to_string(::getpid()) + ".docx";
	GError * err = nullptr;
	GsfOutput * file = gsf_output_stdio_new(tmp.c_str(), &err);
	bool ok = file &&
		doc->saveAs(file, static_cast<int>(IE_Exp::fileTypeForSuffix(".docx")),
				   false, nullptr) == UT_OK;
	if (file)
		g_object_unref(file);
	TFPASS(ok);
	if (!ok) {
		unlink(tmp.c_str());
		doc->unref();
		return;
	}

	std::string srcdoc;
	TFPASS(TF_Test::ensure_test_data("/test/wp/tst04/o09_chartparts.docx", srcdoc));

	// every satellite part survives byte-for-byte at its original path
	static const char * parts[] = {
		"word/embeddings/Microsoft_Excel_Worksheet1.xlsx",
		"word/charts/style1.xml",
		"word/charts/colors1.xml",
	};
	for (const char * part : parts)
	{
		std::string src, out;
		TFPASS(zip_member(srcdoc.c_str() + 7, part, src));
		TFPASS(zip_member(tmp.c_str(), part, out));
		TFPASS(!src.empty() && src == out);
	}

	// the chart part's .rels is rebuilt under the output chart name and
	// keeps the original relationships verbatim
	std::vector<std::string> names = zip_members(tmp.c_str());
	std::string relsName, chartName;
	for (const std::string & n : names)
	{
		if (n.find("word/charts/_rels/") == 0)
			relsName = n;
		if (n.find("word/charts/chart") == 0 && n.size() > 4 &&
			n.compare(n.size() - 4, 4, ".xml") == 0)
			chartName = n;
	}
	TFPASS(!relsName.empty());
	TFPASS(!chartName.empty());
	if (!relsName.empty() && !chartName.empty())
	{
		std::string base = chartName.substr(
			std::string("word/charts/").size());
		TFPASS(relsName == "word/charts/_rels/" + base + ".rels");
		std::string srcRels, outRels;
		TFPASS(zip_member(srcdoc.c_str() + 7,
						  "word/charts/_rels/chart1.xml.rels", srcRels));
		TFPASS(zip_member(tmp.c_str(), relsName.c_str(), outRels));
		TFPASS(!srcRels.empty() && srcRels == outRels);
	}

	// content types carry the satellite overrides
	std::string ctypes;
	TFPASS(zip_member(tmp.c_str(), "[Content_Types].xml", ctypes));
	TFPASS(ctypes.find("spreadsheetml.sheet") != std::string::npos);
	TFPASS(ctypes.find("chartstyle+xml") != std::string::npos);
	TFPASS(ctypes.find("chartcolorstyle+xml") != std::string::npos);

	unlink(tmp.c_str());
	doc->unref();

	// full chain: docx -> abwn -> docx keeps the satellite parts too
	std::string abwtmp = std::string("/tmp/ie_fixtures_o09_") +
		std::to_string(::getpid()) + ".abwn";
	{
		GsfOutput * abwout = gsf_output_stdio_new(abwtmp.c_str(), &err);
		PD_Document *doc2 = import_file("/test/wp/tst04/o09_chartparts.docx");
		TFPASS(doc2 && abwout);
		if (doc2 && abwout)
		{
			TFPASS(doc2->saveAs(abwout,
				static_cast<int>(IE_Exp::fileTypeForSuffix(".abwn")),
				false, nullptr) == UT_OK);
			g_object_unref(abwout);
			abwout = nullptr;

			PD_Document *doc3 = new PD_Document;
			TFPASS(doc3->readFromFile(abwtmp.c_str(), IEFT_Unknown,
									  nullptr) == UT_OK);
			std::string tmp2 = std::string("/tmp/ie_fixtures_o09_chain_") +
				std::to_string(::getpid()) + ".docx";
			GsfOutput * file2 = gsf_output_stdio_new(tmp2.c_str(), &err);
			TFPASS(file2 &&
				   doc3->saveAs(file2,
					   static_cast<int>(IE_Exp::fileTypeForSuffix(".docx")),
					   false, nullptr) == UT_OK);
			if (file2)
				g_object_unref(file2);

			for (const char * part : parts)
			{
				std::string src, out;
				TFPASS(zip_member(srcdoc.c_str() + 7, part, src));
				TFPASS(zip_member(tmp2.c_str(), part, out));
				TFPASS(!src.empty() && src == out);
			}
			std::string srcRels, outRels;
			std::vector<std::string> names2 = zip_members(tmp2.c_str());
			std::string relsName2;
			for (const std::string & n : names2)
				if (n.find("word/charts/_rels/") == 0)
					relsName2 = n;
			TFPASS(!relsName2.empty());
			if (!relsName2.empty())
			{
				TFPASS(zip_member(srcdoc.c_str() + 7,
								  "word/charts/_rels/chart1.xml.rels",
								  srcRels));
				TFPASS(zip_member(tmp2.c_str(), relsName2.c_str(), outRels));
				TFPASS(!srcRels.empty() && srcRels == outRels);
			}
			unlink(tmp2.c_str());
			doc3->unref();
		}
		if (abwout)
			g_object_unref(abwout);
		if (doc2)
			doc2->unref();
	}
	unlink(abwtmp.c_str());
}

// ------------------------------------------------------------------
// OXML10: literal-only charts of every supported type import as embed
// objects whose stored XML parses back to the right type and literal
// data, renders non-empty, and round-trips byte-for-byte
// ------------------------------------------------------------------
TFTEST_MAIN("OXML10 literal charts parse render and round-trip")
{
	PD_Document *doc = import_file("/test/wp/tst04/o10_richcharts.docx");
	TFPASS(doc);
	if (!doc)
		return;

	std::string tmp = std::string("/tmp/ie_fixtures_o10_") +
		std::to_string(::getpid()) + ".docx";
	GError * err = nullptr;
	GsfOutput * file = gsf_output_stdio_new(tmp.c_str(), &err);
	bool ok = file &&
		doc->saveAs(file, static_cast<int>(IE_Exp::fileTypeForSuffix(".docx")),
				   false, nullptr) == UT_OK;
	if (file)
		g_object_unref(file);
	TFPASS(ok);
	doc->unref();
	if (!ok) {
		unlink(tmp.c_str());
		return;
	}

	std::string srcdoc;
	TFPASS(TF_Test::ensure_test_data("/test/wp/tst04/o10_richcharts.docx",
									 srcdoc));

	struct expectation {
		const char * part;
		GR_ChartType type;
		const char * title;
		bool horizontal;
		double first;
		double last;
		size_t npoints;
	};
	static const expectation exp[] = {
		{ "word/charts/line.xml", GR_ChartType::Line, "Line literal",
		  false, 3.0, 5.0, 3 },
		{ "word/charts/pie.xml", GR_ChartType::Pie, "Pie literal",
		  false, 40.0, 25.0, 3 },
		{ "word/charts/scatter.xml", GR_ChartType::Scatter,
		  "Scatter literal", false, 2.0, 4.0, 3 },
		{ "word/charts/area.xml", GR_ChartType::Area, "Area literal",
		  false, 8.0, 4.0, 2 },
		{ "word/charts/bar.xml", GR_ChartType::Bar, "Bar literal horizontal",
		  true, 6.0, 12.0, 2 },
	};
	/* export writes chart parts under chart<id>.xml regardless of the
	 * original part name — match by content: every source chart part
	 * must appear byte-for-byte among the output chart parts */
	std::vector<std::string> outCharts;
	for (const std::string & n : zip_members(tmp.c_str()))
		if (n.find("word/charts/chart") == 0 && n.size() > 4 &&
			n.compare(n.size() - 4, 4, ".xml") == 0)
		{
			std::string bytes;
			if (zip_member(tmp.c_str(), n.c_str(), bytes))
				outCharts.push_back(bytes);
		}
	TFPASSEQ(outCharts.size(), 5u);

	for (const expectation & e : exp)
	{
		std::string src;
		TFPASS(zip_member(srcdoc.c_str() + 7, e.part, src));
		bool verbatim = false;
		for (const std::string & out : outCharts)
			if (out == src)
				verbatim = true;
		TFPASS(!src.empty() && verbatim);

		GR_Chart chart;
		TFPASS(chart.parse(src.c_str(), src.size()));
		TFPASS(chart.type == e.type);
		TFPASS(chart.isSupported());
		TFPASS(chart.title == e.title);
		TFPASS(chart.barHorizontal == e.horizontal);
		TFPASSEQ(chart.series.size(), 1u);
		if (!chart.series.empty())
		{
			TFPASSEQ(chart.series[0].values.size(), e.npoints);
			TFPASSEQ(chart.series[0].categories.size(), e.npoints);
			if (chart.series[0].values.size() == e.npoints)
			{
				TFPASS(chart.series[0].values.front() == e.first);
				TFPASS(chart.series[0].values.back() == e.last);
			}
		}

		cairo_surface_t * sf =
			cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 320, 200);
		cairo_t * cr = cairo_create(sf);
		cairo_set_source_rgb(cr, 1, 1, 1);
		cairo_paint(cr);
		chart.render(cr, 320, 200, "sans", 9);
		cairo_destroy(cr);
		/* count pixels that are not white — every chart type must paint */
		cairo_surface_flush(sf);
		int colored = 0;
		unsigned char * px = cairo_image_surface_get_data(sf);
		int stride = cairo_image_surface_get_stride(sf);
		for (int y = 0; y < 200; ++y)
			for (int x = 0; x < 320; ++x)
			{
				unsigned char * p = px + y * stride + x * 4;
				if (!(p[0] > 240 && p[1] > 240 && p[2] > 240))
					++colored;
			}
		cairo_surface_destroy(sf);
		TFPASS(colored > 100);
	}

	unlink(tmp.c_str());
}

// ------------------------------------------------------------------
// OXML12: SmartArt with a pre-computed dsp:drawing cache renders as an
// image object/frame instead of a [diagram] marker.  The diagram data,
// layout, quick-style, colors, drawing and data-rels parts all survive
// DOCX and ABWN round-trips byte-for-byte at their package paths.
// ------------------------------------------------------------------
TFTEST_MAIN("OXML12 SmartArt dsp drawing import and verbatim round-trip")
{
	PD_Document *doc = import_file("/test/wp/tst04/o12_smartart.docx");
	TFPASS(doc);
	if (!doc)
		return;

	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("[diagram]") == std::string::npos);
	TFPASS(abwn.find("embed-type:smartart") != std::string::npos);
	TFPASS(abwn.find("smartart-manifest") != std::string::npos);
	/* the inline diagram becomes a scalable image object; the anchored
	 * one becomes a positioned frame carrying the same SmartArt payload */
	TFPASS(abwn.find("<image") != std::string::npos);
	TFPASS(abwn.find("<frame") != std::string::npos);
	/* the SVG posters contain the cached shapes rather than blank boxes;
	 * Beta deliberately relies on dsp:style/a:fontRef for its white text */
	TFPASS(abwn.find("#4472C4") != std::string::npos);
	TFPASS(abwn.find(">Alpha</text>") != std::string::npos);
	TFPASS(abwn.find(">Beta</text>") != std::string::npos);
	TFPASS(abwn.find("#5B9BD5") != std::string::npos);
	TFPASS(abwn.find(">North</text>") != std::string::npos);
	TFPASS(abwn.find("<line") != std::string::npos);

	std::string tmp = std::string("/tmp/ie_fixtures_o12_") +
		std::to_string(::getpid()) + ".docx";
	GError * err = nullptr;
	GsfOutput * file = gsf_output_stdio_new(tmp.c_str(), &err);
	bool ok = file &&
		doc->saveAs(file, static_cast<int>(IE_Exp::fileTypeForSuffix(".docx")),
				   false, nullptr) == UT_OK;
	if (file)
		g_object_unref(file);
	TFPASS(ok);
	doc->unref();
	if (!ok) {
		unlink(tmp.c_str());
		return;
	}

	std::string document, rels, ctypes;
	TFPASS(zip_member(tmp.c_str(), "word/document.xml", document));
	TFPASS(zip_member(tmp.c_str(), "word/_rels/document.xml.rels", rels));
	TFPASS(zip_member(tmp.c_str(), "[Content_Types].xml", ctypes));
	TFPASS(count_of(document, "<dgm:relIds") == 2);
	TFPASS(document.find("drawingml/2006/diagram") != std::string::npos);
	TFPASS(document.find("<wp:anchor") != std::string::npos);
	TFPASS(document.find("<wp:inline") != std::string::npos);
	TFPASS(document.find("relativeFrom=\"column\"><wp:posOffset>914400</wp:posOffset>") != std::string::npos);
	TFPASS(document.find("relativeFrom=\"paragraph\"><wp:posOffset>1828800</wp:posOffset>") != std::string::npos);
	TFPASS(count_of(rels, "/relationships/diagramData") == 2);
	TFPASS(count_of(rels, "/relationships/diagramLayout") == 2);
	TFPASS(count_of(rels, "/relationships/diagramQuickStyle") == 2);
	TFPASS(count_of(rels, "/relationships/diagramColors") == 2);
	TFPASS(ctypes.find("drawingml.diagramData+xml") != std::string::npos);
	TFPASS(ctypes.find("drawingml.diagramLayout+xml") != std::string::npos);
	TFPASS(ctypes.find("drawingml.diagramStyle+xml") != std::string::npos);
	TFPASS(ctypes.find("drawingml.diagramColors+xml") != std::string::npos);
	TFPASS(ctypes.find("drawingml.diagramDrawing+xml") != std::string::npos);
	bool leakedSmartartPoster = false;
	for (const std::string & n : zip_members(tmp.c_str()))
		if (n.find("word/media/snapshot-") == 0 &&
			n.find("obj-diagram-") != std::string::npos)
			leakedSmartartPoster = true;
	TFPASS(!leakedSmartartPoster);

	std::string srcdoc;
	TFPASS(TF_Test::ensure_test_data("/test/wp/tst04/o12_smartart.docx", srcdoc));
	const char * verbatim[] = {
		"word/diagrams/data1.xml",
		"word/diagrams/data2.xml",
		"word/diagrams/layout1.xml",
		"word/diagrams/qs1.xml",
		"word/diagrams/cs1.xml",
		"word/diagrams/drawing1.xml",
		"word/diagrams/drawing2.xml",
		"word/diagrams/_rels/data1.xml.rels",
		"word/diagrams/_rels/data2.xml.rels" };
	for (const char * part : verbatim)
	{
		std::string want, got;
		TFPASS(zip_member(srcdoc.c_str() + 7, part, want));
		TFPASS(zip_member(tmp.c_str(), part, got));
		TFPASS(want == got);
	}

	/* native-format chain: DOCX -> ABWN -> DOCX must retain the manifest,
	 * snapshot, and every verbatim diagram part as well */
	std::string abwtmp = std::string("/tmp/ie_fixtures_o12_") +
		std::to_string(::getpid()) + ".abwn";
	bool abwok = false;
	PD_Document *doc2 = import_file("/test/wp/tst04/o12_smartart.docx");
	TFPASS(doc2);
	if (doc2)
	{
		GsfOutput * abwfile = gsf_output_stdio_new(abwtmp.c_str(), &err);
		abwok = abwfile &&
			doc2->saveAs(abwfile, static_cast<int>(IE_Exp::fileTypeForSuffix(".abwn")),
						 false, nullptr) == UT_OK;
		if (abwfile)
			g_object_unref(abwfile);
		TFPASS(abwok);
		doc2->unref();
	}
	PD_Document *doc3 = nullptr;
	if (abwok)
	{
		doc3 = new PD_Document;
		if (doc3->readFromFile(abwtmp.c_str(), IEFT_Unknown, nullptr) != UT_OK)
		{
			doc3->unref();
			doc3 = nullptr;
		}
	}
	TFPASS(doc3);
	if (doc3)
	{
		std::string tmp2 = std::string("/tmp/ie_fixtures_o12_chain_") +
			std::to_string(::getpid()) + ".docx";
		GsfOutput * file2 = gsf_output_stdio_new(tmp2.c_str(), &err);
		bool ok2 = file2 &&
			doc3->saveAs(file2, static_cast<int>(IE_Exp::fileTypeForSuffix(".docx")),
						 false, nullptr) == UT_OK;
		if (file2)
			g_object_unref(file2);
		TFPASS(ok2);
		if (ok2)
		{
			std::string document2, data1, want1, drawing2, want2drawing;
			TFPASS(zip_member(tmp2.c_str(), "word/document.xml", document2));
			TFPASS(count_of(document2, "<dgm:relIds") == 2);
			TFPASS(zip_member(tmp2.c_str(), "word/diagrams/data1.xml", data1));
			TFPASS(zip_member(srcdoc.c_str() + 7, "word/diagrams/data1.xml", want1));
			TFPASS(data1 == want1);
			TFPASS(zip_member(tmp2.c_str(), "word/diagrams/drawing2.xml", drawing2));
			TFPASS(zip_member(srcdoc.c_str() + 7, "word/diagrams/drawing2.xml", want2drawing));
			TFPASS(drawing2 == want2drawing);
		}
		unlink(tmp2.c_str());
		doc3->unref();
	}
	unlink(abwtmp.c_str());
	unlink(tmp.c_str());
}

// ------------------------------------------------------------------
// OXML11: a floating c:chart imports as a positioned image frame whose
// strux carries the chart payload, then exports back as one wp:anchor
// graphicFrame with the original geometry and chart bytes
// ------------------------------------------------------------------
TFTEST_MAIN("OXML11 anchored chart frame import and docx round-trip")
{
	PD_Document *doc = import_file("/test/wp/tst04/o11_anchoredchart.docx");
	TFPASS(doc);
	if (!doc)
		return;

	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("<frame") != std::string::npos);
	TFPASS(abwn.find("embed-type:chart") != std::string::npos);
	TFPASS(abwn.find("chart-dataid:obj-chart-") != std::string::npos);
	TFPASS(abwn.find("strux-image-dataid") != std::string::npos);
	TFPASS(abwn.find("frame-width:") != std::string::npos);
	TFPASS(abwn.find("frame-height:") != std::string::npos);
	TFPASS(abwn.find("[chart]") == std::string::npos);

	std::string tmp = std::string("/tmp/ie_fixtures_o11_") +
		std::to_string(::getpid()) + ".docx";
	GError * err = nullptr;
	GsfOutput * file = gsf_output_stdio_new(tmp.c_str(), &err);
	bool ok = file &&
		doc->saveAs(file, static_cast<int>(IE_Exp::fileTypeForSuffix(".docx")),
				   false, nullptr) == UT_OK;
	if (file)
		g_object_unref(file);
	TFPASS(ok);
	doc->unref();
	if (!ok) {
		unlink(tmp.c_str());
		return;
	}

	std::string document, rels, ctypes;
	TFPASS(zip_member(tmp.c_str(), "word/document.xml", document));
	TFPASS(zip_member(tmp.c_str(), "word/_rels/document.xml.rels", rels));
	TFPASS(zip_member(tmp.c_str(), "[Content_Types].xml", ctypes));
	TFPASSEQ(count_of(document, "<wp:anchor"), 1u);
	TFPASSEQ(count_of(document, "<wp:inline"), 0u);
	TFPASSEQ(count_of(document, "<c:chart r:id="), 1u);
	TFPASS(document.find("<wp:posOffset>914400</wp:posOffset>") != std::string::npos);
	TFPASS(document.find("<wp:posOffset>457200</wp:posOffset>") != std::string::npos);
	TFPASS(document.find("<wp:extent cx=\"1524000\" cy=\"914400\"/>") != std::string::npos);
	TFPASS(count_of(rels, "/relationships/chart") == 1);
	TFPASS(ctypes.find("drawingml.chart+xml") != std::string::npos);

	std::string srcdoc, srcxml;
	TFPASS(TF_Test::ensure_test_data("/test/wp/tst04/o11_anchoredchart.docx", srcdoc));
	TFPASS(zip_member(srcdoc.c_str() + 7, "word/charts/chart1.xml", srcxml));
	bool verbatim = false;
	for (const std::string & n : zip_members(tmp.c_str()))
		if (n.find("word/charts/chart") == 0 && n.size() > 4 &&
			n.compare(n.size() - 4, 4, ".xml") == 0)
		{
			std::string out;
			if (zip_member(tmp.c_str(), n.c_str(), out) && out == srcxml)
				verbatim = true;
		}
	TFPASS(verbatim);

	// the anchored frame keeps the chart package satellites verbatim too
	static const char * parts[] = {
		"word/embeddings/Microsoft_Excel_Worksheet1.xlsx",
		"word/charts/style1.xml",
		"word/charts/colors1.xml",
	};
	for (const char * part : parts)
	{
		std::string src, out;
		TFPASS(zip_member(srcdoc.c_str() + 7, part, src));
		TFPASS(zip_member(tmp.c_str(), part, out));
		TFPASS(!src.empty() && src == out);
	}
	std::string relsName;
	for (const std::string & n : zip_members(tmp.c_str()))
		if (n.find("word/charts/_rels/") == 0)
			relsName = n;
	TFPASS(!relsName.empty());
	if (!relsName.empty())
	{
		std::string srcRels, outRels;
		TFPASS(zip_member(srcdoc.c_str() + 7,
						  "word/charts/_rels/chart1.xml.rels", srcRels));
		TFPASS(zip_member(tmp.c_str(), relsName.c_str(), outRels));
		TFPASS(!srcRels.empty() && srcRels == outRels);
	}
	TFPASS(ctypes.find("spreadsheetml.sheet") != std::string::npos);
	TFPASS(ctypes.find("chartstyle+xml") != std::string::npos);
	TFPASS(ctypes.find("chartcolorstyle+xml") != std::string::npos);
	bool orphanPoster = false;
	for (const std::string & n : zip_members(tmp.c_str()))
		if (n.find("word/media/snapshot-") == 0)
			orphanPoster = true;
	TFPASS(!orphanPoster);
	unlink(tmp.c_str());

	// the native-format chain is the important regression for frame
	// struxes: the .abw writer must retain the chart payload and all
	// satellites even though there is no PTO_Embed object in the frame
	std::string abwtmp = std::string("/tmp/ie_fixtures_o11_") +
		std::to_string(::getpid()) + ".abwn";
	PD_Document *doc2 = import_file("/test/wp/tst04/o11_anchoredchart.docx");
	GsfOutput * abwout = gsf_output_stdio_new(abwtmp.c_str(), &err);
	TFPASS(doc2 && abwout);
	if (doc2 && abwout)
	{
		TFPASS(doc2->saveAs(abwout,
			static_cast<int>(IE_Exp::fileTypeForSuffix(".abwn")),
			false, nullptr) == UT_OK);
		g_object_unref(abwout);
		abwout = nullptr;

		PD_Document *doc3 = new PD_Document;
		TFPASS(doc3->readFromFile(abwtmp.c_str(), IEFT_Unknown,
								  nullptr) == UT_OK);
		std::string tmp2 = std::string("/tmp/ie_fixtures_o11_chain_") +
			std::to_string(::getpid()) + ".docx";
		GsfOutput * file2 = gsf_output_stdio_new(tmp2.c_str(), &err);
		TFPASS(file2 &&
			   doc3->saveAs(file2,
				   static_cast<int>(IE_Exp::fileTypeForSuffix(".docx")),
				   false, nullptr) == UT_OK);
		if (file2)
			g_object_unref(file2);

		std::string document2;
		TFPASS(zip_member(tmp2.c_str(), "word/document.xml", document2));
		TFPASSEQ(count_of(document2, "<wp:anchor"), 1u);
		TFPASSEQ(count_of(document2, "<wp:inline"), 0u);
		TFPASSEQ(count_of(document2, "<c:chart r:id="), 1u);
		TFPASS(document2.find("<wp:posOffset>914400</wp:posOffset>") != std::string::npos);
		TFPASS(document2.find("<wp:posOffset>457200</wp:posOffset>") != std::string::npos);
		for (const char * part : parts)
		{
			std::string src, out;
			TFPASS(zip_member(srcdoc.c_str() + 7, part, src));
			TFPASS(zip_member(tmp2.c_str(), part, out));
			TFPASS(!src.empty() && src == out);
		}
		std::string relsName2;
		for (const std::string & n : zip_members(tmp2.c_str()))
			if (n.find("word/charts/_rels/") == 0)
				relsName2 = n;
		TFPASS(!relsName2.empty());
		if (!relsName2.empty())
		{
			std::string srcRels, outRels;
			TFPASS(zip_member(srcdoc.c_str() + 7,
							  "word/charts/_rels/chart1.xml.rels", srcRels));
			TFPASS(zip_member(tmp2.c_str(), relsName2.c_str(), outRels));
			TFPASS(!srcRels.empty() && srcRels == outRels);
		}
		unlink(tmp2.c_str());
		doc3->unref();
	}
	if (abwout)
		g_object_unref(abwout);
	if (doc2)
		doc2->unref();
	unlink(abwtmp.c_str());

	/* frame edits win over the import-time OOXML anchor: simulate a
	 * move/resize by editing the live frame properties in the native
	 * serialization, then check that export becomes page-relative
	 * instead of resurrecting the stored column/paragraph offsets */
	std::string moved = abwn;
	bool edits = false;
	const struct { const char * from; const char * to; } subst[] = {
		{ "frame-page-xpos:2.0000in", "frame-page-xpos:3.0000in" },
		{ "frame-page-ypos:1.5000in", "frame-page-ypos:2.5000in" },
		{ "frame-width:1.666667in", "frame-width:2.000000in" },
		{ "frame-height:1.000000in", "frame-height:1.500000in" },
	};
	for (const auto & sub : subst)
	{
		size_t at = moved.find(sub.from);
		if (at != std::string::npos)
		{
			moved.replace(at, strlen(sub.from), sub.to);
			edits = true;
		}
	}
	TFPASS(edits);
	if (edits)
	{
		std::string movedtmp = std::string("/tmp/ie_fixtures_o11_moved_") +
			std::to_string(::getpid()) + ".abwn";
		FILE * fp = fopen(movedtmp.c_str(), "wb");
		TFPASS(fp != nullptr);
		if (fp)
		{
			TFPASS(fwrite(moved.data(), 1, moved.size(), fp) == moved.size());
			fclose(fp);
			PD_Document *doc4 = new PD_Document;
			TFPASS(doc4->readFromFile(movedtmp.c_str(), IEFT_Unknown,
									  nullptr) == UT_OK);
			std::string tmp3 = std::string("/tmp/ie_fixtures_o11_moved_") +
				std::to_string(::getpid()) + ".docx";
			GsfOutput * file3 = gsf_output_stdio_new(tmp3.c_str(), &err);
			TFPASS(file3 &&
				   doc4->saveAs(file3,
					   static_cast<int>(IE_Exp::fileTypeForSuffix(".docx")),
					   false, nullptr) == UT_OK);
			if (file3)
				g_object_unref(file3);
			std::string document3;
			TFPASS(zip_member(tmp3.c_str(), "word/document.xml", document3));
			TFPASS(document3.find(
				"<wp:positionH relativeFrom=\"page\"><wp:posOffset>2743200</wp:posOffset></wp:positionH>") != std::string::npos);
			TFPASS(document3.find(
				"<wp:positionV relativeFrom=\"page\"><wp:posOffset>2286000</wp:posOffset></wp:positionV>") != std::string::npos);
			TFPASS(document3.find("<wp:extent cx=\"1828800\" cy=\"1371600\"/>") != std::string::npos);
			unlink(tmp3.c_str());
			doc4->unref();
		}
		unlink(movedtmp.c_str());
	}
}

// ------------------------------------------------------------------
// OXML03/OXML06: run-level tracked changes map to piece-table
// revisions; moves degrade to del+ins keeping the pairing props
// ------------------------------------------------------------------
TFTEST_MAIN("OXML06 docx tracked changes import as revisions")
{
	PD_Document *doc = import_file("/test/wp/tst04/o06_revisions.docx");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("<revisions") != std::string::npos);
	TFPASS(abwn.find("author=\"Alice\"") != std::string::npos);
	TFPASS(abwn.find("author=\"Bob\"") != std::string::npos);
	// adjacent same-author+date insertions share one revision id
	TFPASS(abwn.find("revision=\"+1\">INSAINSB") != std::string::npos);
	TFPASS(abwn.find("revision=\"-2\">DELONE") != std::string::npos);
	TFPASS(abwn.find("revision=\"+3\">INSC") != std::string::npos);
	// moves keep the pairing name + original w:id
	TFPASS(abwn.find("revision-move=\"mv1\"") != std::string::npos);
	TFPASS(abwn.find("revision-move-id") != std::string::npos);
	// deleted paragraph mark degrades to an inert block prop
	TFPASS(abwn.find("para-mark-rev:-6") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// OXML07: strux-level marks — cell ins/del become real revision marks
// on the cell strux; *Change elements land as inert !id{old} records
// ------------------------------------------------------------------
TFTEST_MAIN("OXML07 docx strux revision marks")
{
	PD_Document *doc = import_file("/test/wp/tst04/o07_struxmarks.docx");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("<cell revision=\"+") != std::string::npos);
	TFPASS(abwn.find("<cell revision=\"-") != std::string::npos);
	// deleted cell content is wrapped in the deletion mark, not live
	TFPASS(abwn.find("revision=\"-5\">deleted cell") != std::string::npos);
	// inert pre-change snapshots round-trip as attributes
	TFPASS(abwn.find("pprchange=\"!") != std::string::npos);
	TFPASS(abwn.find("rprchange=\"!") != std::string::npos);
	TFPASS(abwn.find("sectprchange=\"!") != std::string::npos);
	// live state keeps the NEW values (accepted change)
	TFPASS(abwn.find("text-align:center") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// OXML08: exporting a revised doc emits w:ins/w:del + rPrChange with
// author/date from the revision records, not flattened final state
// ------------------------------------------------------------------
TFTEST_MAIN("OXML08 docx export emits revision markup")
{
	PD_Document *doc = import_file("/test/wp/tst04/o06_revisions.docx");
	TFPASS(doc);
	if (!doc)
		return;

	std::string tmp = std::string("/tmp/ie_fixtures_") +
		std::to_string(::getpid()) + ".docx";
	GError * err = nullptr;
	GsfOutput * file = gsf_output_stdio_new(tmp.c_str(), &err);
	bool ok = file &&
		doc->saveAs(file, static_cast<int>(IE_Exp::fileTypeForSuffix(".docx")),
				   false, nullptr) == UT_OK;
	if (file)
		g_object_unref(file);
	doc->unref();
	TFPASS(ok);
	if (!ok) {
		unlink(tmp.c_str());
		return;
	}

	std::string document;
	TFPASS(zip_member(tmp.c_str(), "word/document.xml", document));
	TFPASS(document.find("<w:ins ") != std::string::npos);
	TFPASS(document.find("<w:del ") != std::string::npos);
	TFPASS(document.find("w:author=\"Alice\"") != std::string::npos);
	// move pairing names round-trip back out as moveFrom/moveTo
	TFPASS(document.find("w:moveFrom") != std::string::npos);
	TFPASS(document.find("w:moveTo") != std::string::npos);

	std::string settings;
	if (zip_member(tmp.c_str(), "word/settings.xml", settings))
		TFPASS(settings.find("w:trackChanges") != std::string::npos);
	unlink(tmp.c_str());
}

TFTEST_MAIN("docx compatibility mode imports and exports")
{
	PD_Document *doc = import_file("/test/wp/cov07/rich.docx");
	TFPASS(doc);
	if (!doc)
		return;

	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("document-compatibility-mode:14") != std::string::npos);

	doc->setProperties({"document-compatibility-mode", "15"});
	std::string tmp = std::string("/tmp/ie_fixtures_compat_") +
		std::to_string(::getpid()) + ".docx";
	GError * err = nullptr;
	GsfOutput * file = gsf_output_stdio_new(tmp.c_str(), &err);
	bool ok = file &&
		doc->saveAs(file, static_cast<int>(IE_Exp::fileTypeForSuffix(".docx")),
				   false, nullptr) == UT_OK;
	if (file)
		g_object_unref(file);
	doc->unref();
	TFPASS(ok);
	if (!ok) {
		unlink(tmp.c_str());
		return;
	}

	std::string settings;
	TFPASS(zip_member(tmp.c_str(), "word/settings.xml", settings));
	TFPASS(settings.find("w:name=\"compatibilityMode\"") != std::string::npos);
	TFPASS(settings.find("w:val=\"15\"") != std::string::npos);
	unlink(tmp.c_str());
}

TFTEST_MAIN("docx complex-script run property imports and exports")
{
	PD_Document *doc = import_file("/test/wp/tst04/o08_cs.docx");
	TFPASS(doc);
	if (!doc)
		return;

	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("complex-script:1") != std::string::npos);

	std::string tmp = std::string("/tmp/ie_fixtures_cs_") +
		std::to_string(::getpid()) + ".docx";
	GError * err = nullptr;
	GsfOutput * file = gsf_output_stdio_new(tmp.c_str(), &err);
	bool ok = file &&
		doc->saveAs(file, static_cast<int>(IE_Exp::fileTypeForSuffix(".docx")),
				   false, nullptr) == UT_OK;
	if (file)
		g_object_unref(file);
	doc->unref();
	TFPASS(ok);
	if (!ok) {
		unlink(tmp.c_str());
		return;
	}

	std::string document;
	TFPASS(zip_member(tmp.c_str(), "word/document.xml", document));
	TFPASS(document.find("<w:cs/>") != std::string::npos);
	unlink(tmp.c_str());
}

// ------------------------------------------------------------------
// ODF01: draw:object is math only when the stream is MathML; other
// objects fall back to the ObjectReplacements preview image
// ------------------------------------------------------------------
TFTEST_MAIN("ODF01 object sniffing: math vs preview fallback")
{
	PD_Document *doc = import_file("/test/wp/tst04/o01_objects.odt");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("<math ") != std::string::npos);
	TFPASS(abwn.find("MathLatex") != std::string::npos);
	TFPASS(abwn.find("application/mathml+xml") != std::string::npos);
	// no object-replacement bitmap survives: the math and chart objects
	// both import as real objects, so their previews are only fallbacks
	TFPASSEQ(count_of(abwn, "mime-type=\"image/png\""), 0u);
	doc->unref();
}

// ------------------------------------------------------------------
// ODF02: text:tracked-changes changed-regions become AD_Revision
// records + fragment/strux marks; deleted payloads never leak live
// ------------------------------------------------------------------
TFTEST_MAIN("ODF02 tracked changes import as revisions")
{
	PD_Document *doc =
		import_file("/test/wp/odt/trackedchanges/document.odt");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("<revisions") != std::string::npos);
	TFPASS(abwn.find("author=\"Alice Author\"") != std::string::npos);
	TFPASS(abwn.find("revision=\"+1\">inserted text") != std::string::npos);
	TFPASS(abwn.find("revision=\"-2\">deletedword") != std::string::npos);
	TFPASS(abwn.find("para-mark-rev") != std::string::npos);
	// format-change mark
	TFPASS(abwn.find("revision=\"!5{}") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// ODF03: exporting a revised doc emits text:tracked-changes regions
// with office:change-info (author/date) + inline change marks
// ------------------------------------------------------------------
TFTEST_MAIN("ODF03 tracked changes export emits changed-regions")
{
	PD_Document *doc =
		import_file("/test/wp/odt/trackedchanges/document.odt");
	TFPASS(doc);
	if (!doc)
		return;

	std::string tmp = std::string("/tmp/ie_fixtures_") +
		std::to_string(::getpid()) + ".odt";
	GError * err = nullptr;
	GsfOutput * file = gsf_output_stdio_new(tmp.c_str(), &err);
	bool ok = file &&
		doc->saveAs(file, static_cast<int>(IE_Exp::fileTypeForSuffix(".odt")),
				   false, nullptr) == UT_OK;
	if (file)
		g_object_unref(file);
	doc->unref();
	TFPASS(ok);
	if (!ok) {
		unlink(tmp.c_str());
		return;
	}

	std::string content;
	TFPASS(zip_member(tmp.c_str(), "content.xml", content));
	unlink(tmp.c_str());
	TFPASS(content.find("text:tracked-changes") != std::string::npos);
	TFPASS(content.find("changed-region") != std::string::npos);
	TFPASS(content.find("office:change-info") != std::string::npos);
	TFPASS(content.find("Alice Author") != std::string::npos);
}

// ------------------------------------------------------------------
// ODF04: embedded chart objects import as chart embeds, renderable
// through GR_Chart, and their object package parts round-trip verbatim
// ------------------------------------------------------------------
TFTEST_MAIN("ODF04 chart object import render and round-trip")
{
	std::string srcdoc;
	TFPASS(TF_Test::ensure_test_data("/test/wp/tst04/o01_objects.odt", srcdoc));
	std::string wantChart, wantStyles;
	TFPASS(zip_member(srcdoc.c_str() + 7, "Object2/content.xml", wantChart));
	TFPASS(zip_member(srcdoc.c_str() + 7, "Object2/styles.xml", wantStyles));

	GR_Chart parsed;
	TFPASS(parsed.parse(wantChart.c_str(), wantChart.size()));
	TFPASS(parsed.type == GR_ChartType::Bar);
	TFPASS(parsed.title == "Regional Sales");
	TFPASSEQ(parsed.series.size(), 2u);
	if (parsed.series.size() == 2)
	{
		TFPASS(parsed.series[0].name == "North");
		TFPASS(parsed.series[1].name == "South");
		TFPASSEQ(parsed.series[0].values.size(), 3u);
		if (parsed.series[0].values.size() == 3)
		{
			TFPASS(parsed.series[0].values[0] == 10.0);
			TFPASS(parsed.series[0].values[2] == 16.0);
		}
		TFPASSEQ(parsed.series[0].categories.size(), 3u);
		if (parsed.series[0].categories.size() == 3)
			TFPASS(parsed.series[0].categories[1] == "Q2");
	}

	PD_Document *doc = import_file("/test/wp/tst04/o01_objects.odt");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("<embed") != std::string::npos);
	TFPASS(abwn.find("embed-type:chart") != std::string::npos);
	TFPASS(abwn.find("obj-chart-") != std::string::npos);
	TFPASS(abwn.find("chartpkg-obj-chart-") != std::string::npos);
	TFPASS(abwn.find("width:3.2in") != std::string::npos);
	TFPASS(abwn.find("height:2.0in") != std::string::npos);
	TFPASS(abwn.find("ascent:2.0in") != std::string::npos);
	TFPASS(abwn.find("frame-type:image") != std::string::npos);
	TFPASS(abwn.find("chart-dataid:obj-chart-") != std::string::npos);
	TFPASS(abwn.find("odf-object-path:Object3/") != std::string::npos);
	TFPASS(abwn.find("frame-width:2.5in") != std::string::npos);
	TFPASS(abwn.find("frame-height:1.5in") != std::string::npos);
	TFPASS(abwn.find("odf-object-path:Object4/") != std::string::npos);
	TFPASS(abwn.find("position-to:page-above-text") != std::string::npos);
	TFPASS(abwn.find("frame-page-xpos:4.0in") != std::string::npos);
	TFPASS(abwn.find("frame-page-ypos:4.0in") != std::string::npos);
	TFPASS(abwn.find("frame-width:2.0in") != std::string::npos);
	TFPASS(abwn.find("frame-height:1.2in") != std::string::npos);
	/* the object replacement bitmap is only a preview: it must not
	 * become the chart itself */
	TFPASS(abwn.find("preview2.png") == std::string::npos);

	std::vector<unsigned char> odt;
	TFPASS(export_mem(doc, ".odt", odt));
	doc->unref();
	if (odt.empty())
		return;
	std::string tmp = std::string("/tmp/ie_fixtures_odf04_") +
		std::to_string(::getpid()) + ".odt";
	FILE * fp = fopen(tmp.c_str(), "wb");
	TFPASS(fp != nullptr);
	if (!fp)
		return;
	TFPASS(fwrite(odt.data(), 1, odt.size(), fp) == odt.size());
	fclose(fp);

	std::string content, manifest, gotChart, gotStyles;
	TFPASS(zip_member(tmp.c_str(), "content.xml", content));
	TFPASS(zip_member(tmp.c_str(), "META-INF/manifest.xml", manifest));
	TFPASS(zip_member(tmp.c_str(), "Object2/content.xml", gotChart));
	TFPASS(zip_member(tmp.c_str(), "Object2/styles.xml", gotStyles));
	std::string gotPosChart, gotPosStyles;
	TFPASS(zip_member(tmp.c_str(), "Object3/content.xml", gotPosChart));
	TFPASS(zip_member(tmp.c_str(), "Object3/styles.xml", gotPosStyles));
	std::string gotPageChart, gotPageStyles;
	TFPASS(zip_member(tmp.c_str(), "Object4/content.xml", gotPageChart));
	TFPASS(zip_member(tmp.c_str(), "Object4/styles.xml", gotPageStyles));
	TFPASS(gotChart == wantChart);
	TFPASS(gotStyles == wantStyles);
	TFPASS(gotPosChart == wantChart);
	TFPASS(gotPosStyles == wantStyles);
	TFPASS(gotPageChart == wantChart);
	TFPASS(gotPageStyles == wantStyles);
	TFPASS(content.find("<draw:object") != std::string::npos);
	TFPASS(content.find("Object2") != std::string::npos);
	TFPASS(content.find("Object3") != std::string::npos);
	TFPASS(content.find("text:anchor-type=\"paragraph\"") != std::string::npos);
	TFPASS(content.find("svg:width=\"2.5in\"") != std::string::npos);
	TFPASS(content.find("svg:height=\"1.5in\"") != std::string::npos);
	TFPASS(content.find("Object4") != std::string::npos);
	TFPASS(content.find("text:anchor-type=\"page\"") != std::string::npos);
	TFPASS(content.find("svg:x=\"4.0in\"") != std::string::npos);
	TFPASS(content.find("svg:y=\"4.0in\"") != std::string::npos);
	TFPASS(content.find("svg:width=\"2.0in\"") != std::string::npos);
	TFPASS(content.find("svg:height=\"1.2in\"") != std::string::npos);
	TFPASS(content.find("<draw:text-box") == std::string::npos);
	/* positioned frames must be children of their containing paragraph,
	 * not invalidly nested in a second synthetic paragraph */
	TFPASS(content.find("Positioned: <text:p>") == std::string::npos);
	TFPASS(content.find("Page: <text:p>") == std::string::npos);
	for (const std::string& member : zip_members(tmp.c_str()))
		TFPASS(member.find("snapshot-svg-obj-chart-") == std::string::npos);
	TFPASS(manifest.find("Object2/") != std::string::npos);
	TFPASS(manifest.find("application/vnd.oasis.opendocument.chart") !=
		   std::string::npos);
	TFPASS(manifest.find("Object2/content.xml") != std::string::npos);
	TFPASS(manifest.find("Object2/styles.xml") != std::string::npos);
	TFPASS(manifest.find("Object3/content.xml") != std::string::npos);
	TFPASS(manifest.find("Object4/content.xml") != std::string::npos);
	TFPASS(manifest.find("Object4/styles.xml") != std::string::npos);

	PD_Document * doc2 = new PD_Document;
	bool ok2 = doc2->readFromFile(tmp.c_str(), IEFT_Unknown, nullptr) == UT_OK;
	TFPASS(ok2);
	if (ok2)
	{
		std::string abwn2;
		TFPASS(export_abwn(doc2, abwn2));
		TFPASS(abwn2.find("embed-type:chart") != std::string::npos);
		TFPASS(abwn2.find("chartpkg-obj-chart-") != std::string::npos);
	}
	doc2->unref();
	unlink(tmp.c_str());

	/* the full native-format chain must retain the chart payload and
	 * its satellite object files as well as a direct ODT round-trip */
	std::string abwpath = std::string("/tmp/ie_fixtures_odf04_") +
		std::to_string(::getpid()) + ".abwn";
	fp = fopen(abwpath.c_str(), "wb");
	TFPASS(fp != nullptr);
	if (!fp)
		return;
	TFPASS(fwrite(abwn.data(), 1, abwn.size(), fp) == abwn.size());
	fclose(fp);
	PD_Document * doc3 = new PD_Document;
	bool ok3 = doc3->readFromFile(abwpath.c_str(), IEFT_Unknown, nullptr) == UT_OK;
	TFPASS(ok3);
	if (ok3)
	{
		std::vector<unsigned char> odt3;
		TFPASS(export_mem(doc3, ".odt", odt3));
		if (!odt3.empty())
		{
			fp = fopen(tmp.c_str(), "wb");
			TFPASS(fp != nullptr);
			if (fp)
			{
				TFPASS(fwrite(odt3.data(), 1, odt3.size(), fp) == odt3.size());
				fclose(fp);
				std::string gotChart3, gotStyles3;
				TFPASS(zip_member(tmp.c_str(), "Object2/content.xml", gotChart3));
				TFPASS(zip_member(tmp.c_str(), "Object2/styles.xml", gotStyles3));
				std::string gotPosChart3, gotPageChart3;
				TFPASS(zip_member(tmp.c_str(), "Object3/content.xml", gotPosChart3));
				TFPASS(zip_member(tmp.c_str(), "Object4/content.xml", gotPageChart3));
				TFPASS(gotChart3 == wantChart);
				TFPASS(gotStyles3 == wantStyles);
				TFPASS(gotPosChart3 == wantChart);
				TFPASS(gotPageChart3 == wantChart);
			}
		}
	}
	doc3->unref();
	unlink(abwpath.c_str());
	unlink(tmp.c_str());
}

// ------------------------------------------------------------------
// ODF05: cross-format conversion — a DOCX DrawingML chart exports as
// a real synthesized ODF chart object rather than degrading to the
// poster image, with correct series data, manifest entries and the
// thumbnail member listed (LibreOffice 26.8 refuses packages whose
// manifest omits any zip member)
// ------------------------------------------------------------------
TFTEST_MAIN("ODF05 docx charts convert to synthesized ODF chart objects")
{
	PD_Document *doc = import_file("/test/wp/tst04/o09_chartparts.docx");
	TFPASS(doc);
	if (!doc)
		return;

	std::vector<unsigned char> odt;
	TFPASS(export_mem(doc, ".odt", odt));
	doc->unref();
	if (odt.empty())
		return;
	std::string tmp = std::string("/tmp/ie_fixtures_odf05_") +
		std::to_string(::getpid()) + ".odt";
	FILE * fp = fopen(tmp.c_str(), "wb");
	TFPASS(fp != nullptr);
	if (!fp)
		return;
	TFPASS(fwrite(odt.data(), 1, odt.size(), fp) == odt.size());
	fclose(fp);

	std::string content, manifest, obj;
	TFPASS(zip_member(tmp.c_str(), "content.xml", content));
	TFPASS(zip_member(tmp.c_str(), "META-INF/manifest.xml", manifest));
	TFPASS(zip_member(tmp.c_str(), "Object_obj-chart-0/content.xml", obj));

	/* the chart must export as a real embedded object, not a bitmap */
	TFPASS(content.find("<draw:object") != std::string::npos);
	TFPASS(content.find("./Object_obj-chart-0/") != std::string::npos);

	/* the synthesized chart carries the source data and structure */
	TFPASS(obj.find("chart:class=\"chart:bar\"") != std::string::npos);
	TFPASS(obj.find("Quarterly sales") != std::string::npos);
	TFPASS(obj.find("local-table") != std::string::npos);
	TFPASS(obj.find("table:table-header-rows") != std::string::npos);
	TFPASS(obj.find("table:table-rows") != std::string::npos);
	TFPASS(obj.find(">North<") != std::string::npos);
	TFPASS(obj.find("office:value=\"10\"") != std::string::npos);
	TFPASS(obj.find("office:value=\"25\"") != std::string::npos);

	/* the synthesized chart reparses to the same model */
	GR_Chart back;
	TFPASS(back.parse(obj.c_str(), obj.size()));
	TFPASS(back.type == GR_ChartType::Bar);
	TFPASS(back.title == "Quarterly sales");
	TFPASSEQ(back.series.size(), 1u);
	if (back.series.size() == 1)
	{
		TFPASS(back.series[0].name == "North");
		TFPASSEQ(back.series[0].values.size(), 2u);
		if (back.series[0].values.size() == 2)
		{
			TFPASS(back.series[0].values[0] == 10.0);
			TFPASS(back.series[0].values[1] == 25.0);
		}
		TFPASSEQ(back.series[0].categories.size(), 2u);
		if (back.series[0].categories.size() == 2)
		{
			TFPASS(back.series[0].categories[0] == "Q1");
			TFPASS(back.series[0].categories[1] == "Q2");
		}
	}

	/* manifest: the object directory, its content stream and the
	 * thumbnail must all be listed — LibreOffice 26.8 refuses to load
	 * packages whose manifest omits any zip member */
	TFPASS(manifest.find("Object_obj-chart-0/") != std::string::npos);
	TFPASS(manifest.find("application/vnd.oasis.opendocument.chart") !=
		   std::string::npos);
	TFPASS(manifest.find("Object_obj-chart-0/content.xml") != std::string::npos);
	TFPASS(manifest.find("Thumbnails/thumbnail.png") != std::string::npos);

	/* the thumbnail member itself must exist and be a real rendered
	 * PNG of the first page — export renders a parallel print layout
	 * headless, so even CLI conversions produce one */
	std::string thumbpng;
	TFPASS(zip_member(tmp.c_str(), "Thumbnails/thumbnail.png", thumbpng));
	TFPASS(thumbpng.size() > 100);
	static const char pngMagic[8] = {'\x89', 'P', 'N', 'G', '\r', '\n', '\x1a', '\n'};
	TFPASS(thumbpng.size() > 8 &&
		   thumbpng.compare(0, 8, pngMagic, 8) == 0);

	/* the converted ODT reimports as a live chart embed */
	PD_Document * doc2 = new PD_Document;
	bool ok2 = doc2->readFromFile(tmp.c_str(), IEFT_Unknown, nullptr) == UT_OK;
	TFPASS(ok2);
	if (ok2)
	{
		std::string abwn2;
		TFPASS(export_abwn(doc2, abwn2));
		TFPASS(abwn2.find("embed-type:chart") != std::string::npos);
	}
	doc2->unref();
	unlink(tmp.c_str());

	/* positioned DOCX charts convert through the same synthesis: the
	 * floating frame must carry a draw:object reference rather than
	 * degrading to the rendered poster image */
	doc = import_file("/test/wp/tst04/o11_anchoredchart.docx");
	TFPASS(doc);
	if (!doc)
		return;
	odt.clear();
	TFPASS(export_mem(doc, ".odt", odt));
	doc->unref();
	if (odt.empty())
		return;
	fp = fopen(tmp.c_str(), "wb");
	TFPASS(fp != nullptr);
	if (!fp)
		return;
	TFPASS(fwrite(odt.data(), 1, odt.size(), fp) == odt.size());
	fclose(fp);
	TFPASS(zip_member(tmp.c_str(), "content.xml", content));
	TFPASS(zip_member(tmp.c_str(), "Object_obj-chart-0/content.xml", obj));
	TFPASS(content.find("<draw:object") != std::string::npos);
	TFPASS(content.find("./Object_obj-chart-0/") != std::string::npos);
	TFPASS(content.find("<draw:image") == std::string::npos);
	TFPASS(obj.find("chart:class=\"chart:bar\"") != std::string::npos);
	TFPASS(obj.find("table:table-rows") != std::string::npos);
	unlink(tmp.c_str());
}

// ------------------------------------------------------------------
// WP02: header/footer groups import as PTX_SectionHdrFtr struxes
// instead of being swallowed; a footnote inside the header survives
// ------------------------------------------------------------------
TFTEST_MAIN("WP02 wpd headers and footers import")
{
	PD_Document *doc = import_file("/test/wp/tst04/wpd02_hdrftr.wpd");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("type=\"header\"") != std::string::npos);
	TFPASS(abwn.find("type=\"footer\"") != std::string::npos);
	// the body section references both hdrftr ids
	TFPASS(abwn.find("header=\"") != std::string::npos);
	TFPASS(abwn.find("footer=\"") != std::string::npos);
	// the footnote inside the header subdocument was not swallowed
	TFPASS(abwn.find("<foot ") != std::string::npos);
	TFPASS(abwn.find("footnote-id") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// WP03: insertBinaryObject feeds the box's cached PNG through the
// image pipeline; as-char anchors become inline images
// ------------------------------------------------------------------
TFTEST_MAIN("WP03 wpd embedded image imports")
{
	PD_Document *doc = import_file("/test/wp/tst04/wpd_img_char.wpd");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("<image dataid=") != std::string::npos);
	TFPASS(abwn.find("mime-type=\"image/png\"") != std::string::npos);
	doc->unref();

	// the page-anchored box lands as a positioned image frame
	doc = import_file("/test/wp/tst04/wpd_img_page.wpd");
	TFPASS(doc);
	if (!doc)
		return;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("frame-type:image") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// WP04: hyperlink + page-number field + comment + text box all map to
// real piece-table constructs
// ------------------------------------------------------------------
TFTEST_MAIN("WP04 wpd link/field/comment/textbox import")
{
	PD_Document *doc = import_file("/test/wp/tst04/wpd04.wpd");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("xlink:href=\"https://example.com/\"")
		   != std::string::npos);
	TFPASS(abwn.find("type=\"page_number\"") != std::string::npos);
	TFPASS(abwn.find("<ann ") != std::string::npos);
	TFPASS(abwn.find("<annotate") != std::string::npos);
	TFPASS(abwn.find("frame-type:textbox") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// WPCOV: synthetic WP6 kitchen sink (tools/mkwpdcov.py) — doc-summary
// metadata, header/footer variants, ordered+unordered+nested lists,
// foot/endnotes, two tables with cell fills/spans, paragraph and span
// properties, page/column breaks.  The summary packet also pins the
// dc:type-vs-dc:category metadata crash this fixture originally
// exposed.
// ------------------------------------------------------------------
TFTEST_MAIN("WPCOV wpd kitchen sink")
{
	PD_Document *doc = import_file("/test/wp/wpcov/cov_rich.wpd");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	// extended document summary -> document metadata
	TFPASS(abwn.find("<m key=\"dc.creator\">WP Author") != std::string::npos);
	TFPASS(abwn.find("<m key=\"dc.subject\">WP Subject") != std::string::npos);
	TFPASS(abwn.find("<m key=\"dc.publisher\">WP Publisher")
		   != std::string::npos);
	TFPASS(abwn.find("<m key=\"dc.type\">WP Category") != std::string::npos);
	TFPASS(abwn.find("<m key=\"abiword.keywords\">wpk1 wpk2")
		   != std::string::npos);
	TFPASS(abwn.find("<m key=\"dc.description\">WP abstract text")
		   != std::string::npos);
	// header/footer sections incl. the even variant; the footer
	// carries an inline page-number field from the display ref
	TFPASS(abwn.find("type=\"header\"") != std::string::npos);
	TFPASS(abwn.find("type=\"header-even\"") != std::string::npos);
	TFPASS(abwn.find("type=\"footer\"") != std::string::npos);
	TFPASS(abwn.find("type=\"page_number\"") != std::string::npos);
	// lists: bullet list + ordered list + a nested level
	TFPASS(count_of(abwn, "list_label") >= 6);
	TFPASS(abwn.find("list-style:5") != std::string::npos);
	TFPASS(abwn.find("level=\"2\"") != std::string::npos);
	TFPASS(abwn.find("Bullet") != std::string::npos);
	TFPASS(abwn.find("Nested") != std::string::npos);
	// notes
	TFPASS(abwn.find("type=\"footnote_ref\"") != std::string::npos);
	TFPASS(abwn.find("<foot ") != std::string::npos);
	TFPASS(abwn.find("type=\"endnote_ref\"") != std::string::npos);
	TFPASS(abwn.find("<endnote ") != std::string::npos);
	// two tables with cell fill + a spanning attach
	TFPASS(count_of(abwn, "<table") >= 2);
	TFPASS(abwn.find("background-color:ff0000") != std::string::npos);
	TFPASS(abwn.find("background-color:00ff00") != std::string::npos);
	TFPASS(abwn.find("right-attach:2") != std::string::npos);
	// paragraph + span properties
	TFPASS(abwn.find("text-align:center") != std::string::npos);
	TFPASS(abwn.find("text-align:right") != std::string::npos);
	TFPASS(abwn.find("tabstops:") != std::string::npos);
	TFPASS(abwn.find("font-weight:bold") != std::string::npos);
	TFPASS(abwn.find("text-decoration:underline") != std::string::npos);
	TFPASS(abwn.find("text-decoration:line-through") != std::string::npos);
	TFPASS(abwn.find("text-position:superscript") != std::string::npos);
	TFPASS(abwn.find("bgcolor:#ffff00") != std::string::npos);
	TFPASS(abwn.find("color:#ff3333") != std::string::npos);
	TFPASS(abwn.find("font-family:Coverage Serif") != std::string::npos);
	// section/column/page breaks
	TFPASS(abwn.find("columns:2") != std::string::npos);
	TFPASS(abwn.find("<cbr/>") != std::string::npos);
	TFPASS(abwn.find("<pbr/>") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// WPCOV: the same stream inside a structured container
// ("PerfectOffice_MAIN" member of a zip) drives the importer's
// isStructured()/getSubStreamByName() path
// ------------------------------------------------------------------
TFTEST_MAIN("WPCOV wpd structured container")
{
	PD_Document *doc = import_file("/test/wp/wpcov/cov_ole.wpd");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("<m key=\"dc.creator\">WP Author") != std::string::npos);
	TFPASS(abwn.find("Bullet") != std::string::npos);
	TFPASS(abwn.find("type=\"footnote_ref\"") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// MTH01: markdown $...$ and $$...$$ become PTO_Math objects
// ------------------------------------------------------------------
TFTEST_MAIN("MTH01 markdown math becomes PTO_Math")
{
	PD_Document *doc = import_file("/test/wp/tst04/math.md");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("<math ") != std::string::npos);
	TFPASS(abwn.find("display:inline") != std::string::npos);
	TFPASS(abwn.find("display:block") != std::string::npos);
	TFPASS(abwn.find("MathLatex") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// MTH02: LaTeX $...$ and equation environments become PTO_Math objects
// ------------------------------------------------------------------
TFTEST_MAIN("MTH02 latex math becomes PTO_Math")
{
	PD_Document *doc = import_file("/test/wp/tst04/math.tex");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	TFPASS(abwn.find("<math ") != std::string::npos);
	TFPASS(abwn.find("display:inline") != std::string::npos);
	TFPASS(abwn.find("display:block") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// MTH03: markdown export emits dollar-delimited LaTeX for math
// objects (round-trips through MTH01's importer)
// ------------------------------------------------------------------
TFTEST_MAIN("MTH03 markdown export emits math source")
{
	PD_Document *doc = import_file("/test/wp/tst04/math.md");
	TFPASS(doc);
	if (!doc)
		return;
	std::vector<unsigned char> md;
	TFPASS(export_mem(doc, ".md", md));
	std::string text(reinterpret_cast<const char *>(md.data()), md.size());
	// inline math comes back as $...$ latex
	TFPASS(text.find("$x^2") != std::string::npos);
	// display math as $$...$$
	TFPASS(text.find("$$") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// TST09: kitchen-sink RTF drives list tables, list overrides,
// revisions, annotations, cell shading, headers/footers, endnotes and
// field/metadata keyword paths through the RTF importer
// ------------------------------------------------------------------
TFTEST_MAIN("TST09 rtf kitchen sink")
{
	PD_Document *doc = import_file("/test/wp/tst09/kitchen.rtf");
	TFPASS(doc);
	if (!doc)
		return;
	std::string abwn;
	TFPASS(export_abwn(doc, abwn));
	// lists via listtable + listoverridetable
	TFPASS(count_of(abwn, "list_label") >= 4);
	// tracked changes: insertion + deletion
	TFPASS(abwn.find("<c revision=\"1{") != std::string::npos);
	TFPASS(abwn.find("<c revision=\"-2\"") != std::string::npos);
	// annotation + endnote anchor
	TFPASS(abwn.find("annotation=\"") != std::string::npos);
	TFPASS(abwn.find("endnote_ref") != std::string::npos);
	// tables with cell shading
	TFPASS(count_of(abwn, "<table") >= 2);
	TFPASS(abwn.find("background-color:ff0000") != std::string::npos);
	TFPASS(abwn.find("background-color:00ff00") != std::string::npos);
	// headers/footers incl. even/first variants, page fields
	TFPASS(abwn.find("header-first") != std::string::npos);
	TFPASS(abwn.find("header-even") != std::string::npos);
	TFPASS(abwn.find("footer-first") != std::string::npos);
	TFPASS(abwn.find("type=\"page_number\"") != std::string::npos);
	TFPASS(abwn.find("type=\"page_count\"") != std::string::npos);
	// date/time + metadata fields
	TFPASS(abwn.find("type=\"date\"") != std::string::npos);
	TFPASS(abwn.find("type=\"time\"") != std::string::npos);
	TFPASS(abwn.find("type=\"meta_title\"") != std::string::npos);
	doc->unref();
}

// ------------------------------------------------------------------
// ABW compat: document-compatibility-mode round-trips through the
// native format — the mode gate must see mode 14 documents as legacy
// ------------------------------------------------------------------
TFTEST_MAIN("ABW document-compatibility-mode round-trips")
{
	static const char * tpl =
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<abiword template=\"false\" file-format=\"1.1\" version=\"3.0\" "
		"xml:space=\"preserve\" props=\"document-compatibility-mode:%s\">"
		"<section><p style=\"Normal\">hello world</p></section></abiword>";

	for (const char * mode : {"14", "15"})
	{
		char buf[1024];
		snprintf(buf, sizeof buf, tpl, mode);
		std::string tmp = std::string("/tmp/compatmode_") +
			std::to_string(::getpid()) + "_" + mode + ".abw";
		FILE * fp = fopen(tmp.c_str(), "wb");
		TFPASS(fp != nullptr);
		if (!fp)
			continue;
		fwrite(buf, 1, strlen(buf), fp);
		fclose(fp);

		PD_Document * doc = new PD_Document;
		bool ok = doc->readFromFile(tmp.c_str(), IEFT_Unknown, nullptr) == UT_OK;
		TFPASS(ok);
		if (ok)
		{
			const PP_AttrProp * pAP = doc->getAttrProp();
			TFPASS(pAP != nullptr);
			const gchar * pszMode = nullptr;
			bool found = pAP && pAP->getProperty("document-compatibility-mode", pszMode);
			TFPASS(found);
			TFPASS(found && pszMode && 0 == strcmp(pszMode, mode));
		}
		doc->unref();
		unlink(tmp.c_str());
	}
}
