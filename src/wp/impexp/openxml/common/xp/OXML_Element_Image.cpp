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
#include "OXML_Element_Image.h"

// Abinova includes
#include "ut_std_string.h"
#include "ut_types.h"
#include "ut_string.h"
#include "ut_path.h"
#include "pd_Document.h"
#include "pp_AttrProp.h"
#include "OXMLi_PackageManager.h"
#include "OXML_Document.h"
#include "gr_Chart.h"

#include <gsf/gsf.h>
#include <cairo-svg.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <utility>
#include <vector>

#include "ut_xml.h"
/**/ #include <libxml/parser.h>
/**/ #include <libxml/tree.h>

OXML_Element_Image::OXML_Element_Image(const std::string & id) : 
	OXML_Element(id, IMG_TAG, IMAGE)
{
}

OXML_Element_Image::~OXML_Element_Image()
{

}

struct SmartartManifestPart
{
	bool rels = false;
	std::string role;
	std::string path;
	std::string dataid;
};

/* parse the tiny smartartpkg manifest written at import time */
static std::vector<SmartartManifestPart> s_read_smartart_manifest(
	PD_Document * pDoc, const gchar * szManifest)
{
	std::vector<SmartartManifestPart> out;
	UT_ConstByteBufPtr manBuf;
	if (!szManifest || !*szManifest || !pDoc ||
		!pDoc->getDataItemDataByName(szManifest, manBuf, nullptr, nullptr) ||
		!manBuf)
		return out;
	UT_XML_UntrustedParseScope scope;
	xmlDoc * doc = xmlReadMemory(
		reinterpret_cast<const char *>(manBuf->getPointer(0)),
		static_cast<int>(manBuf->getLength()), "smartartpkg.xml", nullptr,
		XML_PARSE_NONET | XML_PARSE_NOENT);
	if (!doc)
		return out;
	for (xmlNode * n = xmlDocGetRootElement(doc); n; n = n->next)
	{
		if (n->type != XML_ELEMENT_NODE)
			continue;
		for (xmlNode * c = n->children; c; c = c->next)
		{
			if (c->type != XML_ELEMENT_NODE)
				continue;
			SmartartManifestPart part;
			const char * nm = reinterpret_cast<const char *>(c->name);
			if (!strcmp(nm, "part"))
				part.rels = false;
			else if (!strcmp(nm, "rels"))
				part.rels = true;
			else
				continue;
			auto attr = [&](const char * a) -> std::string {
				xmlChar * v = xmlGetProp(c,
					reinterpret_cast<const xmlChar *>(a));
				std::string r = v ? reinterpret_cast<const char *>(v) : "";
				if (v)
					xmlFree(v);
				return r;
			};
			part.role = attr("role");
			part.path = attr("path");
			part.dataid = attr("dataid");
			if (!part.path.empty() && !part.dataid.empty() &&
				part.path[0] != '/' &&
				part.path.find("..") == std::string::npos)
				out.push_back(part);
		}
	}
	xmlFreeDoc(doc);
	return out;
}

static const char * s_smartart_role_ctype(const std::string & role)
{
	if (role == "dm")
		return "application/vnd.openxmlformats-officedocument.drawingml.diagramData+xml";
	if (role == "lo")
		return "application/vnd.openxmlformats-officedocument.drawingml.diagramLayout+xml";
	if (role == "qs")
		return "application/vnd.openxmlformats-officedocument.drawingml.diagramStyle+xml";
	if (role == "cs")
		return "application/vnd.openxmlformats-officedocument.drawingml.diagramColors+xml";
	return nullptr;
}

static const char * s_smartart_role_reltype(const std::string & role)
{
	if (role == "dm")
		return "http://schemas.openxmlformats.org/officeDocument/2006/relationships/diagramData";
	if (role == "lo")
		return "http://schemas.openxmlformats.org/officeDocument/2006/relationships/diagramLayout";
	if (role == "qs")
		return "http://schemas.openxmlformats.org/officeDocument/2006/relationships/diagramQuickStyle";
	if (role == "cs")
		return "http://schemas.openxmlformats.org/officeDocument/2006/relationships/diagramColors";
	return nullptr;
}

/* write every harvested SmartArt part back at its original in-package
 * path.  writePackagePart dedupes shared layout/style/color parts. */
static void s_write_smartart_parts(IE_Exp_OpenXML * exporter,
								   PD_Document * pDoc,
								   const std::vector<SmartartManifestPart> & parts)
{
	for (const SmartartManifestPart & part : parts)
	{
		UT_ConstByteBufPtr bytes;
		std::string mime;
		if (!pDoc->getDataItemDataByName(part.dataid.c_str(), bytes, &mime,
										 nullptr) || !bytes)
			continue;
		if (exporter->writePackagePart(part.path.c_str(), bytes) != UT_OK)
			continue;
		if (!part.rels)
		{
			const char * roleType = s_smartart_role_ctype(part.role);
			if (mime.empty() && roleType)
				mime = roleType;
			if (mime.empty() && part.path.find("/drawing") != std::string::npos)
				mime = "application/vnd.ms-office.drawingml.diagramDrawing+xml";
			if (!mime.empty())
				exporter->addContentTypeOverride(part.path.c_str(), mime.c_str());
		}
	}
}

/* write the harvested chart sub-parts back to the package: the .rels
 * part (renamed to follow the output chart file name) plus every
 * verbatim sub-part at its original in-package path with its content
 * type override */
static void s_write_chart_parts(IE_Exp_OpenXML * exporter,
								PD_Document * pDoc,
								const gchar * szManifest,
								const std::string & chartFile)
{
	UT_ConstByteBufPtr manBuf;
	if (!szManifest || !*szManifest ||
		!pDoc->getDataItemDataByName(szManifest, manBuf, nullptr, nullptr) ||
		!manBuf)
		return;

	UT_XML_UntrustedParseScope scope;
	xmlDoc * doc = xmlReadMemory(
		reinterpret_cast<const char *>(manBuf->getPointer(0)),
		static_cast<int>(manBuf->getLength()), "chartpkg.xml", nullptr,
		XML_PARSE_NONET | XML_PARSE_NOENT);
	if (!doc)
		return;
	for (xmlNode * n = xmlDocGetRootElement(doc); n; n = n->next)
	{
		if (n->type != XML_ELEMENT_NODE)
			continue;
		for (xmlNode * c = n->children; c; c = c->next)
		{
			if (c->type != XML_ELEMENT_NODE)
				continue;
			const char * nm = reinterpret_cast<const char *>(c->name);
			auto attr = [&](const char * a) -> std::string {
				xmlChar * v = xmlGetProp(c,
					reinterpret_cast<const xmlChar *>(a));
				std::string r = v ? reinterpret_cast<const char *>(v) : "";
				if (v)
					xmlFree(v);
				return r;
			};
			std::string dataid = attr("dataid");
			if (dataid.empty())
				continue;
			UT_ConstByteBufPtr bytes;
			std::string mime;
			if (!pDoc->getDataItemDataByName(dataid.c_str(), bytes, &mime,
											 nullptr) || !bytes)
				continue;
			if (!strcmp(nm, "rels"))
			{
				std::string relsPath = "word/charts/_rels/" + chartFile + ".rels";
				exporter->writePackagePart(relsPath.c_str(), bytes);
			}
			else if (!strcmp(nm, "part"))
			{
				std::string path = attr("path");
				/* the path is ultimately document-controlled: only flat
				 * in-package paths without escapes are written */
				if (path.empty() || path[0] == '/' ||
					path.find("..") != std::string::npos)
					continue;
				if (exporter->writePackagePart(path.c_str(), bytes) == UT_OK &&
					!mime.empty())
					exporter->addContentTypeOverride(path.c_str(), mime.c_str());
			}
		}
	}
	xmlFreeDoc(doc);
}

/*! Serialize a displayed SmartArt snapshot back as the original
 * dgm:relIds object.  The snapshot is only a display proxy: it is not
 * written as a media part, while every harvested diagram part is written
 * verbatim through the manifest. */
UT_Error OXML_Element_Image::_serializeSmartart(IE_Exp_OpenXML * exporter)
{
	const gchar * szManifest = nullptr;
	if (getProperty("smartart-manifest", szManifest) != UT_OK ||
		!szManifest || !*szManifest)
		return UT_ERROR;
	PD_Document * pDoc = exporter->getDoc();
	std::vector<SmartartManifestPart> parts =
		s_read_smartart_manifest(pDoc, szManifest);
	if (parts.empty())
		return UT_ERROR;

	/* Re-create the four document relationships.  Even when several
	 * diagrams share a layout/style/colors part, each graphicFrame gets
	 * its own relationship id, exactly as Word writes them. */
	static const char * order[] = { "dm", "lo", "qs", "cs" };
	std::string relAttrs;
	for (const char * role : order)
	{
		const SmartartManifestPart * hit = nullptr;
		for (const SmartartManifestPart & part : parts)
			if (!part.rels && part.role == role)
			{
				hit = &part;
				break;
			}
		if (!hit)
			continue;
		const char * relType = s_smartart_role_reltype(role);
		if (!relType)
			continue;
		std::string target = hit->path;
		if (target.compare(0, 5, "word/") == 0)
			target.erase(0, 5);
		std::string rid = "rId" + getId() + role;
		UT_Error err = exporter->setDiagramRelation(target.c_str(), rid.c_str(), relType);
		if (err != UT_OK)
			return err;
		relAttrs += " r:";
		relAttrs += role;
		relAttrs += "=\"";
		relAttrs += rid;
		relAttrs += "\"";
	}
	if (relAttrs.find("r:dm=") == std::string::npos)
		return UT_ERROR;

	const gchar * szValue = nullptr;
	bool bPositionedImage =
		(getAttribute("strux-image-dataid", szValue) == UT_OK);
	const gchar * width = "3.0in";
	const gchar * height = "2.0in";
	const gchar * wrapMode = nullptr;
	UT_Error err = UT_OK;
	if (bPositionedImage)
	{
		getProperty("wrap-mode", wrapMode);
		getProperty("frame-height", height);
		getProperty("frame-width", width);

		const gchar * curX = nullptr, * curY = nullptr;
		const gchar * baseX = nullptr, * baseY = nullptr;
		const gchar * rawX = nullptr, * rawY = nullptr;
		const gchar * hFrom = nullptr, * vFrom = nullptr;
		if (getProperty("frame-page-xpos", curX) != UT_OK || !curX)
			getProperty("xpos", curX);
		if (getProperty("frame-page-ypos", curY) != UT_OK || !curY)
			getProperty("ypos", curY);
		getProperty("smartart-anchor-page-xpos", baseX);
		getProperty("smartart-anchor-page-ypos", baseY);
		getProperty("smartart-anchor-xpos", rawX);
		getProperty("smartart-anchor-ypos", rawY);
		bool importX = rawX && baseX && curX && !strcmp(baseX, curX);
		bool importY = rawY && baseY && curY && !strcmp(baseY, curY);
		std::string outX = importX ? rawX : (curX ? curX : "0.0in");
		std::string outY = importY ? rawY : (curY ? curY : "0.0in");
		if (importX)
		{
			getProperty("hpos-from", hFrom);
			if (!hFrom || !*hFrom)
				hFrom = "column";
		}
		else
			hFrom = "page";
		if (importY)
		{
			getProperty("vpos-from", vFrom);
			if (!vFrom || !*vFrom)
				vFrom = "paragraph";
		}
		else
			vFrom = "page";
		err = exporter->setPositionedDiagram(getId().c_str(), relAttrs.c_str(),
			width, height, outX.c_str(), outY.c_str(), wrapMode, hFrom, vFrom);
	}
	else
	{
		getProperty("height", height);
		getProperty("width", width);
		err = exporter->setDiagram(getId().c_str(), relAttrs.c_str(), width, height);
	}
	if (err != UT_OK)
		return err;
	s_write_smartart_parts(exporter, pDoc, parts);
	return UT_OK;
}

UT_Error OXML_Element_Image::serialize(IE_Exp_OpenXML* exporter)
{
	UT_Error err = UT_OK;
	const gchar* szValue;
	const gchar* height = "1.0in";
	const gchar* width = "1.0in";
	const gchar* xpos = "0.0in";
	const gchar* ypos = "0.0in";
	const gchar* wrapMode = nullptr;
	bool bPositionedImage = false;

	bPositionedImage = (getAttribute("strux-image-dataid", szValue) == UT_OK);

	if (!bPositionedImage)
	{
		getAttribute("dataid", szValue);
	}

	/* SmartArt snapshots are display proxies only: export the preserved
	 * diagram package as dgm:relIds instead of the rendered SVG image */
	const gchar * szEmbedType = nullptr;
	if (getProperty("embed-type", szEmbedType) == UT_OK &&
		szEmbedType && !strcmp(szEmbedType, "smartart") &&
		_serializeSmartart(exporter) == UT_OK)
		return UT_OK;

	/* chart embeds write their preserved chart XML part and a c:chart
	 * graphicFrame instead of the snapshot picture used by other embed
	 * kinds */
	if (getProperty("embed-type", szEmbedType) == UT_OK &&
		szEmbedType && !strcmp(szEmbedType, "chart"))
	{
		const gchar * szChartDataID = nullptr;
		if (getProperty("chart-dataid", szChartDataID) != UT_OK ||
			!szChartDataID || !*szChartDataID)
			szChartDataID = szValue;
		UT_ConstByteBufPtr pChart;
		if (!szChartDataID || !*szChartDataID ||
			!exporter->getDoc()->getDataItemDataByName(
				szChartDataID, pChart, nullptr, nullptr) || !pChart)
			return UT_OK;
		std::string chartFile = "chart" + getId() + ".xml";
		std::string chartRelId("rId");
		chartRelId += getId();
		if ((err = exporter->writeChart(chartFile.c_str(), pChart)) != UT_OK)
			return err;
		if ((err = exporter->setChartRelation(chartFile.c_str(),
											 chartRelId.c_str())) != UT_OK)
			return err;
		/* anchored charts live in a frame strux — serialize the frame
		 * geometry as wp:anchor instead of the inline form */
		if (bPositionedImage)
		{
			getProperty("wrap-mode", wrapMode);
			getProperty("frame-height", height);
			getProperty("frame-width", width);

			/* frame-page-* is the live position.  The import also keeps
			 * the original OOXML offsets plus the resolved import-time
			 * page position: while they still match, round-trip the
			 * original relativeFrom/posOffset pair exactly; once the
			 * user moves the frame, export the new position page-relative
			 * instead of resurrecting the stale import offset. */
			const gchar * curX = nullptr, * curY = nullptr;
			const gchar * baseX = nullptr, * baseY = nullptr;
			const gchar * rawX = nullptr, * rawY = nullptr;
			const gchar * hFrom = nullptr, * vFrom = nullptr;
			if (getProperty("frame-page-xpos", curX) != UT_OK || !curX)
				getProperty("xpos", curX);
			if (getProperty("frame-page-ypos", curY) != UT_OK || !curY)
				getProperty("ypos", curY);
			getProperty("chart-anchor-page-xpos", baseX);
			getProperty("chart-anchor-page-ypos", baseY);
			getProperty("chart-anchor-xpos", rawX);
			getProperty("chart-anchor-ypos", rawY);
			bool importX = rawX && baseX && curX && !strcmp(baseX, curX);
			bool importY = rawY && baseY && curY && !strcmp(baseY, curY);
			std::string outX = importX ? rawX : (curX ? curX : xpos);
			std::string outY = importY ? rawY : (curY ? curY : ypos);
			if (importX)
			{
				getProperty("hpos-from", hFrom);
				if (!hFrom || !*hFrom)
					hFrom = "column";
			}
			else
				hFrom = "page";
			if (importY)
			{
				getProperty("vpos-from", vFrom);
				if (!vFrom || !*vFrom)
					vFrom = "paragraph";
			}
			else
				vFrom = "page";
			err = exporter->setPositionedChart(getId().c_str(),
				chartRelId.c_str(), width, height, outX.c_str(), outY.c_str(),
				wrapMode, hFrom, vFrom);
		}
		else
		{
			getProperty("height", height);
			getProperty("width", width);
			err = exporter->setChart(getId().c_str(), chartRelId.c_str(),
									 width, height);
		}
		if (err != UT_OK)
			return err;
		const gchar * szManifest = nullptr;
		if (getProperty("chart-manifest", szManifest) == UT_OK &&
			szManifest && *szManifest)
			s_write_chart_parts(exporter, exporter->getDoc(), szManifest,
								chartFile);
		return UT_OK;
	}

	/* szValue is a document-controlled data-item id; sanitize so the
	 * filename is a flat, quote-free zip member name that matches the
	 * sanitized name OXML_Image::serialize writes into word/media/ */
	std::string filename = UT_sanitizeFileName(szValue);

	std::string extension;
	if(!exporter->getDoc()->getDataItemFileExtension(szValue, extension))
		extension = ".png";
	filename += extension;

	std::string relId("rId");
	relId += getId();

	err = exporter->setImageRelation(filename.c_str(), relId.c_str());
	if(err != UT_OK)
		return err;

	/* media objects: the payload data item becomes a word/media part
	 * plus a:videoFile/a:audioFile (and p14:media for Word's playback
	 * path) inside the picture's pic:nvPr — the poster stays the
	 * a:blip so every reader still renders the frame */
	std::string mediaNvPr;
	const gchar * szMediaDataID = nullptr;
	if (getProperty("media-dataid", szMediaDataID) == UT_OK &&
		szMediaDataID && *szMediaDataID)
	{
		const gchar * szKind = nullptr;
		getProperty("media-kind", szKind);
		bool bVideo = szKind && !strcmp(szKind, "video");
		bool bAudio = szKind && !strcmp(szKind, "audio");
		if (bVideo || bAudio)
		{
			UT_ConstByteBufPtr pMedia;
			if (exporter->getDoc()->getDataItemDataByName(
					szMediaDataID, pMedia, nullptr, nullptr) && pMedia)
			{
				std::string mediaFile = UT_sanitizeFileName(szMediaDataID);
				std::string mExt;
				if (!exporter->getDoc()->getDataItemFileExtension(
						szMediaDataID, mExt))
				{
					mExt = ".bin";
					const gchar * szMName = nullptr;
					if (getProperty("media-name", szMName) == UT_OK && szMName)
					{
						/* media-name is document-controlled: only a
						 * short ".alnum" tail is a plausible extension;
						 * anything else could smuggle '/', quotes or
						 * markup into the zip member name and the
						 * .rels Target attribute */
						const char * dot = strrchr(szMName, '.');
						bool bSafeExt = false;
						if (dot && dot[1])
						{
							size_t el = strlen(dot);  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction
							bSafeExt = (el >= 2 && el <= 8);
							for (size_t k = 1; bSafeExt && dot[k]; ++k)
								bSafeExt = g_ascii_isalnum(dot[k]);
						}
						if (bSafeExt)
							mExt = dot;
					}
				}
				mediaFile += mExt;
				if (exporter->writeImage(mediaFile.c_str(), pMedia) == UT_OK)
				{
					std::string mediaRelId = relId;
					mediaRelId += "m";
					std::string p14RelId = relId;
					p14RelId += "p";
					exporter->setMediaRelation(mediaFile.c_str(),
						mediaRelId.c_str(),
						"http://schemas.openxmlformats.org/officeDocument/2006/relationships/media");
					exporter->setMediaRelation(mediaFile.c_str(),
						p14RelId.c_str(),
						"http://schemas.microsoft.com/office/2007/relationships/media");
					mediaNvPr = "<pic:nvPr><a:";
					mediaNvPr += bVideo ? "videoFile" : "audioFile";
					mediaNvPr += " r:link=\"" + mediaRelId +
						"\"/><p14:media xmlns:p14=\"http://schemas.microsoft.com/office/powerpoint/2010/main\" r:embed=\"" +
						p14RelId + "\"/></pic:nvPr>";
				}
			}
		}
	}
	const char * szNvPr = mediaNvPr.empty() ? nullptr : mediaNvPr.c_str();

	/* the picture's accessibility text rides wp:docPr/pic:cNvPr as
	 * descr/title — escape for the attribute context */
	std::string docPrAttrs;
	{
		const gchar * szAlt = nullptr, * szTitle = nullptr;
		getAttribute("alt", szAlt);
		getAttribute("title", szTitle);
		auto esc = [](const gchar * v, std::string & out) {
			for (const char * c = v; c && *c; ++c)
			{
				switch (*c)
				{
				case '&':  out += "&amp;";  break;
				case '<':  out += "&lt;";   break;
				case '>':  out += "&gt;";   break;
				case '"':  out += "&quot;"; break;
				default:   out += *c;
				}
			}
		};
		if (szAlt && *szAlt)
		{
			docPrAttrs += " descr=\"";
			esc(szAlt, docPrAttrs);
			docPrAttrs += "\"";
		}
		if (szTitle && *szTitle)
		{
			docPrAttrs += " title=\"";
			esc(szTitle, docPrAttrs);
			docPrAttrs += "\"";
		}
	}
	const char * szDocPrAttrs = docPrAttrs.empty() ? nullptr
		: docPrAttrs.c_str();

	if(bPositionedImage)
	{
		// positioned image
		getProperty("wrap-mode", wrapMode);
		getProperty("frame-height", height);
		getProperty("frame-width", width);
		getProperty("xpos", xpos);
		getProperty("ypos", ypos);
		err = exporter->setPositionedImage(getId().c_str(), relId.c_str(), filename.c_str(), width, height, xpos, ypos, wrapMode, szNvPr, szDocPrAttrs);
		if(err != UT_OK)
			return err;
	}
	else
	{
		// inline image
		getProperty("height", height);
		getProperty("width", width);

		/* embeds may carry no explicit size — the run falls back to
		 * the manager's natural size, so do the same here by reading
		 * the poster PNG's IHDR (96 device px per inch) */
		std::string wFromSnap, hFromSnap;
		if ((!width || UT_convertToInches(width) <= 0) &&
			szValue && *szValue)
		{
			UT_ConstByteBufPtr pSnap;
			if (exporter->getDoc()->getDataItemDataByName(
					szValue, pSnap, nullptr, nullptr) &&
				pSnap && pSnap->getLength() >= 24)
			{
				const UT_Byte * d = pSnap->getPointer(0);
				if (d && !memcmp(d, "\x89PNG\r\n\x1a\n", 8))
				{
					const UT_Byte * ihdr = d + 16;
					UT_uint32 pw = (ihdr[0] << 24) | (ihdr[1] << 16) |
						(ihdr[2] << 8) | ihdr[3];
					UT_uint32 ph = (ihdr[4] << 24) | (ihdr[5] << 16) |
						(ihdr[6] << 8) | ihdr[7];
					if (pw && ph)
					{
						wFromSnap = UT_convertToDimensionlessString(pw / 96.0, ".4");
						wFromSnap += "in";
						hFromSnap = UT_convertToDimensionlessString(ph / 96.0, ".4");
						hFromSnap += "in";
					}
				}
			}
		}
		if (!width || UT_convertToInches(width) <= 0)
			width = wFromSnap.empty() ? "1.0in" : wFromSnap.c_str();
		if (!height || UT_convertToInches(height) <= 0)
			height = hFromSnap.empty() ? "1.0in" : hFromSnap.c_str();
		err = exporter->setImage(getId().c_str(), relId.c_str(), filename.c_str(), width, height, szNvPr, szDocPrAttrs);
		if(err != UT_OK)
			return err;
	}
	return UT_OK;
}

UT_Error OXML_Element_Image::addToPT(PD_Document * pDocument)
{
	/* already emitted as a page frame inside a body story — the
	 * owning header/footer shadow adds nothing for this image */
	if (m_hoisted)
		return UT_OK;

	return _emitToPT(pDocument);
}

/* emitted by a document section while the header/footer part is
 * still only referenced — the image becomes a page-anchored frame
 * in the body flow and the hdrftr story later adds nothing */
UT_Error OXML_Element_Image::addToPTAsFrame(PD_Document * pDocument)
{
	m_hoisted = true;
	return _emitToPT(pDocument);
}

UT_Error OXML_Element_Image::_emitToPT(PD_Document * pDocument)
{
	OXML_Document* doc = OXML_Document::getInstance();
	if(!doc)
	{
		/* even without a document context, still flush children:
		 * w:drawing wraps shapes/textboxes too, and a bare
		 * OXML_Element_Image pushed for them can own a TextBox
		 * child that must not be dropped */
		return addChildrenToPT(pDocument);
	}
	OXML_SharedImage sImage = doc->getImageById(getId());

	/* an a:graphicData payload with no importer support (chart,
	 * SmartArt diagram, OLE object, DrawingML table, ...) produces
	 * no image — the listener tagged it altcontent-kind so a
	 * placeholder marker can stand in instead of dropping it */
	const gchar * szKind = nullptr;
	const bool bPlaceholder =
		(getProperty("altcontent-kind", szKind) == UT_OK && szKind
		 && !sImage);

	if(!sImage && !bPlaceholder)
	{
		UT_DEBUGMSG(("SERHAT: Skipping image element in import, since fail occurred in import of image data previously\n"));
		return addChildrenToPT(pDocument);
	}

	UT_Error ret = UT_OK;
	bool bInline = false;
	const gchar* szValue = nullptr;

	ret = getProperty("height", szValue);
	if(ret == UT_OK && szValue)
	{
		bInline = true;
	}

	/* chart and SmartArt payloads are no longer placeholders when their
	 * cached renderable payload is present */
	if (szKind && !strcmp(szKind, "chart") &&
		_addChartEmbedToPT(pDocument, sImage) == UT_OK)
		return UT_OK;
	if (szKind && !strcmp(szKind, "diagram") &&
		_addDiagramEmbedToPT(pDocument) == UT_OK)
		return UT_OK;

	if(!bInline)
	{
		ret = setProperty("frame-type", bPlaceholder ? "textbox" : "image");
		if(ret != UT_OK)
			return ret;

		/* wp14 percent metrics and wp:align anchoring resolve to
		 * offsets now that page size and extent are known */
		resolveAnchorMetrics();
		resolveAnchorAlignment();

		/* the listener records wp:anchor offsets as xpos/ypos which are
		 * not frame props — translate them to page anchoring */
		const gchar * szPos = nullptr;
		if (getProperty("xpos", szPos) == UT_OK && szPos)
		{
			setProperty("frame-page-xpos", szPos);
			setProperty("position-to", "page-above-text");
		}
		if (getProperty("ypos", szPos) == UT_OK && szPos)
			setProperty("frame-page-ypos", szPos);

		if (bPlaceholder)
		{
			/* a frame needs an anchor even when the drawing carried
			 * no usable position */
			if (getProperty("frame-page-xpos", szPos) != UT_OK || !szPos)
				setProperty("position-to", "column-above-text");
		}
		else
		{
			/* Word pictures don't carry our default frame outline */
			const gchar * szHas = nullptr;
			if (getProperty("top-style", szHas) != UT_OK || !szHas)
			{
				setProperty("top-style", "none");
				setProperty("bot-style", "none");
				setProperty("left-style", "none");
				setProperty("right-style", "none");
			}
			if (getProperty("bg-style", szHas) != UT_OK || !szHas)
				setProperty("bg-style", "0");
		}
	}

	/* no image data but an unsupported payload — emit a visible
	 * "[kind]" marker where the object should be */
	if (bPlaceholder)
	{
		std::string mark("[");
		mark += szKind;
		mark += "]";
		UT_UCS4String ucs(mark.c_str());
		if (bInline)
		{
			/* keep the object's rel metadata on the marker span so
			 * a round-trip still knows what part was dropped */
			if (!pDocument->appendFmt(getAttributesWithProps()))
				return UT_ERROR;
			if (!pDocument->appendSpan(ucs.ucs4_str(), static_cast<UT_uint32>(ucs.length())))
				return UT_ERROR;
			if (!pDocument->appendFmt(PP_NOPROPS))
				return UT_ERROR;
			return addChildrenToPT(pDocument);
		}
		/* anchored: a bordered frame keeps the drawing's real
		 * position and size around the marker */
		const PP_PropertyVector patts = getAttributesWithProps();
		if (!pDocument->appendStrux(PTX_SectionFrame, patts))
			return UT_ERROR;
		if (!pDocument->appendStrux(PTX_Block, PP_NOPROPS))
			return UT_ERROR;
		if (!pDocument->appendSpan(ucs.ucs4_str(), static_cast<UT_uint32>(ucs.length())))
			return UT_ERROR;
		ret = addChildrenToPT(pDocument);
		if (ret != UT_OK)
			return ret;
		return pDocument->appendStrux(PTX_EndFrame, PP_NOPROPS)
			? UT_OK : UT_ERROR;
	}

	if(getId().empty())
	{
		return addChildrenToPT(pDocument);
	}

	/* a:videoFile/a:audioFile/p14:media inside pic:nvPr made this
	 * picture a media object — rebuild it as a playable embed with the
	 * blip as its poster instead of a plain inline image */
	{
		const gchar * szMediaRid = nullptr;
		if (sImage &&
			getProperty("media-rid", szMediaRid) == UT_OK && szMediaRid &&
			*szMediaRid &&
			_addMediaEmbedToPT(pDocument, sImage, szMediaRid) == UT_OK)
			return UT_OK;
	}

	if(bInline)
	{
		ret = setAttribute("dataid", getId().c_str());
		if(ret != UT_OK)
			return ret;
	}
	else
	{
		ret = setAttribute("strux-image-dataid", getId().c_str());
		if(ret != UT_OK)
			return ret;
	}

	const PP_PropertyVector atts = getAttributesWithProps();

	if(bInline)
	{
		if(!pDocument->appendObject(PTO_Image, atts))
			return UT_ERROR;
	}
	else
	{
		ret = pDocument->appendStrux(PTX_SectionFrame, atts) ? UT_OK : UT_ERROR;
		if(ret != UT_OK)
			return ret;

		ret = this->addChildrenToPT(pDocument);
		if(ret != UT_OK)
			return ret;

		ret = pDocument->appendStrux(PTX_EndFrame, PP_NOPROPS) ? UT_OK : UT_ERROR;
		if(ret != UT_OK)
			return ret;
	}
	return UT_OK;
}


/* read every byte of an opened package part into a new buffer */
static UT_ByteBufPtr s_read_part_bytes(GsfInput * part)
{
	if (!part)
		return nullptr;
	UT_ByteBufPtr buf(new UT_ByteBuf);
	while (gsf_input_remaining(part) > 0)
	{
		gsf_off_t len = gsf_input_remaining(part);
		const guint8 * d = gsf_input_read(part, len, nullptr);
		if (!d)
			break;
		buf->append(d, static_cast<UT_uint32>(len));
	}
	g_object_unref(part);
	if (!buf->getLength())
		return nullptr;
	return buf;
}

/* package-path helpers for chart sub-part harvesting: rels targets are
 * relative to the chart part ("../embeddings/x.xlsx" from word/charts)
 * and must normalize to a flat in-package path, or "" when they escape */
static std::string s_dirname(const std::string & path)
{
	size_t slash = path.rfind('/');
	return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

static std::string s_basename(const std::string & path)
{
	size_t slash = path.rfind('/');
	return slash == std::string::npos ? path : path.substr(slash + 1);
}

static std::string s_normalize_part_path(const std::string & baseDir,
										 const std::string & target)
{
	std::string joined;
	if (!target.empty() && target[0] == '/')
		joined = target.substr(1);
	else if (baseDir.empty())
		joined = target;
	else
		joined = baseDir + "/" + target;

	std::vector<std::string> segs;
	size_t pos = 0;
	while (pos <= joined.size())
	{
		size_t slash = joined.find('/', pos);
		std::string seg = slash == std::string::npos ?
			joined.substr(pos) : joined.substr(pos, slash - pos);
		if (seg.empty() || seg == ".")
			;
		else if (seg == "..")
		{
			if (segs.empty())
				return std::string();  // escapes the package root
			segs.pop_back();
		}
		else
			segs.push_back(seg);
		if (slash == std::string::npos)
			break;
		pos = slash + 1;
	}
	if (segs.empty())
		return std::string();
	std::string out;
	for (const auto & seg : segs)
	{
		if (!out.empty())
			out += '/';
		out += seg;
	}
	return out;
}

/* one Relationship element out of a .rels part (flat libxml2 walk) */
struct ChartRel
{
	std::string id, type, target;
	bool external = false;
};

static std::vector<ChartRel> s_parse_rels_xml(const UT_ByteBufPtr & bytes)
{
	std::vector<ChartRel> out;
	if (!bytes || !bytes->getLength())
		return out;
	UT_XML_UntrustedParseScope scope;
	xmlDoc * doc = xmlReadMemory(
		reinterpret_cast<const char *>(bytes->getPointer(0)),
		static_cast<int>(bytes->getLength()), "rels.xml", nullptr,
		XML_PARSE_NONET | XML_PARSE_NOENT);
	if (!doc)
		return out;
	for (xmlNode * n = xmlDocGetRootElement(doc); n; n = n->next)
	{
		if (n->type != XML_ELEMENT_NODE)
			continue;
		for (xmlNode * c = n->children; c; c = c->next)
		{
			if (c->type != XML_ELEMENT_NODE ||
				strcmp(reinterpret_cast<const char *>(c->name), "Relationship"))
				continue;
			ChartRel rel;
			auto attr = [&](const char * nm) -> std::string {
				xmlChar * v = xmlGetProp(c,
					reinterpret_cast<const xmlChar *>(nm));
				std::string r = v ? reinterpret_cast<const char *>(v) : "";
				if (v)
					xmlFree(v);
				return r;
			};
			rel.id = attr("Id");
			rel.type = attr("Type");
			rel.target = attr("Target");
			std::string mode = attr("TargetMode");
			rel.external = (mode == "External");
			if (!rel.id.empty() && !rel.target.empty())
				out.push_back(rel);
		}
	}
	xmlFreeDoc(doc);
	return out;
}

/* [Content_Types].xml lookup: Override wins, else the extension Default */
static std::string s_content_type_for_part(OXMLi_PackageManager * mgr,
										   const std::string & path)
{
	std::string fallback("application/octet-stream");
	if (!mgr)
		return fallback;
	UT_ByteBufPtr bytes = s_read_part_bytes(
		mgr->openPartByPath("[Content_Types].xml"));
	if (!bytes)
		return fallback;
	UT_XML_UntrustedParseScope scope;
	xmlDoc * doc = xmlReadMemory(
		reinterpret_cast<const char *>(bytes->getPointer(0)),
		static_cast<int>(bytes->getLength()), "ct.xml", nullptr,
		XML_PARSE_NONET | XML_PARSE_NOENT);
	if (!doc)
		return fallback;
	std::string wantOverride = "/" + path;
	size_t dot = path.rfind('.');
	std::string ext = dot == std::string::npos ? "" : path.substr(dot + 1);
	std::string result, deflt;
	for (xmlNode * n = xmlDocGetRootElement(doc); n && result.empty(); n = n->next)
	{
		if (n->type != XML_ELEMENT_NODE)
			continue;
		for (xmlNode * c = n->children; c; c = c->next)
		{
			if (c->type != XML_ELEMENT_NODE)
				continue;
			const char * nm = reinterpret_cast<const char *>(c->name);
			xmlChar * v = nullptr;
			if (!strcmp(nm, "Override") &&
				(v = xmlGetProp(c, reinterpret_cast<const xmlChar *>("PartName"))))
			{
				bool match = wantOverride == reinterpret_cast<const char *>(v);
				xmlFree(v);
				if (match)
				{
					v = xmlGetProp(c, reinterpret_cast<const xmlChar *>("ContentType"));
					if (v)
					{
						result = reinterpret_cast<const char *>(v);
						xmlFree(v);
					}
					break;
				}
			}
			else if (!strcmp(nm, "Default") && deflt.empty() && !ext.empty() &&
					 (v = xmlGetProp(c, reinterpret_cast<const xmlChar *>("Extension"))))
			{
				bool match = ext == reinterpret_cast<const char *>(v);
				xmlFree(v);
				if (match)
				{
					v = xmlGetProp(c, reinterpret_cast<const xmlChar *>("ContentType"));
					if (v)
					{
						deflt = reinterpret_cast<const char *>(v);
						xmlFree(v);
					}
				}
			}
		}
	}
	xmlFreeDoc(doc);
	if (!result.empty())
		return result;
	return deflt.empty() ? fallback : deflt;
}

static void s_xml_escape_attr(const std::string & in, std::string & out)
{
	for (char ch : in)
	{
		switch (ch)
		{
		case '&':  out += "&amp;";  break;
		case '<':  out += "&lt;";   break;
		case '"':  out += "&quot;"; break;
		default:   out += ch;
		}
	}
}

/*! Harvest the chart part's own relationship parts — the embedded
 * workbook, chart style and colors parts that virtually every real
 * Word chart carries.  Everything is stored verbatim: the .rels XML
 * as one data item, every internal target part as another (mime type
 * from [Content_Types].xml), and a tiny manifest data item ties them
 * to their in-package paths so the DOCX exporter can rebuild the same
 * package structure byte-for-byte. */
static void s_harvest_chart_parts(PD_Document * pDocument,
								  OXMLi_PackageManager * mgr,
								  const std::string & chartPath,
								  const std::string & dataID,
								  PP_PropertyVector & keep)
{
	std::string relsPath = s_dirname(chartPath) + "/_rels/" +
		s_basename(chartPath) + ".rels";
	UT_ByteBufPtr relsBuf = s_read_part_bytes(mgr->openPartByPath(relsPath));
	if (!relsBuf)
		return;

	std::string relsID = "chartrels-" + dataID;
	if (!pDocument->createDataItem(relsID.c_str(), false, relsBuf,
								   "application/vnd.openxmlformats-package.relationships+xml",
								   nullptr))
		return;

	std::vector<ChartRel> rels = s_parse_rels_xml(relsBuf);
	std::string manifest = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<chartpkg>";
	manifest += "<rels dataid=\"";
	manifest += relsID;
	manifest += "\"/>";
	size_t count = 0;
	std::string chartDir = s_dirname(chartPath);
	for (const ChartRel & rel : rels)
	{
		if (rel.external)
			continue;
		std::string sub = s_normalize_part_path(chartDir, rel.target);
		if (sub.empty() || sub == chartPath)
			continue;
		UT_ByteBufPtr subBuf = s_read_part_bytes(mgr->openPartByPath(sub));
		if (!subBuf)
			continue;
		std::string subID = "chartsub-" + dataID + "-" + std::to_string(count);
		std::string ctype = s_content_type_for_part(mgr, sub);
		if (!pDocument->createDataItem(subID.c_str(), false, subBuf,
									   ctype, nullptr))
			continue;
		manifest += "<part path=\"";
		s_xml_escape_attr(sub, manifest);
		manifest += "\" dataid=\"";
		manifest += subID;
		manifest += "\"/>";
		++count;
	}
	manifest += "</chartpkg>";

	UT_ByteBufPtr manBuf(new UT_ByteBuf);
	manBuf->append(reinterpret_cast<const UT_Byte *>(manifest.c_str()),
				   static_cast<UT_uint32>(manifest.size()));
	std::string manID = "chartpkg-" + dataID;
	if (pDocument->createDataItem(manID.c_str(), false, manBuf,
								  "application/vnd.abinova.chartpkg+xml",
								  nullptr))
		PP_addOrSetAttribute("chart-manifest", manID.c_str(), keep);
}

/* look up one key in the compact "dm=rId lo=rId ..." altcontent-rels
 * property harvested from dgm:relIds */
static std::string s_rel_spec_value(const std::string & spec, const char * key)
{
	if (!key || !*key)
		return "";
	std::string want(key);
	want += "=";
	size_t pos = 0;
	while (pos <= spec.size())
	{
		size_t end = spec.find(' ', pos);
		std::string tok = spec.substr(pos, end == std::string::npos ?
									   std::string::npos : end - pos);
		if (tok.compare(0, want.size(), want) == 0)
			return tok.substr(want.size());
		if (end == std::string::npos)
			break;
		pos = end + 1;
	}
	return "";
}

/* Harvest every part needed for a verbatim SmartArt round-trip.  The
 * four dgm:relIds parts are main-document relationships; the cached
 * dsp:drawing (and any pictures embedded in the data model) hangs off
 * the data part's own .rels.  The manifest records package paths and
 * deterministic data-item names, mirroring the chartpkg mechanism. */
static void s_harvest_smartart_parts(PD_Document * pDocument,
									 OXMLi_PackageManager * mgr,
									 const std::string & dataPath,
									 const std::string & dataID,
									 const std::string & relSpec,
									 PP_PropertyVector & keep)
{
	if (!pDocument || !mgr || dataPath.empty())
		return;

	struct Role { const char * key; const char * ctype; };
	static const Role roles[] = {
		{ "dm", "application/vnd.openxmlformats-officedocument.drawingml.diagramData+xml" },
		{ "lo", "application/vnd.openxmlformats-officedocument.drawingml.diagramLayout+xml" },
		{ "qs", "application/vnd.openxmlformats-officedocument.drawingml.diagramStyle+xml" },
		{ "cs", "application/vnd.openxmlformats-officedocument.drawingml.diagramColors+xml" }
	};

	std::string manifest = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<smartartpkg>";
	bool haveMain = false;
	for (const Role & role : roles)
	{
		std::string rid = s_rel_spec_value(relSpec, role.key);
		if (rid.empty())
			continue;
		std::string path = mgr->getPartPath(rid.c_str());
		if (path.empty())
			continue;
		UT_ByteBufPtr bytes = s_read_part_bytes(mgr->openPartByPath(path));
		if (!bytes)
			continue;
		std::string itemID = std::string("smartartpart-") + dataID + "-" + role.key;
		if (!pDocument->createDataItem(itemID.c_str(), false, bytes,
									   role.ctype, nullptr))
			continue;
		manifest += "<part role=\"";
		manifest += role.key;
		manifest += "\" path=\"";
		s_xml_escape_attr(path, manifest);
		manifest += "\" dataid=\"";
		manifest += itemID;
		manifest += "\"/>";
		if (!strcmp(role.key, "dm"))
			haveMain = true;
	}
	if (!haveMain)
		return;

	/* The drawing is not a document relationship: dataN.xml points at it
	 * through dsp:dataModelExt and dataN.xml.rels.  Keep that rels part
	 * verbatim too, then harvest every internal target it names. */
	std::string relsPath = s_dirname(dataPath) + "/_rels/" +
		s_basename(dataPath) + ".rels";
	UT_ByteBufPtr relsBuf = s_read_part_bytes(mgr->openPartByPath(relsPath));
	if (relsBuf)
	{
		std::string relsID = "smartartrels-" + dataID;
		if (pDocument->createDataItem(relsID.c_str(), false, relsBuf,
									  "application/vnd.openxmlformats-package.relationships+xml",
									  nullptr))
		{
			manifest += "<rels path=\"";
			s_xml_escape_attr(relsPath, manifest);
			manifest += "\" dataid=\"";
			manifest += relsID;
			manifest += "\"/>";
		}
		std::vector<ChartRel> rels = s_parse_rels_xml(relsBuf);
		std::string dataDir = s_dirname(dataPath);
		size_t count = 0;
		for (const ChartRel & rel : rels)
		{
			if (rel.external)
				continue;
			std::string sub = s_normalize_part_path(dataDir, rel.target);
			if (sub.empty() || sub == dataPath)
				continue;
			UT_ByteBufPtr subBuf = s_read_part_bytes(mgr->openPartByPath(sub));
			if (!subBuf)
				continue;
			std::string ctype = s_content_type_for_part(mgr, sub);
			if ((ctype == "application/xml" || ctype == "application/octet-stream") &&
				sub.find("/drawing") != std::string::npos)
				ctype = "application/vnd.ms-office.drawingml.diagramDrawing+xml";
			std::string subID = "smartartsub-" + dataID + "-" + std::to_string(count);
			if (!pDocument->createDataItem(subID.c_str(), false, subBuf,
										   ctype, nullptr))
				continue;
			manifest += "<part path=\"";
			s_xml_escape_attr(sub, manifest);
			manifest += "\" dataid=\"";
			manifest += subID;
			manifest += "\"/>";
			++count;
		}
	}
	manifest += "</smartartpkg>";

	UT_ByteBufPtr manBuf(new UT_ByteBuf);
	manBuf->append(reinterpret_cast<const UT_Byte *>(manifest.c_str()),
				   static_cast<UT_uint32>(manifest.size()));
	std::string manID = "smartartpkg-" + dataID;
	if (pDocument->createDataItem(manID.c_str(), false, manBuf,
								  "application/vnd.abinova.smartartpkg+xml",
								  nullptr))
	{
		PP_addOrSetAttribute("smartart-manifest", manID.c_str(), keep);
		PP_addOrSetAttribute("smartart-dataid", dataID.c_str(), keep);
	}
}

/* ---- SmartArt dsp:drawing snapshot renderer ---------------------------
 * dsp:drawing is already laid out by the producing application.  The
 * renderer below only replays those cached shapes into an SVG poster:
 * no SmartArt layout algorithm is involved.  It intentionally covers
 * the common DrawingML shape vocabulary used by diagram caches and
 * falls back to rectangles for exotic presets. */

static xmlNode * s_dgm_child(xmlNode * n, const char * name)
{
	if (!n)
		return nullptr;
	for (xmlNode * c = n->children; c; c = c->next)
		if (c->type == XML_ELEMENT_NODE &&
			!strcmp(reinterpret_cast<const char *>(c->name), name))
			return c;
	return nullptr;
}

static std::string s_dgm_prop(xmlNode * n, const char * name)
{
	if (!n)
		return "";
	xmlChar * v = xmlGetProp(n, reinterpret_cast<const xmlChar *>(name));
	std::string out = v ? reinterpret_cast<const char *>(v) : "";
	if (v)
		xmlFree(v);
	return out;
}

static double s_dgm_num(const std::string & v, double fallback = 0.0)
{
	if (v.empty())
		return fallback;
	char * end = nullptr;
	double d = strtod(v.c_str(), &end);
	return end != v.c_str() ? d : fallback;
}

static std::string s_dgm_escape_text(const std::string & in)
{
	std::string out;
	for (char ch : in)
	{
		switch (ch)
		{
		case '&': out += "&amp;"; break;
		case '<': out += "&lt;"; break;
		case '>': out += "&gt;"; break;
		default: out += ch;
		}
	}
	return out;
}

struct DgmPaint
{
	int r = 0;
	int g = 0;
	int b = 0;
	double a = 1.0;
	bool valid = false;
};

static DgmPaint s_dgm_scheme_color(const std::string & val)
{
	DgmPaint out;
	OXML_Document * doc = OXML_Document::getInstance();
	if (!doc || !doc->getTheme())
		return out;
	OXML_ColorName cn = LIGHT1;
	if (val == "lt1" || val == "bg1")      cn = LIGHT1;
	else if (val == "lt2" || val == "bg2") cn = LIGHT2;
	else if (val == "dk1" || val == "tx1") cn = DARK1;
	else if (val == "dk2" || val == "tx2") cn = DARK2;
	else if (val == "accent1") cn = ACCENT1;
	else if (val == "accent2") cn = ACCENT2;
	else if (val == "accent3") cn = ACCENT3;
	else if (val == "accent4") cn = ACCENT4;
	else if (val == "accent5") cn = ACCENT5;
	else if (val == "accent6") cn = ACCENT6;
	else if (val == "hlink")   cn = HYPERLINK;
	else if (val == "folHlink") cn = FOLLOWED_HYPERLINK;
	else return out;
	std::string hex = doc->getTheme()->getColor(cn);
	if (hex.size() >= 6)
	{
		if (hex[0] == '#')
			hex.erase(0, 1);
		unsigned int r = 0, g = 0, b = 0;
		if (sscanf(hex.c_str(), "%02x%02x%02x", &r, &g, &b) == 3)
		{
			out.r = static_cast<int>(r);
			out.g = static_cast<int>(g);
			out.b = static_cast<int>(b);
			out.valid = true;
		}
	}
	return out;
}

/* Parse a DrawingML color element plus the common lum/tint/shade/alpha
 * transforms.  This intentionally mirrors the subset the shape importer
 * resolves, but produces RGBA for SVG output. */
static DgmPaint s_dgm_color(xmlNode * colorNode)
{
	DgmPaint out;
	if (!colorNode)
		return out;
	std::string nm = reinterpret_cast<const char *>(colorNode->name);
	if (nm == "srgbClr")
	{
		std::string v = s_dgm_prop(colorNode, "val");
		if (!v.empty() && v[0] == '#')
			v.erase(0, 1);
		unsigned int r = 0, g = 0, b = 0;
		if (v.size() >= 6 && sscanf(v.c_str(), "%02x%02x%02x", &r, &g, &b) == 3)
		{
			out.r = static_cast<int>(r);
			out.g = static_cast<int>(g);
			out.b = static_cast<int>(b);
			out.valid = true;
		}
	}
	else if (nm == "schemeClr")
		out = s_dgm_scheme_color(s_dgm_prop(colorNode, "val"));
	else if (nm == "scrgbClr")
	{
		auto chan = [](const std::string & s) {
			double v = s_dgm_num(s) * 255.0 / 100000.0 + 0.5;
			if (v < 0.0) return 0;
			if (v > 255.0) return 255;
			return static_cast<int>(v);
		};
		out.r = chan(s_dgm_prop(colorNode, "r"));
		out.g = chan(s_dgm_prop(colorNode, "g"));
		out.b = chan(s_dgm_prop(colorNode, "b"));
		out.valid = true;
	}
	else if (nm == "sysClr")
	{
		std::string v = s_dgm_prop(colorNode, "lastClr");
		if (v.empty())
			v = s_dgm_prop(colorNode, "val") == "windowText" ? "000000" : "FFFFFF";
		unsigned int r = 0, g = 0, b = 0;
		if (sscanf(v.c_str(), "%02x%02x%02x", &r, &g, &b) == 3)
		{
			out.r = static_cast<int>(r);
			out.g = static_cast<int>(g);
			out.b = static_cast<int>(b);
			out.valid = true;
		}
	}
	else if (nm == "prstClr")
	{
		static const std::map<std::string, const char *> prst = {
			{"black","000000"},{"white","FFFFFF"},{"red","FF0000"},
			{"green","008000"},{"blue","0000FF"},{"yellow","FFFF00"},
			{"gray","808080"},{"dkGray","A9A9A9"},{"ltGray","D3D3D3"},
			{"orange","FFA500"},{"purple","800080"},{"cyan","00FFFF"},
			{"magenta","FF00FF"},{"brown","A52A2A"},{"navy","000080"},
			{"silver","C0C0C0"},{"maroon","800000"},{"olive","808000"},
			{"teal","008080"},{"lime","00FF00"},{"pink","FFC0CB"},
			{"gold","FFD700"},{"violet","EE82EE"},{"indigo","4B0082"}
		};
		auto it = prst.find(s_dgm_prop(colorNode, "val"));
		if (it != prst.end())
		{
			unsigned int r = 0, g = 0, b = 0;
			if (sscanf(it->second, "%02x%02x%02x", &r, &g, &b) == 3)
			{
				out.r = static_cast<int>(r);
				out.g = static_cast<int>(g);
				out.b = static_cast<int>(b);
				out.valid = true;
			}
		}
	}
	if (!out.valid)
		return out;

	double lumMod = 1.0, lumOff = 0.0, tint = -1.0, shade = -1.0;
	for (xmlNode * c = colorNode->children; c; c = c->next)
	{
		if (c->type != XML_ELEMENT_NODE)
			continue;
		std::string tn = reinterpret_cast<const char *>(c->name);
		double v = s_dgm_num(s_dgm_prop(c, "val")) / 100000.0;
		if (tn == "lumMod")      lumMod = v;
		else if (tn == "lumOff") lumOff = v;
		else if (tn == "tint")   tint = v;
		else if (tn == "shade")  shade = v;
		else if (tn == "alpha")  out.a = v;
	}
	auto xf = [&](int c) {
		double v = c;
		if (shade >= 0.0)
			v *= shade;
		if (tint >= 0.0)
			v = v * tint + 255.0 * (1.0 - tint);
		v = v * lumMod + 255.0 * lumOff;
		if (v < 0.0) v = 0.0;
		if (v > 255.0) v = 255.0;
		return static_cast<int>(v + 0.5);
	};
	out.r = xf(out.r);
	out.g = xf(out.g);
	out.b = xf(out.b);
	return out;
}

static xmlNode * s_dgm_first_color(xmlNode * parent)
{
	if (!parent)
		return nullptr;
	static const char * names[] = {
		"srgbClr", "schemeClr", "scrgbClr", "sysClr", "prstClr" };
	for (xmlNode * c = parent->children; c; c = c->next)
	{
		if (c->type != XML_ELEMENT_NODE)
			continue;
		for (const char * nm : names)
			if (!strcmp(reinterpret_cast<const char *>(c->name), nm))
				return c;
	}
	return nullptr;
}

static std::string s_dgm_paint_attrs(const DgmPaint & p, const char * base)
{
	std::string out;
	if (!p.valid)
		return out;
	char buf[128];
	g_snprintf(buf, sizeof(buf), " %s=\"#%02X%02X%02X\"", base, p.r, p.g, p.b);
	out = buf;
	if (p.a < 0.999)
	{
		g_snprintf(buf, sizeof(buf), " %s-opacity=\"%.3f\"", base, p.a);
		out += buf;
	}
	return out;
}

struct DgmXform
{
	double sx = 1.0;
	double sy = 1.0;
	double tx = 0.0;
	double ty = 0.0;
};

static double s_dgm_x(const DgmXform & t, double x) { return x * t.sx + t.tx; }
static double s_dgm_y(const DgmXform & t, double y) { return y * t.sy + t.ty; }

/* Compose the group child coordinate space into the transform that
 * maps to output coordinates.  Rotated/flipped groups are extremely
 * rare in diagram caches; shape-level rotation is handled separately. */
static DgmXform s_dgm_compose_group(const DgmXform & parent, xmlNode * grpSpPr)
{
	DgmXform out = parent;
	xmlNode * xfrm = grpSpPr ? s_dgm_child(grpSpPr, "xfrm") : nullptr;
	if (!xfrm)
		return out;
	xmlNode * off = s_dgm_child(xfrm, "off");
	xmlNode * ext = s_dgm_child(xfrm, "ext");
	xmlNode * chOff = s_dgm_child(xfrm, "chOff");
	xmlNode * chExt = s_dgm_child(xfrm, "chExt");
	if (!off || !ext || !chOff || !chExt)
		return out;
	double ox = s_dgm_num(s_dgm_prop(off, "x"));
	double oy = s_dgm_num(s_dgm_prop(off, "y"));
	double cx = s_dgm_num(s_dgm_prop(ext, "cx"));
	double cy = s_dgm_num(s_dgm_prop(ext, "cy"));
	double cox = s_dgm_num(s_dgm_prop(chOff, "x"));
	double coy = s_dgm_num(s_dgm_prop(chOff, "y"));
	double ccx = s_dgm_num(s_dgm_prop(chExt, "cx"));
	double ccy = s_dgm_num(s_dgm_prop(chExt, "cy"));
	if (ccx == 0.0 || ccy == 0.0)
		return out;
	double rx = cx / ccx;
	double ry = cy / ccy;
	out.tx = parent.sx * (ox - cox * rx) + parent.tx;
	out.ty = parent.sy * (oy - coy * ry) + parent.ty;
	out.sx = parent.sx * rx;
	out.sy = parent.sy * ry;
	return out;
}

static void s_dgm_fmt_num(std::string & out, double v)
{
	char buf[64];
	g_snprintf(buf, sizeof(buf), "%.2f", v);
	out += buf;
}

/* Approximate common preset geometries with SVG primitives/polygons.
 * Coordinates are points by the time this helper is called. */
static void s_dgm_geometry(std::string & svg, const std::string & prst,
						   double x, double y, double w, double h,
						   const std::string & attrs, bool flipH)
{
	char numbuf[64];
	auto num = [&](double v) {
		g_snprintf(numbuf, sizeof(numbuf), "%.2f", v);
		return std::string(numbuf);
	};
	if (prst == "ellipse" || prst == "ellipseRibbon" ||
		prst == "donut" || prst == "pie")
	{
		svg += "<ellipse cx=\"" + num(x + w / 2.0) + "\" cy=\"" +
			num(y + h / 2.0) + "\" rx=\"" + num(w / 2.0) + "\" ry=\"" +
			num(h / 2.0) + "\"" + attrs + "/>";
		return;
	}
	if (prst == "line" || prst == "straightConnector1")
	{
		double x2 = x + w, y2 = y + h;
		if (flipH)
			std::swap(x, x2);
		svg += "<line x1=\"" + num(x) + "\" y1=\"" + num(y) +
			"\" x2=\"" + num(x2) + "\" y2=\"" + num(y2) + "\"" + attrs + "/>";
		return;
	}

	std::vector<std::pair<double, double>> pts;
	bool polygon = true;
	if (prst == "triangle")
		pts = {{x + w/2, y}, {x + w, y + h}, {x, y + h}};
	else if (prst == "rtTriangle")
		pts = {{x, y}, {x, y + h}, {x + w, y + h}};
	else if (prst == "diamond")
		pts = {{x + w/2, y}, {x + w, y + h/2}, {x + w/2, y + h}, {x, y + h/2}};
	else if (prst == "chevron" || prst == "pentagon")
	{
		double a = w * 0.28;
		pts = {{x, y}, {x + w - a, y}, {x + w, y + h/2},
			   {x + w - a, y + h}, {x, y + h}, {x + a, y + h/2}};
	}
	else if (prst == "homePlate" || prst == "rightArrow")
	{
		double a = w * 0.32;
		pts = {{x, y}, {x + w - a, y}, {x + w, y + h/2},
			   {x + w - a, y + h}, {x, y + h}};
	}
	else if (prst == "leftArrow")
	{
		double a = w * 0.32;
		pts = {{x + w, y}, {x + a, y}, {x, y + h/2},
			   {x + a, y + h}, {x + w, y + h}};
	}
	else if (prst == "upArrow")
		pts = {{x + w/2, y}, {x + w, y + h/2}, {x + w*0.68, y + h/2},
			   {x + w*0.68, y + h}, {x + w*0.32, y + h}, {x + w*0.32, y + h/2},
			   {x, y + h/2}};
	else if (prst == "downArrow")
		pts = {{x + w/2, y + h}, {x + w, y + h/2}, {x + w*0.68, y + h/2},
			   {x + w*0.68, y}, {x + w*0.32, y}, {x + w*0.32, y + h/2},
			   {x, y + h/2}};
	else if (prst == "hexagon")
	{
		double a = w * 0.22;
		pts = {{x + a, y}, {x + w - a, y}, {x + w, y + h/2},
			   {x + w - a, y + h}, {x + a, y + h}, {x, y + h/2}};
	}
	else if (prst == "parallelogram")
	{
		double a = w * 0.25;
		pts = {{x + a, y}, {x + w, y}, {x + w - a, y + h}, {x, y + h}};
	}
	else if (prst == "trapezoid")
	{
		double a = w * 0.22;
		pts = {{x + a, y}, {x + w - a, y}, {x + w, y + h}, {x, y + h}};
	}
	else
		polygon = false;

	if (polygon)
	{
		svg += "<polygon points=\"";
		for (const auto & pt : pts)
			svg += num(pt.first) + "," + num(pt.second) + " ";
		svg += "\"" + attrs + "/>";
		return;
	}

	std::string rx;
	if (prst == "roundRect" || prst == "round1Rect" ||
		prst == "round2SameRect" || prst == "round2DiagRect")
		rx = " rx=\"" + num(std::min(w, h) * 0.10) + "\"";
	svg += "<rect x=\"" + num(x) + "\" y=\"" + num(y) + "\" width=\"" +
		num(w) + "\" height=\"" + num(h) + "\"" + rx + attrs + "/>";
}

static void s_dgm_render_text(std::string & svg, xmlNode * txBody,
							  double x, double y, double w, double h,
							  const DgmPaint & defaultColor)
{
	if (!txBody)
		return;
	struct Para
	{
		std::string text;
		double size = 12.0;
		bool bold = false;
		bool italic = false;
		DgmPaint color;
		std::string align;
	};
	std::vector<Para> paras;
	xmlNode * bodyPr = s_dgm_child(txBody, "bodyPr");
	for (xmlNode * p = txBody->children; p; p = p->next)
	{
		if (p->type != XML_ELEMENT_NODE ||
			strcmp(reinterpret_cast<const char *>(p->name), "p"))
			continue;
		Para para;
		xmlNode * pPr = s_dgm_child(p, "pPr");
		if (pPr)
			para.align = s_dgm_prop(pPr, "algn");
		for (xmlNode * r = p->children; r; r = r->next)
		{
			if (r->type != XML_ELEMENT_NODE)
				continue;
			const char * rn = reinterpret_cast<const char *>(r->name);
			if (!strcmp(rn, "r"))
			{
				xmlNode * rPr = s_dgm_child(r, "rPr");
				if (rPr)
				{
					double sz = s_dgm_num(s_dgm_prop(rPr, "sz"), -1.0);
					if (sz > 0.0)
						para.size = sz / 100.0;
					std::string b = s_dgm_prop(rPr, "b");
					std::string i = s_dgm_prop(rPr, "i");
					para.bold = (b == "1" || b == "true");
					para.italic = (i == "1" || i == "true");
					xmlNode * fill = s_dgm_child(rPr, "solidFill");
					DgmPaint c = s_dgm_color(s_dgm_first_color(fill));
					if (c.valid)
						para.color = c;
				}
				for (xmlNode * t = r->children; t; t = t->next)
					if (t->type == XML_ELEMENT_NODE &&
						!strcmp(reinterpret_cast<const char *>(t->name), "t"))
					{
						xmlChar * txt = xmlNodeGetContent(t);
						if (txt)
						{
							para.text += reinterpret_cast<const char *>(txt);
							xmlFree(txt);
						}
					}
			}
		}
		paras.push_back(para);
	}
	if (paras.empty())
		return;

	double lIns = 45720.0 / 12700.0, rIns = 45720.0 / 12700.0;
	double tIns = 22860.0 / 12700.0, bIns = 22860.0 / 12700.0;
	std::string anchor = "t";
	if (bodyPr)
	{
		lIns = s_dgm_num(s_dgm_prop(bodyPr, "lIns"), 45720.0) / 12700.0;
		rIns = s_dgm_num(s_dgm_prop(bodyPr, "rIns"), 45720.0) / 12700.0;
		tIns = s_dgm_num(s_dgm_prop(bodyPr, "tIns"), 22860.0) / 12700.0;
		bIns = s_dgm_num(s_dgm_prop(bodyPr, "bIns"), 22860.0) / 12700.0;
		anchor = s_dgm_prop(bodyPr, "anchor");
		if (anchor.empty())
			anchor = "t";
	}
	double line = 0.0;
	for (const Para & para : paras)
		line += para.size * 1.18;
	double tx = x + lIns;
	double ty = y + tIns;
	double tw = w - lIns - rIns;
	double th = h - tIns - bIns;
	if (anchor == "ctr")
		ty += (th - line) / 2.0;
	else if (anchor == "b")
		ty += th - line;

	double cy = ty;
	for (const Para & para : paras)
	{
		if (!para.text.empty())
		{
			double xx = tx;
			std::string anchorAttr("start");
			if (para.align == "ctr")
			{
				xx = tx + tw / 2.0;
				anchorAttr = "middle";
			}
			else if (para.align == "r")
			{
				xx = tx + tw;
				anchorAttr = "end";
			}
			DgmPaint c = para.color.valid ? para.color : defaultColor;
			if (!c.valid)
			{
				c.r = c.g = c.b = 0;
				c.valid = true;
			}
			svg += "<text x=\"";
			s_dgm_fmt_num(svg, xx);
			svg += "\" y=\"";
			s_dgm_fmt_num(svg, cy + para.size * 0.88);
			svg += "\" font-family=\"Arial,Helvetica,sans-serif\" font-size=\"";
			s_dgm_fmt_num(svg, para.size);
			svg += "\" text-anchor=\"" + anchorAttr + "\"";
			if (para.bold)
				svg += " font-weight=\"bold\"";
			if (para.italic)
				svg += " font-style=\"italic\"";
			svg += s_dgm_paint_attrs(c, "fill");
			svg += ">" + s_dgm_escape_text(para.text) + "</text>";
		}
		cy += para.size * 1.18;
	}
}

static void s_dgm_render_shape(std::string & svg, xmlNode * sp,
							   const DgmXform & xform)
{
	xmlNode * spPr = s_dgm_child(sp, "spPr");
	if (!spPr)
		return;
	xmlNode * xfrm = s_dgm_child(spPr, "xfrm");
	if (!xfrm)
		return;
	xmlNode * off = s_dgm_child(xfrm, "off");
	xmlNode * ext = s_dgm_child(xfrm, "ext");
	if (!off || !ext)
		return;
	double x = s_dgm_x(xform, s_dgm_num(s_dgm_prop(off, "x"))) / 12700.0;
	double y = s_dgm_y(xform, s_dgm_num(s_dgm_prop(off, "y"))) / 12700.0;
	double x2 = s_dgm_x(xform, s_dgm_num(s_dgm_prop(off, "x")) +
						 s_dgm_num(s_dgm_prop(ext, "cx"))) / 12700.0;
	double y2 = s_dgm_y(xform, s_dgm_num(s_dgm_prop(off, "y")) +
						 s_dgm_num(s_dgm_prop(ext, "cy"))) / 12700.0;
	double w = x2 - x;
	double h = y2 - y;
	if (w < 0.0) w = 0.0;
	if (h < 0.0) h = 0.0;

	xmlNode * geom = s_dgm_child(spPr, "prstGeom");
	std::string prst = geom ? s_dgm_prop(geom, "prst") : "rect";
	if (prst.empty())
		prst = "rect";

	/* fill: explicit spPr fill first; otherwise the style fillRef color.
	 * noFill stays transparent.  A gradient is approximated by its first stop. */
	DgmPaint fill;
	bool explicitNoFill = false;
	for (xmlNode * c = spPr->children; c; c = c->next)
	{
		if (c->type != XML_ELEMENT_NODE)
			continue;
		std::string nm = reinterpret_cast<const char *>(c->name);
		if (nm == "solidFill")
		{
			fill = s_dgm_color(s_dgm_first_color(c));
			break;
		}
		if (nm == "gradFill")
		{
			xmlNode * gsLst = s_dgm_child(c, "gsLst");
			xmlNode * gs = gsLst ? s_dgm_child(gsLst, "gs") : nullptr;
			fill = s_dgm_color(s_dgm_first_color(gs));
			break;
		}
		if (nm == "noFill")
		{
			explicitNoFill = true;
			break;
		}
	}
	xmlNode * style = s_dgm_child(sp, "style");
	if (!fill.valid && !explicitNoFill && style)
	{
		xmlNode * fillRef = s_dgm_child(style, "fillRef");
		if (fillRef && s_dgm_prop(fillRef, "idx") != "0")
			fill = s_dgm_color(s_dgm_first_color(fillRef));
	}

	/* outline */
	DgmPaint linePaint;
	double lineW = 0.0;
	xmlNode * ln = s_dgm_child(spPr, "ln");
	if (ln)
	{
		bool noLine = s_dgm_child(ln, "noFill") != nullptr;
		if (!noLine)
		{
			xmlNode * lf = s_dgm_child(ln, "solidFill");
			linePaint = s_dgm_color(s_dgm_first_color(lf));
			if (!linePaint.valid)
			{
				linePaint.r = linePaint.g = linePaint.b = 0;
				linePaint.valid = true;
			}
			lineW = s_dgm_num(s_dgm_prop(ln, "w"), 9525.0) / 12700.0;
		}
	}
	else if (style)
	{
		xmlNode * lnRef = s_dgm_child(style, "lnRef");
		if (lnRef && s_dgm_prop(lnRef, "idx") != "0")
		{
			linePaint = s_dgm_color(s_dgm_first_color(lnRef));
			if (linePaint.valid)
				lineW = 1.0;
		}
	}

	std::string attrs;
	if (fill.valid)
		attrs += s_dgm_paint_attrs(fill, "fill");
	else
		attrs += " fill=\"none\"";
	if (linePaint.valid && lineW > 0.0)
	{
		attrs += s_dgm_paint_attrs(linePaint, "stroke");
		char buf[64];
		g_snprintf(buf, sizeof(buf), " stroke-width=\"%.2f\"", lineW);
		attrs += buf;
	}
	else
		attrs += " stroke=\"none\"";

	bool flipH = s_dgm_prop(xfrm, "flipH") == "1" ||
		s_dgm_prop(xfrm, "flipH") == "true";
	std::string before, after;
	double rot = s_dgm_num(s_dgm_prop(xfrm, "rot")) / 60000.0;
	bool flipV = s_dgm_prop(xfrm, "flipV") == "1" ||
		s_dgm_prop(xfrm, "flipV") == "true";
	if ((rot != 0.0 || flipV) && prst != "line")
	{
		char buf[160];
		double cx = x + w / 2.0, cy = y + h / 2.0;
		g_snprintf(buf, sizeof(buf),
				   "<g transform=\"rotate(%.2f %.2f %.2f)%s\">",
				   rot, cx, cy, flipV ? " scale(1 -1)" : "");
		before = buf;
		after = "</g>";
	}
	svg += before;
	s_dgm_geometry(svg, prst, x, y, w, h, attrs, flipH);
	DgmPaint fontColor;
	if (style)
	{
		xmlNode * fontRef = s_dgm_child(style, "fontRef");
		if (fontRef)
			fontColor = s_dgm_color(s_dgm_first_color(fontRef));
	}
	xmlNode * txBody = s_dgm_child(sp, "txBody");
	if (txBody)
	{
		double tx = x, ty = y, tw = w, th = h;
		xmlNode * txXfrm = s_dgm_child(sp, "txXfrm");
		xmlNode * txo = txXfrm ? s_dgm_child(txXfrm, "off") : nullptr;
		xmlNode * txe = txXfrm ? s_dgm_child(txXfrm, "ext") : nullptr;
		if (txo && txe)
		{
			double tx2 = s_dgm_x(xform, s_dgm_num(s_dgm_prop(txo, "x")) +
								 s_dgm_num(s_dgm_prop(txe, "cx"))) / 12700.0;
			double ty2 = s_dgm_y(xform, s_dgm_num(s_dgm_prop(txo, "y")) +
								 s_dgm_num(s_dgm_prop(txe, "cy"))) / 12700.0;
			tx = s_dgm_x(xform, s_dgm_num(s_dgm_prop(txo, "x"))) / 12700.0;
			ty = s_dgm_y(xform, s_dgm_num(s_dgm_prop(txo, "y"))) / 12700.0;
			tw = tx2 - tx;
			th = ty2 - ty;
		}
		s_dgm_render_text(svg, txBody, tx, ty, tw, th, fontColor);
	}
	svg += after;
}

static void s_dgm_render_group(std::string & svg, xmlNode * grp,
							   const DgmXform & parent)
{
	DgmXform xform = s_dgm_compose_group(parent, s_dgm_child(grp, "grpSpPr"));
	for (xmlNode * c = grp->children; c; c = c->next)
	{
		if (c->type != XML_ELEMENT_NODE)
			continue;
		std::string nm = reinterpret_cast<const char *>(c->name);
		if (nm == "sp" || nm == "cxnSp")
			s_dgm_render_shape(svg, c, xform);
		else if (nm == "grpSp")
			s_dgm_render_group(svg, c, xform);
	}
}

/* Render a dsp:drawing part as a scalable SVG snapshot.  The cached
 * coordinates are EMU; the viewBox is scaled to the frame's inch size. */
static UT_ByteBufPtr s_render_smartart_snapshot(const UT_ByteBufPtr & drawingBuf,
												double widthIn, double heightIn)
{
	if (!drawingBuf || !drawingBuf->getLength())
		return nullptr;
	UT_XML_UntrustedParseScope scope;
	xmlDoc * doc = xmlReadMemory(
		reinterpret_cast<const char *>(drawingBuf->getPointer(0)),
		static_cast<int>(drawingBuf->getLength()), "drawing.xml", nullptr,
		XML_PARSE_NONET | XML_PARSE_NOENT);
	if (!doc)
		return nullptr;
	xmlNode * root = xmlDocGetRootElement(doc);
	xmlNode * tree = s_dgm_child(root, "spTree");
	if (!tree)
	{
		xmlFreeDoc(doc);
		return nullptr;
	}

	/* Root xfrm gives the diagram coordinate space when present.  Most
	 * real caches leave dsp:grpSpPr empty; then the outer wp:extent is
	 * already the coordinate space. */
	double coordW = widthIn * 914400.0;
	double coordH = heightIn * 914400.0;
	xmlNode * gpr = s_dgm_child(tree, "grpSpPr");
	xmlNode * gx = gpr ? s_dgm_child(gpr, "xfrm") : nullptr;
	xmlNode * ge = gx ? s_dgm_child(gx, "ext") : nullptr;
	xmlNode * gce = gx ? s_dgm_child(gx, "chExt") : nullptr;
	if (gce && s_dgm_num(s_dgm_prop(gce, "cx")) > 0.0 &&
		s_dgm_num(s_dgm_prop(gce, "cy")) > 0.0)
	{
		coordW = s_dgm_num(s_dgm_prop(gce, "cx"));
		coordH = s_dgm_num(s_dgm_prop(gce, "cy"));
	}
	else if (ge && s_dgm_num(s_dgm_prop(ge, "cx")) > 0.0 &&
			 s_dgm_num(s_dgm_prop(ge, "cy")) > 0.0)
	{
		coordW = s_dgm_num(s_dgm_prop(ge, "cx"));
		coordH = s_dgm_num(s_dgm_prop(ge, "cy"));
	}
	if (widthIn <= 0.0) widthIn = 3.0;
	if (heightIn <= 0.0) heightIn = 2.0;
	if (coordW <= 0.0) coordW = widthIn * 914400.0;
	if (coordH <= 0.0) coordH = heightIn * 914400.0;

	DgmXform fit;
	fit.sx = widthIn * 914400.0 / coordW;
	fit.sy = heightIn * 914400.0 / coordH;

	std::string body;
	s_dgm_render_group(body, tree, fit);
	if (body.empty())
	{
		xmlFreeDoc(doc);
		return nullptr;
	}
	xmlFreeDoc(doc);

	double widthPt = widthIn * 72.0;
	double heightPt = heightIn * 72.0;
	std::string svg = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
	svg += "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"";
	s_dgm_fmt_num(svg, widthPt);
	svg += "pt\" height=\"";
	s_dgm_fmt_num(svg, heightPt);
	svg += "pt\" viewBox=\"0 0 ";
	s_dgm_fmt_num(svg, widthPt);
	svg += " ";
	s_dgm_fmt_num(svg, heightPt);
	svg += "\">";
	svg += body;
	svg += "</svg>\n";

	UT_ByteBufPtr out(new UT_ByteBuf);
	out->append(reinterpret_cast<const UT_Byte *>(svg.c_str()),
				static_cast<UT_uint32>(svg.size()));
	return out;
}

static cairo_status_t s_chart_svg_write(void * buf, const unsigned char * data,
										unsigned int length)
{
	UT_ByteBuf * b = static_cast<UT_ByteBuf *>(buf);
	return b->append(data, length) ? CAIRO_STATUS_SUCCESS
								   : CAIRO_STATUS_WRITE_ERROR;
}

/* Render a usable poster for charts that carry no fallback picture.
 * The frame then behaves exactly like any other image frame: the SVG
 * scales with the frame while the original chart XML stays read-only
 * in chart-dataid for round-tripping. */
static UT_ByteBufPtr s_render_chart_snapshot(const UT_ByteBufPtr & chartBuf,
											 double widthIn, double heightIn)
{
	if (!chartBuf || !chartBuf->getLength())
		return nullptr;
	GR_Chart chart;
	/* parse() reports false for unsupported chart types too, but it
	 * still leaves enough model state for render()'s titled placeholder;
	 * even a malformed/empty chart must keep a poster so the frame —
	 * and therefore the verbatim chart payload — is not dropped. */
	chart.parse(reinterpret_cast<const char *>(chartBuf->getPointer(0)),
				chartBuf->getLength());
	if (widthIn <= 0.0)
		widthIn = 5.0;
	if (heightIn <= 0.0)
		heightIn = 3.0;

	UT_ByteBufPtr out(new UT_ByteBuf);
	cairo_surface_t * sf = cairo_svg_surface_create_for_stream(
		reinterpret_cast<cairo_write_func_t>(s_chart_svg_write), out.get(),
		widthIn * 72.0, heightIn * 72.0);
	cairo_t * cr = cairo_create(sf);
	chart.render(cr, widthIn * 72.0, heightIn * 72.0, "sans", 9.0);
	cairo_destroy(cr);
	cairo_surface_finish(sf);
	cairo_status_t status = cairo_surface_status(sf);
	cairo_surface_destroy(sf);
	if (status != CAIRO_STATUS_SUCCESS || !out->getLength())
		return nullptr;
	return out;
}

static xmlNode * s_dgm_find_data_model_ext(xmlNode * n)
{
	for (xmlNode * c = n; c; c = c->next)
	{
		if (c->type != XML_ELEMENT_NODE)
			continue;
		if (!strcmp(reinterpret_cast<const char *>(c->name), "dataModelExt"))
			return c;
		if (xmlNode * hit = s_dgm_find_data_model_ext(c->children))
			return hit;
	}
	return nullptr;
}

/* Resolve the cached drawing part named by the data model's
 * dsp:dataModelExt through the data part's own relationships. */
static std::string s_smartart_drawing_path(OXMLi_PackageManager * mgr,
										   const std::string & dataPath,
										   const UT_ByteBufPtr & dataBuf)
{
	if (!mgr || !dataBuf)
		return "";
	UT_XML_UntrustedParseScope scope;
	xmlDoc * doc = xmlReadMemory(
		reinterpret_cast<const char *>(dataBuf->getPointer(0)),
		static_cast<int>(dataBuf->getLength()), "diagram-data.xml", nullptr,
		XML_PARSE_NONET | XML_PARSE_NOENT);
	if (!doc)
		return "";
	xmlNode * ext = s_dgm_find_data_model_ext(xmlDocGetRootElement(doc));
	std::string relId = ext ? s_dgm_prop(ext, "relId") : "";
	xmlFreeDoc(doc);
	if (relId.empty())
		return "";

	std::string relsPath = s_dirname(dataPath) + "/_rels/" +
		s_basename(dataPath) + ".rels";
	UT_ByteBufPtr relsBuf = s_read_part_bytes(mgr->openPartByPath(relsPath));
	if (!relsBuf)
		return "";
	std::vector<ChartRel> rels = s_parse_rels_xml(relsBuf);
	for (const ChartRel & rel : rels)
		if (!rel.external && rel.id == relId)
			return s_normalize_part_path(s_dirname(dataPath), rel.target);
	return "";
}

/*! Import a SmartArt dgm:relIds payload through its cached dsp:drawing.
 * The cached drawing already contains the layout, so no SmartArt layout
 * algorithm is needed: replaying it into an SVG gives a faithful,
 * scalable display object.  The original diagram package is harvested
 * verbatim in parallel and stays the authoritative read-only payload for
 * DOCX round-trips.  Diagrams without a drawing cache fail here and keep
 * the historical [diagram] marker path. */
UT_Error OXML_Element_Image::_addDiagramEmbedToPT(PD_Document * pDocument)
{
	OXMLi_PackageManager * mgr = OXMLi_PackageManager::getInstance();
	if (!mgr)
		return UT_ERROR;

	const gchar * szPart = nullptr;
	if (getProperty("altcontent-part", szPart) != UT_OK ||
		!szPart || !*szPart)
		return UT_ERROR;
	std::string dataPath(szPart);
	UT_ByteBufPtr dataBuf = s_read_part_bytes(mgr->openPartByPath(dataPath));
	if (!dataBuf)
		return UT_ERROR;
	std::string drawingPath = s_smartart_drawing_path(mgr, dataPath, dataBuf);
	if (drawingPath.empty())
		return UT_ERROR;
	UT_ByteBufPtr drawingBuf = s_read_part_bytes(mgr->openPartByPath(drawingPath));
	if (!drawingBuf)
		return UT_ERROR;

	bool bInline = false;
	const gchar * szDim = nullptr;
	if (getProperty("height", szDim) == UT_OK && szDim && *szDim)
		bInline = true;

	double widthIn = 3.0, heightIn = 2.0;
	if (getProperty("width", szDim) == UT_OK && szDim)
		widthIn = UT_convertToInches(szDim);
	if (getProperty("height", szDim) == UT_OK && szDim)
		heightIn = UT_convertToInches(szDim);

	/* Resolve anchored geometry before the frame strux freezes it.  As
	 * with charts, keep raw OOXML offsets plus the resolved import-time
	 * page position so an unmoved export can use the original anchor. */
	if (!bInline)
	{
		const gchar * szRaw = nullptr;
		std::string rawX, rawY;
		if (getProperty("xpos", szRaw) == UT_OK && szRaw)
			rawX = szRaw;
		if (getProperty("ypos", szRaw) == UT_OK && szRaw)
			rawY = szRaw;

		setProperty("frame-type", "image");
		resolveAnchorMetrics();
		resolveAnchorAlignment();

		const gchar * szPctX = nullptr;
		const gchar * szPctY = nullptr;
		getProperty("pct-pos-x", szPctX);
		getProperty("pct-pos-y", szPctY);
		bool rawXExact = !rawX.empty() && (!szPctX || !*szPctX);
		bool rawYExact = !rawY.empty() && (!szPctY || !*szPctY);
		if (rawXExact)
			setProperty("smartart-anchor-xpos", rawX.c_str());
		if (rawYExact)
			setProperty("smartart-anchor-ypos", rawY.c_str());
		if (getProperty("xpos", szRaw) == UT_OK && szRaw)
		{
			setProperty("smartart-anchor-page-xpos", szRaw);
			setProperty("frame-page-xpos", szRaw);
			setProperty("position-to", "page-above-text");
		}
		if (getProperty("ypos", szRaw) == UT_OK && szRaw)
		{
			setProperty("smartart-anchor-page-ypos", szRaw);
			setProperty("frame-page-ypos", szRaw);
		}
		if (getProperty("frame-width", szDim) == UT_OK && szDim)
			widthIn = UT_convertToInches(szDim);
		if (getProperty("frame-height", szDim) == UT_OK && szDim)
			heightIn = UT_convertToInches(szDim);

		const gchar * szHas = nullptr;
		if (getProperty("top-style", szHas) != UT_OK || !szHas)
		{
			setProperty("top-style", "none");
			setProperty("bot-style", "none");
			setProperty("left-style", "none");
			setProperty("right-style", "none");
		}
		if (getProperty("bg-style", szHas) != UT_OK || !szHas)
			setProperty("bg-style", "0");
	}

	UT_ByteBufPtr svg = s_render_smartart_snapshot(drawingBuf, widthIn, heightIn);
	if (!svg)
		return UT_ERROR;
	std::string dataID = "obj-diagram-" +
		std::to_string(pDocument->getUID(UT_UniqueId::Image));
	std::string snapID = "snapshot-svg-" + dataID;
	std::string svgMime = "image/svg+xml";
	if (!pDocument->createDataItem(snapID.c_str(), false, svg, svgMime, nullptr))
		return UT_ERROR;

	PP_PropertyVector props = getProperties();
	PP_PropertyVector keep;
	for (size_t i = 0; i + 1 < props.size(); i += 2)
	{
		const std::string & n = props[i];
		if (n == "media-rid" || n == "media-dataid")
			continue;
		keep.push_back(props[i]);
		keep.push_back(props[i + 1]);
	}
	PP_addOrSetAttribute("embed-type", "smartart", keep);

	const gchar * szRels = nullptr;
	std::string relSpec;
	if (getProperty("altcontent-rels", szRels) == UT_OK && szRels)
		relSpec = szRels;
	s_harvest_smartart_parts(pDocument, mgr, dataPath, dataID, relSpec, keep);
	const gchar * szHaveManifest = nullptr;
	bool haveManifest = false;
	for (size_t i = 0; i + 1 < keep.size(); i += 2)
		if (keep[i] == "smartart-manifest")
			haveManifest = true;
	(void)szHaveManifest;
	if (!haveManifest)
		return UT_ERROR;

	std::string pstr;
	for (size_t i = 0; i + 1 < keep.size(); i += 2)
	{
		pstr += keep[i];
		pstr += ":";
		pstr += keep[i + 1];
		pstr += ";";
	}
	if (!pstr.empty())
		pstr.resize(pstr.length() - 1);

	if (!bInline)
	{
		PP_PropertyVector atts;
		atts.push_back("strux-image-dataid");
		atts.push_back(snapID);
		if (!pstr.empty())
		{
			atts.push_back("props");
			atts.push_back(pstr);
		}
		if (!pDocument->appendStrux(PTX_SectionFrame, atts))
			return UT_ERROR;
		return pDocument->appendStrux(PTX_EndFrame, PP_NOPROPS)
			? UT_OK : UT_ERROR;
	}

	PP_PropertyVector atts;
	atts.push_back("dataid");
	atts.push_back(snapID);
	if (!pstr.empty())
	{
		atts.push_back("props");
		atts.push_back(pstr);
	}
	return pDocument->appendObject(PTO_Image, atts) ? UT_OK : UT_ERROR;
}

/*!
 * Import a c:chart graphicData payload as a native chart embed.  The
 * chart part is stored verbatim as the object's data item: the chart
 * manager parses its cached literals for display now, and keeping the
 * original bytes is what later lets the DOCX exporter write the part
 * back unchanged while the object itself is unedited.
 *
 * Inline charts are real PTO_Embed objects in the text flow.  Anchored
 * charts instead become empty image frames whose strux carries the
 * chart data id and manifest; the frame's image is the poster SVG/PNG.
 * That matches the exporter's positioned-image frame path and avoids
 * serializing the rendering object as a second inline chart.
 */
UT_Error OXML_Element_Image::_addChartEmbedToPT(
	PD_Document * pDocument, const OXML_SharedImage & poster)
{
	OXMLi_PackageManager * mgr = OXMLi_PackageManager::getInstance();
	if (!mgr)
		return UT_ERROR;

	GsfInput * part = nullptr;
	const gchar * szPart = nullptr;
	if (getProperty("altcontent-part", szPart) == UT_OK &&
		szPart && *szPart)
		part = mgr->openPartByPath(szPart);
	if (!part)
	{
		const gchar * szRels = nullptr;
		if (getProperty("altcontent-rels", szRels) == UT_OK &&
			szRels && *szRels)
		{
			std::string rels(szRels);
			std::string rid;
			static const char * pref[] = { "id=", "dm=", "em=" };
			for (const char * p : pref)
			{
				size_t pos = rels.find(p);
				if (pos != std::string::npos)
				{
					pos += strlen(p);  // NOSONAR cpp:S5813 — literal prefix
					size_t end = rels.find(' ', pos);
					rid = rels.substr(pos, end == std::string::npos ?
										 std::string::npos : end - pos);
					break;
				}
			}
			if (!rid.empty())
				part = mgr->openPartByRelId(rid.c_str());
		}
	}
	UT_ByteBufPtr chartBuf = s_read_part_bytes(part);
	if (!chartBuf)
		return UT_ERROR;

	std::string dataID = "obj-chart-" +
		std::to_string(pDocument->getUID(UT_UniqueId::Image));
	std::string mime =
		"application/vnd.openxmlformats-officedocument.drawingml.chart+xml";
	if (!pDocument->createDataItem(dataID.c_str(), false, chartBuf,
								 mime, nullptr))
		return UT_ERROR;

	bool bInline = false;
	{
		const gchar * szInlineHeight = nullptr;
		bInline = getProperty("height", szInlineHeight) == UT_OK &&
			szInlineHeight && *szInlineHeight;
	}

	/* Resolve anchored geometry before it is frozen into the frame
	 * strux.  Keep both the raw OOXML offsets (for an unmoved exact
	 * round-trip) and the resolved page positions (so export can tell
	 * whether the user subsequently moved the frame). */
	if (!bInline)
	{
		const gchar * szRaw = nullptr;
		std::string rawX, rawY;
		if (getProperty("xpos", szRaw) == UT_OK && szRaw)
			rawX = szRaw;
		if (getProperty("ypos", szRaw) == UT_OK && szRaw)
			rawY = szRaw;

		setProperty("frame-type", "image");
		resolveAnchorMetrics();
		resolveAnchorAlignment();

		/* wp14 percentage positions also pass through xpos/ypos as a
		 * temporary Letter estimate before resolveAnchorMetrics();
		 * those are not real posOffsets and must not be round-tripped
		 * as exact offsets. */
		const gchar * szPctX = nullptr;
		const gchar * szPctY = nullptr;
		getProperty("pct-pos-x", szPctX);
		getProperty("pct-pos-y", szPctY);
		bool rawXExact = !rawX.empty() && (!szPctX || !*szPctX);
		bool rawYExact = !rawY.empty() && (!szPctY || !*szPctY);
		if (rawXExact)
			setProperty("chart-anchor-xpos", rawX.c_str());
		if (rawYExact)
			setProperty("chart-anchor-ypos", rawY.c_str());
		if (getProperty("xpos", szRaw) == UT_OK && szRaw)
		{
			setProperty("chart-anchor-page-xpos", szRaw);
			setProperty("frame-page-xpos", szRaw);
			setProperty("position-to", "page-above-text");
		}
		if (getProperty("ypos", szRaw) == UT_OK && szRaw)
		{
			setProperty("chart-anchor-page-ypos", szRaw);
			setProperty("frame-page-ypos", szRaw);
		}

		const gchar * szHas = nullptr;
		if (getProperty("top-style", szHas) != UT_OK || !szHas)
		{
			setProperty("top-style", "none");
			setProperty("bot-style", "none");
			setProperty("left-style", "none");
			setProperty("right-style", "none");
		}
		if (getProperty("bg-style", szHas) != UT_OK || !szHas)
			setProperty("bg-style", "0");
	}

	/* Word's fallback picture, when one was supplied, remains useful as
	 * the poster for readers that do not have the chart manager.  When
	 * the package has no fallback picture, synthesize one from the
	 * cached chart literals so an anchored frame is never blank. */
	std::string snapID;
	if (poster && poster->getBuffer())
	{
		snapID = "snapshot-png-" + dataID;
		std::string snapMime = poster->getMimeType();
		if (snapMime.empty())
			snapMime = "image/png";
		if (!pDocument->createDataItem(snapID.c_str(), false,
									poster->getBuffer(), snapMime, nullptr))
			snapID.clear();
	}
	if (snapID.empty() && !bInline)
	{
		double widthIn = 5.0, heightIn = 3.0;
		const gchar * szDim = nullptr;
		if (getProperty("frame-width", szDim) == UT_OK && szDim)
			widthIn = UT_convertToInches(szDim);
		if (getProperty("frame-height", szDim) == UT_OK && szDim)
			heightIn = UT_convertToInches(szDim);
		UT_ByteBufPtr svg = s_render_chart_snapshot(chartBuf, widthIn, heightIn);
		if (svg)
		{
			snapID = "snapshot-svg-" + dataID;
			std::string svgMime = "image/svg+xml";
			if (!pDocument->createDataItem(snapID.c_str(), false,
										svg, svgMime, nullptr))
				snapID.clear();
		}
	}

	PP_PropertyVector props = getProperties();
	PP_PropertyVector keep;
	for (size_t i = 0; i + 1 < props.size(); i += 2)
	{
		const std::string & n = props[i];
		if (n == "media-rid" || n == "media-dataid")
			continue;
		keep.push_back(props[i]);
		keep.push_back(props[i + 1]);
	}
	PP_addOrSetAttribute("embed-type", "chart", keep);
	if (!bInline)
		PP_addOrSetAttribute("chart-dataid", dataID.c_str(), keep);
	const gchar * szHeight = nullptr;
	if (getProperty("height", szHeight) == UT_OK && szHeight && *szHeight)
	{
		/* embed objects stand on the baseline; making the ascent the
		 * whole frame height preserves the wp:extent exactly */
		PP_addOrSetAttribute("ascent", szHeight, keep);
		PP_addOrSetAttribute("descent", "0in", keep);
	}

	const gchar * szPartPath = nullptr;
	if (getProperty("altcontent-part", szPartPath) == UT_OK &&
		szPartPath && *szPartPath)
		s_harvest_chart_parts(pDocument, mgr, szPartPath, dataID, keep);

	std::string pstr;
	for (size_t i = 0; i + 1 < keep.size(); i += 2)
	{
		pstr += keep[i];
		pstr += ":";
		pstr += keep[i + 1];
		pstr += ";";
	}
	if (!pstr.empty())
		pstr.resize(pstr.length() - 1);

	if (!bInline)
	{
		if (snapID.empty())
			return UT_ERROR;
		PP_PropertyVector atts;
		atts.push_back("strux-image-dataid");
		atts.push_back(snapID);
		if (!pstr.empty())
		{
			atts.push_back("props");
			atts.push_back(pstr);
		}
		if (!pDocument->appendStrux(PTX_SectionFrame, atts))
			return UT_ERROR;
		return pDocument->appendStrux(PTX_EndFrame, PP_NOPROPS)
			? UT_OK : UT_ERROR;
	}

	PP_PropertyVector atts;
	atts.push_back("dataid");
	atts.push_back(dataID);
	if (!pstr.empty())
	{
		atts.push_back("props");
		atts.push_back(pstr);
	}
	return pDocument->appendObject(PTO_Embed, atts) ? UT_OK : UT_ERROR;
}

/* mime guess for a word/media part name — [Content_Types].xml isn't
 * consulted, the extension is authoritative enough for playback */
static std::string s_mimeForMediaPart(const std::string & partPath)
{
	static const struct { const char * ext; const char * mime; } map[] = {
		{".mp4", "video/mp4"}, {".m4v", "video/mp4"},
		{".mov", "video/quicktime"}, {".avi", "video/x-msvideo"},
		{".mkv", "video/x-matroska"}, {".webm", "video/webm"},
		{".wmv", "video/x-ms-wmv"}, {".ogv", "video/ogg"},
		{".mpg", "video/mpeg"}, {".mpeg", "video/mpeg"},
		{".3gp", "video/3gpp"}, {".flv", "video/x-flv"},
		{".mp3", "audio/mpeg"}, {".m4a", "audio/mp4"},
		{".wav", "audio/wav"}, {".ogg", "audio/ogg"},
		{".oga", "audio/ogg"}, {".flac", "audio/flac"},
		{".aac", "audio/aac"}, {".wma", "audio/x-ms-wma"},
		{".weba", "audio/webm"}, {".mid", "audio/midi"}
	};
	size_t dot = partPath.rfind('.');
	if (dot == std::string::npos)
		return "application/octet-stream";
	std::string ext = partPath.substr(dot);
	for (auto & c : ext)
		c = static_cast<char>(g_ascii_tolower(c));
	for (const auto & e : map)
		if (ext == e.ext)
			return e.mime;
	return "application/octet-stream";
}

/*!
 * The drawing's pic:nvPr referenced a word/media part (a:videoFile,
 * a:audioFile or p14:media) — import the payload as a piece-table
 * embedded object: the media bytes become the data item, the picture's
 * blip becomes its "snapshot-png-" poster, and the object is appended
 * as a PTO_Embed so the media manager can play it.
 */
UT_Error OXML_Element_Image::_addMediaEmbedToPT(
	PD_Document * pDocument, const OXML_SharedImage & poster,
	const gchar * szMediaRid)
{
	OXMLi_PackageManager * mgr = OXMLi_PackageManager::getInstance();
	if (!mgr || !szMediaRid || !*szMediaRid)
		return UT_ERROR;
	GsfInput * part = mgr->openPartByRelId(szMediaRid);
	if (!part)
		return UT_ERROR;

	UT_ByteBufPtr mbuf(new UT_ByteBuf);
	while (gsf_input_remaining(part) > 0)
	{
		gsf_off_t len = gsf_input_remaining(part);
		const guint8 * d = gsf_input_read(part, len, nullptr);
		if (!d)
			break;
		mbuf->append(d, static_cast<UT_uint32>(len));
	}
	g_object_unref(part);
	if (!mbuf->getLength())
		return UT_ERROR;

	std::string partPath = mgr->getPartPath(szMediaRid);
	std::string mime = s_mimeForMediaPart(partPath);
	std::string dataID = "obj-media-";
	dataID += szMediaRid;

	if (!pDocument->createDataItem(dataID.c_str(), false, mbuf,
	                             mime, nullptr))
		return UT_ERROR;

	/* the blip keeps its own data item for the document; copy it into
	 * the embed's poster slot so the media manager renders it */
	if (poster && poster->getBuffer())
	{
		std::string snapID = "snapshot-png-";
		snapID += dataID;
		std::string snapMime = poster->getMimeType();
		if (snapMime.empty())
			snapMime = "image/png";
		pDocument->createDataItem(snapID.c_str(), false,
		                        poster->getBuffer(), snapMime, nullptr);
	}

	/* rebuild the object attrs: keep the picture's real props
	 * (height/width/title) but drop image attrs and our internal
	 * media bookkeeping */
	PP_PropertyVector props = getProperties();
	PP_PropertyVector keep;
	for (size_t i = 0; i + 1 < props.size(); i += 2)
	{
		const std::string & n = props[i];
		if (n == "media-rid" || n == "media-dataid" ||
			n.compare(0, 11, "altcontent-") == 0)
			continue;
		keep.push_back(props[i]);
		keep.push_back(props[i + 1]);
	}
	PP_addOrSetAttribute("embed-type", "media", keep);
	{
		const gchar * szKind = nullptr;
		if (getProperty("media-kind", szKind) != UT_OK || !szKind || !*szKind)
			szKind = "video";
		PP_addOrSetAttribute("media-kind", szKind, keep);
	}
	if (!partPath.empty())
	{
		const char * base = UT_basename(partPath.c_str());
		/* the OPC part name is document-controlled — ':'/';' would be
		 * re-parsed as prop separators when keep is serialized below
		 * (same scrub s_embedFileInDoc applies to user filenames) */
		std::string sBase(base ? base : "");
		for (auto & c : sBase)
			if (c == ';' || c == ':')
				c = ' ';
		if (!sBase.empty())
			PP_addOrSetAttribute("media-name", sBase, keep);
	}
	std::string pstr;
	for (size_t i = 0; i + 1 < keep.size(); i += 2)
	{
		pstr += keep[i];
		pstr += ":";
		pstr += keep[i + 1];
		pstr += ";";
	}
	if (!pstr.empty())
		pstr.resize(pstr.length() - 1);

	PP_PropertyVector atts;
	atts.push_back("dataid");
	atts.push_back(dataID);
	if (!pstr.empty())
	{
		atts.push_back("props");
		atts.push_back(pstr);
	}
	return pDocument->appendObject(PTO_Embed, atts) ? UT_OK : UT_ERROR;
}
