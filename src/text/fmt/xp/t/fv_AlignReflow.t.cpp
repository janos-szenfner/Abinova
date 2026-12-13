/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; indent-tabs-mode: t -*- */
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

/*
 * Headless coverage of paragraph alignment transitions (ALIGN01):
 * a line that was laid out justified keeps its inflated run widths
 * when the block's alignment changes to right/center/left, so the
 * line lays out wider than the column and right-aligned text is
 * pushed left of the text column into the margin/pasteboard.
 * These tests walk the real fp_Line/fp_Run geometry on a widget-less
 * GR_UnixCairoGraphics so no display is needed.
 */

#include "tf_test.h"

#include "pd_Document.h"
#include "pt_PieceTable.h"
#include "fl_DocLayout.h"
#include "fl_BlockLayout.h"
#include "fb_Alignment.h"
#include "fp_Line.h"
#include "fp_Run.h"
#include "fp_TextRun.h"
#include "fv_View.h"
#include "gr_UnixCairoGraphics.h"
#include "xap_App.h"
#include "xap_EditMethods.h"
#include "ev_EditMethod.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "ut_string_class.h"

#define TFSUITE "core.text.fmt.alignreflow"

namespace {

struct AlignView
{
	AlignView() = default;
	AlignView(const AlignView &) = delete;
	AlignView &operator=(const AlignView &) = delete;

	bool loadFile(const char *absPath)
	{
		doc = new PD_Document;
		if (doc->readFromFile(absPath, IEFT_Unknown, nullptr) != UT_OK)
		{
			doc->unref();
			doc = nullptr;
			return false;
		}
		return finish();
	}

	/* scratch document: one block per '\n' in `text` — same pattern
	 * as fv_EditOps.t.cpp */
	bool load(const std::string &text)
	{
		doc = new PD_Document;
		if (doc->createRawDocument() != UT_OK)
		{
			doc->unref();
			doc = nullptr;
			return false;
		}
		pt_PieceTable * pt = doc->getPieceTable();
		bool ok = pt->appendStrux(PTX_Section, PP_NOPROPS);
		const char *p = text.c_str();
		while (p)
		{
			const char *nl = strchr(p, '\n');
			ok = ok && pt->appendStrux(PTX_Block, PP_NOPROPS);
			UT_UCS4String s(p, nl ? static_cast<size_t>(nl - p)
								  : strlen(p));  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction
			if (s.length())
			{
				ok = ok && pt->appendSpan(s.ucs4_str(),
							static_cast<UT_uint32>(s.length()));
			}
			p = nl ? nl + 1 : nullptr;
		}
		if (!ok)
		{
			doc->unref();
			doc = nullptr;
			return false;
		}
		doc->finishRawCreation();
		return finish();
	}

	bool finish()
	{
		GR_UnixCairoAllocInfo ai(nullptr);
		graphics = XAP_App::getApp()->newGraphics(GRID_UNIX_PANGO, ai);
		if (!graphics)
			return false;
		layout = new FL_DocLayout(doc, graphics);
		view = new FV_View(XAP_App::getApp(), nullptr, layout);
		layout->fillLayouts();
		layout->formatAll();
		view->setWindowSize(800, 600);
		return layout->countPages() > 0;
	}

	~AlignView()
	{
		delete view;
		delete layout;
		delete graphics;
		if (doc)
			doc->unref();
	}

	PD_Document *doc = nullptr;
	GR_Graphics *graphics = nullptr;
	FL_DocLayout *layout = nullptr;
	FV_View *view = nullptr;
};

std::vector<fp_Line *> ar_blockLines(fl_BlockLayout * bl)
{
	std::vector<fp_Line *> lines;
	for (fp_Container * c = bl->getFirstContainer(); c;
		 c = static_cast<fp_Container *>(c->getNext()))
	{
		fp_Line * l = static_cast<fp_Line *>(c);
		lines.push_back(l);
		if (l->isLastLineInBlock())
			break;
	}
	return lines;
}

struct LineGeom
{
	UT_sint32 x0 = 0;	/* x of the first visible run */
	UT_sint32 x1 = 0;	/* right edge of the last visible run */
	UT_sint32 w = 0;	/* sum of visible run widths */
	UT_sint32 trail = 0;/* width of trailing spaces */
	bool seen = false;
};

LineGeom ar_measure(fp_Line * l)
{
	LineGeom g;
	g.w = l->calculateWidthOfLine();
	g.trail = l->calculateWidthOfTrailingSpaces();
	for (UT_sint32 i = 0; i < l->countRuns(); ++i)
	{
		fp_Run * r = l->getRunAtVisPos(i);
		if (!r || r->isHidden())
			continue;
		if (!g.seen)
		{
			g.x0 = r->getX();
			g.seen = true;
		}
		g.x1 = r->getX() + r->getWidth();
	}
	return g;
}

std::string ar_lineText(fp_Line * l)
{
	std::string out;
	for (UT_sint32 i = 0; i < l->countRuns(); ++i)
	{
		fp_Run * r = l->getRunAtVisPos(i);
		if (!r || r->isHidden() || r->getType() != FPRUN_TEXT)
			continue;
		fp_TextRun * tr = static_cast<fp_TextRun *>(r);
		std::vector<UT_UCS4Char> buf(tr->getLength() + 1, 0);
		UT_uint32 max = static_cast<UT_uint32>(buf.size());
		if (tr->getStr(buf.data(), max) != 0)
			continue;
		UT_UTF8String utf8;
		utf8.appendUCS4(buf.data(), max);
		out += utf8.utf8_str();
	}
	return out;
}

std::vector<UT_sint32> ar_splitOffsets(fp_TextRun * tr)
{
	std::vector<UT_sint32> offsets;
	for (UT_sint32 width = 1; width <= tr->getWidth(); ++width)
	{
		fp_RunSplitInfo si = {};
		si.iOffset = -1;
		if (tr->findMaxLeftFitSplitPoint(width, si) &&
			std::find(offsets.begin(), offsets.end(), si.iOffset) == offsets.end())
			offsets.push_back(si.iOffset);
	}
	return offsets;
}

bool ar_hasSplitAt(const std::vector<UT_sint32> & offsets, UT_sint32 offset)
{
	return std::find(offsets.begin(), offsets.end(), offset) != offsets.end();
}

/* justification distributes in layout units at the line level and in
 * pango units at the glyph level, so a reset line can differ from its
 * pre-justify width by a couple of layout units per space; anything
 * that tight still catches a line that stays inflated to the column */
const UT_sint32 AR_TOL = 60;

/* invoke a registered alignment verb the same way the ribbon button
 * and the Ctrl+L/E/R/J binding do — through the app's edit-method
 * container, not by poking the block property directly */
bool callAlignMethod(FV_View * v, const char * name)
{
	static EV_EditMethodContainer * s_emc = AP_GetEditMethods();
	EV_EditMethod * em =
		s_emc ? s_emc->findEditMethodByName(name) : nullptr;
	if (!em)
		return false;
	EV_EditMethodCallData cd;
	return em->Fn(v, &cd);
}

const char * const AR_METHODS[4] = {
	"alignLeft", "alignCenter", "alignRight", "alignJustify"
};
const char * const AR_PROPS[4] = {
	"left", "center", "right", "justify"
};

/* the column invariant, in a line's own coordinate space: no visible
 * run may start left of the text-area edge into the margin/pasteboard
 * and none may end right of the right text edge — except trailing
 * whitespace, which legitimately hangs off the visual end of the
 * line (the right edge for LTR, the left edge for RTL) */
void ar_assertInColumn(fp_Line * l, UT_BidiCharType dom)
{
	LineGeom g = ar_measure(l);
	if (!g.seen)
		return;
	const UT_sint32 lo = l->getLeftThick() -
		(dom == UT_BIDI_RTL ? g.trail : 0) - AR_TOL;
	const UT_sint32 hi = l->getMaxWidth() - l->getRightThick() +
		(dom == UT_BIDI_RTL ? 0 : g.trail) + AR_TOL;
	if (g.x0 < lo || g.x1 > hi)
	{
		fprintf(stderr, "BOUNDS x0=%d x1=%d lo=%d hi=%d lt=%d rt=%d "
				"maxW=%d trail=%d dom=%d nRuns=%d\n",
				g.x0, g.x1, lo, hi, l->getLeftThick(), l->getRightThick(),
				l->getMaxWidth(), g.trail, dom, l->countRuns());
		for (UT_sint32 i = 0; i < l->countRuns(); ++i)
		{
			fp_Run * r = l->getRunAtVisPos(i);
			if (!r)
				continue;
			fprintf(stderr, "  run[%d] type=%d x=%d w=%d hid=%d\n",
					i, r->getType(), r->getX(), r->getWidth(),
					r->isHidden() ? 1 : 0);
		}
	}
	TFPASS(g.x0 >= lo);
	TFPASS(g.x1 <= hi);
}

void ar_assertAllLines(fl_BlockLayout * bl)
{
	bool bad = false;
	std::vector<fp_Line *> lines = ar_blockLines(bl);
	for (fp_Line * l : lines)
	{
		LineGeom g = ar_measure(l);
		if (!g.seen)
			continue;
		const UT_sint32 lo = l->getLeftThick() -
			(bl->getDominantDirection() == UT_BIDI_RTL ? g.trail : 0) - AR_TOL;
		const UT_sint32 hi = l->getMaxWidth() - l->getRightThick() +
			(bl->getDominantDirection() == UT_BIDI_RTL ? 0 : g.trail) + AR_TOL;
		if (g.x0 < lo || g.x1 > hi)
			bad = true;
	}
	if (bad)
	{
		int li = 0;
		for (fp_Line * l : lines)
		{
			fprintf(stderr, "LINE %d maxW=%d x=%d\n", li++,
					l->getMaxWidth(), l->getX());
			for (UT_sint32 i = 0; i < l->countRuns(); ++i)
			{
				fp_Run * r = l->getRunAtVisPos(i);
				if (!r)
					continue;
				fprintf(stderr, "  run[%d] type=%d x=%d w=%d hid=%d "
						"off=%u len=%u\n", i, r->getType(), r->getX(),
						r->getWidth(), r->isHidden() ? 1 : 0,
						r->getBlockOffset(), r->getLength());
			}
		}
	}
	for (fp_Line * l : lines)
		ar_assertInColumn(l, bl->getDominantDirection());
}

}

TFTEST_MAIN("justify -> right/center/left clears stale justification")
{
	AlignView hv;
	std::string text;
	for (int i = 0; i < 80; ++i)
		text += "the quick brown fox jumps over lazy dog " +
			std::to_string(i) + " ";
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 3);
	if (lines.size() < 3)
		return;

	/* baseline geometry in left alignment */
	std::vector<LineGeom> nat;
	for (fp_Line * l : lines)
		nat.push_back(ar_measure(l));
	const UT_sint32 avail = lines[0]->getAvailableWidth();
	TFPASS(avail > 0);

	/* justify the paragraph: every non-last line must inflate to
	 * fill the column — this is the state that used to survive the
	 * next alignment change */
	TFPASS(v->setBlockFormat({"text-align", "justify"}));
	hv.layout->formatAll();
	lines = ar_blockLines(bl);
	TFPASS(lines.size() == nat.size());
	bool sawJustified = false;
	for (size_t i = 0; i + 1 < lines.size(); ++i)
	{
		LineGeom g = ar_measure(lines[i]);
		if (g.w > nat[i].w)
			sawJustified = true;
	}
	TFPASS(sawJustified);

	/* right: the inflated widths must be gone — the line width must
	 * return to the natural width and the laid-out text must end at
	 * the right edge of the text area */
	TFPASS(v->setBlockFormat({"text-align", "right"}));
	hv.layout->formatAll();
	lines = ar_blockLines(bl);
	for (size_t i = 0; i < lines.size(); ++i)
	{
		LineGeom g = ar_measure(lines[i]);
		const UT_sint32 rightEdge =
			lines[i]->getMaxWidth() - lines[i]->getRightThick();
		TFPASS(std::abs(g.w - nat[i].w) <= AR_TOL);
		TFPASS(std::abs(g.x0 - (rightEdge - (g.w - g.trail))) <= AR_TOL);
		TFPASS(g.x0 >= lines[i]->getLeftThick() - AR_TOL);
		TFPASS(g.x1 <= rightEdge + g.trail + AR_TOL);
	}

	/* center: same stale-width check plus symmetric placement */
	TFPASS(v->setBlockFormat({"text-align", "center"}));
	hv.layout->formatAll();
	lines = ar_blockLines(bl);
	for (size_t i = 0; i < lines.size(); ++i)
	{
		LineGeom g = ar_measure(lines[i]);
		const UT_sint32 extra = avail - g.w;
		const UT_sint32 expect =
			lines[i]->getLeftThick() + (extra > 0 ? extra / 2 : 0);
		TFPASS(std::abs(g.w - nat[i].w) <= AR_TOL);
		TFPASS(std::abs(g.x0 - expect) <= AR_TOL);
	}

	/* back to left and once more through justify to make sure the
	 * reset is repeatable, not a one-shot */
	TFPASS(v->setBlockFormat({"text-align", "left"}));
	hv.layout->formatAll();
	lines = ar_blockLines(bl);
	for (size_t i = 0; i < lines.size(); ++i)
	{
		LineGeom g = ar_measure(lines[i]);
		TFPASS(std::abs(g.w - nat[i].w) <= AR_TOL);
		TFPASS(g.x0 == lines[i]->getLeftThick());
	}

	TFPASS(v->setBlockFormat({"text-align", "justify"}));
	hv.layout->formatAll();
	TFPASS(v->setBlockFormat({"text-align", "right"}));
	hv.layout->formatAll();
	lines = ar_blockLines(bl);
	for (size_t i = 0; i < lines.size(); ++i)
	{
		LineGeom g = ar_measure(lines[i]);
		TFPASS(std::abs(g.w - nat[i].w) <= AR_TOL);
		TFPASS(g.x0 >= lines[i]->getLeftThick() - AR_TOL);
	}
}

TFTEST_MAIN("right-aligned text ends at the right edge in a bordered block")
{
	AlignView hv;
	std::string text;
	for (int i = 0; i < 40; ++i)
		text += "a bordered paragraph of words to wrap " +
			std::to_string(i) + " ";
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;

	/* thick borders so a missing left/right-thickness term shifts
	 * the layout well beyond the tolerance */
	TFPASS(v->setBlockFormat({
		"left-style", "solid",
		"left-color", "000000",
		"left-thickness", "20pt",
		"left-space", "10pt",
		"right-style", "solid",
		"right-color", "000000",
		"right-thickness", "20pt",
		"right-space", "10pt",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;
	TFPASS(lines[0]->getLeftThick() > AR_TOL);
	TFPASS(lines[0]->getRightThick() > AR_TOL);

	TFPASS(v->setBlockFormat({"text-align", "right"}));
	hv.layout->formatAll();
	lines = ar_blockLines(bl);
	for (fp_Line * l : lines)
	{
		LineGeom g = ar_measure(l);
		const UT_sint32 rightEdge =
			l->getMaxWidth() - l->getRightThick();
		/* the text must end at the right edge of the text area,
		 * not short of it by the left border thickness */
		TFPASS(g.x1 >= rightEdge - AR_TOL);
		TFPASS(g.x1 <= rightEdge + g.trail + AR_TOL);
		TFPASS(g.x0 >= l->getLeftThick() - AR_TOL);
	}
}

/* a line wider than the text area must not be pushed left of the
 * text boundary — Word keeps the overflow inside the column.  The
 * over-wide state the ALIGN01 screenshot showed (stale justification,
 * an unsplittable run) is forced directly so the initialize() clamp
 * is what gets exercised */
TFTEST_MAIN("right-align clamps an over-wide line at the left boundary")
{
	AlignView hv;
	std::string text;
	for (int i = 0; i < 80; ++i)
		text += "the quick brown fox jumps over lazy dog " +
			std::to_string(i) + " ";
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;

	TFPASS(v->setBlockFormat({"text-align", "right"}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;

	fb_Alignment * align = bl->getAlignment();
	TFPASS(align != nullptr);
	if (!align)
		return;
	TFPASS(align->getType() == FB_ALIGNMENT_RIGHT);

	bool sawClamped = false;
	for (fp_Line * l : lines)
	{
		const UT_sint32 avail = l->getAvailableWidth();
		const UT_sint32 iWidth =
			l->calculateWidthOfLine() - l->calculateWidthOfTrailingSpaces();
		if (l->countJustificationPoints() == 0)
			continue;

		/* inflate past the column — the state the ALIGN01 bug left a
		 * line in; the start position must clamp at the left text
		 * boundary, not go negative.  fp_Line::justify can stop
		 * distributing early when the point count runs out, so aim
		 * well past the edge */
		l->justify(avail - iWidth + avail);
		align->initialize(l);
		const UT_sint32 start = align->getStartPosition();
		TFPASS(start >= l->getLeftThick());
		if (start == l->getLeftThick())
			sawClamped = true;
		l->resetJustification(false);
	}
	TFPASS(sawClamped);

	/* and every right-aligned run must still start at or right of
	 * the left text boundary on the relayout */
	hv.layout->formatAll();
	for (fp_Line * l : ar_blockLines(bl))
	{
		LineGeom g = ar_measure(l);
		TFPASS(g.x0 >= l->getLeftThick() - AR_TOL);
	}
}

/* force the stale-justify bug shape directly: inflate a line's runs
 * the way a justify pass does, then re-lay it out under a non-justify
 * alignment — the layout must restore natural widths */
TFTEST_MAIN("layout clears stale justification on non-justify lines")
{
	AlignView hv;
	std::string text;
	for (int i = 0; i < 80; ++i)
		text += "the quick brown fox jumps over lazy dog " +
			std::to_string(i) + " ";
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;

	TFPASS(v->setBlockFormat({"text-align", "right"}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;

	/* natural right-aligned geometry */
	std::vector<LineGeom> nat;
	for (fp_Line * l : lines)
		nat.push_back(ar_measure(l));

	bool sawInflated = false;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		fp_Line * l = lines[i];
		const UT_sint32 avail = l->getAvailableWidth();
		const UT_sint32 iWidth =
			l->calculateWidthOfLine() - l->calculateWidthOfTrailingSpaces();
		const UT_sint32 extra = avail - iWidth;

		/* mimic a justify pass having left the runs stretched —
		 * the state a stale line carries into a right-align; a
		 * line with no justification points cannot inflate */
		if (extra > 0 && l->countJustificationPoints() > 0)
		{
			l->justify(extra);
			sawInflated = sawInflated ||
				l->calculateWidthOfLine() > nat[i].w;
		}

		l->layout();

		LineGeom g = ar_measure(l);
		/* without the reset in fp_Line::layout the inflated width
		 * stays and the line is pushed left of the column by
		 * exactly that inflation */
		TFPASS(std::abs(g.w - nat[i].w) <= AR_TOL);
		TFPASS(g.x0 >= l->getLeftThick() - AR_TOL);
		TFPASS(g.x1 <= l->getMaxWidth() - l->getRightThick() +
			   g.trail + AR_TOL);
	}
	TFPASS(sawInflated);
}

/* the last line of a justified block must not keep stretched
 * widths — it renders flush-left like Word's last line */
TFTEST_MAIN("justify initialize resets a stale last line")
{
	AlignView hv;
	std::string text;
	for (int i = 0; i < 80; ++i)
		text += "the quick brown fox jumps over lazy dog " +
			std::to_string(i) + " ";
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;

	TFPASS(v->setBlockFormat({"text-align", "justify"}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;

	fp_Line * last = lines.back();
	TFPASS(last->isLastLineInBlock());
	const UT_sint32 natW = last->calculateWidthOfLine();
	const UT_sint32 avail = last->getAvailableWidth();
	const UT_sint32 extra = avail -
		(natW - last->calculateWidthOfTrailingSpaces());
	TFPASS(extra > AR_TOL);

	/* inflate the last line the way a justify pass left it when it
	 * was not yet the last line — same formula as
	 * fb_Alignment_justify::initialize; distribution can stop early
	 * when the point count runs out, so assert on inflation itself */
	last->justify(extra);
	TFPASS(last->calculateWidthOfLine() > natW);

	last->layout();

	LineGeom g = ar_measure(last);
	TFPASS(std::abs(g.w - natW) <= AR_TOL);
	TFPASS(g.x0 >= last->getLeftThick() - AR_TOL);
}

/* ALIGN02: the four alignment verbs driven through the real
 * edit methods (the path the ribbon buttons and Ctrl+L/E/R/J
 * bindings take), on a plain and a bordered wrapped paragraph,
 * through every ordered pair of alignments — the transition
 * matrix.  After each transition every line's runs must sit
 * inside the text column and the block property must show the
 * verb actually landed. */
TFTEST_MAIN("alignment edit methods keep every line's runs inside the column")
{
	AlignView hv;
	std::string text;
	for (int i = 0; i < 80; ++i)
		text += "the quick brown fox jumps over lazy dog " +
			std::to_string(i) + " ";
	text += "\n";
	for (int i = 0; i < 60; ++i)
		text += "a bordered second paragraph wrapping " +
			std::to_string(i) + " ";
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl1 = v->getBlockAtPosition(2);
	TFPASS(bl1 != nullptr);
	if (!bl1)
		return;
	fl_BlockLayout * bl2 = bl1->getNextBlockInDocument();
	TFPASS(bl2 != nullptr);
	if (!bl2)
		return;

	v->setPoint(bl2->getPosition() + 2);
	TFPASS(v->setBlockFormat({
		"left-style", "solid",
		"left-color", "000000",
		"left-thickness", "20pt",
		"right-style", "solid",
		"right-color", "000000",
		"right-thickness", "20pt",
	}));
	hv.layout->formatAll();
	{
		std::vector<fp_Line *> bl2lines = ar_blockLines(bl2);
		TFPASS(!bl2lines.empty());
		if (!bl2lines.empty())
			TFPASS(bl2lines[0]->getLeftThick() > AR_TOL);
	}

	for (int from = 0; from < 4; ++from)
	{
		for (int to = 0; to < 4; ++to)
		{
			if (to == from)
				continue;
			for (fl_BlockLayout * bl : {bl1, bl2})
			{
				v->setPoint(bl->getPosition() + 2);
				TFPASS(callAlignMethod(v, AR_METHODS[from]));
				TFPASS(callAlignMethod(v, AR_METHODS[to]));
			}
			hv.layout->formatAll();
			for (fl_BlockLayout * bl : {bl1, bl2})
			{
				const char * al = bl->getProperty("text-align");
				TFPASS(al != nullptr);
				TFPASS(al && !strcmp(al, AR_PROPS[to]));
				ar_assertAllLines(bl);
			}
			/* right-align must reach the right text edge — a
			 * missing leftThick anchor lands the text a border's
			 * thickness short of it instead */
			if (to == 2)
			{
				for (fl_BlockLayout * bl : {bl1, bl2})
				{
					for (fp_Line * l : ar_blockLines(bl))
					{
						LineGeom g = ar_measure(l);
						if (!g.seen)
							continue;
						const UT_sint32 re = l->getMaxWidth() -
							l->getRightThick();
						TFPASS(g.x1 >= re - AR_TOL);
					}
				}
			}
			/* center must sit symmetric in the text area when the
			 * line does not fill it */
			if (to == 1)
			{
				for (fl_BlockLayout * bl : {bl1, bl2})
				{
					for (fp_Line * l : ar_blockLines(bl))
					{
						LineGeom g = ar_measure(l);
						if (!g.seen)
							continue;
						const UT_sint32 re = l->getMaxWidth() -
							l->getRightThick();
						const UT_sint32 extra =
							l->getAvailableWidth() - g.w;
						if (extra <= AR_TOL)
							continue;
						TFPASS(std::abs((g.x0 - l->getLeftThick()) -
								(re - g.x1)) <= 2 * AR_TOL);
					}
				}
			}
		}
	}
}

/* paragraph indents reshape the line's own geometry — first-line
 * indent narrows the first line, hanging indent widens it — but
 * the column invariant must hold for every line under every
 * alignment, and every line keeps the same column right edge */
TFTEST_MAIN("first-line and hanging indents keep aligned text in the column")
{
	AlignView hv;
	std::string a, b;
	for (int i = 0; i < 60; ++i)
		a += "first line indented paragraph words " +
			std::to_string(i) + " ";
	for (int i = 0; i < 60; ++i)
		b += "hanging indent paragraph of running text " +
			std::to_string(i) + " ";
	TFPASS(hv.load(a + "\n" + b));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * blA = v->getBlockAtPosition(2);
	TFPASS(blA != nullptr);
	if (!blA)
		return;
	fl_BlockLayout * blB = blA->getNextBlockInDocument();
	TFPASS(blB != nullptr);
	if (!blB)
		return;

	v->setPoint(blA->getPosition() + 2);
	TFPASS(v->setBlockFormat({"text-indent", "0.75in"}));
	v->setPoint(blB->getPosition() + 2);
	TFPASS(v->setBlockFormat({
		"margin-left", "0.9in",
		"text-indent", "-0.4in",
	}));
	hv.layout->formatAll();

	/* the indents must actually shape the lines, otherwise the
	 * geometry asserts below are measuring the wrong thing */
	std::vector<fp_Line *> la = ar_blockLines(blA);
	std::vector<fp_Line *> lb = ar_blockLines(blB);
	TFPASS(la.size() >= 2 && lb.size() >= 2);
	if (la.size() < 2 || lb.size() < 2)
		return;
	const UT_sint32 colRightA =
		la[0]->getX() + la[0]->getMaxWidth();
	const UT_sint32 colRightB =
		lb[0]->getX() + lb[0]->getMaxWidth();
	for (fp_Line * l : la)
		TFPASS(l->getX() + l->getMaxWidth() == colRightA);
	for (fp_Line * l : lb)
		TFPASS(l->getX() + l->getMaxWidth() == colRightB);
	TFPASS(la[0]->getX() > la[1]->getX());  /* first-line indent */
	TFPASS(lb[0]->getX() < lb[1]->getX());  /* hanging indent */

	for (const char * m : AR_METHODS)
	{
		for (fl_BlockLayout * bl : {blA, blB})
		{
			v->setPoint(bl->getPosition() + 2);
			TFPASS(callAlignMethod(v, m));
		}
		hv.layout->formatAll();
		ar_assertAllLines(blA);
		ar_assertAllLines(blB);
	}
}

/* tab runs participate in alignment: under every alignment the
 * laid-out runs must stay in the column, and under left-align the
 * run after a tab must land on the stop the line itself reports */
TFTEST_MAIN("tab stops keep aligned text inside the column")
{
	AlignView hv;
	std::string text = "aa\tbb\tcc ";
	for (int i = 0; i < 40; ++i)
		text += "tail words to wrap the line " + std::to_string(i) + " ";
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"tabstops", "2in/L,4.5in/R",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.empty())
		return;

	/* first line: find the first tab run and assert the run after
	 * it lands on the stop the line's own tab table reports */
	fp_Line * l0 = lines[0];
	fp_Run * tab = nullptr;
	fp_Run * after = nullptr;
	for (UT_sint32 i = 0; i < l0->countRuns(); ++i)
	{
		fp_Run * r = l0->getRunAtVisPos(i);
		if (!r || r->isHidden())
			continue;
		if (!tab && r->getType() == FPRUN_TAB)
		{
			tab = r;
			continue;
		}
		if (tab && !after)
			after = r;
	}
	TFPASS(tab != nullptr && after != nullptr);
	if (tab && after)
	{
		UT_sint32 iPos = 0;
		eTabType type = FL_TAB_LEFT;
		eTabLeader leader = FL_LEADER_NONE;
		TFPASS(l0->findNextTabStop(tab->getX(), iPos, type, leader));
		TFPASS(type == FL_TAB_LEFT);
		TFPASS(std::abs(after->getX() - iPos) <= AR_TOL);
	}

	for (const char * m : AR_METHODS)
	{
		v->setPoint(bl->getPosition() + 2);
		TFPASS(callAlignMethod(v, m));
		hv.layout->formatAll();
		ar_assertAllLines(bl);
	}
}

TFTEST_MAIN("a left tab whose text does not fit moves to the next line")
{
	AlignView hv;
	std::string text(60, 'a');
	text += '\t';
	text += std::string(30, 'b');
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"tabstops", "3in/L",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;

	int tabLine = -1;
	fp_Run * tab = nullptr;
	for (size_t l = 0; l < lines.size(); ++l)
	{
		for (UT_sint32 i = 0; i < lines[l]->countRuns(); ++i)
		{
			fp_Run * r = lines[l]->getRunAtVisPos(i);
			if (r && !r->isHidden() && r->getType() == FPRUN_TAB)
			{
				tabLine = static_cast<int>(l);
				tab = r;
			}
		}
	}
	TFPASS(tab != nullptr);
	TFPASS(tabLine == 1);
	if (tabLine == 1 && tab)
	{
		fp_Run * after = tab->getNextRun();
		TFPASS(after != nullptr && after->getLine() == lines[1]);
		if (after && after->getLine() == lines[1])
		{
			UT_sint32 iPos = 0;
			eTabType type = FL_TAB_LEFT;
			eTabLeader leader = FL_LEADER_NONE;
			TFPASS(lines[1]->findNextTabStop(lines[1]->getLeftThick(), iPos, type, leader));
			TFPASS(type == FL_TAB_LEFT);
			TFPASS(std::abs(after->getX() - iPos) <= AR_TOL);
		}
	}
}

TFTEST_MAIN("a modern right tab past the margin ends at the right indent")
{
	AlignView hv;
	TFPASS(hv.load("aa\tbbbb"));
	if (!hv.view)
		return;
	hv.doc->setProperties({"document-compatibility-mode", "15"});
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"tabstops", "20in/R",
		"margin-right", "0.75in",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(!lines.empty());
	if (lines.empty())
		return;
	TFPASS(bl->getRightMargin() > 0);
	fp_Run * tab = nullptr;
	fp_Run * after = nullptr;
	for (UT_sint32 i = 0; i < lines[0]->countRuns(); ++i)
	{
		fp_Run * r = lines[0]->getRunAtVisPos(i);
		if (!r || r->isHidden())
			continue;
		if (!tab && r->getType() == FPRUN_TAB)
		{
			tab = r;
			continue;
		}
		if (tab && !after)
			after = r;
	}
	TFPASS(tab != nullptr && after != nullptr);
	if (!tab || !after)
		return;
	UT_sint32 iPos = 0;
	eTabType type = FL_TAB_LEFT;
	eTabLeader leader = FL_LEADER_NONE;
	TFPASS(lines[0]->findNextTabStop(tab->getX(), iPos, type, leader));
	TFPASS(type == FL_TAB_RIGHT);
	TFPASS(std::abs(after->getX() + after->getWidth() - iPos) <= AR_TOL);
}

TFTEST_MAIN("a modern centre tab past the margin ends at the right indent")
{
	AlignView hv;
	TFPASS(hv.load("aa\tbbbb"));
	if (!hv.view)
		return;
	hv.doc->setProperties({"document-compatibility-mode", "15"});
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"tabstops", "20in/C",
		"margin-right", "0.75in",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(!lines.empty());
	if (lines.empty())
		return;
	fp_Run * tab = nullptr;
	fp_Run * after = nullptr;
	for (UT_sint32 i = 0; i < lines[0]->countRuns(); ++i)
	{
		fp_Run * r = lines[0]->getRunAtVisPos(i);
		if (!r || r->isHidden())
			continue;
		if (!tab && r->getType() == FPRUN_TAB)
		{
			tab = r;
			continue;
		}
		if (tab && !after)
			after = r;
	}
	TFPASS(tab != nullptr && after != nullptr);
	if (!tab || !after)
		return;
	UT_sint32 iPos = 0;
	eTabType type = FL_TAB_LEFT;
	eTabLeader leader = FL_LEADER_NONE;
	TFPASS(lines[0]->findNextTabStop(tab->getX(), iPos, type, leader));
	TFPASS(std::abs(after->getX() + after->getWidth() - iPos) <= AR_TOL);
}

TFTEST_MAIN("a hyphen before digits is a line-break opportunity")
{
	AlignView hv;
	TFPASS(hv.load("aaaaaaaa-123456789"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"margin-right", "5.3in",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;
	const std::string first = ar_lineText(lines[0]);
	const std::string second = ar_lineText(lines[1]);
	TFPASS(!first.empty() && first.back() == '-');
	TFPASS(!second.empty() && second.front() == '1');
}

TFTEST_MAIN("a hyphen before digits breaks across a formatting boundary")
{
	AlignView hv;
	TFPASS(hv.load("aaaaaaaa-123456789"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->cmdSelect(11, 20);
	TFPASS(v->setCharFormat({"font-weight", "bold"}));
	v->cmdUnselectSelection();
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"margin-right", "5.3in",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;
	const std::string first = ar_lineText(lines[0]);
	const std::string second = ar_lineText(lines[1]);
	TFPASS(!first.empty() && first.back() == '-');
	TFPASS(!second.empty() && second.front() == '1');
}

TFTEST_MAIN("no line break right after a slash")
{
	AlignView hv;
	TFPASS(hv.load("aaaaa abc/defghij"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"margin-right", "5.3in",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	bool splitAfterSlash = false;
	for (size_t i = 0; i + 1 < lines.size(); ++i)
	{
		const std::string first = ar_lineText(lines[i]);
		const std::string second = ar_lineText(lines[i + 1]);
		if (!first.empty() && first.back() == '/' &&
			!second.empty() && second.front() == 'd')
			splitAfterSlash = true;
	}
	TFPASS(!splitAfterSlash);
}

TFTEST_MAIN("a slash inside a Latin word is no line-break edge")
{
	AlignView hv;
	TFPASS(hv.load("aaaaa and/or"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"margin-right", "5.7in",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;
	const std::string second = ar_lineText(lines[1]);
	TFPASS(second.compare(0, 3, "and") == 0);
}

TFTEST_MAIN("a slash before Thai is a line-break opportunity")
{
	AlignView hv;
	TFPASS(hv.load("aaaaa abc/ภาษาไทยภาษาไทย"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"margin-right", "5.3in",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;
	const std::string first = ar_lineText(lines[0]);
	const std::string second = ar_lineText(lines[1]);
	TFPASS(!first.empty() && first.back() == '/');
	TFPASS(second.compare(0, strlen("ภ"), "ภ") == 0);
}

TFTEST_MAIN("a complex-script slash after Thai is a line-break opportunity")
{
	AlignView hv;
	TFPASS(hv.load("aaaaa ไทย/2563"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->cmdSelect(11, 12);
	TFPASS(v->setCharFormat({"complex-script", "1"}));
	v->cmdUnselectSelection();
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	hv.layout->formatAll();

	fp_Run * slash = nullptr;
	for (fp_Run * r = bl->getFirstRun(); r; r = r->getNextRun())
	{
		if (r->getType() == FPRUN_TEXT && r->getBlockOffset() == 9 &&
			r->getLength() == 1)
			slash = r;
	}
	TFPASS(slash != nullptr);
	if (!slash)
		return;
	TFPASS(slash->canBreakAfter());
}

TFTEST_MAIN("a complex-script slash before Thai can start the next line")
{
	AlignView hv;
	TFPASS(hv.load("abc/ภาษา"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->cmdSelect(5, 6);
	TFPASS(v->setCharFormat({"complex-script", "1"}));
	v->cmdUnselectSelection();
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	hv.layout->formatAll();

	fp_Run * slash = nullptr;
	fp_Run * before = nullptr;
	for (fp_Run * r = bl->getFirstRun(); r; r = r->getNextRun())
	{
		if (r->getType() == FPRUN_TEXT && r->getBlockOffset() == 3 &&
			r->getLength() == 1)
			slash = r;
		if (r->getType() == FPRUN_TEXT && r->getBlockOffset() == 0 &&
			r->getLength() == 3)
			before = r;
	}
	TFPASS(slash != nullptr && before != nullptr);
	if (!slash || !before)
		return;
	TFPASS(before->canBreakAfter());
}

TFTEST_MAIN("a slash outside the complex-script run cannot start the next line")
{
	AlignView hv;
	TFPASS(hv.load("abc/ภาษา"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->cmdSelect(2, 5);
	TFPASS(v->setCharFormat({"complex-script", "1"}));
	v->cmdUnselectSelection();
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	hv.layout->formatAll();

	fp_Run * before = nullptr;
	for (fp_Run * r = bl->getFirstRun(); r; r = r->getNextRun())
	{
		if (r->getType() == FPRUN_TEXT && r->getBlockOffset() == 0 &&
			r->getLength() == 3)
			before = r;
	}
	TFPASS(before != nullptr);
	if (!before)
		return;
	TFPASS(!before->canBreakAfter());
}

TFTEST_MAIN("a complex-script slash before Thai breaks inside one run")
{
	AlignView hv;
	TFPASS(hv.load("abc/ภาษา"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->cmdSelect(2, 10);
	TFPASS(v->setCharFormat({"complex-script", "1"}));
	v->cmdUnselectSelection();
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	hv.layout->formatAll();

	fp_TextRun * text = nullptr;
	for (fp_Run * r = bl->getFirstRun(); r; r = r->getNextRun())
	{
		if (r->getType() == FPRUN_TEXT && r->getBlockOffset() == 0 &&
			r->getLength() == 4)
			text = static_cast<fp_TextRun *>(r);
	}
	TFPASS(text != nullptr);
	if (!text)
		return;
	const std::vector<UT_sint32> offsets = ar_splitOffsets(text);
	TFPASS(ar_hasSplitAt(offsets, 2));
}

TFTEST_MAIN("a Latin-script slash before Thai does not break before inside one run")
{
	AlignView hv;
	TFPASS(hv.load("abc/ภาษา"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	hv.layout->formatAll();

	fp_TextRun * text = nullptr;
	for (fp_Run * r = bl->getFirstRun(); r; r = r->getNextRun())
	{
		if (r->getType() == FPRUN_TEXT && r->getBlockOffset() == 0 &&
			r->getLength() == 4)
			text = static_cast<fp_TextRun *>(r);
	}
	TFPASS(text != nullptr);
	if (!text)
		return;
	const std::vector<UT_sint32> offsets = ar_splitOffsets(text);
	TFPASS(!ar_hasSplitAt(offsets, 2));
}

TFTEST_MAIN("a complex-script slash after Thai breaks inside the following run")
{
	AlignView hv;
	TFPASS(hv.load("ไทย/2563"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->cmdSelect(2, 10);
	TFPASS(v->setCharFormat({"complex-script", "1"}));
	v->cmdUnselectSelection();
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	hv.layout->formatAll();

	fp_TextRun * text = nullptr;
	for (fp_Run * r = bl->getFirstRun(); r; r = r->getNextRun())
	{
		if (r->getType() == FPRUN_TEXT && r->getBlockOffset() == 3 &&
			r->getLength() == 5)
			text = static_cast<fp_TextRun *>(r);
	}
	TFPASS(text != nullptr);
	if (!text)
		return;
	const std::vector<UT_sint32> offsets = ar_splitOffsets(text);
	TFPASS(ar_hasSplitAt(offsets, 3));
}

TFTEST_MAIN("a Latin-script slash after Thai does not break inside the following run")
{
	AlignView hv;
	TFPASS(hv.load("ไทย/2563"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	hv.layout->formatAll();

	fp_TextRun * text = nullptr;
	for (fp_Run * r = bl->getFirstRun(); r; r = r->getNextRun())
	{
		if (r->getType() == FPRUN_TEXT && r->getBlockOffset() == 3 &&
			r->getLength() == 5)
			text = static_cast<fp_TextRun *>(r);
	}
	TFPASS(text != nullptr);
	if (!text)
		return;
	const std::vector<UT_sint32> offsets = ar_splitOffsets(text);
	TFPASS(!ar_hasSplitAt(offsets, 3));
}

TFTEST_MAIN("a Latin-script slash next to Thai keeps the ordinary no-break rule")
{
	AlignView hv;
	TFPASS(hv.load("aaaaa ไทย/2563"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->cmdSelect(11, 12);
	TFPASS(v->setCharFormat({"font-weight", "bold"}));
	v->cmdUnselectSelection();
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	hv.layout->formatAll();

	fp_Run * slash = nullptr;
	for (fp_Run * r = bl->getFirstRun(); r; r = r->getNextRun())
	{
		if (r->getType() == FPRUN_TEXT && r->getBlockOffset() == 9 &&
			r->getLength() == 1)
			slash = r;
	}
	TFPASS(slash != nullptr);
	if (!slash)
		return;
	TFPASS(!slash->canBreakAfter());
}

TFTEST_MAIN("a Latin-script slash before Thai cannot start the next line")
{
	AlignView hv;
	TFPASS(hv.load("abc/ภาษา"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->cmdSelect(5, 6);
	TFPASS(v->setCharFormat({"font-weight", "bold"}));
	v->cmdUnselectSelection();
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	hv.layout->formatAll();

	fp_Run * slash = nullptr;
	fp_Run * before = nullptr;
	for (fp_Run * r = bl->getFirstRun(); r; r = r->getNextRun())
	{
		if (r->getType() == FPRUN_TEXT && r->getBlockOffset() == 3 &&
			r->getLength() == 1)
			slash = r;
		if (r->getType() == FPRUN_TEXT && r->getBlockOffset() == 0 &&
			r->getLength() == 3)
			before = r;
	}
	TFPASS(slash != nullptr && before != nullptr);
	if (!slash || !before)
		return;
	TFPASS(!before->canBreakAfter());
}

TFTEST_MAIN("a row of hyphens wraps between hyphens")
{
	AlignView hv;
	TFPASS(hv.load("aaaaa ------------------------------bbbbbbbb"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"margin-right", "5.3in",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;
	const std::string first = ar_lineText(lines[0]);
	const std::string second = ar_lineText(lines[1]);
	TFPASS(!first.empty() && first.back() == '-');
	TFPASS(!second.empty() && second.front() == '-');
}

TFTEST_MAIN("a hyphen before a slash and a letter is a line-break opportunity")
{
	AlignView hv;
	TFPASS(hv.load("aaaaa abc-/Secrecy"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"margin-right", "5.3in",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;
	const std::string first = ar_lineText(lines[0]);
	const std::string second = ar_lineText(lines[1]);
	TFPASS(!first.empty() && first.back() == '-');
	TFPASS(!second.empty() && second.front() == '/');
}

TFTEST_MAIN("a full stop before a parenthesis is no line break")
{
	AlignView hv;
	TFPASS(hv.load("aaaaa x.(yyyyyyyy"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"margin-right", "5.3in",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;
	const std::string first = ar_lineText(lines[0]);
	const std::string second = ar_lineText(lines[1]);
	TFPASS(!second.empty() && second.front() == 'x');
}

/* the line breaker force-splits a word wider than the column at an
 * arbitrary character (fb_LineBreaker): the pieces fill the text
 * area exactly, so under every alignment — bordered, where the
 * anchors' leftThick term matters — every split piece must stay
 * inside the column and never shift left into the margin */
TFTEST_MAIN("an over-wide unbreakable word stays inside the column")
{
	AlignView hv;
	std::string text(600, 'w');
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"left-style", "solid",
		"left-color", "000000",
		"left-thickness", "20pt",
		"right-style", "solid",
		"right-color", "000000",
		"right-thickness", "20pt",
	}));
	hv.layout->formatAll();
	{
		std::vector<fp_Line *> lines = ar_blockLines(bl);
		TFPASS(lines.size() >= 2);
	}

	for (const char * m : AR_METHODS)
	{
		v->setPoint(bl->getPosition() + 2);
		TFPASS(callAlignMethod(v, m));
		hv.layout->formatAll();
		ar_assertAllLines(bl);
	}
}

/* RTL flips the semantics: right-align and justified lines anchor
 * at the RIGHT edge under WORK_BACKWARD, trailing spaces hang off
 * the LEFT edge.  Asymmetric borders make the pre-ALIGN01 anchors
 * visible — they measured from the wrong edge */
TFTEST_MAIN("an RTL block keeps aligned text inside the column")
{
	AlignView hv;
	std::string text;
	/* Hebrew, long enough to wrap several lines */
	for (int i = 0; i < 25; ++i)
		text += "שלום עולם זוהי פסקה ארוכה בעברית לבדיקת יישור ";
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"dom-dir", "rtl",
		"left-style", "solid",
		"left-color", "000000",
		"left-thickness", "30pt",
		"right-style", "solid",
		"right-color", "000000",
		"right-thickness", "8pt",
	}));
	hv.layout->formatAll();

	TFPASS(bl->getDominantDirection() == UT_BIDI_RTL);
	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.empty())
		return;
	TFPASS(lines[0]->getLeftThick() > lines[0]->getRightThick());

	for (int a = 0; a < 4; ++a)
	{
		v->setPoint(bl->getPosition() + 2);
		TFPASS(callAlignMethod(v, AR_METHODS[a]));
		hv.layout->formatAll();
		for (fp_Line * l : ar_blockLines(bl))
		{
			ar_assertInColumn(l, UT_BIDI_RTL);
			LineGeom g = ar_measure(l);
			if (!g.seen)
				continue;
			const UT_sint32 re =
				l->getMaxWidth() - l->getRightThick();
			/* right-align and non-last justified lines anchor at
			 * the right text edge; a start position measured from
			 * availableWidth alone lands a leftThick short of it */
			if (a == 2 || (a == 3 && !l->isLastLineInBlock()))
				TFPASS(g.x1 >= re - AR_TOL);
			/* left-align anchors at the left edge minus the
			 * trailing spaces that hang off it */
			if (a == 0)
				TFPASS(std::abs(g.x0 -
						(l->getLeftThick() - g.trail)) <= AR_TOL);
		}
	}
}

/* a list item's first line carries the label field, the label tab
 * and the hanging indent — alignment must keep all of it inside
 * the column just like a plain paragraph */
TFTEST_MAIN("list labels stay inside the column under alignment")
{
	AlignView hv;
	std::string rich;
	TFPASS(TF_Test::ensure_test_data("/test/wp/cov07/rich.abw", rich));
	TFPASS(hv.loadFile(rich.c_str()));
	if (!hv.view)
		return;
	FV_View * v = hv.view;

	std::vector<fl_BlockLayout *> listBlocks;
	for (fl_BlockLayout * b = hv.layout->findBlockAtPosition(2); b;
		 b = b->getNextBlockInDocument())
	{
		if (b->getAutoNum())
			listBlocks.push_back(b);
	}
	/* the fixture carries numbered, nested-numbered and bulleted
	 * items — the asserts below are meaningless without them */
	TFPASS(listBlocks.size() >= 3);
	if (listBlocks.empty())
		return;

	for (int a = 0; a < 4; ++a)
	{
		for (fl_BlockLayout * bl : listBlocks)
		{
			v->setPoint(bl->getPosition() + 1);
			TFPASS(callAlignMethod(v, AR_METHODS[a]));
		}
		hv.layout->formatAll();
		for (fl_BlockLayout * bl : listBlocks)
		{
			ar_assertAllLines(bl);
			for (fp_Line * l : ar_blockLines(bl))
			{
				/* the list-label field run must be present and
				 * inside the column too — that's the edge case:
				 * the label hangs in the outdent of the first line */
				for (UT_sint32 i = 0; i < l->countRuns(); ++i)
				{
					fp_Run * r = l->getRunAtVisPos(i);
					if (!r || r->isHidden() ||
						r->getType() != FPRUN_FIELD)
						continue;
					const UT_sint32 re = l->getMaxWidth() -
						l->getRightThick() + l->calculateWidthOfTrailingSpaces();
					TFPASS(r->getX() >=
						   l->getLeftThick() - l->calculateWidthOfTrailingSpaces() - AR_TOL);
					TFPASS(r->getX() + r->getWidth() <= re + AR_TOL);
				}
			}
		}
	}
}

TFTEST_MAIN("a line never starts with a small kana or the prolonged sound mark")
{
	/* JIS X 4051 kinsoku: small kana and the prolonged sound mark are
	 * non-starters. Pango already vetoes the break before them — pin
	 * the behavior so the platform contract cannot silently regress.
	 * small kana ゃ sits at index 4, the prolonged mark ー at 10 */
	AlignView hv;
	TFPASS(hv.load("\xe3\x81\x82\xe3\x81\x84\xe3\x81\x86\xe3\x81\x88\xe3\x82\x83\xe3\x81\x8a\xe3\x81\x8b\xe3\x81\x8d\xe3\x81\x8f\xe3\x81\x91\xe3\x83\xbc\xe3\x81\x93\xe3\x81\x95\xe3\x81\x97\xe3\x81\x99"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"margin-right", "5.5in",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	for (fp_Line * l : lines)
	{
		const std::string t = ar_lineText(l);
		if (t.empty())
			continue;
		/* no line starts with the small kana or the prolonged mark:
		 * the non-starter either joins the previous line or pulls its
		 * predecessor down with it */
		TFPASS(t.compare(0, 3, "\xe3\x82\x83") != 0);
		TFPASS(t.compare(0, 3, "\xe3\x83\xbc") != 0);
	}
	/* and the small kana/prolonged mark must never be orphaned from
	 * their predecessor across a line boundary: wherever ゃ sits at a
	 * line start the test above fails, so the joining must show up as
	 * a line ending in ゃ or carrying ゃ non-initially */
	bool foundJoined = false;
	for (fp_Line * l : lines)
	{
		const std::string t = ar_lineText(l);
		size_t pos = t.find("\xe3\x82\x83");
		if (pos != std::string::npos && pos > 0)
			foundJoined = true;
		if (!t.empty() && t.size() >= 3 &&
			t.compare(t.size() - 3, 3, "\xe3\x82\x83") == 0)
			foundJoined = true;
	}
	TFPASS(foundJoined);
}

TFTEST_MAIN("kinsoku non-starters cover the katakana phonetic extensions")
{
	/* U+31F0 KATAKANA LETTER SMALL KU at index 4 — the extensions
	 * ㇰ…ㇿ are non-starters like the ordinary small kana */
	AlignView hv;
	TFPASS(hv.load("\xe3\x82\xa2\xe3\x82\xa4\xe3\x82\xa6\xe3\x82\xa8\xe3\x87\xb0\xe3\x82\xaa\xe3\x82\xab\xe3\x82\xad\xe3\x82\xaf\xe3\x82\xb1\xe3\x82\xb3\xe3\x82\xb5\xe3\x82\xb7\xe3\x82\xb9"));
	if (!hv.view)
		return;
	FV_View * v = hv.view;
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"margin-right", "5.5in",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	for (fp_Line * l : lines)
	{
		const std::string t = ar_lineText(l);
		if (!t.empty())
			TFPASS(t.compare(0, 3, "\xe3\x87\xb0") != 0);
	}
}

TFTEST_MAIN("a hanging indent's first-line tab stays on its line")
{
	/* Word exception to break-before-tab: the structural first-line
	 * tab of a hanging-indent paragraph does not move to the next
	 * line when the label before it overruns its stop — moving it
	 * would collapse the hanging-indent layout entirely */
	AlignView hv;
	std::string text(20, 'a');
	text += '\t';
	text += std::string(90, 'b');
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"margin-left", "1in",
		"text-indent", "-1in",
		"margin-right", "4in",
		"tabstops", "1in/L",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;

	/* the tab must be on the FIRST line with its label, not pushed
	 * onto the continuation lines */
	fp_Run * tab = nullptr;
	int tabLine = -1;
	for (size_t l = 0; l < lines.size(); ++l)
		for (UT_sint32 i = 0; i < lines[l]->countRuns(); ++i)
		{
			fp_Run * r = lines[l]->getRunAtVisPos(i);
			if (r && !r->isHidden() && r->getType() == FPRUN_TAB)
			{
				tab = r;
				tabLine = static_cast<int>(l);
			}
		}
	TFPASS(tab != nullptr);
	TFPASS(tabLine == 0);

	/* and the first line must carry tab text after the label rather
	 * than the label standing alone */
	if (tabLine == 0)
	{
		const std::string first = ar_lineText(lines[0]);
		TFPASS(first.size() > 20);
	}
}

TFTEST_MAIN("a non-first tab in a hanging indent still moves with its text")
{
	/* only the structural first tab is exempt; a second tab that
	 * overruns follows the ordinary break-before-tab rule */
	AlignView hv;
	std::string text(4, 'a');
	text += '\t';
	text += std::string(30, 'b');
	text += '\t';
	text += std::string(40, 'c');
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	TFPASS(v->setBlockFormat({
		"margin-left", "1in",
		"text-indent", "-1in",
		"margin-right", "4in",
		"tabstops", "1in/L",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;
	/* count tabs per line: the first line must hold exactly one tab
	 * (the structural one); nothing is asserted about the second
	 * beyond it not being stranded ahead of the first */
	int tabsFirstLine = 0;
	for (UT_sint32 i = 0; i < lines[0]->countRuns(); ++i)
	{
		fp_Run * r = lines[0]->getRunAtVisPos(i);
		if (r && !r->isHidden() && r->getType() == FPRUN_TAB)
			++tabsFirstLine;
	}
	TFPASS(tabsFirstLine == 1);
}

TFTEST_MAIN("left tab stop past the right indent wraps with its text")
{
	AlignView hv;
	std::string text(6, 'a');
	text += '\t';
	text += std::string(30, 'b');
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;
	/* Narrow column, tab stop at 4in — past the right indent. Word
	 * sends such a tab to the next line together with its text even
	 * though the label before it is short. */
	TFPASS(v->setBlockFormat({
		"margin-right", "4in",
		"tabstops", "4in/L",
		"text-align", "left",
	}));
	hv.layout->formatAll();

	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;

	/* The first line carries only the label. */
	int tabLine = -1;
	for (size_t l = 0; l < lines.size(); ++l)
		for (UT_sint32 i = 0; i < lines[l]->countRuns(); ++i)
		{
			fp_Run * r = lines[l]->getRunAtVisPos(i);
			if (r && !r->isHidden() && r->getType() == FPRUN_TAB)
			{
				tabLine = static_cast<int>(l);
				break;
			}
		}
	TFPASS(tabLine == 1);

	/* The tab text starts on the tab's line, not on the label line. */
	std::string first = ar_lineText(lines[0]);
	TFPASS(first.find('b') == std::string::npos);
	TFPASS(ar_lineText(lines[1]).find('b') != std::string::npos);
}

TFTEST_MAIN("negative justification shrinks a line's spaces")
{
	AlignView hv;
	std::string text;
	for (int i = 0; i < 40; ++i)
		text += "the quick brown fox jumps over lazy dog " +
			std::to_string(i) + " ";
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;

	hv.layout->formatAll();
	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;

	fp_Line * l = lines[0];
	LineGeom nat = ar_measure(l);
	TFPASS(l->countJustificationPoints() > 0);

	/* shrink by a small negative amount: the line width must drop
	 * by close to that amount (per-space distribution rounds) */
	const UT_sint32 shrink = 120;
	l->justify(-shrink);
	LineGeom shrunk = ar_measure(l);
	TFPASS(shrunk.w < nat.w);
	TFPASS(std::abs((nat.w - shrunk.w) - shrink) <= 20);

	/* reset must restore the natural width exactly */
	l->resetJustification(false);
	l->resetJustification(true);
	LineGeom back = ar_measure(l);
	TFPASS(std::abs(back.w - nat.w) <= AR_TOL);

	/* expansion still works and is unchanged */
	l->justify(150);
	LineGeom wide = ar_measure(l);
	TFPASS(wide.w > nat.w);
	TFPASS(std::abs((wide.w - nat.w) - 150) <= 20);
	l->resetJustification(true);
}

TFTEST_MAIN("legacy compatibility mode never shrinks spaces")
{
	AlignView hv;
	std::string text;
	for (int i = 0; i < 40; ++i)
		text += "the quick brown fox jumps over lazy dog " +
			std::to_string(i) + " ";
	TFPASS(hv.load(text));
	if (!hv.view)
		return;
	FV_View * v = hv.view;
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	TFPASS(bl != nullptr);
	if (!bl)
		return;

	hv.doc->setProperties({"document-compatibility-mode", "14"});
	hv.layout->formatAll();
	std::vector<fp_Line *> lines = ar_blockLines(bl);
	TFPASS(lines.size() >= 2);
	if (lines.size() < 2)
		return;

	fp_Line * l = lines[0];
	LineGeom nat = ar_measure(l);

	/* mode 14: a negative amount is ignored entirely */
	l->justify(-120);
	LineGeom after = ar_measure(l);
	TFPASS(std::abs(after.w - nat.w) <= AR_TOL);
}

namespace {

/* words on the first line of a justified/left block, measured by
 * spaces in the extracted line text */
int ar_lineWords(fp_Line * l, std::string &textOut)
{
	textOut = ar_lineText(l);
	int words = 0;
	for (char c : textOut)
		if (c == ' ')
			++words;
	return words;
}

struct ShrinkScene
{
	int words = 0;
	int lines = 0;
	UT_sint32 width = 0;
	UT_sint32 trail = 0;
	UT_sint32 avail = 0;
};

bool ar_scene(AlignView &hv, const char *margin, const char *align,
			  const char *compatMode, ShrinkScene &sc)
{
	std::string text;
	for (int i = 0; i < 60; ++i)
		text += "aaaa bbbb cccc dddd ";
	if (!hv.load(text))
		return false;
	if (!hv.view)
		return false;
	if (compatMode)
		hv.doc->setProperties({"document-compatibility-mode", compatMode});
	FV_View * v = hv.view;
	v->setPoint(2);
	fl_BlockLayout * bl = v->getBlockAtPosition(2);
	if (!bl)
		return false;
	if (!v->setBlockFormat({
		"margin-right", margin,
		"text-align", align,
	}))
		return false;
	hv.layout->formatAll();
	std::vector<fp_Line *> lines = ar_blockLines(bl);
	if (lines.empty())
		return false;
	std::string t0;
	sc.words = ar_lineWords(lines[0], t0);
	sc.lines = static_cast<int>(lines.size());
	LineGeom g = ar_measure(lines[0]);
	sc.width = g.w;
	sc.trail = g.trail;
	sc.avail = lines[0]->getAvailableWidth();
	return true;
}

}

TFTEST_MAIN("justified lines shrink to fit one more word in modern mode")
{
	/* sweep column widths: legacy-justified, left-aligned modern and
	 * left-aligned legacy must break identically everywhere (no
	 * shrinking outside modern justification); modern-justified may
	 * only ever fit MORE words, never fewer; and the shrink window
	 * must actually engage for some widths */
	bool sawShrink = false;
	for (double marg = 2.0; marg < 6.0; marg += 0.4)
	{
		char buf[32];
		snprintf(buf, sizeof buf, "%.2fin", marg);

		ShrinkScene j14, j15, l14, l15;
		{
			AlignView hv;
			TFPASS(ar_scene(hv, buf, "justify", "14", j14));
		}
		{
			AlignView hv;
			TFPASS(ar_scene(hv, buf, "justify", "15", j15));
		}
		{
			AlignView hv;
			TFPASS(ar_scene(hv, buf, "left", "14", l14));
		}
		{
			AlignView hv;
			TFPASS(ar_scene(hv, buf, "left", "15", l15));
		}

		TFPASS(j14.words == l14.words);
		TFPASS(j14.words == l15.words);
		TFPASS(j15.words >= j14.words);
		if (j15.words > j14.words)
			sawShrink = true;
	}
	TFPASS(sawShrink);
}

TFTEST_MAIN("leading spaces are not justification points")
{
	/* spaces before the line's first character keep their width in
	 * justified lines (Word): identical content with and without
	 * leading indentation must count the same justification points —
	 * the four leading spaces add none, while the interior spaces
	 * still count */
	auto countFirst = [](AlignView &hv, const char *text, UT_uint32 &out) -> bool
	{
		if (!hv.load(text) || !hv.view)
			return false;
		FV_View * v = hv.view;
		v->setPoint(2);
		fl_BlockLayout * bl = v->getBlockAtPosition(2);
		if (!bl)
			return false;
		hv.layout->formatAll();
		std::vector<fp_Line *> lines = ar_blockLines(bl);
		if (lines.empty())
			return false;
		out = lines[0]->countJustificationPoints();
		return true;
	};

	UT_uint32 plain = 0, indented = 0, moreInterior = 0;
	{
		AlignView hv;
		TFPASS(countFirst(hv, "aa bb cc", plain));
	}
	{
		AlignView hv;
		TFPASS(countFirst(hv, "    aa bb cc", indented));
	}
	{
		AlignView hv;
		TFPASS(countFirst(hv, "    aa bb cc dd", moreInterior));
	}
	TFPASS(plain == 2);
	TFPASS(indented == plain);
	TFPASS(moreInterior == plain + 1);
}

TFTEST_MAIN("a justified line never shrinks spaces before its last tab")
{
	/* Word shrinks a tabbed line counting only the spaces after its
	 * last tab. A scene whose post-tab content is one spaceless word
	 * therefore has no shrink budget at all on the tab line — pre-tab
	 * spaces never compress — so modern-justified breaking must be
	 * identical to left-aligned breaking at every column width (any
	 * divergence would be a shrink fed by the pre-tab spaces) */
	for (double marg = 2.0; marg < 6.0; marg += 0.4)
	{
		char buf[32];
		snprintf(buf, sizeof buf, "%.2fin", marg);

		std::string lineText[2];
		int nlines[2] = {0, 0};
		for (int a = 0; a < 2; ++a)
		{
			AlignView hv;
			std::string text = "aaaa bbbb cccc dddd\t";
			text += "wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww";
			text += " aaaa bbbb cccc dddd aaaa bbbb cccc dddd";
			TFPASS(hv.load(text));
			if (!hv.view)
				return;
			hv.doc->setProperties({"document-compatibility-mode", "15"});
			FV_View * v = hv.view;
			v->setPoint(2);
			fl_BlockLayout * bl = v->getBlockAtPosition(2);
			TFPASS(bl != nullptr);
			if (!bl)
				return;
			TFPASS(v->setBlockFormat({
				"margin-right", buf,
				"text-align", a ? "left" : "justify",
			}));
			hv.layout->formatAll();
			std::vector<fp_Line *> lines = ar_blockLines(bl);
			TFPASS(lines.size() >= 2);
			if (lines.size() < 2)
				return;
			lineText[a] = ar_lineText(lines[0]);
			nlines[a] = static_cast<int>(lines.size());
		}
		/* the break positions are the invariant, not the widths —
		 * justification stretches line width regardless */
		TFPASS(lineText[0] == lineText[1]);
		TFPASS(nlines[0] == nlines[1]);
	}
}

TFTEST_MAIN("a shrunk line compresses back inside the column")
{
	/* margin 3.80in is inside the shrink window for this text: the
	 * modern-justified first line keeps one more word than legacy,
	 * and negative justification then compresses its spaces so the
	 * laid-out line ends at the right edge instead of overflowing */
	ShrinkScene j14, j15;
	{
		AlignView hv;
		TFPASS(ar_scene(hv, "3.80in", "justify", "14", j14));
	}
	{
		AlignView hv;
		TFPASS(ar_scene(hv, "3.80in", "justify", "15", j15));
	}
	TFPASS(j15.words > j14.words);

	/* content width (less trailing spaces, which hang) sits within
	 * a small tolerance of the available width — the spaces absorbed
	 * the overrun rather than the text sticking out past the edge */
	UT_sint32 content = j15.width - j15.trail;
	TFPASS(std::abs(content - j15.avail) <= 30);
}
