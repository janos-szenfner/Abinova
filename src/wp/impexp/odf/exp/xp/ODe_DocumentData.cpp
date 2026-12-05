/* AbiSource
 * 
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
 
// Class definition include
#include "ODe_Common.h"
#include "ODe_DocumentData.h"
#include "ODe_AuxiliaryData.h"
#include "ODe_ListLevelStyle.h"
#include "ODe_Style_List.h"
#include "ODe_Style_MasterPage.h"
#include "ODe_Style_PageLayout.h"
#include "ODe_Style_Style.h"
#include "ut_misc.h"
#include "pd_Document.h"

#include <ctime>

/**
 * Constructor
 */
ODe_DocumentData::ODe_DocumentData(PD_Document* pAbiDoc) :
    m_styles(pAbiDoc),
    m_pOfficeTextTemp(nullptr),
    m_pAbiDoc(pAbiDoc)
{
}


/**
 * Destructor
 */
ODe_DocumentData::~ODe_DocumentData() {
    for (auto& kv : m_masterStyles) {
        delete kv.second;
    }

    if (m_pOfficeTextTemp != nullptr) {
        ODe_gsf_output_close(m_pOfficeTextTemp);
    }
}


/**
 * Do all necessary work before starting to listen the Abinova document.
 */
bool ODe_DocumentData::doPreListeningWork() {
    bool ok;
    
    ok = m_styles.fetchRegularStyleStyles();
    if (!ok) {
        return false;
    }


    /////
    // Creates a <style:page-layout> from the info that goes on the <pagesize>
    // tag of abw files.
    ODe_Style_PageLayout* pPageLayout;
    
    pPageLayout = new ODe_Style_PageLayout();
    pPageLayout->setName("Standard");
    
    m_stylesAutoStyles.addPageLayout(pPageLayout);

    pPageLayout->fetchAttributesFromAbiDoc(m_pAbiDoc);
    
    
    
    // Create the "Standard" master page style
    ODe_Style_MasterPage* pMPStyle;
    pMPStyle = new ODe_Style_MasterPage("Standard", "Standard");
    m_masterStyles.emplace("Standard", pMPStyle);
    
    
    m_pOfficeTextTemp = gsf_output_memory_new();
    if (m_pOfficeTextTemp == nullptr) {
        return false;
    }
    
    // If we've reached this point, everything is fine.
    return true;
}


/**
 * Do all necessary work after having read the Abinova document.
 */
bool ODe_DocumentData::doPostListeningWork() {
    UT_uint32 i, j, count, count2;
    
    ////
    // Build the <office:font-face-decls> element for the Styles XML file.

    auto pStylesVector = m_stylesAutoStyles.getParagraphStyles();
    count = static_cast<UT_uint32>(pStylesVector->size());
    for (i=0; i<count; i++) {
        m_stylesXMLFontDecls.addFont( (*pStylesVector)[i]->getFontName() );
    }

    pStylesVector = m_stylesAutoStyles.getTextStyles();
    count = static_cast<UT_uint32>(pStylesVector->size());
    for (i=0; i<count; i++) {
        m_stylesXMLFontDecls.addFont( (*pStylesVector)[i]->getFontName() );
    }

    pStylesVector = m_styles.getParagraphStylesEnumeration();
    count = static_cast<UT_uint32>(pStylesVector->size());
    for (i=0; i<count; i++) {
        m_stylesXMLFontDecls.addFont( (*pStylesVector)[i]->getFontName() );
    }

    pStylesVector = m_styles.getTextStylesEnumeration();
    count = static_cast<UT_uint32>(pStylesVector->size());
    for (i=0; i<count; i++) {
        m_stylesXMLFontDecls.addFont( (*pStylesVector)[i]->getFontName() );
    }

    ////
    // Build the <office:font-face-decls> element for the Content XML file.

    pStylesVector = m_contentAutoStyles.getParagraphStyles();
    count = static_cast<UT_uint32>(pStylesVector->size());
    for (i=0; i<count; i++) {
        m_stylesXMLFontDecls.addFont( (*pStylesVector)[i]->getFontName() );
    }

    pStylesVector = m_contentAutoStyles.getTextStyles();
    count = static_cast<UT_uint32>(pStylesVector->size());
    for (i=0; i<count; i++) {
        m_contentXMLFontDecls.addFont( (*pStylesVector)[i]->getFontName() );
    }

    auto pListStyles = m_contentAutoStyles.getListStyles();
    count = static_cast<UT_uint32>(pListStyles->size());
    for (i=0; i<count; i++) {
        auto pListLevelStyles = (*pListStyles)[i]->getListLevelStyles();
        count2 = static_cast<UT_uint32>(pListLevelStyles->size());
        for (j=0; j<count2; j++) {
            m_contentXMLFontDecls.addFont((*pListLevelStyles)[j]->getFontName());
        }
    }

    ////
    // Build/expand the <style:default-style> paragraph elements for the Styles
    // XML file based on the existence of Abinova's default-tab-interval 
    // property in any of the automatic or normal styles.
    // 
    pStylesVector = m_contentAutoStyles.getParagraphStyles();
    count = static_cast<UT_uint32>(pStylesVector->size());
    for (i=0; i<count; i++) {
        handleDefaultTabInterval((*pStylesVector)[i]);
    }

    pStylesVector = m_stylesAutoStyles.getTextStyles();
    count = static_cast<UT_uint32>(pStylesVector->size());
    for (i=0; i<count; i++) {
        handleDefaultTabInterval((*pStylesVector)[i]);
    }

    pStylesVector = m_styles.getParagraphStylesEnumeration();
    count = static_cast<UT_uint32>(pStylesVector->size());
    for (i=0; i<count; i++) {
        handleDefaultTabInterval((*pStylesVector)[i]);
    }

    return true;
}


/**
 * 
 */
void ODe_DocumentData::handleDefaultTabInterval(ODe_Style_Style* pStyle) {
    UT_return_if_fail(pStyle);
    
    UT_UTF8String defaultTabInterval = pStyle->getDefaultTabInterval();
    if (defaultTabInterval.empty())
        return;

    // remove the default tab interval property from the style
    pStyle->setDefaultTabInterval("");

    // ... and create a default style to hold the default tab interval property
    ODe_Style_Style* pDefaultStyle = m_styles.getDefaultStyles().getStyle("paragraph");
    if (!pDefaultStyle) {
        pDefaultStyle = new ODe_Style_Style();
        pDefaultStyle->setFamily("paragraph");
        pDefaultStyle->makeDefaultStyle();
        m_styles.getDefaultStyles().storeStyle("paragraph", pDefaultStyle);
    }
    // NOTE: if a paragraph default style already exists with a default tab interval
    // property set, then we'll just overwrite it. This can happen because Abinova 
    // supports such a property on every paragraph and paragraph style, but ODT only 
    // supports one on the default paragraph style.
    pDefaultStyle->setDefaultTabInterval(defaultTabInterval);
}


/**
 * 
 */
bool ODe_DocumentData::writeStylesXML(GsfOutfile* pOdt) const {
    GsfOutput* pStylesStream;
    bool ok;
    
    pStylesStream = gsf_outfile_new_child (pOdt, "styles.xml", FALSE);
    
    const char * const preamble [] = {
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n",
    "\n",
    "<office:document-styles"
    " xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
    " xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\""
    " xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\""
    " xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\""
    " xmlns:draw=\"urn:oasis:names:tc:opendocument:xmlns:drawing:1.0\""
    " xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\""
    " xmlns:xlink=\"http://www.w3.org/1999/xlink\""
    " xmlns:dc=\"http://purl.org/dc/elements/1.1/\""
    " xmlns:meta=\"urn:oasis:names:tc:opendocument:xmlns:meta:1.0\""
    " xmlns:number=\"urn:oasis:names:tc:opendocument:xmlns:datastyle:1.0\""
    " xmlns:svg=\"urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0\""
    " xmlns:chart=\"urn:oasis:names:tc:opendocument:xmlns:chart:1.0\""
    " xmlns:dr3d=\"urn:oasis:names:tc:opendocument:xmlns:dr3d:1.0\""
    " xmlns:math=\"http://www.w3.org/1998/Math/MathML\""
    " xmlns:form=\"urn:oasis:names:tc:opendocument:xmlns:form:1.0\""
    " xmlns:script=\"urn:oasis:names:tc:opendocument:xmlns:script:1.0\""
    " xmlns:ooo=\"http://openoffice.org/2004/office\""
    " xmlns:ooow=\"http://openoffice.org/2004/writer\""
    " xmlns:oooc=\"http://openoffice.org/2004/calc\""
    " xmlns:dom=\"http://www.w3.org/2001/xml-events\""
    " office:version=\"1.4\">\n"};
    
    ODe_writeToStream(pStylesStream, preamble, G_N_ELEMENTS(preamble));
    
    m_stylesXMLFontDecls.write(pStylesStream);
    
    m_styles.write(pStylesStream);
    m_stylesAutoStyles.write(pStylesStream);
    
    ODe_writeUTF8String(pStylesStream, " <office:master-styles>\n");

    for (const auto& kv : m_masterStyles) {
        ok = kv.second->write(pStylesStream);

        if (!ok) {
            return false;
        }
    }
    
    ODe_writeUTF8String(pStylesStream, " </office:master-styles>\n");
    
    ODe_writeUTF8String(pStylesStream, "</office:document-styles>");
    
    ODe_gsf_output_close(pStylesStream);
    
    return true;
}


/**
 * 
 */
/* <office:change-info> shared by every region type: dc:creator /
 * dc:date come from the revision's AD_Revision record and are
 * omitted when unknown. */
static void _writeChangeInfo(GsfOutput* pStream, PD_Document* pDoc,
                             UT_uint32 revId) {
    UT_UTF8String output = "<office:change-info>";

    if (pDoc) {
        UT_sint32 idx = pDoc->getRevisionIndxFromId(revId);
        if (idx >= 0) {
            const AD_Revision& rev = pDoc->getRevisions()[idx];

            if (!rev.getAuthor().empty()) {
                output += "<dc:creator>";
                output += UT_UTF8String(rev.getAuthor().c_str()).escapeXML();
                output += "</dc:creator>";
            }

            time_t tStart = rev.getStartTime();
            if (tStart > 0) {
                struct tm tmv;
                char buf[32];
#ifdef _WIN32
                // no gmtime_r on mingw; gmtime_s has swapped args
                if (gmtime_s(&tmv, &tStart) == 0 &&
#else
                if (gmtime_r(&tStart, &tmv) &&
#endif
                    strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%S", &tmv)) {
                    output += "<dc:date>";
                    output += buf;
                    output += "</dc:date>";
                }
            }
        }
    }

    output += "</office:change-info>";
    ODe_writeUTF8String(pStream, output);
}


bool ODe_DocumentData::writeContentXML(GsfOutfile* pOdt,
                                       const ODe_AuxiliaryData& rAuxData) {
    GsfOutput* pContentStream;
    
    pContentStream = gsf_outfile_new_child (pOdt, "content.xml", FALSE);
    
    const char * const preamble [] = {
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n",
    "\n",
    "<office:document-content"
    " xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\""
    " xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\""
    " xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\""
    " xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\""
    " xmlns:draw=\"urn:oasis:names:tc:opendocument:xmlns:drawing:1.0\""
    " xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\""
    " xmlns:xlink=\"http://www.w3.org/1999/xlink\""
    " xmlns:dc=\"http://purl.org/dc/elements/1.1/\""
    " xmlns:meta=\"urn:oasis:names:tc:opendocument:xmlns:meta:1.0\""
    " xmlns:number=\"urn:oasis:names:tc:opendocument:xmlns:datastyle:1.0\""
    " xmlns:svg=\"urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0\""
    " xmlns:chart=\"urn:oasis:names:tc:opendocument:xmlns:chart:1.0\""
    " xmlns:dr3d=\"urn:oasis:names:tc:opendocument:xmlns:dr3d:1.0\""
    " xmlns:math=\"http://www.w3.org/1998/Math/MathML\""
    " xmlns:form=\"urn:oasis:names:tc:opendocument:xmlns:form:1.0\""
    " xmlns:script=\"urn:oasis:names:tc:opendocument:xmlns:script:1.0\""
    " xmlns:ooo=\"http://openoffice.org/2004/office\""
    " xmlns:ooow=\"http://openoffice.org/2004/writer\""
    " xmlns:oooc=\"http://openoffice.org/2004/calc\""
    " xmlns:dom=\"http://www.w3.org/2001/xml-events\""
    " xmlns:xforms=\"http://www.w3.org/2002/xforms\""
    " xmlns:xsd=\"http://www.w3.org/2001/XMLSchema\""
    " xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\""
    " office:version=\"1.4\">\n"};
    
    ODe_writeToStream(pContentStream, preamble, G_N_ELEMENTS(preamble));
    
    m_contentXMLFontDecls.write(pContentStream);
    
    m_contentAutoStyles.write(pContentStream);
    
    ODe_writeUTF8String(pContentStream, " <office:body>\n"
                                        "  <office:text>\n");

    // <text:tracked-changes> must precede the body content it marks.
    if (!rAuxData.m_changeRegions.empty()) {
        bool bTrack = m_pAbiDoc && m_pAbiDoc->isMarkRevisions();
        if (!bTrack && m_pAbiDoc && m_pAbiDoc->getAttrProp()) {
            /* odt -> odt round-trip: the flag survives as the
             * "document-track-changes" doc property. */
            const gchar* pValue = nullptr;
            if (m_pAbiDoc->getAttrProp()->getProperty(
                        "document-track-changes", pValue) && pValue)
                bTrack = !strcmp(pValue, "1") || !strcmp(pValue, "true") ||
                         !strcmp(pValue, "on");
        }

        ODe_writeUTF8String(pContentStream,
            UT_UTF8String_sprintf(
                "  <text:tracked-changes text:track-changes=\"%s\">\n",
                bTrack ? "true" : "false"));

        for (const ODe_ChangeRegion& region : rAuxData.m_changeRegions) {
            UT_UTF8String output;
            UT_UTF8String_sprintf(output,
                "   <text:changed-region text:id=\"%s\">\n",
                region.id.utf8_str());
            ODe_writeUTF8String(pContentStream, output);

            switch (region.type) {
            case ODe_ChangeRegion::Type_Deletion:
                ODe_writeUTF8String(pContentStream,
                                    "    <text:deletion>");
                _writeChangeInfo(pContentStream, m_pAbiDoc, region.revId);
                if (region.payload.empty())
                    ODe_writeUTF8String(pContentStream, "<text:p/>");
                else {
                    ODe_writeUTF8String(pContentStream, "<text:p>");
                    ODe_writeUTF8String(pContentStream, region.payload);
                    ODe_writeUTF8String(pContentStream, "</text:p>");
                }
                ODe_writeUTF8String(pContentStream,
                                    "</text:deletion>\n");
                break;
            case ODe_ChangeRegion::Type_Insertion:
                ODe_writeUTF8String(pContentStream,
                                    "    <text:insertion>");
                _writeChangeInfo(pContentStream, m_pAbiDoc, region.revId);
                ODe_writeUTF8String(pContentStream,
                                    "</text:insertion>\n");
                break;
            case ODe_ChangeRegion::Type_FormatChange:
                ODe_writeUTF8String(pContentStream,
                                    "    <text:format-change>");
                _writeChangeInfo(pContentStream, m_pAbiDoc, region.revId);
                ODe_writeUTF8String(pContentStream,
                                    "</text:format-change>\n");
                break;
            }

            ODe_writeUTF8String(pContentStream,
                                "   </text:changed-region>\n");
        }

        ODe_writeUTF8String(pContentStream,
                            "  </text:tracked-changes>\n");
    }

    ODe_gsf_output_write(pContentStream, gsf_output_size (m_pOfficeTextTemp),
			 gsf_output_memory_get_bytes (GSF_OUTPUT_MEMORY (m_pOfficeTextTemp)));
    
    ODe_gsf_output_close (m_pOfficeTextTemp);
    m_pOfficeTextTemp = nullptr;
    
    ODe_writeUTF8String(pContentStream,
        "  </office:text>\n"
        " </office:body>\n"
        "</office:document-content>");
        
    ODe_gsf_output_close(pContentStream);
    
    return true;
}
