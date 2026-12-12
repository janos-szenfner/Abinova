/* AbiSource
 * 
 * Copyright (C) 2002 Dom Lachowicz <cinamod@hotmail.com>
 * Copyright (C) 2004 Robert Staudinger <robsta@stereolyzer.net>
 * Copyright (C) 2009 Hubert Figuiere
 * Copyright (C) 2005 INdT
 * Copyright (C) 2025-2026 Abinova contributors
 * Author: Daniel d'Andrada T. de Carvalho <daniel.carvalho@indt.org.br>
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
 
 
// Abiword includes
#include "ut_bytebuf.h"
#include "ut_path.h"
#include "pd_Document.h"

// Class definition include
#include "ODe_PicturesWriter.h"

// Internal includes
#include "ODe_Common.h"
#include "ut_xml.h"
#include "gr_Chart.h"

#include <libxml/parser.h>
#include <libxml/tree.h>

#include <algorithm>
#include <map>
#include <set>
#include <utility>
#include <cstring>



namespace {

struct OdfChartPackage
{
	std::string base;
	std::string objectPath; // canonical, no trailing slash
	std::vector<std::pair<std::string, std::string>> parts;
};

std::string xml_prop(xmlNode* n, const char* name)
{
	if (!n)
		return "";
	xmlChar* v = xmlGetProp(n, reinterpret_cast<const xmlChar*>(name));
	if (!v)
		return "";
	std::string out(reinterpret_cast<const char*>(v));
	xmlFree(v);
	return out;
}

bool valid_relative_path(const std::string& path, bool directory)
{
	if (path.empty() || path[0] == '/' || path.find('\\') != std::string::npos ||
		path.find_first_of("\"'<&") != std::string::npos)
		return false;
	size_t pos = 0;
	while (pos <= path.size())
	{
		size_t slash = path.find('/', pos);
		std::string seg = slash == std::string::npos
			? path.substr(pos) : path.substr(pos, slash - pos);
		bool last = slash == std::string::npos;
		if (seg.empty() || seg == "." || seg == "..")
		{
			if (!(directory && last && seg.empty()))
				return false;
		}
		if (last)
			break;
		pos = slash + 1;
	}
	return true;
}

std::string canonical_object_path(std::string path)
{
	while (path.compare(0, 2, "./") == 0)
		path.erase(0, 2);
	while (!path.empty() && path.back() == '/')
		path.pop_back();
	return valid_relative_path(path, true) ? path : "";
}

bool parse_chart_package(PD_Document* pDoc, const std::string& name,
						 const UT_ConstByteBufPtr& buf, OdfChartPackage& out)
{
	static const std::string prefix("chartpkg-obj-chart-");
	if (name.compare(0, prefix.size(), prefix) != 0 || !buf || !buf->getLength())
		return false;
	UT_XML_UntrustedParseScope untrusted;
	xmlDoc* doc = xmlReadMemory(reinterpret_cast<const char*>(buf->getPointer(0)),
		static_cast<int>(buf->getLength()), "chartpkg.xml", nullptr,
		XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING);
	if (!doc)
		return false;
	xmlNode* root = xmlDocGetRootElement(doc);
	bool ok = root && xml_prop(root, "format") == "odf";
	if (ok)
	{
		out.base = "obj-chart-" + name.substr(prefix.size());
		out.objectPath = canonical_object_path(xml_prop(root, "object-path"));
		ok = !out.objectPath.empty();
	}
	if (ok)
	{
		for (xmlNode* c = root->children; c; c = c->next)
		{
			if (!c || c->type != XML_ELEMENT_NODE ||
				strcmp(reinterpret_cast<const char*>(c->name), "part"))
				continue;
			std::string path = xml_prop(c, "path");
			std::string dataid = xml_prop(c, "dataid");
			if (!path.empty() && !dataid.empty() &&
				valid_relative_path(path, false))
				out.parts.push_back({path, dataid});
		}
	}
	xmlFreeDoc(doc);
	(void)pDoc;
	return ok;
}

std::vector<OdfChartPackage> collect_chart_packages(PD_Document* pDoc)
{
	std::vector<OdfChartPackage> out;
	const char* szName = nullptr;
	std::string mimeType;
	UT_ConstByteBufPtr buf;
	for (UT_uint32 k = 0;
		 pDoc->enumDataItems(k, nullptr, &szName, buf, &mimeType); ++k)
	{
		OdfChartPackage pkg;
		if (parse_chart_package(pDoc, szName, buf, pkg))
			out.push_back(pkg);
	}
	return out;
}

/*! A non-ODF chart payload (DrawingML chart XML, native or
 *  DOCX-imported) converts to an ODF chart subdocument at export: the
 *  model parses out of the payload and re-serializes through
 *  GR_Chart::serializeODF. The object path derives from the dataid
 *  exactly like the inline fallback in the content listener, so both
 *  sides agree without coordination. Returns an empty string when the
 *  payload is missing or does not convert. */
std::string convert_chart_payload(const UT_ConstByteBufPtr& buf)
{
	if (!buf || !buf->getLength())
		return "";
	GR_Chart chart;
	if (!chart.parse(reinterpret_cast<const char*>(buf->getPointer(0)),
					 buf->getLength()))
		return "";
	return chart.serializeODF();
}

bool chart_payload_mime(const std::string& mimeType)
{
	return mimeType.find("drawingml.chart") != std::string::npos;
}

std::string converted_object_path(const char* szName)
{
	if (!szName || !*szName)
		return "";
	return std::string("Object_") + UT_sanitizeFileName(szName);
}

std::vector<std::pair<std::string, std::string>>
collect_converted_charts(PD_Document* pDoc)
{
	/* dataid -> ODF content.xml for every convertible non-ODF chart
	 * payload in the document */
	std::vector<std::pair<std::string, std::string>> out;
	const char* szName = nullptr;
	std::string mimeType;
	UT_ConstByteBufPtr buf;
	for (UT_uint32 k = 0;
		 pDoc->enumDataItems(k, nullptr, &szName, buf, &mimeType); ++k)
	{
		if (!chart_payload_mime(mimeType))
			continue;
		std::string xml = convert_chart_payload(buf);
		if (!xml.empty())
			out.push_back({szName, xml});
	}
	return out;
}

GsfOutput* chart_directory(GsfOutfile* root,
						   std::map<std::string, GsfOutput*>& dirs,
						   const std::string& dirPath)
{
	if (dirPath.empty())
		return GSF_OUTPUT(root);
	auto existing = dirs.find(dirPath);
	if (existing != dirs.end())
		return existing->second;

	GsfOutput* parent = GSF_OUTPUT(root);
	std::string current;
	size_t pos = 0;
	while (pos < dirPath.size())
	{
		size_t slash = dirPath.find('/', pos);
		std::string seg = slash == std::string::npos
			? dirPath.substr(pos) : dirPath.substr(pos, slash - pos);
		if (seg.empty())
			break;
		if (!current.empty())
			current += "/";
		current += seg;
		auto it = dirs.find(current);
		if (it != dirs.end())
		{
			parent = it->second;
		}
		else
		{
			GsfOutput* child = gsf_outfile_new_child(
				GSF_OUTFILE(parent), seg.c_str(), TRUE);
			if (!child)
				return nullptr;
			dirs[current] = child;
			parent = child;
		}
		if (slash == std::string::npos)
			break;
		pos = slash + 1;
	}
	return parent;
}

bool write_chart_file(GsfOutfile* root,
					  std::map<std::string, GsfOutput*>& dirs,
					  const std::string& objectPath,
					  const std::string& relPath,
					  const UT_ConstByteBufPtr& buf)
{
	if (!buf || !valid_relative_path(relPath, false))
		return false;
	std::string dir = objectPath;
	std::string leaf = relPath;
	const size_t slash = relPath.find_last_of('/');
	if (slash != std::string::npos)
	{
		dir += "/" + relPath.substr(0, slash);
		leaf = relPath.substr(slash + 1);
	}
	GsfOutput* parent = chart_directory(root, dirs, dir);
	if (!parent)
		return false;
	GsfOutput* out = gsf_outfile_new_child(GSF_OUTFILE(parent),
										 leaf.c_str(), FALSE);
	if (!out)
		return false;
	bool ok = gsf_output_write(out, buf->getLength(), buf->getPointer(0));
	ODe_gsf_output_close(out);
	return ok;
}

void close_chart_directories(std::map<std::string, GsfOutput*>& dirs)
{
	std::vector<std::pair<size_t, GsfOutput*>> ordered;
	for (const auto& item : dirs)
		ordered.push_back({std::count(item.first.begin(), item.first.end(), '/'),
						   item.second});
	std::sort(ordered.begin(), ordered.end(),
			  [](const auto& a, const auto& b) { return a.first > b.first; });
	for (const auto& item : ordered)
		ODe_gsf_output_close(item.second);
	dirs.clear();
}

bool write_odf_chart_objects(PD_Document* pDoc, GsfOutfile* pODT)
{
	bool ok = true;
	std::set<std::string> written;
	for (const OdfChartPackage& pkg : collect_chart_packages(pDoc))
	{
		UT_ConstByteBufPtr content;
		if (!pDoc->getDataItemDataByName(pkg.base.c_str(), content,
									 nullptr, nullptr) || !content)
			continue;
		std::map<std::string, GsfOutput*> dirs;
		if (written.insert(pkg.objectPath + "/content.xml").second)
			ok = write_chart_file(pODT, dirs, pkg.objectPath, "content.xml",
								  content) && ok;
		for (const auto& part : pkg.parts)
		{
			if (part.first == "content.xml")
				continue;
			UT_ConstByteBufPtr bytes;
			if (!pDoc->getDataItemDataByName(part.second.c_str(), bytes,
										 nullptr, nullptr) || !bytes)
				continue;
			if (written.insert(pkg.objectPath + "/" + part.first).second)
				ok = write_chart_file(pODT, dirs, pkg.objectPath,
									  part.first, bytes) && ok;
		}
		close_chart_directories(dirs);
	}

	/* non-ODF chart payloads (native or DOCX-imported DrawingML)
	 * convert to synthesized ODF chart subdocuments */
	for (const auto& conv : collect_converted_charts(pDoc))
	{
		std::string objectPath = converted_object_path(conv.first.c_str());
		if (objectPath.empty())
			continue;
		if (!written.insert(objectPath + "/content.xml").second)
			continue;
		UT_ByteBufPtr content(new UT_ByteBuf);
		content->append(reinterpret_cast<const UT_Byte*>(conv.second.c_str()),
						static_cast<UT_uint32>(conv.second.size()));
		std::map<std::string, GsfOutput*> dirs;
		ok = write_chart_file(pODT, dirs, objectPath, "content.xml",
							  UT_ConstByteBufPtr(content)) && ok;
		close_chart_directories(dirs);
	}
	return ok;
}

std::string chart_part_mime(const std::string& path)
{
	const size_t dot = path.find_last_of('.');
	const std::string ext = dot == std::string::npos ? "" : path.substr(dot);
	if (ext == ".xml") return "text/xml";
	if (ext == ".png") return "image/png";
	if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
	if (ext == ".svg") return "image/svg+xml";
	return "application/octet-stream";
}

bool chart_internal_item(const char* name, const std::string& mimeType)
{
	if (!name)
		return false;
	static const char* prefixes[] = {
		"chartpkg-obj-chart-",
		"chartsub-obj-chart-",
		"chartrels-obj-chart-",
		/* import-time scalable posters are layout artifacts, not package parts */
		"snapshot-svg-obj-chart-",
		"snapshot-png-obj-chart-"
	};
	for (const char* prefix : prefixes)
		if (!strncmp(name, prefix, strlen(prefix)))
			return true;
	return !strncmp(name, "obj-chart-", 10) &&
		mimeType.find("chart") != std::string::npos;
}

} // namespace

bool ODe_PicturesWriter::isOdfChartInternalItem(const char* name,
												 const std::string& mimeType)
{
	return chart_internal_item(name, mimeType);
}

std::vector<std::string> ODe_PicturesWriter::odfChartObjectPaths(PD_Document* pDoc)
{
	std::vector<std::string> out;
	for (const OdfChartPackage& pkg : collect_chart_packages(pDoc))
		out.push_back(pkg.objectPath + "/");
	for (const auto& conv : collect_converted_charts(pDoc))
	{
		std::string objectPath = converted_object_path(conv.first.c_str());
		if (!objectPath.empty())
			out.push_back(objectPath + "/");
	}
	return out;
}

std::vector<std::pair<std::string, std::string>>
ODe_PicturesWriter::odfChartObjectFiles(PD_Document* pDoc)
{
	std::vector<std::pair<std::string, std::string>> out;
	for (const OdfChartPackage& pkg : collect_chart_packages(pDoc))
	{
		out.push_back({pkg.objectPath + "/content.xml", "text/xml"});
		for (const auto& part : pkg.parts)
			if (part.first != "content.xml")
				out.push_back({pkg.objectPath + "/" + part.first,
							   chart_part_mime(part.first)});
	}
	for (const auto& conv : collect_converted_charts(pDoc))
	{
		std::string objectPath = converted_object_path(conv.first.c_str());
		if (!objectPath.empty())
			out.push_back({objectPath + "/content.xml", "text/xml"});
	}
	return out;
}

/**
 * Writes all pictures inside the Pictures subdirectory.
 */
bool ODe_PicturesWriter::writePictures(PD_Document* pDoc, GsfOutfile* pODT) 
{
    if (!write_odf_chart_objects(pDoc, pODT))
        return false;

    const char * szName;
    std::string mimeType;
	std::string extension;
	std::string fullName;
    UT_ConstByteBufPtr pByteBuf;
    GsfOutput* pImg;
    GsfOutput* pPicsDir = nullptr;
    
    for (UT_uint32 k=0;
         (pDoc->enumDataItems(k,
                              nullptr,
                              &szName,
                              pByteBuf,
                              &mimeType));
         k++) {
            		
        // Chart payloads/manifests are object-package internals, not
        // Pictures. We must also avoid saving RDF data as image.
        if (!mimeType.empty() && mimeType != "application/rdf+xml" &&
            mimeType != "application/vnd.abinova.chartpkg+xml" &&
            mimeType != "application/vnd.abinova.odfchart+xml" &&
            !chart_internal_item(szName, mimeType)) {
            if (pPicsDir == nullptr) {
                // create Pictures directory
                pPicsDir = gsf_outfile_new_child(pODT, "Pictures", TRUE);
                if (pPicsDir == nullptr)
                    return false;
            }
			pDoc->getDataItemFileExtension(szName, extension, true);
			// szName is a document-controlled data-item id - sanitize
			// so it stays a flat name inside the Pictures/ zip dir
			fullName = UT_sanitizeFileName(szName) + extension;
            pImg = gsf_outfile_new_child(GSF_OUTFILE(pPicsDir),
                                         fullName.c_str(), FALSE);
            if (pImg == nullptr)
                continue;

            ODe_gsf_output_write(pImg, pByteBuf->getLength(),
                                pByteBuf->getPointer(0));

            ODe_gsf_output_close(pImg);
        }
    }

    if (pPicsDir != nullptr) {
        ODe_gsf_output_close(pPicsDir);
    }

    return true;
}
