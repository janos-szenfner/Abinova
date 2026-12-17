/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; -*- */

/* AbiSource
 * 
 * Copyright (C) 2008 Firat Kiyak <firatkiyak@gmail.com>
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


// Class definition include
#include "ie_exp_OpenXML.h"
#include "ut_docprotect.h"

// Abiword includes
#include "ut_std_string.h"
#include "ut_raii.h"
#include "pd_Document.h"

// External includes
#include <cstring>
#include <ctime>

namespace {

/*
 * Drop the caller's reference on a GsfOutput/GsfOutfile handle,
 * closing the stream first if it is still open, and clear the
 * pointer so it cannot be released twice.
 */
template <typename T>
void s_release_gsf_output(T*& output)
{
	if (!output)
		return;
	GsfOutput* out = GSF_OUTPUT(output);
	if (!gsf_output_is_closed(out))
		gsf_output_close(out);
	g_object_unref(G_OBJECT(output));
	output = nullptr;
}

/*
 * True when the value looks like an ISO-8601/W3CDTF date-time
 * ("2024-03-15T10:30:00Z" or "2024-03-15").  Word requires typed
 * xsd:dateTime values for dcterms dates, so anything else is skipped
 * rather than written out malformed.
 */
bool _looksLikeISODate(const std::string & val)
{
	if (val.size() < 10)
		return false;
	return g_ascii_isdigit(val[0]) && g_ascii_isdigit(val[1]) &&
		g_ascii_isdigit(val[2]) && g_ascii_isdigit(val[3]) &&
		val[4] == '-' && g_ascii_isdigit(val[5]) && g_ascii_isdigit(val[6]) &&
		val[7] == '-' && g_ascii_isdigit(val[8]) && g_ascii_isdigit(val[9]);
}

std::string _escape(const std::string & val)
{
	return UT_escapeXML(val);
}

} // anonymous namespace

/**
 * Constructor
 */
IE_Exp_OpenXML::IE_Exp_OpenXML (PD_Document * pDocument)
  : IE_Exp (pDocument), 
	m_pDoc(pDocument),
	root(nullptr),
	relsDir(nullptr),
	wordDir(nullptr),
	wordRelsDir(nullptr),
	wordMediaDir(nullptr),
	wordChartsDir(nullptr),
	contentTypesStream(nullptr),
	relStream(nullptr),
	wordRelStream(nullptr),
	documentStream(nullptr),
	settingsStream(nullptr),
	stylesStream(nullptr),
	numberingStream(nullptr),
	headerStream(nullptr),
	footerStream(nullptr),
	footnoteStream(nullptr),
	endnoteStream(nullptr),
	commentStream(nullptr),
	isOverline(false),
	m_iDelDepth(0)
{
}

/**
 * Destructor
 */
IE_Exp_OpenXML::~IE_Exp_OpenXML ()
{
	_cleanup();
}

/**
 * Export the OOXML document here
 */
UT_Error IE_Exp_OpenXML::_writeDocument ()
{
	UT_Error err = UT_SAVE_EXPORTERROR;
	
	IE_Exp_OpenXML_Listener* listener = new IE_Exp_OpenXML_Listener(getDoc());

	OXML_Document* doc_ptr = listener->getDocument();
	
	if(doc_ptr)
		err = doc_ptr->serialize(this);
		
	DELETEP(listener);

	return err;	
}

/**
 * Starts exporting the OXML_Document object
 */
UT_Error IE_Exp_OpenXML::startDocument()
{
	GError *err = nullptr;
	UT_Error error = UT_OK;

	GsfOutput* sink = getFp();

	if(!sink)
		return UT_SAVE_EXPORTERROR;

	/* gsf_outfile_zip_new refs the sink itself; m_fp's reference stays
	 * with the exporter and is released by IE_Exp::_closeFile() */
	root = gsf_outfile_zip_new(sink, &err);

	if(err || !root)
	{
		UT_DEBUGMSG(("FRT: ERROR, Zip root file couldn't be created\n"));
		g_clear_error(&err);
		return UT_IE_COULDNOTWRITE;
	}

	error = startEndnotes();
	if(error != UT_OK)
		return error;

	error = startComments();
	if(error != UT_OK)
		return error;

	error = startFootnotes();
	if(error != UT_OK)
		return error;

	error = startHeaders();
	if(error != UT_OK)
		return error;

	error = startFooters();
	if(error != UT_OK)
		return error;

	error = startContentTypes();
	if(error != UT_OK)
		return error;

	error = startRelations();
	if(error != UT_OK)
		return error;

	error = startWordRelations();
	if(error != UT_OK)
		return error;

	error = startWordMedia();
	if(error != UT_OK)
		return error;

	error = _writeDocProps();
	if(error != UT_OK)
		return error;

	error = startMainPart();
	if(error != UT_OK)
		return error;

	error = startSettings();
	if(error != UT_OK)
		return error;

	error = startStyles();
	if(error != UT_OK)
		return error;

	error = startNumbering();
	if(error != UT_OK)
		return error;

	return UT_OK;	
}

/**
 * Finishes exporting OXML_Document object
 */
UT_Error IE_Exp_OpenXML::finishDocument()
{
	UT_Error error = UT_OK;

	error = finishMainPart();
	if(error != UT_OK)
		return error;

	error = finishSettings();
	if(error != UT_OK)
		return error;

	error = finishNumbering();
	if(error != UT_OK)
		return error;

	error = finishStyles();
	if(error != UT_OK)
		return error;

	error = _writeFontTable();
	if(error != UT_OK)
		return error;

	error = finishWordMedia();
	if(error != UT_OK)
		return error;

	error = finishWordCharts();
	if(error != UT_OK)
		return error;

	error = finishPackageParts();
	if(error != UT_OK)
		return error;

	error = finishWordRelations();
	if(error != UT_OK)
		return error;

	error = finishRelations();
	if(error != UT_OK)
		return error;

	error = finishContentTypes();
	if(error != UT_OK)
		return error;

	error = finishHeaders();
	if(error != UT_OK)
		return error;

	error = finishFooters();
	if(error != UT_OK)
		return error;

	error = finishFootnotes();
	if(error != UT_OK)
		return error;

	error = finishEndnotes();
	if(error != UT_OK)
		return error;

	error = finishComments();
	if(error != UT_OK)
		return error;

	if(!gsf_output_close(GSF_OUTPUT(root)))
	{
		UT_DEBUGMSG(("FRT: ERROR, zip root file couldn't be closed\n"));
		return UT_SAVE_EXPORTERROR;
	}

	s_release_gsf_output(root);

	return UT_OK;
}

/**
 * Starts exporting the OXML_Section object's properties
 */
UT_Error IE_Exp_OpenXML::startSectionProperties()
{
	return writeTargetStream(TARGET_DOCUMENT, "<w:sectPr>");
}

/**
 * Finishes exporting the OXML_Section object's properties
 */
UT_Error IE_Exp_OpenXML::finishSectionProperties()
{
	return writeTargetStream(TARGET_DOCUMENT, "</w:sectPr>");
}

/**
 * Starts exporting the OXML_Element_Paragraph object
 */
UT_Error IE_Exp_OpenXML::startParagraph(int target)
{
	return writeTargetStream(target, "<w:p>");
}

/**
 * Finishes exporting the OXML_Element_Paragraph object
 */
UT_Error IE_Exp_OpenXML::finishParagraph(int target)
{
	return writeTargetStream(target, "</w:p>");
}

/**
 * Starts exporting the OXML_Element_Text object
 */
UT_Error IE_Exp_OpenXML::startText(int target)
{
	if(isOverline)
	{
		return writeTargetStream(target, "<w:fldChar w:fldCharType=\"begin\"/></w:r><w:r><w:instrText xml:space=\"preserve\"> EQ \\x \\to(");
	}
	else if(inDeletedScope())
	{
		// CT_TrackChange w:del payloads use w:delText, not w:t
		return writeTargetStream(target, "<w:delText xml:space=\"preserve\">");
	}
	else
	{
		return writeTargetStream(target, "<w:t xml:space=\"preserve\">");
	}
}

/**
 * Writes the actual content of OXML_Element_Text object
 */
UT_Error IE_Exp_OpenXML::writeText(int target, const UT_UCS4Char* text, bool list)
{
	// This shouldn't happen, but if it does just return UT_OK
	// to prevent export errors
	UT_return_val_if_fail(text, UT_OK);

	UT_uint32 len = UT_UCS4_strlen(text);

	UT_UTF8String sEscText;
	sEscText.reserve(len);

	const UT_UCS4Char* pText;
	for(pText = text; pText < text + len; pText++)
	{
		// Skipping first tab character of list element
		if(list && pText == text && *pText == '\t')
		{
			continue;
		}

		switch(*pText)
		{
			// any other special handling needed?

			default:

				if((*pText >= 0x20 && *pText != 0x7f) ||
					(*pText == '\n' || *pText == '\r' || *pText == '\t'))
				{
					sEscText.appendUCS4(pText, 1);
				}
				else
				{
					xxx_UT_DEBUGMSG(("OOXML export: dropping character (%d)\n", *pText));
				}
		}
	}

	sEscText.escapeXML();

	return writeTargetStream(target, sEscText.utf8_str());
}

/**
 * Finishes exporting the OXML_Element_Text object
 */
UT_Error IE_Exp_OpenXML::finishText(int target)
{
	if(isOverline)
	{
		return writeTargetStream(target, ") </w:instrText></w:r><w:r><w:fldChar w:fldCharType=\"end\"/>");
	}
	else if(inDeletedScope())
	{
		return writeTargetStream(target, "</w:delText>");
	}
	else
	{
		return writeTargetStream(target, "</w:t>");
	}
}

/**
 * Starts exporting the OXML_Element_Math object
 */
UT_Error IE_Exp_OpenXML::startMath()
{
    return writeTargetStream(TARGET_DOCUMENT, "<m:oMathPara>");
}

/**
 * Writes the actual content of OXML_Element_Math object
 */
UT_Error IE_Exp_OpenXML::writeMath(const char* omml)
{
    std::string str;
    str.assign(omml);
    return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Finishes exporting the OXML_Element_Math object
 */
UT_Error IE_Exp_OpenXML::finishMath()
{
    return writeTargetStream(TARGET_DOCUMENT, "</m:oMathPara>");
}

/**
 * Starts exporting the OXML_Element_Run object
 */
UT_Error IE_Exp_OpenXML::startRun(int target)
{
	return writeTargetStream(target, "<w:r>");
}

/**
 * Finishes exporting the OXML_Element_Run object
 */
UT_Error IE_Exp_OpenXML::finishRun(int target)
{
	isOverline = false;
	return writeTargetStream(target, "</w:r>");
}

/**
 * Starts exporting the OXML_Element_Run object's properties
 */
UT_Error IE_Exp_OpenXML::startRunProperties(int target)
{
	return writeTargetStream(target, "<w:rPr>");
}

/**
 * Finishes exporting the OXML_Element_Run object's properties
 */
UT_Error IE_Exp_OpenXML::finishRunProperties(int target)
{
	return writeTargetStream(target, "</w:rPr>");
}

/* Tracked-change element attributes: w:id is the piece-table
 * revision id; w:author and w:date come from the document's
 * AD_Revision record (both are optional in the schema and omitted
 * when unknown).  w:name links a w:moveFrom/w:moveTo pair. */
std::string IE_Exp_OpenXML::_revisionTagAttrs(UT_uint32 revId, const gchar* name)
{
	std::string s(" w:id=\"");
	s += UT_std_string_sprintf("%u", revId);
	s += "\"";

	if(m_pDoc)
	{
		UT_sint32 idx = m_pDoc->getRevisionIndxFromId(revId);
		if(idx >= 0)
		{
			const AD_Revision & rev = m_pDoc->getRevisions()[idx];

			if(!rev.getAuthor().empty())
			{
				s += " w:author=\"";
				s += UT_escapeXML(rev.getAuthor());
				s += "\"";
			}

			time_t tStart = rev.getStartTime();
			if(tStart > 0)
			{
				struct tm tmv;
				char buf[32];
#ifdef _WIN32
				// no gmtime_r on mingw; gmtime_s has swapped args
				if(gmtime_s(&tmv, &tStart) == 0 &&
#else
				if(gmtime_r(&tStart, &tmv) &&
#endif
				   strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tmv))
				{
					s += " w:date=\"";
					s += buf;
					s += "\"";
				}
			}
		}
	}

	if(name && *name)
	{
		s += " w:name=\"";
		s += UT_escapeXML(name);
		s += "\"";
	}

	return s;
}

UT_Error IE_Exp_OpenXML::_writeRevisionTag(int target, const char* tag,
										   UT_uint32 revId, const gchar* name,
										   bool bEmpty)
{
	std::string str("<w:");
	str += tag;
	str += _revisionTagAttrs(revId, name);
	str += bEmpty ? "/>" : ">";
	return writeTargetStream(target, str.c_str());
}

/**
 * Opens a tracked-change element (w:ins / w:del / w:moveFrom /
 * w:moveTo or a w:*Change container) around run-level content
 */
UT_Error IE_Exp_OpenXML::startRevision(int target, const char* tag,
									   UT_uint32 revId, const gchar* name)
{
	if(!strcmp(tag, "del") || !strcmp(tag, "moveFrom"))
		m_iDelDepth++;
	return _writeRevisionTag(target, tag, revId, name, false);
}

/**
 * Closes a tracked-change element opened by startRevision
 */
UT_Error IE_Exp_OpenXML::finishRevision(int target, const char* tag)
{
	std::string str("</w:");
	str += tag;
	str += ">";
	if(!strcmp(tag, "del") || !strcmp(tag, "moveFrom"))
		m_iDelDepth--;
	return writeTargetStream(target, str.c_str());
}

/**
 * Emits a self-closing tracked-change mark (w:cellIns, w:cellDel,
 * w:cellMerge, paragraph-mark w:ins/w:del inside w:pPr/w:rPr, ...)
 */
UT_Error IE_Exp_OpenXML::setRevisionMark(int target, const char* tag,
									   UT_uint32 revId)
{
	return _writeRevisionTag(target, tag, revId, nullptr, true);
}

/**
 * Starts exporting the OXML_Element_Paragraph object's properties
 */
UT_Error IE_Exp_OpenXML::startParagraphProperties(int target)
{
	return writeTargetStream(target, "<w:pPr>");
}

/**
 * Finishes exporting the OXML_Element_Paragraph object's properties
 */
UT_Error IE_Exp_OpenXML::finishParagraphProperties(int target)
{
	return writeTargetStream(target, "</w:pPr>");
}

/**
 * Starts exporting the OXML_Element_Table object
 */
UT_Error IE_Exp_OpenXML::startTable()
{
	return writeTargetStream(TARGET_DOCUMENT, "<w:tbl>");
}

/**
 * Finishes exporting the OXML_Element_Table object
 */
UT_Error IE_Exp_OpenXML::finishTable()
{
	return writeTargetStream(TARGET_DOCUMENT, "</w:tbl>");
}

/**
 * Starts exporting the OXML_Element_Table's properties
 */
UT_Error IE_Exp_OpenXML::startTableProperties(int target)
{
	return writeTargetStream(target, "<w:tblPr>");
}

/**
 * Finishes exporting the OXML_Element_Table's properties
 */
UT_Error IE_Exp_OpenXML::finishTableProperties(int target)
{
	return writeTargetStream(target, "</w:tblPr>");
}

/**
 * Starts exporting the OXML_Element_Table's border properties
 */
UT_Error IE_Exp_OpenXML::startTableBorderProperties(int target)
{
	return writeTargetStream(target, "<w:tblBorders>");
}

/**
 * Finishes exporting the OXML_Element_Table's border properties
 */
UT_Error IE_Exp_OpenXML::finishTableBorderProperties(int target)
{
	return writeTargetStream(target, "</w:tblBorders>");
}

/**
 * Starts exporting the OXML_Element_Cell's border properties
 */
UT_Error IE_Exp_OpenXML::startCellBorderProperties(int target)
{
	return writeTargetStream(target, "<w:tcBorders>");
}

/**
 * Finishes exporting the OXML_Element_Cell's border properties
 */
UT_Error IE_Exp_OpenXML::finishCellBorderProperties(int target)
{
	return writeTargetStream(target, "</w:tcBorders>");
}

/**
 * Starts exporting the OXML_Element_List properties
 */
UT_Error IE_Exp_OpenXML::startListProperties(int target)
{
	return writeTargetStream(target, "<w:numPr>");
}

/**
 * Finishes exporting the OXML_Element_List properties
 */
UT_Error IE_Exp_OpenXML::finishListProperties(int target)
{
	return writeTargetStream(target, "</w:numPr>");
}

/**
 * Starts exporting the OXML_List abstract numbering
 */
UT_Error IE_Exp_OpenXML::startAbstractNumbering(int target, UT_uint32 id)
{
	char buffer[12]; 
	int len = snprintf(buffer, 12, "%d", id);
	if(len <= 0)
		return UT_IE_COULDNOTWRITE;

	std::string str("<w:abstractNum w:abstractNumId=\"");
	str += buffer;
	str += "\">";
	return writeTargetStream(target, str.c_str());
}

/**
 * Finishes exporting the OXML_List abstract numbering
 */
UT_Error IE_Exp_OpenXML::finishAbstractNumbering(int target)
{
	return writeTargetStream(target, "</w:abstractNum>");
}

/**
 * Starts exporting the OXML_List numbering
 */
UT_Error IE_Exp_OpenXML::startNumbering(int target, UT_uint32 id)
{
	char buffer[12]; 
	int len = snprintf(buffer, 12, "%d", id);
	if(len <= 0)
		return UT_IE_COULDNOTWRITE;

	std::string str("<w:num w:numId=\"");
	str += buffer;
	str += "\">";
	return writeTargetStream(target, str.c_str());
}

/**
 * Finishes exporting the OXML_List numbering definition
 */
UT_Error IE_Exp_OpenXML::finishNumbering(int target)
{
	return writeTargetStream(target, "</w:num>");
}

/**
 * Starts exporting the OXML_List abstract numbering level
 */
UT_Error IE_Exp_OpenXML::startNumberingLevel(int target, UT_uint32 id)
{
	char buffer[12]; 
	int len = snprintf(buffer, 12, "%d", id);
	if(len <= 0)
		return UT_IE_COULDNOTWRITE;

	std::string str("<w:lvl w:ilvl=\"");
	str += buffer;
	str += "\">";
	return writeTargetStream(target, str.c_str());
}

/**
 * Finishes exporting the OXML_List abstract numbering level
 */
UT_Error IE_Exp_OpenXML::finishNumberingLevel(int target)
{
	return writeTargetStream(target, "</w:lvl>");
}

/**
 * Starts exporting the OXML_Element_Row object
 */
UT_Error IE_Exp_OpenXML::startRow()
{
	return writeTargetStream(TARGET_DOCUMENT, "<w:tr>");
}

/**
 * Finishes exporting the OXML_Element_Row object
 */
UT_Error IE_Exp_OpenXML::finishRow()
{
	return writeTargetStream(TARGET_DOCUMENT, "</w:tr>");
}

/**
 * Starts exporting the OXML_Element_Cell object
 */
UT_Error IE_Exp_OpenXML::startCell()
{
	return writeTargetStream(TARGET_DOCUMENT, "<w:tc>");
}

/**
 * Finishes exporting the OXML_Element_Cell object
 */
UT_Error IE_Exp_OpenXML::finishCell()
{
	return writeTargetStream(TARGET_DOCUMENT, "</w:tc>");
}

/**
 * Starts exporting the OXML_Element_Cell object's properties
 */
UT_Error IE_Exp_OpenXML::startCellProperties(int target)
{
	return writeTargetStream(target, "<w:tcPr>");
}

/**
 * Finishes exporting the OXML_Element_Cell object's properties
 */
UT_Error IE_Exp_OpenXML::finishCellProperties(int target)
{
	return writeTargetStream(target, "</w:tcPr>");
}

/**
 * Starts exporting the OXML_Element_Hyperlink object
 */
UT_Error IE_Exp_OpenXML::startExternalHyperlink(const gchar* id)
{
	std::string str("<w:hyperlink r:id=\"");
	str += id;
	str += "\">";
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Starts exporting the OXML_Element_Hyperlink object
 */
UT_Error IE_Exp_OpenXML::startInternalHyperlink(const gchar* anchor)
{
	UT_UTF8String sEscAnchor = anchor;
	sEscAnchor.escapeXML();

	std::string str("<w:hyperlink w:anchor=\"");
	str += sEscAnchor.utf8_str();
	str += "\">";
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Finishes exporting the OXML_Element_Hyperlink object
 */
UT_Error IE_Exp_OpenXML::finishHyperlink()
{
	return writeTargetStream(TARGET_DOCUMENT, "</w:hyperlink>");
}

/**
 * Exports the OXML_Element_BookmarkStart object
 */
UT_Error IE_Exp_OpenXML::startBookmark(const gchar* id, const gchar* name)
{
	UT_UTF8String sEscName = name;
	sEscName.escapeXML();

	std::string str("<w:bookmarkStart w:id=\"");
	str += id;
	str += "\" ";
	str += "w:name=\"";
	str += sEscName.utf8_str();
	str += "\"/>";
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Exports the OXML_Element_BookmarkFinish object
 */
UT_Error IE_Exp_OpenXML::finishBookmark(const gchar* id)
{
	std::string str("<w:bookmarkEnd w:id=\"");
	str += id;
	str += "\"/>";
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Exports an ink stroke frame as a wps custGeom shape anchored to the
 * page - the path is our normalized "M x y L x y ..." (0..1000 box)
 * replayed in EMU.  The docPr name encodes the tool and drawing
 * order ("Ink pen <id> #<n>") so a re-import recognises it as ink.
 */
UT_Error IE_Exp_OpenXML::setInkShape(int target, const gchar* id,
								   const gchar* xpos, const gchar* ypos,
								   const gchar* width, const gchar* height,
								   const gchar* path, const gchar* color,
								   const gchar* thick, bool bBehind,
								   const gchar* tool, const gchar* order)
{
	std::string w(convertToPositiveEmus(width ? width : "0.1in"));
	std::string h(convertToPositiveEmus(height ? height : "0.1in"));
	std::string x(convertToPositiveEmus(xpos ? xpos : "0in"));
	std::string y(convertToPositiveEmus(ypos ? ypos : "0in"));
	double dEmuW = UT_convertDimensionless(w.c_str());
	double dEmuH = UT_convertDimensionless(h.c_str());
	if (dEmuW < 1.0) dEmuW = 1.0;
	if (dEmuH < 1.0) dEmuH = 1.0;
	double lwEmu = 12700.0;
	if (thick && *thick)
	{
		double t = UT_convertToLogicalUnits(thick);
		lwEmu = t * (914400.0 / 1440.0);
		if (lwEmu < 0.0) lwEmu = 0.0;
	}
	/* normalized path -> EMU path stream */
	std::string pathStr;
	if (path && *path)
	{
		char cmd = 'M';
		double nums[6]; int nNums = 0;
		gchar * copy = g_strdup(path);
		gchar * save = nullptr;
		auto flush = [&]() {
			if (nNums < 2) { nNums = 0; return; }
			char b[96];
			if (cmd == 'M')
				g_snprintf(b, sizeof(b),
						   "<a:moveTo><a:pt x=\"%d\" y=\"%d\"/></a:moveTo>",
						   (int)(nums[0]*dEmuW/1000.0), (int)(nums[1]*dEmuH/1000.0));
			else
				g_snprintf(b, sizeof(b),
						   "<a:lnTo><a:pt x=\"%d\" y=\"%d\"/></a:lnTo>",
						   (int)(nums[0]*dEmuW/1000.0), (int)(nums[1]*dEmuH/1000.0));
			pathStr += b;
			nNums = 0;
		};
		for (gchar * tok = strtok_r(copy, " \t", &save); tok;
			 tok = strtok_r(nullptr, " \t", &save))
		{
			if (g_ascii_isalpha(tok[0]))
			{
				flush();
				cmd = tok[0];
				continue;
			}
			double v = g_ascii_strtod(tok, nullptr);
			nums[nNums < 6 ? nNums : 5] = v;
			if (cmd == 'M' || cmd == 'L')
			{
				nNums++;
				if (nNums >= 2) flush();
			}
			else
			{
				nNums++;
				if (cmd == 'C' && nNums >= 6)
				{
					char b[256];
					g_snprintf(b, sizeof(b),
							   "<a:cubicBezTo>"
							   "<a:pt x=\"%d\" y=\"%d\"/>"
							   "<a:pt x=\"%d\" y=\"%d\"/>"
							   "<a:pt x=\"%d\" y=\"%d\"/>"
							   "</a:cubicBezTo>",
							   (int)(nums[0]*dEmuW/1000.0),(int)(nums[1]*dEmuH/1000.0),
							   (int)(nums[2]*dEmuW/1000.0),(int)(nums[3]*dEmuH/1000.0),
							   (int)(nums[4]*dEmuW/1000.0),(int)(nums[5]*dEmuH/1000.0));
					pathStr += b;
					nNums = 0;
				}
			}
		}
		flush();
		g_free(copy);
	}
	std::string name("Ink ");
	name += (tool && *tool) ? tool : "pen";
	name += " ";
	name += id ? id : "0";
	if (order && *order && strcmp(order, "0"))
	{
		name += " #";
		name += order;
	}
	std::string esc(name);
	for (auto & c : esc) if (c == '"') c = '\'';
	std::string str;
	str += "<w:drawing>";
	str += "<wp:anchor distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\"";
	str += " simplePos=\"0\" allowOverlap=\"1\" layoutInCell=\"1\"";
	str += " locked=\"0\" behindDoc=\"";
	str += bBehind ? "1" : "0";
	str += "\" relativeHeight=\"0\">";
	str += "<wp:simplePos x=\"0\" y=\"0\"/>";
	str += "<wp:positionH relativeFrom=\"page\"><wp:posOffset>" + x + "</wp:posOffset></wp:positionH>";
	str += "<wp:positionV relativeFrom=\"page\"><wp:posOffset>" + y + "</wp:posOffset></wp:positionV>";
	str += "<wp:extent cx=\"" + w + "\" cy=\"" + h + "\"/>";
	str += "<wp:docPr id=\"";
	str += id ? id : "0";
	str += "\" name=\"" + esc + "\"/>";
	str += "<a:graphic xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\">";
	str += "<a:graphicData uri=\"http://schemas.microsoft.com/office/word/2010/wordprocessingShape\">";
	str += "<wps:wsp xmlns:wps=\"http://schemas.microsoft.com/office/word/2010/wordprocessingShape\">";
	str += "<wps:spPr>";
	str += "<a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"" + w + "\" cy=\"" + h + "\"/></a:xfrm>";
	str += "<a:custGeom><a:avLst/><a:gdLst/><a:ahLst/><a:cxnLst/><a:rect l=\"l\" t=\"t\" r=\"r\" b=\"b\"/>";
	str += "<a:pathLst><a:path w=\"" + w + "\" h=\"" + h + "\">";
	str += pathStr;
	str += "</a:path></a:pathLst></a:custGeom>";
	str += "<a:noFill/>";
	str += "<a:ln w=\"" + UT_std_string_sprintf("%.0f", lwEmu) + "\" cap=\"rnd\">";
	str += "<a:solidFill><a:srgbClr val=\"";
	str += (color && *color) ? color : "000000";
	str += "\"/></a:solidFill><a:round/></a:ln>";
	str += "</wps:spPr></wps:wsp></a:graphicData></a:graphic></wp:anchor></w:drawing>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Starts exporting the OXML_Element_TextBox object
 */
UT_Error IE_Exp_OpenXML::startTextBox(int target, const gchar* id)
{
	std::string str("");
	str += "<w:pict>";
	str += "<v:shape w:id=\"";
	str += id;
	str += "\" ";
	return writeTargetStream(target, str.c_str());
}

/**
 * Finishes exporting the OXML_Element_TextBox object
 */
UT_Error IE_Exp_OpenXML::finishTextBox(int target)
{
	std::string str("");
	str += "</v:shape>";
	str += "</w:pict>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Starts exporting the OXML_Element_TextBox object's properties
 */
UT_Error IE_Exp_OpenXML::startTextBoxProperties(int target)
{
	std::string str("");
	str += "style=\"";
	return writeTargetStream(target, str.c_str());
}

/**
 * Finishes exporting the OXML_Element_TextBox object's properties
 */
UT_Error IE_Exp_OpenXML::finishTextBoxProperties(int target)
{
	std::string str("");
	str += "\">";
	return writeTargetStream(target, str.c_str());
}

/**
 * Starts exporting the OXML_Element_TextBox object's content
 */
UT_Error IE_Exp_OpenXML::startTextBoxContent(int target)
{
	std::string str("<v:textbox>");
	str += "<w:txbxContent>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Finishes exporting the OXML_Element_TextBox object's content
 */
UT_Error IE_Exp_OpenXML::finishTextBoxContent(int target)
{
	std::string str("</w:txbxContent>");
	str += "</v:textbox>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets textbox width
 */
UT_Error IE_Exp_OpenXML::setTextBoxWidth(int target, const gchar* width)
{
	std::string str("width:");
	str += convertToPoints(width);
	str += "pt;";	
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets textbox height
 */
UT_Error IE_Exp_OpenXML::setTextBoxHeight(int target, const gchar* height)
{
	std::string str("height:");
	str += convertToPoints(height);
	str += "pt;";	
	return writeTargetStream(target, str.c_str());
}

/**
 * Writes a prebuilt o:signatureline element inside the current v:shape
 * (signature-line textbox frames only)
 */
UT_Error IE_Exp_OpenXML::setTextBoxSignatureLine(int target, const std::string & xml)
{
	return writeTargetStream(target, xml.c_str());
}

/**
 * Writes to the target stream
 */
UT_Error IE_Exp_OpenXML::writeTargetStream(int target, const char* str)
{
	if(!str) 
		return UT_IE_COULDNOTWRITE;

	if(!gsf_output_puts(getTargetStream(target), str))
	{
		UT_DEBUGMSG(("FRT: ERROR, cannot write string %s to target stream %d\n", str, target));	
		return UT_IE_COULDNOTWRITE;
	}
	return UT_OK;
}

/**
 * Retrieves the target stream
 */
GsfOutput* IE_Exp_OpenXML::getTargetStream(int target)
{
	switch(target)
	{
		case TARGET_STYLES:
			return stylesStream;
		case TARGET_DOCUMENT:
			return documentStream;
		case TARGET_DOCUMENT_RELATION:
			return wordRelStream;
		case TARGET_RELATION:
			return relStream;
		case TARGET_CONTENT:
			return contentTypesStream;
		case TARGET_NUMBERING:
			return numberingStream;
		case TARGET_HEADER:
			return headerStream;
		case TARGET_FOOTER:
			return footerStream;
		case TARGET_SETTINGS:
			return settingsStream;
		case TARGET_FOOTNOTE:
			return footnoteStream;
		case TARGET_ENDNOTE:
			return endnoteStream;
		case TARGET_COMMENTS:
			return commentStream;
		default:
			UT_ASSERT_HARMLESS(UT_SHOULD_NOT_HAPPEN);
			return documentStream;
	}
}
	
/**
 * Sets bold style
 */
UT_Error IE_Exp_OpenXML::setBold(int target)
{
	return writeTargetStream(target, "<w:b/>");
}

/**
 * Sets italic style
 */
UT_Error IE_Exp_OpenXML::setItalic(int target)
{
	return writeTargetStream(target, "<w:i/>");
}

UT_Error IE_Exp_OpenXML::setComplexScript(int target)
{
	return writeTargetStream(target, "<w:cs/>");
}

/**
 * Sets underline style
 */
UT_Error IE_Exp_OpenXML::setUnderline(int target)
{
	return writeTargetStream(target, "<w:u w:val=\"single\"/>");
}

/**
 * Sets overline style
 */
UT_Error IE_Exp_OpenXML::setOverline()
{
	isOverline = true;
	return UT_OK;
}

/**
 * Sets line-through style
 */
UT_Error IE_Exp_OpenXML::setLineThrough(int target)
{
	return writeTargetStream(target, "<w:strike/>");
}

/**
 * Sets superscript style
 */
UT_Error IE_Exp_OpenXML::setSuperscript(int target)
{
	return writeTargetStream(target, "<w:vertAlign w:val=\"superscript\"/>");
}

/**
 * Sets subscript style
 */
UT_Error IE_Exp_OpenXML::setSubscript(int target)
{
	return writeTargetStream(target, "<w:vertAlign w:val=\"subscript\"/>");
}

/**
 * Sets text color style
 */
UT_Error IE_Exp_OpenXML::setTextColor(int target, const gchar* color)
{
	std::string str("<w:color w:val=\"");
	str += UT_colorToHex(color);
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets background color style
 */
UT_Error IE_Exp_OpenXML::setBackgroundColor(int target, const gchar* color)
{
	std::string str("<w:shd w:fill=\"");
	str += UT_colorToHex(color);
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets font size
 */
UT_Error IE_Exp_OpenXML::setFontSize(int target, const gchar* size)
{
	std::string str("<w:sz w:val=\"");
	str += computeFontSize(size);
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets font family
 */
UT_Error IE_Exp_OpenXML::setFontFamily(int target, const gchar* family)
{
	UT_UTF8String sEscFamily = family;
	sEscFamily.escapeXML();

	//remember it for the fontTable.xml part written in finishDocument
	if (family && *family)
		usedFonts.insert(family);

	std::string str("<w:rFonts w:ascii=\"");
	str += sEscFamily.utf8_str();
	str += "\" w:cs=\"";
	str += sEscFamily.utf8_str();
	str += "\" w:hAnsi=\"";
	str += sEscFamily.utf8_str();
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets language
 */
UT_Error IE_Exp_OpenXML::setLanguage(int target, const gchar* lang)
{
	UT_UTF8String sEscLang = lang;
	sEscLang.escapeXML();

	std::string str("<w:lang w:val=\"");
	str += sEscLang.utf8_str();
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets no proof
 */
UT_Error IE_Exp_OpenXML::setNoProof(int target)
{
	return writeTargetStream(target, "<w:noProof/>");
}

/**
 * Sets text direction, eg. right-to-left
 */
UT_Error IE_Exp_OpenXML::setTextDirection(int target, const gchar* direction)
{
	std::string str(direction);
	if(str.compare("rtl") == 0)
		return writeTargetStream(target, "<w:rtl v:val=\"on\"/>");
	else if(str.compare("ltr") == 0)
		return writeTargetStream(target, "<w:rtl v:val=\"off\"/>");
	return UT_OK;
}

/**
 * Sets the widows 
 */
UT_Error IE_Exp_OpenXML::setWidows(int target, const gchar* widows)
{
	UT_sint32 wdws = atoi(widows);
	if(wdws > 0)
		return writeTargetStream(target, "<w:widowControl w:val=\"on\"/>");
	return UT_OK;
}

/**
 * Sets text alignment
 */
UT_Error IE_Exp_OpenXML::setTextAlignment(int target, const gchar* alignment)
{
	std::string str("<w:jc w:val=\"");
	str += alignment;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Writes a <w:pBdr> paragraph-border element (built by the caller).
 */
UT_Error IE_Exp_OpenXML::setParagraphBorders(int target, const gchar* pBdr)
{
	return writeTargetStream(target, pBdr);
}

/**
 * Sets the paragraph style
 */
UT_Error IE_Exp_OpenXML::setParagraphStyle(int target, const gchar* style)
{
	UT_UTF8String sEscStyle = style;
	sEscStyle.escapeXML();

	std::string str("<w:pStyle w:val=\"");
	str += sEscStyle.utf8_str();
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets text indentation
 */
UT_Error IE_Exp_OpenXML::setTextIndentation(int target, const gchar* indentation)
{
	const gchar* twips = convertToPositiveTwips(indentation);
	if(!twips)
		return UT_OK;

	std::string str("<w:ind ");

	if(isNegativeQuantity(indentation))
		str += "w:hanging=\"";
	else
		str += "w:firstLine=\"";

	str += twips;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets paragraph left margin
 */
UT_Error IE_Exp_OpenXML::setParagraphLeftMargin(int target, const gchar* margin)
{
	const gchar* twips = convertToTwips(margin);
	if(!twips)
		return UT_OK;

	std::string str("<w:ind w:left=\"");
	str += twips;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets paragraph right margin
 */
UT_Error IE_Exp_OpenXML::setParagraphRightMargin(int target, const gchar* margin)
{
	const gchar* twips = convertToTwips(margin);
	if(!twips)
		return UT_OK;

	std::string str("<w:ind w:right=\"");
	str += twips;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets paragraph top margin
 */
UT_Error IE_Exp_OpenXML::setParagraphTopMargin(int target, const gchar* margin)
{
	const gchar* twips = convertToPositiveTwips(margin);
	if(!twips)
		return UT_OK;

	std::string str("<w:spacing w:before=\"");
	str += twips;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets the necessary relationship for hyperlink target address
 */
UT_Error IE_Exp_OpenXML::setHyperlinkRelation(int target, const char* id, const char* addr, const char* mode)
{
	UT_UTF8String sEscAddr = addr;
	sEscAddr.escapeURL();

	std::string str("<Relationship Id=\"");
	str += id;
	str += "\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/hyperlink\" ";
	str += "Target=\"";
	str += sEscAddr.utf8_str();
	str += "\" ";
	str += "TargetMode=\"";
	str += mode;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets the necessary relationships for header
 */
UT_Error IE_Exp_OpenXML::setHeaderRelation(const char* relId, const char* headerId)
{
	UT_Error err = UT_OK;

	std::string str("<Relationship Id=\"");
	str += relId;
	str += "\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/header\" ";
	str += "Target=\"header";
	str += headerId;
	str += ".xml\"/>";

	err = writeTargetStream(TARGET_DOCUMENT_RELATION, str.c_str());
	if(err != UT_OK)
		return err;

	str = "";
	str += "<Override PartName=\"/word/header";
	str += headerId;
	str += ".xml\" ";
	str += "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.header+xml\"/>";

	return writeTargetStream(TARGET_CONTENT, str.c_str());
}

/**
 * Sets the titlePg tag for the first page headers/footers
 */
UT_Error IE_Exp_OpenXML::setTitlePage()
{
	return writeTargetStream(TARGET_DOCUMENT, "<w:titlePg/>");
}

/**
 * Sets the evenAndOddHeaders tag for the even/odd page headers/footers
 */
UT_Error IE_Exp_OpenXML::setEvenAndOddHeaders()
{
	return writeTargetStream(TARGET_SETTINGS, "<w:evenAndOddHeaders/>");
}

/**
 * Sets the necessary relationship for footer
 */
UT_Error IE_Exp_OpenXML::setFooterRelation(const char* relId, const char* footerId)
{
	UT_Error err = UT_OK;

	std::string str("<Relationship Id=\"");
	str += relId;
	str += "\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/footer\" ";
	str += "Target=\"footer";
	str += footerId;
	str += ".xml\"/>";

	err = writeTargetStream(TARGET_DOCUMENT_RELATION, str.c_str());
	if(err != UT_OK)
		return err;

	str = "";
	str += "<Override PartName=\"/word/footer";
	str += footerId;
	str += ".xml\" ";
	str += "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.footer+xml\"/>";

	return writeTargetStream(TARGET_CONTENT, str.c_str());
}

/**
 * Sets paragraph bottom margin
 */
UT_Error IE_Exp_OpenXML::setParagraphBottomMargin(int target, const gchar* margin)
{
	const gchar* twips = convertToPositiveTwips(margin);
	if(!twips)
		return UT_OK;

	std::string str("<w:spacing w:after=\"");
	str += twips;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets line height
 */
UT_Error IE_Exp_OpenXML::setLineHeight(int target, const gchar* height)
{
	const gchar* twips = nullptr;
	const gchar* lineRule = nullptr;

	if(strstr(height, "pt+")) 
	{
		lineRule = "atLeast";
		std::string h(height);
		h.resize(h.length()-1); //get rid of '+' char
		twips = convertToTwips(h.c_str());
	}
	else if(strstr(height, "pt")) 
	{
		lineRule = "exact";
		twips = convertToTwips(height);
	}
	else 
	{
		lineRule = "auto";
		twips = convertToLines(height);
	}
	
	if(!twips)
		return UT_OK;
	
	std::string str("<w:spacing w:line=\"");
	str += twips;
	str += "\" w:lineRule=\"";
	str += lineRule;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets tab stops
 */
UT_Error IE_Exp_OpenXML::setTabstops(int target, const gchar* tabstops)
{
	std::string tabs("<w:tabs>");

	std::string str("");
	str += tabstops;
	str += ",";

	std::string::size_type prev = -1;
	std::string::size_type pos = str.find_first_of(",");
		
	while (pos != std::string::npos) 
	{
		std::string token("");
		token = str.substr(prev+1, pos-prev-1);

		std::string::size_type typePos = token.find_first_of("/");

		if(typePos != std::string::npos)
		{
			std::string tabStopType = token.substr(typePos+1, 1);
			std::string type = token.substr(typePos+2, token.length()-1);		
			token = token.substr(0, typePos);

			if(strstr(tabStopType.c_str(), "L"))
				tabs += "<w:tab w:val=\"left\" ";
			else if(strstr(tabStopType.c_str(), "R"))
				tabs += "<w:tab w:val=\"right\" ";
			else if(strstr(tabStopType.c_str(), "C"))
				tabs += "<w:tab w:val=\"center\" ";
			else if(strstr(tabStopType.c_str(), "D"))
				tabs += "<w:tab w:val=\"decimal\" ";
			else if(strstr(tabStopType.c_str(), "B"))
				tabs += "<w:tab w:val=\"bar\" ";
			else
				tabs += "<w:tab w:val=\"clear\" ";


			if(strstr(type.c_str(), "3"))
				tabs += "w:leader=\"underscore\" ";
			else if(strstr(type.c_str(), "1"))
				tabs += "w:leader=\"dot\" ";
			else if(strstr(type.c_str(), "2"))
				tabs += "w:leader=\"hyphen\" ";
		
			tabs += "w:pos=\"";
			tabs += convertToPositiveTwips(token.c_str());
			tabs += "\"/>";	
		}
	
		prev = pos;	
		pos = str.find_first_of(",", pos + 1);
	}

	tabs += "</w:tabs>";

	return writeTargetStream(target, tabs.c_str());
}

/**
 * Sets the columns for the section
 */
UT_Error IE_Exp_OpenXML::setColumns(int target, const gchar* num, const gchar* sep)
{
	if(UT_convertDimensionless(num) <= 0)
		return UT_OK;

	if((strcmp(sep, "on") != 0) && (strcmp(sep, "off") != 0))
	{
		// this code should never be reached due to the string checks in
		// OXML_Section::serializeProperties()
		UT_ASSERT_NOT_REACHED();
		return UT_OK;
	}

	std::string str("");
	str += "<w:cols ";
	str += "w:num=\"";
	str += num;
	str += "\" ";
	str += "w:sep=\"";
	str += sep;
	str += "\" ";
	str += "w:equalWidth=\"1\"/>";

	return writeTargetStream(target, str.c_str());
}

/**
 * Sets the section type continuous
 */
UT_Error IE_Exp_OpenXML::setContinuousSection(int target)
{
	std::string str("");
	str += "<w:type w:val=\"continuous\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets grid span for horizontally merged cells
 */
UT_Error IE_Exp_OpenXML::setGridSpan(int target, UT_sint32 hspan)
{
	char buffer[12]; 
	int len = snprintf(buffer, 12, "%d", hspan);
	if(len <= 0)
		return UT_IE_COULDNOTWRITE;
	std::string str("<w:gridSpan w:val=\"");
	str += buffer;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets vertical merge feature for vertically merged cells
 */
UT_Error IE_Exp_OpenXML::setVerticalMerge(int target, const char* vmerge)
{
	std::string str("<w:vMerge w:val=\"");
	str += vmerge;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}


/**
 * Sets page break
 */
UT_Error IE_Exp_OpenXML::setPageBreak(int target)
{
	std::string str("<w:pageBreakBefore/>");
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets page size and orientation
 */
UT_Error IE_Exp_OpenXML::setPageSize(int target, const char* width, const char* height, const char* orientation)
{
	std::string str("<w:pgSz w:w=\"");
	str += width;
	str += "\"";

	str += " w:h=\"";
	str += height;
	str += "\"";

	str += " w:orient=\"";
	str += orientation;
	str += "\"/>";

	return writeTargetStream(target, str.c_str());	
}

/**
 * Sets page margins
 */
UT_Error IE_Exp_OpenXML::setPageMargins(int target, const char* top, const char* left, const char* right, const char* bottom)
{
	std::string str("<w:pgMar w:top=\"");
	str += convertToTwips(top);
	str += "\"";

	str += " w:left=\"";
	str += convertToTwips(left);
	str += "\"";

	str += " w:right=\"";
	str += convertToTwips(right);
	str += "\"";

	str += " w:bottom=\"";
	str += convertToTwips(bottom);
	str += "\"/>";

	return writeTargetStream(target, str.c_str());	
}

/**
 * Sets table border style for the specified border in the table
 */
UT_Error IE_Exp_OpenXML::setTableBorder(int target, const char* border, const char* type, const char* color, const char* size)
{
	UT_return_val_if_fail(type, UT_OK);
	
	std::string str("<w:");
	str += border;
	str += " w:val=\"";
	str += type;
	str += "\"";

	if(color)
	{
		str += " w:color=\"";
		str += UT_colorToHex(color);
		str += "\"";
	}

	if(size)
	{
		str += " w:sz=\"";
		str += computeBorderWidth(size);
		str += "\"";
	}

	str += "/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Starts table-level cell margins (w:tblCellMar)
 */
UT_Error IE_Exp_OpenXML::startTableCellMargins(int target)
{
	return writeTargetStream(target, "<w:tblCellMar>");
}

/**
 * Finishes table-level cell margins
 */
UT_Error IE_Exp_OpenXML::finishTableCellMargins(int target)
{
	return writeTargetStream(target, "</w:tblCellMar>");
}

/**
 * Writes one side of w:tblCellMar; the value is any dimension string,
 * written as twips
 */
UT_Error IE_Exp_OpenXML::setTableCellMargin(int target, const char* side, const char* value)
{
	UT_return_val_if_fail(side && value, UT_OK);

	std::string str("<w:");
	str += side;
	str += " w:w=\"";
	str += convertToPositiveTwips(value);
	str += "\" w:type=\"dxa\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets table row height to some exact value
 */
UT_Error IE_Exp_OpenXML::setRowHeight(int target, const char* height)
{
	std::string str("<w:trHeight w:val=\"");
	str += convertToPositiveTwips(height);
	str += "\" w:hRule=\"exact\"/>";
	return writeTargetStream(target, str.c_str());
}


/**
 * Starts table grid
 */
UT_Error IE_Exp_OpenXML::startTableGrid(int target)
{
	return writeTargetStream(target, "<w:tblGrid>");
}

/**
 * Finishes table grid
 */
UT_Error IE_Exp_OpenXML::finishTableGrid(int target)
{
	return writeTargetStream(target, "</w:tblGrid>");
}

/**
 * Starts table row properties
 */
UT_Error IE_Exp_OpenXML::startRowProperties(int target)
{
	return writeTargetStream(target, "<w:trPr>");
}

/**
 * Finishes table row properties
 */
UT_Error IE_Exp_OpenXML::finishRowProperties(int target)
{
	return writeTargetStream(target, "</w:trPr>");
}

/**
 * Starts table property exceptions (w:tblPrEx — row-level container
 * CT_Row places before w:trPr); only emitted to carry a tracked
 * w:tblPrExChange on export.
 */
UT_Error IE_Exp_OpenXML::startTablePrEx(int target)
{
	return writeTargetStream(target, "<w:tblPrEx>");
}

/**
 * Finishes table property exceptions
 */
UT_Error IE_Exp_OpenXML::finishTablePrEx(int target)
{
	return writeTargetStream(target, "</w:tblPrEx>");
}

/**
 * Emits <w:tblHeader/> — repeat-as-header-row flag; used live and to
 * replay a captured trPrChange snapshot (val "0"/"false" -> w:val="0").
 */
UT_Error IE_Exp_OpenXML::setTableHeader(int target, const gchar* val)
{
	if(val && (!strcmp(val, "0") || !strcmp(val, "false") || !strcmp(val, "off")))
		return writeTargetStream(target, "<w:tblHeader w:val=\"0\"/>");
	return writeTargetStream(target, "<w:tblHeader/>");
}

/**
 * Starts footnote
 */
UT_Error IE_Exp_OpenXML::startFootnote(const char* id)
{
	std::string str("<w:footnote w:id=\"");
	str += id;
	str += "\">";
	return writeTargetStream(TARGET_FOOTNOTE, str.c_str());
}

/**
 * Finishes footnote
 */
UT_Error IE_Exp_OpenXML::finishFootnote()
{
	return writeTargetStream(TARGET_FOOTNOTE, "</w:footnote>");
}

/**
 * Starts endnote
 */
UT_Error IE_Exp_OpenXML::startEndnote(const char* id)
{
	std::string str("<w:endnote w:id=\"");
	str += id;
	str += "\">";
	return writeTargetStream(TARGET_ENDNOTE, str.c_str());
}

/**
 * Finishes endnote
 */
UT_Error IE_Exp_OpenXML::finishEndnote()
{
	return writeTargetStream(TARGET_ENDNOTE, "</w:endnote>");
}

/**
 * Starts a comment in word/comments.xml; author/date/initials are
 * optional and skipped when empty. All are document-controlled so
 * they are XML-escaped before being written as attribute values.
 */
UT_Error IE_Exp_OpenXML::startComment(const char* id, const gchar* author, const gchar* date, const gchar* initials)
{
	std::string str("<w:comment w:id=\"");
	str += id;
	str += "\"";
	if(author && *author)
	{
		str += " w:author=\"";
		str += UT_escapeXML(author);
		str += "\"";
	}
	if(date && *date)
	{
		str += " w:date=\"";
		str += UT_escapeXML(date);
		str += "\"";
	}
	if(initials && *initials)
	{
		str += " w:initials=\"";
		str += UT_escapeXML(initials);
		str += "\"";
	}
	str += ">";
	return writeTargetStream(TARGET_COMMENTS, str.c_str());
}

/**
 * Finishes a comment in word/comments.xml
 */
UT_Error IE_Exp_OpenXML::finishComment()
{
	return writeTargetStream(TARGET_COMMENTS, "</w:comment>");
}

/**
 * Starts a comment range in the main document
 */
UT_Error IE_Exp_OpenXML::setCommentRangeStart(int target, const char* id)
{
	std::string str("<w:commentRangeStart w:id=\"");
	str += id;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Ends a comment range in the main document and emits the run
 * carrying the w:commentReference mark that Word displays for it
 */
UT_Error IE_Exp_OpenXML::setCommentRangeEnd(int target, const char* id)
{
	std::string str("<w:commentRangeEnd w:id=\"");
	str += id;
	str += "\"/>";
	str += "<w:r><w:rPr><w:rStyle w:val=\"CommentReference\"/></w:rPr>";
	str += "<w:commentReference w:id=\"";
	str += id;
	str += "\"/></w:r>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Emits a complex-field character run (begin/separate/end) — used
 * for the TOC field wrapper
 */
UT_Error IE_Exp_OpenXML::setFieldChar(int target, const char* fldCharType)
{
	std::string str("<w:r><w:fldChar w:fldCharType=\"");
	str += fldCharType;
	str += "\"/></w:r>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Emits a field instruction run — used for the TOC field instruction
 */
UT_Error IE_Exp_OpenXML::setFieldInstr(int target, const std::string& instr)
{
	std::string str("<w:r><w:instrText xml:space=\"preserve\">");
	str += UT_escapeXML(instr);
	str += "</w:instrText></w:r>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets grid column
 */
UT_Error IE_Exp_OpenXML::setGridCol(int target, const char* column)
{
	const gchar* twips = convertToPositiveTwips(column);
	if(!twips || !*twips)
		return UT_OK;

	std::string str("");
	str += "<w:gridCol w:w=\"";
	str += twips;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets column width
 */
UT_Error IE_Exp_OpenXML::setColumnWidth(int target, const char* width)
{
	const gchar* twips = convertToPositiveTwips(width);
	if(!twips || !*twips)
		return UT_OK;

	std::string str("");
	str += "<w:tcW w:w=\"";
	str += twips;
	str += "\" w:type=\"dxa\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets list level
 */
UT_Error IE_Exp_OpenXML::setListLevel(int target, const char* level)
{
	std::string str("<w:ilvl w:val=\"");
	str += level;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets list format
 */
UT_Error IE_Exp_OpenXML::setListFormat(int target, const char* format)
{
	std::string str("<w:numId w:val=\"");
	str += format;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets list type
 */
UT_Error IE_Exp_OpenXML::setListType(int target, const char* type)
{
	std::string str("<w:numFmt w:val=\"");
	str += type;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets the start value of the list
 */
UT_Error IE_Exp_OpenXML::setListStartValue(int target, UT_uint32 startValue)
{
	char buffer[12]; 
	int len = snprintf(buffer, 12, "%d", startValue);
	if(len <= 0)
		return UT_IE_COULDNOTWRITE;

	std::string str("<w:start w:val=\"");
	str += buffer;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets list level text
 */
UT_Error IE_Exp_OpenXML::setListLevelText(int target, const char* text)
{
	UT_UTF8String sEscText = text;
	if(!isListBullet(text))
		sEscText.escapeXML();

	std::string str("<w:lvlText w:val=\"");
	str += sEscText.utf8_str();
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Checks whether given a string is a special list bullet symbol
 */
bool IE_Exp_OpenXML::isListBullet(const char* str)
{
	return !strcmp(str, BULLET) || !strcmp(str, SQUARE) || !strcmp(str, TRIANGLE) || !strcmp(str, TICK) || !strcmp(str, IMPLIES) || 
			!strcmp(str, DIAMOND) || !strcmp(str, BOX) || !strcmp(str, HAND) || !strcmp(str, HEART) || !strcmp(str, DASH);
}

/**
 * Sets abstract numbering id
 */
UT_Error IE_Exp_OpenXML::setAbstractNumberingId(int target, UT_uint32 id)
{
	char buffer[12]; 
	int len = snprintf(buffer, 12, "%d", id);
	if(len <= 0)
		return UT_IE_COULDNOTWRITE;

	std::string str("<w:abstractNumId w:val=\"");
	str += buffer;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}


/**
 * Sets the multilevel type of the list
 */
UT_Error IE_Exp_OpenXML::setMultilevelType(int target, const char* type)
{
	std::string str("<w:multiLevelType w:val=\"");
	str += type;
	str += "\"/>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Sets the inline image
 */
UT_Error IE_Exp_OpenXML::setImage(const char* id, const char* relId, const char* filename, const char* width, const char* height, const char* szNvPr, const char* szDocPrAttrs)
{
	std::string str("");
	std::string h("");
	std::string w("");

	h += convertToPositiveEmus(height);
	w += convertToPositiveEmus(width);

	str += "<w:drawing>";
	str += "<wp:inline distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\">";
	str += "<wp:extent cx=\"";
	str += w;
	str += "\" cy=\"";
	str += h;
	str += "\"/>";
	str += "<wp:docPr id=\"";
	str += id;
	str += "\" name=\"";
	str += filename;
	str += "\"";
	if (szDocPrAttrs && *szDocPrAttrs)
		str += szDocPrAttrs;
	str += "/>";
	str += "<a:graphic>";
	str += "<a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/picture\">";
	str += "<pic:pic>";
	str += "<pic:nvPicPr>";
	str += "<pic:cNvPr id=\"";
	str += id;
	str += "\" name=\"";
	str += filename;
	str += "\"";
	if (szDocPrAttrs && *szDocPrAttrs)
		str += szDocPrAttrs;
	str += "/>";
	str += "<pic:cNvPicPr/>";
	if (szNvPr && *szNvPr)
		str += szNvPr;
	str += "</pic:nvPicPr>";
	str += "<pic:blipFill>";
	str += "<a:blip r:embed=\"";
	str += relId;
	str += "\"/>";
	str += "</pic:blipFill>";
	str += "<pic:spPr>";
	str += "<a:xfrm>";
	str += "<a:off x=\"0\" y=\"0\"/>";
	str += "<a:ext cx=\"";
	str += w;
	str += "\" cy=\"";
	str += h;
	str += "\"/>";
	str += "</a:xfrm>";
	str += "<a:prstGeom prst=\"rect\">";
	str += "<a:avLst/>";
	str += "</a:prstGeom>";
	str += "</pic:spPr>";
	str += "</pic:pic>";
	str += "</a:graphicData>";
	str += "</a:graphic>";
	str += "</wp:inline>";
	str += "</w:drawing>";

	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Sets the positioned image
 */
UT_Error IE_Exp_OpenXML::setPositionedImage(const char* id, const char* relId, const char* filename, const char* width, const char* height, const char* xpos, const char* ypos, const char* wrapMode, const char* szNvPr, const char* szDocPrAttrs)
{
	std::string str("");
	std::string h("");
	std::string w("");
	std::string x("");
	std::string y("");
	std::string wm("bothSides"); // default wrap mode

	if(wrapMode && !strcmp(wrapMode, "wrapped-to-right"))
	{
		wm = "right";
	}
	else if(wrapMode && !strcmp(wrapMode, "wrapped-to-left"))
	{
		wm = "left";
	}

	h += convertToPositiveEmus(height);
	w += convertToPositiveEmus(width);
	x += convertToPositiveEmus(xpos);
	y += convertToPositiveEmus(ypos);

	str += "<w:drawing>";
	str += "<wp:anchor distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\" simplePos=\"0\" allowOverlap=\"0\" layoutInCell=\"1\" locked=\"0\" behindDoc=\"0\" relativeHeight=\"0\">";
	str += "<wp:simplePos x=\"0\" y=\"0\"/>";
	str += "<wp:positionH relativeFrom=\"column\">";
	str += "<wp:posOffset>";
	str += x;
	str += "</wp:posOffset>";
	str += "</wp:positionH>";
	str += "<wp:positionV relativeFrom=\"paragraph\">";
	str += "<wp:posOffset>";
	str += y;
	str += "</wp:posOffset>";
	str += "</wp:positionV>";
	str += "<wp:extent cx=\"";
	str += w;
	str += "\" cy=\"";
	str += h;
	str += "\"/>";
	str += "<wp:effectExtent l=\"0\" t=\"0\" r=\"0\" b=\"0\"/>";
	str += "<wp:wrapSquare wrapText=\"";
	str += wm;
	str += "\"/>";
	str += "<wp:docPr id=\"";
	str += id;
	str += "\" name=\"";
	str += filename;
	str += "\"";
	if (szDocPrAttrs && *szDocPrAttrs)
		str += szDocPrAttrs;
	str += "/>";
	str += "<wp:cNvGraphicFramePr>";
	str += "<a:graphicFrameLocks noChangeAspect=\"1\"/>";
	str += "</wp:cNvGraphicFramePr>";
	str += "<a:graphic>";
	str += "<a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/picture\">";
	str += "<pic:pic>";
	str += "<pic:nvPicPr>";
	str += "<pic:cNvPr id=\"";
	str += id;
	str += "\" name=\"";
	str += filename;
	str += "\"";
	if (szDocPrAttrs && *szDocPrAttrs)
		str += szDocPrAttrs;
	str += "/>";
	str += "<pic:cNvPicPr/>";
	if (szNvPr && *szNvPr)
		str += szNvPr;
	str += "</pic:nvPicPr>";
	str += "<pic:blipFill>";
	str += "<a:blip r:embed=\"";
	str += relId;
	str += "\"/>";
	str += "</pic:blipFill>";
	str += "<pic:spPr>";
	str += "<a:xfrm>";
	str += "<a:off x=\"0\" y=\"0\"/>";
	str += "<a:ext cx=\"";
	str += w;
	str += "\" cy=\"";
	str += h;
	str += "\"/>";
	str += "</a:xfrm>";
	str += "<a:prstGeom prst=\"rect\">";
	str += "<a:avLst/>";
	str += "</a:prstGeom>";
	str += "</pic:spPr>";
	str += "</pic:pic>";
	str += "</a:graphicData>";
	str += "</a:graphic>";
	str += "</wp:anchor>";
	str += "</w:drawing>";

	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Sets the relation of the image 
 */
UT_Error IE_Exp_OpenXML::setImageRelation(const char* filename, const char* id)
{
	std::string str("<Relationship Id=\"");
	str += id;
	str += "\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/image\" ";
	str += "Target=\"media/";
	str += filename;
	str += "\"/>";

	return writeTargetStream(TARGET_DOCUMENT_RELATION, str.c_str());
}

/**
 * Sets a media relationship (a:videoFile/a:audioFile/p14:media target)
 */
UT_Error IE_Exp_OpenXML::setMediaRelation(const char* filename, const char* id, const char* szRelType)
{
	std::string str("<Relationship Id=\"");
	str += id;
	str += "\" ";
	str += "Type=\"";
	str += szRelType;
	str += "\" ";
	str += "Target=\"media/";
	str += filename;
	str += "\"/>";

	return writeTargetStream(TARGET_DOCUMENT_RELATION, str.c_str());
}


/**
 * Writes an inline chart graphicFrame.  The chart payload itself lives
 * in word/charts and is related through document.xml.rels.
 */
UT_Error IE_Exp_OpenXML::setChart(const char* id, const char* relId,
								  const char* width, const char* height)
{
	std::string h(convertToPositiveEmus(height));
	std::string w(convertToPositiveEmus(width));
	std::string str;
	str += "<w:drawing>";
	str += "<wp:inline distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\">";
	str += "<wp:extent cx=\"" + w + "\" cy=\"" + h + "\"/>";
	str += "<wp:docPr id=\"";
	str += id;
	str += "\" name=\"chart ";
	str += id;
	str += "\"/>";
	str += "<wp:cNvGraphicFramePr><a:graphicFrameLocks noChangeAspect=\"1\"/></wp:cNvGraphicFramePr>";
	str += "<a:graphic><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/chart\">";
	str += "<c:chart r:id=\"";
	str += relId;
	str += "\"/></a:graphicData></a:graphic>";
	str += "</wp:inline></w:drawing>";
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Writes an anchored (floating) chart graphicFrame — same payload as
 * the inline variant but positioned by the frame geometry.
 */
UT_Error IE_Exp_OpenXML::setPositionedChart(const char* id, const char* relId,
											const char* width, const char* height,
											const char* xpos, const char* ypos,
											const char* wrapMode,
											const char* hposFrom, const char* vposFrom)
{
	std::string h(convertToPositiveEmus(height));
	std::string w(convertToPositiveEmus(width));
	std::string x(convertToPositiveEmus(xpos));
	std::string y(convertToPositiveEmus(ypos));
	std::string wm("bothSides");
	if (wrapMode && !strcmp(wrapMode, "wrapped-to-right"))
		wm = "right";
	else if (wrapMode && !strcmp(wrapMode, "wrapped-to-left"))
		wm = "left";
	bool belowText = wrapMode && !strcmp(wrapMode, "below-text");

	std::string hf = hposFrom && *hposFrom ? hposFrom : "page";
	std::string vf = vposFrom && *vposFrom ? vposFrom : "page";
	static const char * hNames[] = {
		"margin", "page", "column", "character", "leftMargin",
		"rightMargin", "insideMargin", "outsideMargin" };
	static const char * vNames[] = {
		"margin", "page", "paragraph", "line", "topMargin",
		"bottomMargin", "insideMargin", "outsideMargin" };
	bool hOK = false, vOK = false;
	for (const char * n : hNames)
		hOK = hOK || hf == n;
	for (const char * n : vNames)
		vOK = vOK || vf == n;
	if (!hOK)
		hf = "page";
	if (!vOK)
		vf = "page";

	std::string str;
	str += "<w:drawing>";
	str += "<wp:anchor distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\" simplePos=\"0\" allowOverlap=\"0\" layoutInCell=\"1\" locked=\"0\" behindDoc=\"";
	str += belowText ? "1" : "0";
	str += "\" relativeHeight=\"0\">";
	str += "<wp:simplePos x=\"0\" y=\"0\"/>";
	str += "<wp:positionH relativeFrom=\"" + hf + "\"><wp:posOffset>" + x + "</wp:posOffset></wp:positionH>";
	str += "<wp:positionV relativeFrom=\"" + vf + "\"><wp:posOffset>" + y + "</wp:posOffset></wp:positionV>";
	str += "<wp:extent cx=\"" + w + "\" cy=\"" + h + "\"/>";
	str += "<wp:effectExtent l=\"0\" t=\"0\" r=\"0\" b=\"0\"/>";
	str += "<wp:wrapSquare wrapText=\"" + wm + "\"/>";
	str += "<wp:docPr id=\"";
	str += id;
	str += "\" name=\"chart ";
	str += id;
	str += "\"/>";
	str += "<wp:cNvGraphicFramePr><a:graphicFrameLocks noChangeAspect=\"1\"/></wp:cNvGraphicFramePr>";
	str += "<a:graphic><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/chart\">";
	str += "<c:chart r:id=\"";
	str += relId;
	str += "\"/></a:graphicData></a:graphic>";
	str += "</wp:anchor></w:drawing>";
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

UT_Error IE_Exp_OpenXML::setChartRelation(const char* filename, const char* id)
{
	std::string str("<Relationship Id=\"");
	str += id;
	str += "\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/chart\" ";
	str += "Target=\"charts/";
	str += filename;
	str += "\"/>";
	return writeTargetStream(TARGET_DOCUMENT_RELATION, str.c_str());
}


/** SmartArt diagram parts are written at their original package paths;
 * the document relationships therefore use package-relative targets and
 * the standard diagramData/Layout/QuickStyle/Colors relationship types. */
UT_Error IE_Exp_OpenXML::setDiagramRelation(const char* target, const char* id,
											const char* relType)
{
	if (!target || !id || !relType)
		return UT_SAVE_EXPORTERROR;
	std::string str("<Relationship Id=\"");
	str += id;
	str += "\" Type=\"";
	str += relType;
	str += "\" Target=\"";
	str += _escape(target);
	str += "\"/>";
	return writeTargetStream(TARGET_DOCUMENT_RELATION, str.c_str());
}

/** Writes an inline SmartArt graphicFrame.  relAttrs is the already
 * assembled set of r:dm/r:lo/r:qs/r:cs attributes. */
UT_Error IE_Exp_OpenXML::setDiagram(const char* id, const char* relAttrs,
									const char* width, const char* height)
{
	std::string h(convertToPositiveEmus(height));
	std::string w(convertToPositiveEmus(width));
	std::string str;
	str += "<w:drawing>";
	str += "<wp:inline distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\">";
	str += "<wp:extent cx=\"" + w + "\" cy=\"" + h + "\"/>";
	str += "<wp:docPr id=\"";
	str += id;
	str += "\" name=\"SmartArt ";
	str += id;
	str += "\"/>";
	str += "<wp:cNvGraphicFramePr><a:graphicFrameLocks noChangeAspect=\"1\"/></wp:cNvGraphicFramePr>";
	str += "<a:graphic><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/diagram\">";
	str += "<dgm:relIds";
	if (relAttrs)
		str += relAttrs;
	str += "/></a:graphicData></a:graphic>";
	str += "</wp:inline></w:drawing>";
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/** Writes the positioned (wp:anchor) SmartArt graphicFrame. */
UT_Error IE_Exp_OpenXML::setPositionedDiagram(const char* id, const char* relAttrs,
											  const char* width, const char* height,
											  const char* xpos, const char* ypos,
											  const char* wrapMode,
											  const char* hposFrom, const char* vposFrom)
{
	std::string h(convertToPositiveEmus(height));
	std::string w(convertToPositiveEmus(width));
	std::string x(convertToPositiveEmus(xpos));
	std::string y(convertToPositiveEmus(ypos));
	std::string wm("bothSides");
	if (wrapMode && !strcmp(wrapMode, "wrapped-to-right"))
		wm = "right";
	else if (wrapMode && !strcmp(wrapMode, "wrapped-to-left"))
		wm = "left";
	bool belowText = wrapMode && !strcmp(wrapMode, "below-text");
	std::string hf = hposFrom && *hposFrom ? hposFrom : "page";
	std::string vf = vposFrom && *vposFrom ? vposFrom : "page";

	std::string str;
	str += "<w:drawing>";
	str += "<wp:anchor distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\" simplePos=\"0\" allowOverlap=\"0\" layoutInCell=\"1\" locked=\"0\" behindDoc=\"";
	str += belowText ? "1" : "0";
	str += "\" relativeHeight=\"0\">";
	str += "<wp:simplePos x=\"0\" y=\"0\"/>";
	str += "<wp:positionH relativeFrom=\"" + hf + "\"><wp:posOffset>" + x + "</wp:posOffset></wp:positionH>";
	str += "<wp:positionV relativeFrom=\"" + vf + "\"><wp:posOffset>" + y + "</wp:posOffset></wp:positionV>";
	str += "<wp:extent cx=\"" + w + "\" cy=\"" + h + "\"/>";
	str += "<wp:effectExtent l=\"0\" t=\"0\" r=\"0\" b=\"0\"/>";
	str += "<wp:wrapSquare wrapText=\"" + wm + "\"/>";
	str += "<wp:docPr id=\"";
	str += id;
	str += "\" name=\"SmartArt ";
	str += id;
	str += "\"/>";
	str += "<wp:cNvGraphicFramePr><a:graphicFrameLocks noChangeAspect=\"1\"/></wp:cNvGraphicFramePr>";
	str += "<a:graphic><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/diagram\">";
	str += "<dgm:relIds";
	if (relAttrs)
		str += relAttrs;
	str += "/></a:graphicData></a:graphic>";
	str += "</wp:anchor></w:drawing>";
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Sets the simple field
 */
UT_Error IE_Exp_OpenXML::setSimpleField(int target, const char* instr, const char* value)
{
	UT_UTF8String sEscInstr = instr;
	sEscInstr.escapeXML();
	UT_UTF8String sEscValue = value;
	sEscValue.escapeXML();
	
	std::string str("");
	str += "<w:fldSimple w:instr=\"";
	str += sEscInstr.utf8_str();
	str += "\">";
	str += "<w:r>";
	str += "<w:t>";
	str += sEscValue.utf8_str();
	str += "</w:t>";
	str += "</w:r>";
	str += "</w:fldSimple>";
	return writeTargetStream(target, str.c_str());
}

/**
 * Set the header reference
 */
UT_Error IE_Exp_OpenXML::setHeaderReference(const char* id, const char* type)
{
	std::string str("");
	str += "<w:headerReference w:type=\"";
	str += type;
	str += "\" ";
	str += "r:id=\"";
	str += id;
	str += "\"/>";
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Set the footnote reference
 */
UT_Error IE_Exp_OpenXML::setFootnoteReference(const char* id)
{
	std::string str("");
	str += "<w:footnoteReference ";
	str += "w:id=\"";
	str += id;
	str += "\"/>";
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Set the footnoteRef tag
 */
UT_Error IE_Exp_OpenXML::setFootnoteRef()
{
	std::string str("");
	str += "<w:footnoteRef/>";
	return writeTargetStream(TARGET_FOOTNOTE, str.c_str());
}

/**
 * Set the endnote reference
 */
UT_Error IE_Exp_OpenXML::setEndnoteReference(const char* id)
{
	std::string str("");
	str += "<w:endnoteReference ";
	str += "w:id=\"";
	str += id;
	str += "\"/>";
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Set the endnoteRef tag
 */
UT_Error IE_Exp_OpenXML::setEndnoteRef()
{
	std::string str("");
	str += "<w:endnoteRef/>";
	return writeTargetStream(TARGET_ENDNOTE, str.c_str());
}

/**
 * Set the footer reference
 */
UT_Error IE_Exp_OpenXML::setFooterReference(const char* id, const char* type)
{
	std::string str("");
	str += "<w:footerReference w:type=\"";
	str += type;
	str += "\" ";
	str += "r:id=\"";
	str += id;
	str += "\"/>";
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Checks whether the quantity string is a negative quantity
 */
bool IE_Exp_OpenXML::isNegativeQuantity(const gchar* quantity)
{
	return *quantity == '-';
}

/**
 * Converts the string str to EMUs, returns non-negative whole number
 */
const gchar * IE_Exp_OpenXML::convertToPositiveEmus(const gchar* str)
{
	//1 inch = 914400 EMUs
	double emu = UT_convertToInches(str) * 914400;
	if(emu < 1.0) 
		return "0";
	return UT_convertToDimensionlessString(emu, ".0");
}

/**
 * Converts the string str to points
 */
const gchar * IE_Exp_OpenXML::convertToPoints(const gchar* str)
{
	double pt = UT_convertToPoints(str);
	return UT_convertToDimensionlessString(pt, ".0");
}

/**
 * Converts the string str to twips, returns positive whole number or nullptr if twips=0
 */
const gchar * IE_Exp_OpenXML::convertToPositiveTwips(const gchar* str)
{
	double pt = UT_convertToPoints(str) * 20;
	if(pt < 0) 
		pt = -pt;
	if(pt < 1.0)
		pt = 0.0;
	return UT_convertToDimensionlessString(pt, ".0");
}

/**
 * Converts the string str to twips, returns nullptr if twips=0
 */
const gchar * IE_Exp_OpenXML::convertToTwips(const gchar* str)
{
	double pt = UT_convertToPoints(str) * 20;
	if(pt < 1.0 && pt > -1.0)
		return nullptr;
	return UT_convertToDimensionlessString(pt, ".0");
}

/**
 * Converts the string str to lines, returns nullptr if lines=0
 */
const gchar * IE_Exp_OpenXML::convertToLines(const gchar* str)
{
	//1 point == 20 twips; 1 line == 12pts --> 1 line == 20*12=240twips
	double pt = UT_convertDimensionless(str) * 240;
	if(pt < 1.0 && pt > -1.0)
		return nullptr;
	return UT_convertToDimensionlessString(pt, ".0");
}

/**
 * Converts the string str to eighths of a point
 */
const gchar * IE_Exp_OpenXML::computeBorderWidth(const gchar* str)
{
	//in eighths of a point
	double pt = UT_convertToPoints(str) * 8;
	if(pt < 1.0 && pt > -1.0)
		return "0";
	return UT_convertToDimensionlessString(pt, ".0");
}

/**
 * Computes the font-size 
 */
const gchar * IE_Exp_OpenXML::computeFontSize(const gchar* str)
{
	//font-size=X pt --> return 2*X
	double pt = UT_convertDimensionless(str) * 2;
	return UT_convertToDimensionlessString(pt, ".0");
}

/**
 * Cleans up everything. Called by the destructor.
 */
void IE_Exp_OpenXML::_cleanup ()
{
	m_pDoc = nullptr;

	/* the media/header/footer maps own their streams; headerStream and
	 * footerStream are merely aliases of the most recent map entry */
	std::map<std::string, GsfOutput*>::iterator it;
	for (it = mediaStreams.begin(); it != mediaStreams.end(); ++it)
		s_release_gsf_output(it->second);
	mediaStreams.clear();

	for (it = headerStreams.begin(); it != headerStreams.end(); ++it)
	{
		if (headerStream == it->second)
			headerStream = nullptr;
		s_release_gsf_output(it->second);
	}
	headerStreams.clear();

	for (it = footerStreams.begin(); it != footerStreams.end(); ++it)
	{
		if (footerStream == it->second)
			footerStream = nullptr;
		s_release_gsf_output(it->second);
	}
	footerStreams.clear();

	s_release_gsf_output(footnoteStream);
	s_release_gsf_output(endnoteStream);
	s_release_gsf_output(commentStream);
	s_release_gsf_output(settingsStream);
	s_release_gsf_output(headerStream);
	s_release_gsf_output(footerStream);
	s_release_gsf_output(numberingStream);
	s_release_gsf_output(stylesStream);
	s_release_gsf_output(contentTypesStream);
	s_release_gsf_output(relStream);
	s_release_gsf_output(wordRelStream);
	s_release_gsf_output(documentStream);

	s_release_gsf_output(relsDir);
	for (it = chartStreams.begin(); it != chartStreams.end(); ++it)
		s_release_gsf_output(it->second);
	chartStreams.clear();

	for (auto pit = packageStreams.begin(); pit != packageStreams.end(); ++pit)
		s_release_gsf_output(pit->second);
	packageStreams.clear();
	for (auto dit = packageDirs.begin(); dit != packageDirs.end(); ++dit)
	{
		/* the "word" cache entry aliases the wordDir member, which is
		 * released separately below */
		if (dit->second != reinterpret_cast<GsfOutfile*>(wordDir))
			s_release_gsf_output(dit->second);
	}
	packageDirs.clear();

	s_release_gsf_output(wordMediaDir);
	s_release_gsf_output(wordChartsDir);
	s_release_gsf_output(wordRelsDir);
	s_release_gsf_output(wordDir);
	s_release_gsf_output(root);
}

/**
 * Starts the numbering.xml file which describes the default list styles
 */
UT_Error IE_Exp_OpenXML::startNumbering()
{
	UT_Error err = UT_OK;

	numberingStream = gsf_output_memory_new();

	if(!numberingStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, numbering.xml file couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}

	err = writeXmlHeader(numberingStream);
	if(err != UT_OK)
	{
		return err;
	}	

	std::string str("<w:numbering ");
	str += "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"";
	str += ">";

	return writeTargetStream(TARGET_NUMBERING, str.c_str());
}

/**
 * Finishes the numbering.xml file which describes the contents of the package
 */
UT_Error IE_Exp_OpenXML::finishNumbering()
{
	UT_Error err = UT_OK;

	err = writeTargetStream(TARGET_NUMBERING, "</w:numbering>");
	if(err != UT_OK)
	{
		UT_DEBUGMSG(("FRT: ERROR, cannot write to numbering.xml file\n"));	
		return err;
	}

	UT_GsfOutputPtr numberingFile(gsf_outfile_new_child(wordDir, "numbering.xml", FALSE));

	if(!numberingFile)
		return UT_SAVE_EXPORTERROR;

 	if(!gsf_output_write(numberingFile.get(), gsf_output_size(numberingStream),
					 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(numberingStream))))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(numberingStream))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(numberingFile.get()))
	{
		UT_DEBUGMSG(("FRT: ERROR, numbering.xml file couldn't be closed\n"));
		return UT_SAVE_EXPORTERROR;
	}
	return UT_OK;
}

/**
 * Starts the styles.xml file which describes the default styles
 */
UT_Error IE_Exp_OpenXML::startStyles()
{
	UT_Error err = UT_OK;

	stylesStream = gsf_output_memory_new();

	if(!stylesStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, styles.xml file couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}

	err = writeXmlHeader(stylesStream);
	if(err != UT_OK)
	{
		return err;
	}	

	std::string str("<w:styles ");
	str += "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" ";
	str += "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">";

	return writeTargetStream(TARGET_STYLES, str.c_str());
}

/**
 * Finishes the styles.xml file which describes the contents of the package
 */
UT_Error IE_Exp_OpenXML::finishStyles()
{
	UT_Error err = UT_OK;

	err = writeTargetStream(TARGET_STYLES, "</w:styles>");
	if(err != UT_OK)
	{
		UT_DEBUGMSG(("FRT: ERROR, cannot write to styles.xml file\n"));	
		return err;
	}

	UT_GsfOutputPtr stylesFile(gsf_outfile_new_child(wordDir, "styles.xml", FALSE));

	if(!stylesFile)
		return UT_SAVE_EXPORTERROR;

 	if(!gsf_output_write(stylesFile.get(), gsf_output_size(stylesStream),
					 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(stylesStream))))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(stylesStream))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(stylesFile.get()))
	{
		UT_DEBUGMSG(("FRT: ERROR, styles.xml file couldn't be closed\n"));
		return UT_SAVE_EXPORTERROR;
	}
	return UT_OK;
}

/**
 * Writes word/fontTable.xml listing the font families the document
 * actually references (collected by setFontFamily), and registers the
 * part in document.xml.rels + [Content_Types].xml.  Called from
 * finishDocument while the rels and content-type streams are still
 * open; the relationship id is deliberately non-numeric so it cannot
 * collide with the "rId<element id>" ids images and hyperlinks use.
 */
UT_Error IE_Exp_OpenXML::_writeFontTable()
{
	if(usedFonts.empty() || !wordDir)
		return UT_OK;

	UT_Error err = writeTargetStream(TARGET_DOCUMENT_RELATION,
		"<Relationship Id=\"rIdFontTable\" "
		"Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/fontTable\" "
		"Target=\"fontTable.xml\"/>");
	if(err != UT_OK)
		return err;

	err = writeTargetStream(TARGET_CONTENT,
		"<Override PartName=\"/word/fontTable.xml\" "
		"ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.fontTable+xml\"/>");
	if(err != UT_OK)
		return err;

	UT_GsfOutputPtr fontTableFile(
		gsf_outfile_new_child(wordDir, "fontTable.xml", FALSE));
	if(!fontTableFile)
		return UT_SAVE_EXPORTERROR;

	std::string str("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>");
	str += "<w:fonts xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">";
	for(const auto & family : usedFonts)
	{
		UT_UTF8String sEscFamily = family.c_str();
		sEscFamily.escapeXML();
		str += "<w:font w:name=\"";
		str += sEscFamily.utf8_str();
		str += "\"/>";
	}
	str += "</w:fonts>";

 	if(!gsf_output_write(fontTableFile.get(), str.size(),
					 reinterpret_cast<const guint8*>(str.data())))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(fontTableFile.get()))
	{
		UT_DEBUGMSG(("FRT: ERROR, fontTable.xml file couldn't be closed\n"));
		return UT_SAVE_EXPORTERROR;
	}
	return UT_OK;
}

/**
 * Writes docProps/core.xml and docProps/app.xml from the document's
 * meta-data map so Word's document properties survive export.
 * Only properties that are actually set are written.
 */
UT_Error IE_Exp_OpenXML::_writeDocProps()
{
	UT_GsfOutputPtr propsDir(gsf_outfile_new_child(root, "docProps", TRUE));
	if (!propsDir)
		return UT_SAVE_EXPORTERROR;

	std::string val;

	// append "<prefix:name>escaped value</prefix:name>" when the meta
	// key is present and non-empty
	auto prop = [&](const char * szKey, const char * szElement,
					std::string & xml)
	{
		if (m_pDoc->getMetaDataProp(szKey, val) && !val.empty())
			xml += "<" + std::string(szElement) + ">" + _escape(val) +
				"</" + szElement + ">\n";
	};

	// ---------- core.xml ----------
	std::string core(
		"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
		"<cp:coreProperties"
		" xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\""
		" xmlns:dc=\"http://purl.org/dc/elements/1.1/\""
		" xmlns:dcterms=\"http://purl.org/dc/terms/\""
		" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\">\n");

	prop(PD_META_KEY_TITLE, "dc:title", core);
	prop(PD_META_KEY_SUBJECT, "dc:subject", core);
	prop(PD_META_KEY_CREATOR, "dc:creator", core);
	prop(PD_META_KEY_KEYWORDS, "cp:keywords", core);
	prop(PD_META_KEY_DESCRIPTION, "dc:description", core);
	prop(PD_META_KEY_LASTMODIFIEDBY, "cp:lastModifiedBy", core);
	prop(PD_META_KEY_REVISION, "cp:revision", core);
	prop(PD_META_KEY_CATEGORY, "cp:category", core);
	prop(PD_META_KEY_CONTENTSTATUS, "cp:contentStatus", core);
	prop(PD_META_KEY_LANGUAGE, "dc:language", core);

	// dcterms dates must be typed W3CDTF values for Word to accept them
	if (m_pDoc->getMetaDataProp(PD_META_KEY_DATE, val) && _looksLikeISODate(val))
		core += "<dcterms:created xsi:type=\"dcterms:W3CDTF\">" +
			_escape(val) + "</dcterms:created>\n";
	if (m_pDoc->getMetaDataProp(PD_META_KEY_DATE_LAST_CHANGED, val) &&
		_looksLikeISODate(val))
		core += "<dcterms:modified xsi:type=\"dcterms:W3CDTF\">" +
			_escape(val) + "</dcterms:modified>\n";
	if (m_pDoc->getMetaDataProp(PD_META_KEY_LASTPRINTED, val) &&
		_looksLikeISODate(val))
		core += "<cp:lastPrinted>" + _escape(val) + "</cp:lastPrinted>\n";

	core += "</cp:coreProperties>";

	UT_GsfOutputPtr coreFile(gsf_outfile_new_child(
		GSF_OUTFILE(propsDir.get()), "core.xml", FALSE));
	if (!coreFile)
		return UT_SAVE_EXPORTERROR;
	if (!gsf_output_write(coreFile.get(), core.size(),
						 reinterpret_cast<const guint8 *>(core.c_str())) ||
		!gsf_output_close(coreFile.get()))
		return UT_SAVE_EXPORTERROR;

	// ---------- app.xml ----------
	std::string app(
		"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
		"<Properties"
		" xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\""
		" xmlns:vt=\"http://schemas.openxmlformats.org/officeDocument/2006/docPropsVTypes\">\n");

	if (m_pDoc->getMetaDataProp(PD_META_KEY_TEMPLATE, val) && !val.empty())
		app += "<Template>" + _escape(val) + "</Template>\n";
	else
		app += "<Template>Normal.dotm</Template>\n";

	if (m_pDoc->getMetaDataProp(PD_META_KEY_EDITING_DURATION, val) &&
		!val.empty() && val.find_first_not_of("0123456789") == std::string::npos)
		app += "<TotalTime>" + val + "</TotalTime>\n";

	prop(PD_META_KEY_MANAGER, "Manager", app);
	prop(PD_META_KEY_COMPANY, "Company", app);

	app += "<Application>" + _escape(std::string("Abinova/") + PACKAGE_VERSION) +
		"</Application>\n";
	app += "</Properties>";

	UT_GsfOutputPtr appFile(gsf_outfile_new_child(
		GSF_OUTFILE(propsDir.get()), "app.xml", FALSE));
	if (!appFile)
		return UT_SAVE_EXPORTERROR;
	if (!gsf_output_write(appFile.get(), app.size(),
						 reinterpret_cast<const guint8 *>(app.c_str())) ||
		!gsf_output_close(appFile.get()))
		return UT_SAVE_EXPORTERROR;

	return UT_OK;
}

/**
 * Starts the [Content_Types].xml file which describes the contents of the package
 */
UT_Error IE_Exp_OpenXML::startContentTypes()
{
	UT_Error err = UT_OK;

	contentTypesStream = gsf_output_memory_new();

	if(!contentTypesStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, [Content_Types].xml file couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}

	//we only have .rels and .xml file types in the simple basis file
	//TODO: extend this for other file types as needed
	err = writeXmlHeader(contentTypesStream);
	if(err != UT_OK)
	{
		return err;
	}	

	std::string str("<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">");
	str += "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>";
	str += "<Default Extension=\"xml\" ContentType=\"application/xml\"/>";
	str += "<Default Extension=\"png\" ContentType=\"image/png\"/>";
	str += "<Default Extension=\"jpg\" ContentType=\"image/jpeg\"/>";
	str += "<Default Extension=\"jpeg\" ContentType=\"image/jpeg\"/>";
	str += "<Default Extension=\"gif\" ContentType=\"image/gif\"/>";
	str += "<Default Extension=\"tiff\" ContentType=\"image/tiff\"/>";
	str += "<Default Extension=\"svg\" ContentType=\"image/svg+xml\"/>";
	str += "<Default Extension=\"mp3\" ContentType=\"audio/mpeg\"/>";
	str += "<Default Extension=\"m4a\" ContentType=\"audio/mp4\"/>";
	str += "<Default Extension=\"wav\" ContentType=\"audio/wav\"/>";
	str += "<Default Extension=\"ogg\" ContentType=\"audio/ogg\"/>";
	str += "<Default Extension=\"oga\" ContentType=\"audio/ogg\"/>";
	str += "<Default Extension=\"flac\" ContentType=\"audio/flac\"/>";
	str += "<Default Extension=\"aac\" ContentType=\"audio/aac\"/>";
	str += "<Default Extension=\"wma\" ContentType=\"audio/x-ms-wma\"/>";
	str += "<Default Extension=\"weba\" ContentType=\"audio/webm\"/>";
	str += "<Default Extension=\"mid\" ContentType=\"audio/midi\"/>";
	str += "<Default Extension=\"mp4\" ContentType=\"video/mp4\"/>";
	str += "<Default Extension=\"m4v\" ContentType=\"video/mp4\"/>";
	str += "<Default Extension=\"mov\" ContentType=\"video/quicktime\"/>";
	str += "<Default Extension=\"avi\" ContentType=\"video/x-msvideo\"/>";
	str += "<Default Extension=\"mkv\" ContentType=\"video/x-matroska\"/>";
	str += "<Default Extension=\"webm\" ContentType=\"video/webm\"/>";
	str += "<Default Extension=\"wmv\" ContentType=\"video/x-ms-wmv\"/>";
	str += "<Default Extension=\"ogv\" ContentType=\"video/ogg\"/>";
	str += "<Default Extension=\"mpg\" ContentType=\"video/mpeg\"/>";
	str += "<Default Extension=\"mpeg\" ContentType=\"video/mpeg\"/>";
	str += "<Default Extension=\"3gp\" ContentType=\"video/3gpp\"/>";
	str += "<Default Extension=\"flv\" ContentType=\"video/x-flv\"/>";
	str += "<Default Extension=\"bin\" ContentType=\"application/octet-stream\"/>";
	str += "<Override PartName=\"/word/document.xml\" ";
	str += "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>";
	str += "<Override PartName=\"/word/styles.xml\" ";
	str += "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>";
	str += "<Override PartName=\"/word/settings.xml\" ";
	str += "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.settings+xml\"/>";
	str += "<Override PartName=\"/word/numbering.xml\" ";
	str += "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml\"/>";
	str += "<Override PartName=\"/word/footnotes.xml\" ";
	str += "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.footnotes+xml\"/>";
	str += "<Override PartName=\"/word/endnotes.xml\" ";
	str += "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.endnotes+xml\"/>";
	str += "<Override PartName=\"/word/comments.xml\" ";
	str += "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.comments+xml\"/>";
	str += "<Override PartName=\"/docProps/core.xml\" ";
	str += "ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>";
	str += "<Override PartName=\"/docProps/app.xml\" ";
	str += "ContentType=\"application/vnd.openxmlformats-officedocument.extended-properties+xml\"/>";

	return writeTargetStream(TARGET_CONTENT, str.c_str());
}

/**
 * Finishes the [Content_Types].xml file which describes the contents of the package
 */
UT_Error IE_Exp_OpenXML::finishContentTypes()
{
	UT_Error err = UT_OK;

	err = writeTargetStream(TARGET_CONTENT, "</Types>");
	if(err != UT_OK)
	{
		UT_DEBUGMSG(("FRT: ERROR, cannot write to [Content_Types].xml file\n"));	
		return err;
	}

	UT_GsfOutputPtr contentTypesFile(gsf_outfile_new_child(root, "[Content_Types].xml", FALSE));

	if(!contentTypesFile)
		return UT_SAVE_EXPORTERROR;

 	if(!gsf_output_write(contentTypesFile.get(), gsf_output_size(contentTypesStream),
					 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(contentTypesStream))))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(contentTypesStream))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(contentTypesFile.get()))
	{
		UT_DEBUGMSG(("FRT: ERROR, [Content_Types].xml file couldn't be closed\n"));
		return UT_SAVE_EXPORTERROR;
	}
	return UT_OK;
}

/**
 * Writes the relationships for the files within the package 
 * Outputs the _rels folder and _rels/.rels file which defines the package relations.
 */
UT_Error IE_Exp_OpenXML::startRelations()
{
	UT_Error err = UT_OK;

	relStream = gsf_output_memory_new();
	if(!relStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, .rels file couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}

	err = writeXmlHeader(relStream);
	if(err != UT_OK)
	{
		return err;
	}	

	std::string str("<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
	str += "<Relationship Id=\"rId1\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" ";
	str += "Target=\"word/document.xml\"/>";
	str += "<Relationship Id=\"rId2\" ";
	str += "Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" ";
	str += "Target=\"docProps/core.xml\"/>";
	str += "<Relationship Id=\"rId3\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/extended-properties\" ";
	str += "Target=\"docProps/app.xml\"/>";

	return writeTargetStream(TARGET_RELATION, str.c_str());

}

/**
 * Finishes the relationships
 */
UT_Error IE_Exp_OpenXML::finishRelations()
{
	UT_Error err = UT_OK;

	err = writeTargetStream(TARGET_RELATION, "</Relationships>");
	if(err != UT_OK)
	{
		UT_DEBUGMSG(("FRT: ERROR, cannot write to .rels file\n"));	
		return err;
	}

	relsDir = GSF_OUTFILE(gsf_outfile_new_child(root, "_rels", TRUE)); 
	if(!relsDir)
	{
		UT_DEBUGMSG(("FRT: ERROR, _rels directory couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}

	UT_GsfOutputPtr relFile(gsf_outfile_new_child(relsDir, ".rels", FALSE));

	if(!relFile)
		return UT_SAVE_EXPORTERROR;

 	if(!gsf_output_write(relFile.get(), gsf_output_size(relStream),
					 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(relStream))))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(relStream))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(relFile.get()))
	{
		UT_DEBUGMSG(("FRT: ERROR, .rels file couldn't be closed\n"));
		return UT_SAVE_EXPORTERROR;
	}

	return UT_OK;
}

/** 
 * Outputs the word/_rels folder and word/_rels/document.xml.rels file
 */
UT_Error IE_Exp_OpenXML::startWordRelations()
{
	UT_Error err = UT_OK;

	wordRelStream = gsf_output_memory_new();
	if(!wordRelStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, document.xml.rels file couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}

	err = writeXmlHeader(wordRelStream);
	if(err != UT_OK)
	{
		return err;
	}	

	std::string str("<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
	str += "<Relationship Id=\"rId1\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" ";
	str += "Target=\"styles.xml\"/>";
	str += "<Relationship Id=\"rId2\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/numbering\" ";
	str += "Target=\"numbering.xml\"/>";
	str += "<Relationship Id=\"rId3\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/settings\" ";
	str += "Target=\"settings.xml\"/>";
	str += "<Relationship Id=\"rId4\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/footnotes\" ";
	str += "Target=\"footnotes.xml\"/>";
	str += "<Relationship Id=\"rId5\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/endnotes\" ";
	str += "Target=\"endnotes.xml\"/>";
	str += "<Relationship Id=\"rId6\" ";
	str += "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/comments\" ";
	str += "Target=\"comments.xml\"/>";

	return writeTargetStream(TARGET_DOCUMENT_RELATION, str.c_str());

}

/**
 * Finishes the relationships
 */
UT_Error IE_Exp_OpenXML::finishWordRelations()
{
	UT_Error err = UT_OK;
	
	err = writeTargetStream(TARGET_DOCUMENT_RELATION, "</Relationships>");
	if(err != UT_OK)
	{
		UT_DEBUGMSG(("FRT: ERROR, cannot write to document.xml.rels file\n"));	
		return err;
	}

	wordRelsDir = GSF_OUTFILE(gsf_outfile_new_child(wordDir, "_rels", TRUE)); 
	if(!wordRelsDir)
	{
		UT_DEBUGMSG(("FRT: ERROR, word/_rels directory couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}

	UT_GsfOutputPtr wordRelFile(gsf_outfile_new_child(wordRelsDir, "document.xml.rels", FALSE));

	if(!wordRelFile)
		return UT_SAVE_EXPORTERROR;

 	if(!gsf_output_write(wordRelFile.get(), gsf_output_size(wordRelStream),
					 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(wordRelStream))))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(wordRelStream))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(wordRelFile.get()))
	{
		UT_DEBUGMSG(("FRT: ERROR, document.xml.rels file couldn't be closed\n"));
		return UT_SAVE_EXPORTERROR;
	}

	return UT_OK;
}

/** 
 * Does nothing for now. 
 * If we need a default file in word/media folder we should create the necessary stream here.
 */
UT_Error IE_Exp_OpenXML::startWordMedia()
{
	return UT_OK;
}

/**
 * Exports all the image streams to actual files in the word/media folder
 */
UT_Error IE_Exp_OpenXML::finishWordMedia()
{
	wordMediaDir = GSF_OUTFILE(gsf_outfile_new_child(wordDir, "media", TRUE)); 
	if(!wordMediaDir)
	{
		UT_DEBUGMSG(("FRT: ERROR, word/media directory couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}

	std::map<std::string, GsfOutput*>::iterator it;
	for (it = mediaStreams.begin(); it != mediaStreams.end(); it++) {

		UT_GsfOutputPtr imageFile(gsf_outfile_new_child(wordMediaDir, it->first.c_str(), FALSE));

		if(!imageFile)
			return UT_SAVE_EXPORTERROR;

	 	if(!gsf_output_write(imageFile.get(), gsf_output_size(it->second),
						 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(it->second))))
		{
			return UT_SAVE_EXPORTERROR;
		}

		if(!gsf_output_close(it->second))
		{
			return UT_SAVE_EXPORTERROR;
		}

		if(!gsf_output_close(imageFile.get()))
		{
			UT_DEBUGMSG(("FRT: ERROR, image file couldn't be closed\n"));
			return UT_SAVE_EXPORTERROR;
		}
	}
	
	return UT_OK;
}

UT_Error IE_Exp_OpenXML::finishWordCharts()
{
	if (chartStreams.empty())
		return UT_OK;
	wordChartsDir = GSF_OUTFILE(gsf_outfile_new_child(wordDir, "charts", TRUE));
	if(!wordChartsDir)
		return UT_SAVE_EXPORTERROR;
	for (auto it = chartStreams.begin(); it != chartStreams.end(); ++it)
	{
		UT_GsfOutputPtr chartFile(gsf_outfile_new_child(wordChartsDir, it->first.c_str(), FALSE));
		if(!chartFile)
			return UT_SAVE_EXPORTERROR;
		if(!gsf_output_write(chartFile.get(), gsf_output_size(it->second),
						 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(it->second))))
			return UT_SAVE_EXPORTERROR;
		if(!gsf_output_close(it->second) || !gsf_output_close(chartFile.get()))
			return UT_SAVE_EXPORTERROR;
	}
	return UT_OK;
}

/* write the stashed verbatim parts at their original in-package paths,
 * creating intermediate zip directories on demand */
UT_Error IE_Exp_OpenXML::finishPackageParts()
{
	if (packageStreams.empty())
		return UT_OK;

	/* resolve dirPath ("word/embeddings" style) to a zip directory,
	 * creating levels on demand; the first "word" segment aliases the
	 * wordDir member rather than creating a competing child */
	auto dirFor = [&](const std::string & dirPath) -> GsfOutfile* {
		GsfOutfile* parent = nullptr;
		std::string cur;
		size_t pos = 0;
		while (pos <= dirPath.size())
		{
			size_t slash = dirPath.find('/', pos);
			std::string seg = slash == std::string::npos ?
				dirPath.substr(pos) : dirPath.substr(pos, slash - pos);
			if (!seg.empty())
			{
				std::string next = cur.empty() ? seg : cur + "/" + seg;
				auto dit = packageDirs.find(next);
				if (dit != packageDirs.end())
				{
					parent = dit->second;
				}
				else if (seg == "word" && cur.empty())
				{
					parent = wordDir;
					packageDirs[next] = parent; // non-owning alias
				}
				else
				{
					GsfOutfile* base = parent ? parent : GSF_OUTFILE(root);
					parent = GSF_OUTFILE(gsf_outfile_new_child(base, seg.c_str(), TRUE));
					if (!parent)
						return static_cast<GsfOutfile*>(nullptr);
					packageDirs[next] = parent;
				}
				cur = next;
			}
			if (slash == std::string::npos)
				break;
			pos = slash + 1;
		}
		return parent;
	};

	for (auto it = packageStreams.begin(); it != packageStreams.end(); ++it)
	{
		const std::string & path = it->first;
		size_t slash = path.rfind('/');
		std::string dir = slash == std::string::npos ? "" : path.substr(0, slash);
		std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
		GsfOutfile* parent = dir.empty() ? GSF_OUTFILE(root) : dirFor(dir);
		if (!parent)
			return UT_SAVE_EXPORTERROR;
		UT_GsfOutputPtr partFile(gsf_outfile_new_child(parent, name.c_str(), FALSE));
		if (!partFile)
			return UT_SAVE_EXPORTERROR;
		if (!gsf_output_write(partFile.get(), gsf_output_size(it->second),
							  gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(it->second))))
			return UT_SAVE_EXPORTERROR;
		if (!gsf_output_close(it->second) || !gsf_output_close(partFile.get()))
			return UT_SAVE_EXPORTERROR;
	}
	return UT_OK;
}

/**
 * Starts the main part of the document to word/document.xml file.
 */
UT_Error IE_Exp_OpenXML::startMainPart()
{
	UT_Error err = UT_OK;

	documentStream = gsf_output_memory_new();
	if(!documentStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, document.xml file couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}	

	err = writeXmlHeader(documentStream);
	if(err != UT_OK)
	{
		return err;
	}	

	std::string str("<w:document xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" ");
	str += "xmlns:v=\"urn:schemas-microsoft-com:vml\" ";
	str += "xmlns:wx=\"http://schemas.microsoft.com/office/word/2003/auxHint\" ";
	str += "xmlns:wp=\"http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing\" ";
	str += "xmlns:m=\"http://schemas.openxmlformats.org/officeDocument/2006/math\" ";
	str += "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" ";
	str += "xmlns:c=\"http://schemas.openxmlformats.org/drawingml/2006/chart\" ";
	str += "xmlns:dgm=\"http://schemas.openxmlformats.org/drawingml/2006/diagram\" ";
	str += "xmlns:pic=\"http://schemas.openxmlformats.org/drawingml/2006/picture\" ";
	str += "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:body>";
	
	return writeTargetStream(TARGET_DOCUMENT, str.c_str());
}

/**
 * Finishes the main part of the document to word/document.xml file.
 */
UT_Error IE_Exp_OpenXML::finishMainPart()
{
	UT_Error err = UT_OK;

	err = writeTargetStream(TARGET_DOCUMENT, "</w:body></w:document>");
	if(err != UT_OK)
	{
		UT_DEBUGMSG(("FRT: ERROR, cannot write to document.xml file\n"));	
		return err;
	}

	wordDir = GSF_OUTFILE(gsf_outfile_new_child(root, "word", TRUE)); 
	if(!wordDir)
	{
		UT_DEBUGMSG(("FRT: ERROR, word directory couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}
	
	UT_GsfOutputPtr documentFile(gsf_outfile_new_child(wordDir, "document.xml", FALSE));

	if(!documentFile)
		return UT_SAVE_EXPORTERROR;

 	if(!gsf_output_write(documentFile.get(), gsf_output_size(documentStream),
					 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(documentStream))))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(documentStream))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(documentFile.get()))
	{
		UT_DEBUGMSG(("FRT: ERROR, document.xml file couldn't be closed\n"));
		return UT_SAVE_EXPORTERROR;
	}

	return UT_OK;
}

/**
 * Starts the settings of the document in word/settings.xml file.
 */
UT_Error IE_Exp_OpenXML::startSettings()
{
	UT_Error err = UT_OK;

	settingsStream = gsf_output_memory_new();
	if(!settingsStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, settings.xml file couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}	

	err = writeXmlHeader(settingsStream);
	if(err != UT_OK)
	{
		return err;
	}	

	std::string str("<w:settings xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" ");
	str += "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">";

	/* Word turns tracking on for a document via w:trackChanges —
	 * mirror the piece table's mark-revisions flag so exported
	 * ins/del markup stays live.  On a docx -> docx round-trip the
	 * flag instead survives as the "document-track-changes" doc
	 * property (the importer does not set the marking flag itself),
	 * so consult both. */
	bool bTrack = m_pDoc && m_pDoc->isMarkRevisions();
	if(!bTrack && m_pDoc && m_pDoc->getAttrProp())
	{
		const gchar * v = nullptr;
		if(m_pDoc->getAttrProp()->getProperty("document-track-changes",
											  v) && v)
			bTrack = !strcmp(v, "1") || !strcmp(v, "true") ||
					 !strcmp(v, "on");
	}
	if(bTrack)
		str += "<w:trackChanges/>";

	if(m_pDoc && m_pDoc->getAttrProp())
	{
		const gchar * compat = nullptr;
		if(m_pDoc->getAttrProp()->getProperty("document-compatibility-mode",
											  compat) && compat && *compat)
		{
			str += "<w:compat><w:compatSetting w:name=\"compatibilityMode\" ";
			str += "w:uri=\"http://schemas.microsoft.com/office/word\" w:val=\"";
			str += UT_escapeXML(compat);
			str += "\"/></w:compat>";
		}
	}

	/* w:documentProtection: the enforced flag + edit mode come from
	 * the document-protected/-protection-mode doc props; every other
	 * attribute (crypt* hash verifier, formatting, newer fields)
	 * splats back out of the packed document-protection-attrs so a
	 * docx -> docx round-trip carries the element whole */
	if(m_pDoc && m_pDoc->getAttrProp())
	{
		const gchar * prot = nullptr, * mode = nullptr, * attrs = nullptr;
		const PP_AttrProp * ap = m_pDoc->getAttrProp();
		ap->getProperty("document-protected", prot);
		ap->getProperty("document-protection-mode", mode);
		ap->getProperty("document-protection-attrs", attrs);
		const bool bProtected = prot &&
			(!strcmp(prot, "1") || !strcmp(prot, "true") ||
			 !strcmp(prot, "on"));
		if(bProtected || (mode && *mode) || (attrs && *attrs))
		{
			str += "<w:documentProtection";
			if(mode && *mode)
			{
				str += " w:edit=\"";
				str += UT_escapeXML(mode);
				str += "\"";
			}
			if(bProtected)
				str += " w:enforcement=\"1\"";
			std::vector<std::pair<std::string, std::string>> extra;
			UT_dp_unpackAttrs(attrs ? attrs : "", extra);
			for(const auto & kv : extra)
			{
				str += " w:";
				str += kv.first;
				str += "=\"";
				str += UT_escapeXML(kv.second);
				str += "\"";
			}
			str += "/>";
		}
	}

	return writeTargetStream(TARGET_SETTINGS, str.c_str());
}

/**
 * Finishes the settings of the document in word/setting.xml file.
 */
UT_Error IE_Exp_OpenXML::finishSettings()
{
	UT_Error err = UT_OK;

	err = writeTargetStream(TARGET_SETTINGS, "</w:settings>");
	if(err != UT_OK)
	{
		UT_DEBUGMSG(("FRT: ERROR, cannot write to settings.xml file\n"));	
		return err;
	}
	
	UT_GsfOutputPtr settingsFile(gsf_outfile_new_child(wordDir, "settings.xml", FALSE));

	if(!settingsFile)
		return UT_SAVE_EXPORTERROR;

 	if(!gsf_output_write(settingsFile.get(), gsf_output_size(settingsStream),
					 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(settingsStream))))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(settingsStream))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(settingsFile.get()))
	{
		UT_DEBUGMSG(("FRT: ERROR, setting.xml file couldn't be closed\n"));
		return UT_SAVE_EXPORTERROR;
	}

	return UT_OK;
}

/**
 * Does nothing for now.
 */
UT_Error IE_Exp_OpenXML::startHeaders()
{
	return UT_OK;
}

/**
 * Finishes the headers in word/header.xml file.
 */
UT_Error IE_Exp_OpenXML::finishHeaders()
{
	std::map<std::string, GsfOutput*>::iterator it;
	for (it = headerStreams.begin(); it != headerStreams.end(); it++) {

		std::string filename("header");
		filename += it->first.c_str();
		filename += ".xml";

		UT_GsfOutputPtr headerFile(gsf_outfile_new_child(wordDir, filename.c_str(), FALSE));

		if(!headerFile)
			return UT_SAVE_EXPORTERROR;

	 	if(!gsf_output_write(headerFile.get(), gsf_output_size(it->second),
						 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(it->second))))
		{
			return UT_SAVE_EXPORTERROR;
		}

		if(!gsf_output_close(it->second))
		{
			return UT_SAVE_EXPORTERROR;
		}

		if(!gsf_output_close(headerFile.get()))
		{
			UT_DEBUGMSG(("FRT: ERROR, header file couldn't be closed\n"));
			return UT_SAVE_EXPORTERROR;
		}
	}
	
	return UT_OK;
}

/**
 * Does nothing for now.
 */
UT_Error IE_Exp_OpenXML::startFooters()
{
	return UT_OK;
}

/**
 * Finishes the headers in word/footer.xml file.
 */
UT_Error IE_Exp_OpenXML::finishFooters()
{
	std::map<std::string, GsfOutput*>::iterator it;
	for (it = footerStreams.begin(); it != footerStreams.end(); it++) {

		std::string filename("footer");
		filename += it->first.c_str();
		filename += ".xml";

		UT_GsfOutputPtr footerFile(gsf_outfile_new_child(wordDir, filename.c_str(), FALSE));

		if(!footerFile)
			return UT_SAVE_EXPORTERROR;

	 	if(!gsf_output_write(footerFile.get(), gsf_output_size(it->second),
						 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(it->second))))
		{
			return UT_SAVE_EXPORTERROR;
		}

		if(!gsf_output_close(it->second))
		{
			return UT_SAVE_EXPORTERROR;
		}

		if(!gsf_output_close(footerFile.get()))
		{
			UT_DEBUGMSG(("FRT: ERROR, footer file couldn't be closed\n"));
			return UT_SAVE_EXPORTERROR;
		}
	}
	
	return UT_OK;
}

/**
 * Starts the footnotes.xml file which describes the footnotes
 */
UT_Error IE_Exp_OpenXML::startFootnotes()
{
	UT_Error err = UT_OK;

	footnoteStream = gsf_output_memory_new();

	if(!footnoteStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, footnotes.xml file couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}

	err = writeXmlHeader(footnoteStream);
	if(err != UT_OK)
	{
		return err;
	}	

	std::string str("<w:footnotes ");
	str += "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"";
	str += ">";

	return writeTargetStream(TARGET_FOOTNOTE, str.c_str());
}

/**
 * Finishes the footnotes.xml file 
 */
UT_Error IE_Exp_OpenXML::finishFootnotes()
{
	UT_Error err = UT_OK;

	err = writeTargetStream(TARGET_FOOTNOTE, "</w:footnotes>");
	if(err != UT_OK)
	{
		UT_DEBUGMSG(("FRT: ERROR, cannot write to footnotes.xml file\n"));	
		return err;
	}

	UT_GsfOutputPtr footnoteFile(gsf_outfile_new_child(wordDir, "footnotes.xml", FALSE));

	if(!footnoteFile)
		return UT_SAVE_EXPORTERROR;

 	if(!gsf_output_write(footnoteFile.get(), gsf_output_size(footnoteStream),
					 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(footnoteStream))))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(footnoteStream))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(footnoteFile.get()))
	{
		UT_DEBUGMSG(("FRT: ERROR, footnotes.xml file couldn't be closed\n"));
		return UT_SAVE_EXPORTERROR;
	}
	return UT_OK;
}

/**
 * Starts the endnotes.xml file which describes the endnotes
 */
UT_Error IE_Exp_OpenXML::startEndnotes()
{
	UT_Error err = UT_OK;

	endnoteStream = gsf_output_memory_new();

	if(!endnoteStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, endnotes.xml file couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}

	err = writeXmlHeader(endnoteStream);
	if(err != UT_OK)
	{
		return err;
	}	

	std::string str("<w:endnotes ");
	str += "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"";
	str += ">";

	return writeTargetStream(TARGET_ENDNOTE, str.c_str());
}

/**
 * Finishes the endnotes.xml file 
 */
UT_Error IE_Exp_OpenXML::finishEndnotes()
{
	UT_Error err = UT_OK;

	err = writeTargetStream(TARGET_ENDNOTE, "</w:endnotes>");
	if(err != UT_OK)
	{
		UT_DEBUGMSG(("FRT: ERROR, cannot write to endnotes.xml file\n"));	
		return err;
	}

	UT_GsfOutputPtr endnoteFile(gsf_outfile_new_child(wordDir, "endnotes.xml", FALSE));

	if(!endnoteFile)
		return UT_SAVE_EXPORTERROR;

 	if(!gsf_output_write(endnoteFile.get(), gsf_output_size(endnoteStream),
					 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(endnoteStream))))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(endnoteStream))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(endnoteFile.get()))
	{
		UT_DEBUGMSG(("FRT: ERROR, endnotes.xml file couldn't be closed\n"));
		return UT_SAVE_EXPORTERROR;
	}
	return UT_OK;
}

/**
 * Starts the comments.xml file which describes the document comments
 * (Abinova annotations and margin notes)
 */
UT_Error IE_Exp_OpenXML::startComments()
{
	UT_Error err = UT_OK;

	commentStream = gsf_output_memory_new();

	if(!commentStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, comments.xml file couldn't be created\n"));
		return UT_SAVE_EXPORTERROR;
	}

	err = writeXmlHeader(commentStream);
	if(err != UT_OK)
	{
		return err;
	}

	std::string str("<w:comments ");
	str += "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"";
	str += ">";

	return writeTargetStream(TARGET_COMMENTS, str.c_str());
}

/**
 * Finishes the comments.xml file
 */
UT_Error IE_Exp_OpenXML::finishComments()
{
	UT_Error err = UT_OK;

	err = writeTargetStream(TARGET_COMMENTS, "</w:comments>");
	if(err != UT_OK)
	{
		UT_DEBUGMSG(("FRT: ERROR, cannot write to comments.xml file\n"));
		return err;
	}

	UT_GsfOutputPtr commentFile(gsf_outfile_new_child(wordDir, "comments.xml", FALSE));

	if(!commentFile)
		return UT_SAVE_EXPORTERROR;

 	if(!gsf_output_write(commentFile.get(), gsf_output_size(commentStream),
					 gsf_output_memory_get_bytes(GSF_OUTPUT_MEMORY(commentStream))))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(commentStream))
	{
		return UT_SAVE_EXPORTERROR;
	}

	if(!gsf_output_close(commentFile.get()))
	{
		UT_DEBUGMSG(("FRT: ERROR, comments.xml file couldn't be closed\n"));
		return UT_SAVE_EXPORTERROR;
	}
	return UT_OK;
}

/**
 * Write the simple xml header to the file
 * This function should be called before anything written to file
 */
UT_Error IE_Exp_OpenXML::writeXmlHeader(GsfOutput* file)
{
	gboolean successful = gsf_output_puts(file, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>");	

	if(!successful)
	{
		UT_DEBUGMSG(("FRT: ERROR, xml header couldn't be written\n"));	
		return UT_IE_COULDNOTWRITE;
	}

	return UT_OK;
}

UT_Error IE_Exp_OpenXML::startStyle(const std::string& name, const std::string& basedon, const std::string& followedby, const std::string& type)
{
	std::string sEscName = UT_escapeXML(name);
	std::string sEscBasedOn = UT_escapeXML(basedon);
	std::string sEscFollowedBy = UT_escapeXML(followedby);
	std::string sEscType = UT_escapeXML(type);

	std::string str("");
	str += "<w:style";
	if(!type.empty())
	{
		str += " w:type=\"";
		str += sEscType;
		str += "\"";
	}
	str += " w:styleId=\"";
	str += sEscName;
	str += "\">";
	str += "<w:name w:val=\"";
	str += sEscName;
	str += "\"/>";
	
	if(!basedon.empty())
	{
		str += "<w:basedOn w:val=\"";
		str += sEscBasedOn;
		str += "\"/>";		
	}
	if(!followedby.empty())
	{
		str += "<w:next w:val=\"";
		str += sEscFollowedBy;
		str += "\"/>";
	}

	return writeTargetStream(TARGET_STYLES, str.c_str());
}

UT_Error IE_Exp_OpenXML::finishStyle()
{
	return writeTargetStream(TARGET_STYLES, "</w:style>");
}

UT_Error IE_Exp_OpenXML::startDocumentDefaultProperties()
{
	return writeTargetStream(TARGET_STYLES, "<w:docDefaults>");
}

UT_Error IE_Exp_OpenXML::finishDocumentDefaultProperties()
{
	return writeTargetStream(TARGET_STYLES, "</w:docDefaults>");
}

UT_Error IE_Exp_OpenXML::startRunDefaultProperties()
{
	return writeTargetStream(TARGET_STYLES, "<w:rPrDefault>");
}

UT_Error IE_Exp_OpenXML::finishRunDefaultProperties()
{
	return writeTargetStream(TARGET_STYLES, "</w:rPrDefault>");
}

UT_Error IE_Exp_OpenXML::startParagraphDefaultProperties()
{
	return writeTargetStream(TARGET_STYLES, "<w:pPrDefault>");
}

UT_Error IE_Exp_OpenXML::finishParagraphDefaultProperties()
{
	return writeTargetStream(TARGET_STYLES, "</w:pPrDefault>");
}

UT_Error IE_Exp_OpenXML::writeImage(const char* filename, const UT_ConstByteBufPtr & data)
{
	GsfOutput* imageStream = gsf_output_memory_new();

	if(!imageStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, image file couldn't be created\n"));
		return UT_SAVE_EXPORTERROR;
	}

 	if(!gsf_output_write(imageStream, data->getLength(), data->getPointer(0)))
	{
		s_release_gsf_output(imageStream);
		return UT_SAVE_EXPORTERROR;
	}

	std::string str("");
	str += filename;
	mediaStreams[str] = imageStream;
		
	return UT_OK;
}


UT_Error IE_Exp_OpenXML::writeChart(const char* filename, const UT_ConstByteBufPtr & data)
{
	GsfOutput* chartStream = gsf_output_memory_new();
	if(!chartStream)
		return UT_SAVE_EXPORTERROR;
	if(!gsf_output_write(chartStream, data->getLength(), data->getPointer(0)))
	{
		s_release_gsf_output(chartStream);
		return UT_SAVE_EXPORTERROR;
	}
	chartStreams[filename] = chartStream;

	/* the XML default is not enough: OPC readers look up the chart
	 * part's specific content type */
	std::string partName = std::string("/word/charts/") + filename;
	return addContentTypeOverride(partName.c_str(),
		"application/vnd.openxmlformats-officedocument.drawingml.chart+xml");
}

UT_Error IE_Exp_OpenXML::addContentTypeOverride(const char* partPath,
											const char* contentType)
{
	if (!partPath || !contentType)
		return UT_SAVE_EXPORTERROR;
	std::string key(partPath);
	if (ctOverrideParts.count(key))
		return UT_OK;
	ctOverrideParts.insert(key);
	std::string ct("<Override PartName=\"");
	if (!key.empty() && key[0] == '/')
		ct += key;
	else
		ct += "/" + key;
	ct += "\" ContentType=\"";
	ct += contentType;
	ct += "\"/>";
	return writeTargetStream(TARGET_CONTENT, ct.c_str());
}

/* stash a verbatim package part (embedded workbook, chart style/colors)
 * for writing at finishPackageParts time; dedupe by zip path since
 * several chart embeds can share one workbook */
UT_Error IE_Exp_OpenXML::writePackagePart(const char* zipPath,
										  const UT_ConstByteBufPtr & data)
{
	if (!zipPath || !*zipPath || !data)
		return UT_SAVE_EXPORTERROR;
	std::string key(zipPath);
	if (packageStreams.count(key))
		return UT_OK;
	GsfOutput* stream = gsf_output_memory_new();
	if (!stream)
		return UT_SAVE_EXPORTERROR;
	if (!gsf_output_write(stream, data->getLength(), data->getPointer(0)))
	{
		s_release_gsf_output(stream);
		return UT_SAVE_EXPORTERROR;
	}
	packageStreams[key] = stream;
	return UT_OK;
}

UT_Error IE_Exp_OpenXML::startHeaderStream(const char* id)
{
	UT_Error err = UT_OK;

	headerStream = gsf_output_memory_new();
	if(!headerStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, header.xml file couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}

	err = writeXmlHeader(headerStream);
	if(err != UT_OK)
		return err;

	std::string str("<w:hdr xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" ");
	str += "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">";

	std::string strId("");
	strId += id;
	headerStreams[strId] = headerStream;
	
	return writeTargetStream(TARGET_HEADER, str.c_str());
}

UT_Error IE_Exp_OpenXML::finishHeaderStream()
{
	return writeTargetStream(TARGET_HEADER, "</w:hdr>");
}

UT_Error IE_Exp_OpenXML::startFooterStream(const char* id)
{
	UT_Error err = UT_OK;

	footerStream = gsf_output_memory_new();
	if(!footerStream)
	{
		UT_DEBUGMSG(("FRT: ERROR, footer.xml file couldn't be created\n"));	
		return UT_SAVE_EXPORTERROR;
	}

	err = writeXmlHeader(footerStream);
	if(err != UT_OK)
		return err;

	std::string str("<w:ftr xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" ");
	str += "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">";

	std::string strId("");
	strId += id;
	footerStreams[strId] = footerStream;
	
	return writeTargetStream(TARGET_FOOTER, str.c_str());
}

UT_Error IE_Exp_OpenXML::finishFooterStream()
{
	return writeTargetStream(TARGET_FOOTER, "</w:ftr>");
}
