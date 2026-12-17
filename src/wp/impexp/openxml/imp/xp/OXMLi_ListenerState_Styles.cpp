/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; indent-tabs-mode: t -*- */
/* AbiSource
 *
 * Copyright (C) 2007 Philippe Milot <PhilMilot@gmail.com>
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

#include <cstring>

#include "ut_debugmsg.h"
#include "OXML_Document.h"
#include "OXML_Types.h"
#include "OXMLi_ListenerState_Styles.h"

/*!
 * Map the lowercase w:name values Word/LibreOffice write for builtin
 * styles ("heading 1", "list bullet", ...) onto Abinova's builtin style
 * names so imported paragraphs get the real builtin style instead of a
 * duplicate custom one. LibreOffice does the same kind of aliasing.
 */
static const gchar * _builtinStyleName(const gchar *name)
{
	static const struct { const gchar *docx; const gchar *builtin; } map[] = {
		{ "heading 1",          "Heading 1" },
		{ "heading 2",          "Heading 2" },
		{ "heading 3",          "Heading 3" },
		{ "heading 4",          "Heading 4" },
		{ "heading 5",          "Heading 5" },
		{ "heading 6",          "Heading 6" },
		{ "heading 7",          "Heading 7" },
		{ "heading 8",          "Heading 8" },
		{ "heading 9",          "Heading 9" },
		{ "normal",             "Normal" },
		{ "body text",          "Block Text" },
		{ "plain text",         "Plain Text" },
		{ "list bullet",        "Bullet List" },
		{ "list number",        "Numbered List" },
		{ "no list",            "None" },
		{ "toc heading",        "Contents Header" },
		{ "contents heading",   "Contents Header" },
		{ "footnote text",      "Footnote Text" },
		{ "endnote text",       "Endnote Text" },
		{ "footnote reference", "Footnote Reference" },
		{ "endnote reference",  "Endnote Reference" },
		{ nullptr, nullptr }
	};
	for (int i = 0; map[i].docx; i++) {
		if (!g_ascii_strcasecmp(name, map[i].docx)) {
			return map[i].builtin;
		}
	}
	return name;
}

OXMLi_ListenerState_Styles::OXMLi_ListenerState_Styles()
	: OXMLi_ListenerState(),
	m_pCurrentStyle(nullptr),
	m_szValZero(false)
{

}

OXMLi_ListenerState_Styles::~OXMLi_ListenerState_Styles()
{
}

void OXMLi_ListenerState_Styles::startElement (OXMLi_StartElementRequest * rqst)
{
	UT_return_if_fail( _error_if_fail(rqst != nullptr) );

	if (nameMatches(rqst->pName, NS_W_KEY, "docDefaults")) {
		m_pCurrentStyle = new OXML_Style("Normal", "Normal");
		m_pCurrentStyle->setAttribute(PT_TYPE_ATTRIBUTE_NAME, "P");
		m_pCurrentStyle->setAttribute(PT_FOLLOWEDBY_ATTRIBUTE_NAME, "Current Settings");

		rqst->handled = true;
	} else if (nameMatches(rqst->pName, NS_W_KEY, "rPr") || nameMatches(rqst->pName, NS_W_KEY, "pPr")) {
		//Push a dummy element onto the stack to collect the formatting for the current style.
		OXML_SharedElement dummy(new OXML_Element_Paragraph(""));
		rqst->stck->push(dummy);

		rqst->handled = true;

	} else if (nameMatches(rqst->pName, NS_W_KEY, "tblPr")) {
		//Push a dummy element onto the stack to collect the formatting for the current style.
		OXML_SharedElement dummy(new OXML_Element_Table(""));
		rqst->stck->push(dummy);
		//don't handle the request so that table listener state can adjust its internal state

	} else if (nameMatches(rqst->pName, NS_W_KEY, "trPr")) {
		//Push a dummy element onto the stack to collect the formatting for the current style.
		OXML_SharedElement dummy(new OXML_Element_Row("", nullptr));
		rqst->stck->push(dummy);
		//don't handle the request so that table listener state can adjust its internal state

	} else if (nameMatches(rqst->pName, NS_W_KEY, "tcPr")) {
		//Push a dummy element onto the stack to collect the formatting for the current style.
		OXML_SharedElement dummy(new OXML_Element_Cell("", nullptr, 0, 0, 0, 0));
		rqst->stck->push(dummy);
		//don't handle the request so that table listener state can adjust its internal state

	} else if (nameMatches(rqst->pName, NS_W_KEY, "style")) {
		const gchar * id = attrMatches(NS_W_KEY, "styleId", rqst->ppAtts);
		const gchar * type = attrMatches(NS_W_KEY, "type", rqst->ppAtts);
		UT_return_if_fail( _error_if_fail( id != nullptr ));
		if (!strcmp(id, "Normal")) id = "_Normal"; //Cannot interfere with document defaults
		m_pCurrentStyle = new OXML_Style(id, "");
		if(m_pCurrentStyle == nullptr)
		{
			UT_DEBUGMSG(("SERHAT: Cannot create an OXML_Style object with the given id!\n"));
			return;
		}

		if (!type || !*type) {
			// default to paragraph in the case of a missing/blank attribute
			// (as specified by the spec: 2.7.3.17)
			type = "P";
		}
		else if (!strcmp(type, "character")) {
			type = "C"; //Type is C for "character"
		} else {
			if (!strcmp(type, "table")) {
				/* a table style marked w:default supplies implicit
				 * formatting (notably w:tblCellMar) to tables that
				 * name no style; its presence decides whether margin-
				 * less tables keep Word's zero cell margins or take
				 * the style's, so record it for the import */
				const gchar * def = attrMatches(NS_W_KEY, "default", rqst->ppAtts);
				if (def && (!strcmp(def, "1") || !strcmp(def, "true") || !strcmp(def, "on"))) {
					OXML_Document * odoc = OXML_Document::getInstance();
					if (odoc)
						odoc->setAttribute("has-default-table-style", "1");
				}
			}
			type = "P"; //Type is P for "paragraph", "numbering", and "table"
		}
		m_pCurrentStyle->setAttribute(PT_TYPE_ATTRIBUTE_NAME, type);

		rqst->handled = true;
	} else if (	nameMatches(rqst->pName, NS_W_KEY, "name") ||
				nameMatches(rqst->pName, NS_W_KEY, "basedOn") ||
				nameMatches(rqst->pName, NS_W_KEY, "next")) {
		const gchar * val = attrMatches(NS_W_KEY, "val", rqst->ppAtts);
		UT_return_if_fail( _error_if_fail( m_pCurrentStyle != nullptr && val != nullptr ));
		if (!strcmp(val, "Normal")) val = "_Normal"; //Cannot interfere with document defaults

		if (nameMatches(rqst->pName, NS_W_KEY, "name")) {
			m_pCurrentStyle->setName(_builtinStyleName(val));
		} else if (nameMatches(rqst->pName, NS_W_KEY, "basedOn")) {
			//For now, we use the ID as reference, until all styles have been parsed
			m_pCurrentStyle->setAttribute(PT_BASEDON_ATTRIBUTE_NAME, val);
		} else if (nameMatches(rqst->pName, NS_W_KEY, "next")) {
			//For now, we use the ID as reference, until all styles have been parsed
			m_pCurrentStyle->setAttribute(PT_FOLLOWEDBY_ATTRIBUTE_NAME, val);
		}
		rqst->handled = true;
	} else if (nameMatches(rqst->pName, NS_W_KEY, "sz")) {
		const gchar * val = attrMatches(NS_W_KEY, "val", rqst->ppAtts);
		UT_return_if_fail( this->_error_if_fail(val != nullptr) );
		if(!strcmp(val, "0"))
		{
			m_szValZero = true;
			rqst->handled = true;
		}
	}
}

void OXMLi_ListenerState_Styles::endElement (OXMLi_EndElementRequest * rqst)
{
	UT_return_if_fail( _error_if_fail(rqst != nullptr) );

	if (nameMatches(rqst->pName, NS_W_KEY, "docDefaults") || nameMatches(rqst->pName, NS_W_KEY, "style")) {
		UT_return_if_fail(_error_if_fail(m_pCurrentStyle != nullptr));

		OXML_Document * doc = OXML_Document::getInstance();
		UT_return_if_fail( _error_if_fail(doc != nullptr) );
		OXML_SharedStyle styl(m_pCurrentStyle);
		doc->addStyle(styl);
		m_pCurrentStyle = nullptr;

		rqst->handled = true;
	} else if (nameMatches(rqst->pName, NS_W_KEY, "rPr") ||
			   nameMatches(rqst->pName, NS_W_KEY, "pPr") ||
			   nameMatches(rqst->pName, NS_W_KEY, "tblPr") ||
			   nameMatches(rqst->pName, NS_W_KEY, "trPr") ||
			   nameMatches(rqst->pName, NS_W_KEY, "tcPr")) {
		//Retrieve the formatting collected by the Common listener state.
		OXML_SharedElement dummy = OXMLi_elemTop(rqst->stck);
		PP_PropertyVector props = dummy->getProperties();
		if (!props.empty()) {
			//Pass the retrieved properties to a new style object
			UT_return_if_fail(_error_if_fail(UT_OK == m_pCurrentStyle->appendProperties(props)));
		}
		rqst->stck->pop();

		rqst->handled = !nameMatches(rqst->pName, NS_W_KEY, "tblPr") &&
						!nameMatches(rqst->pName, NS_W_KEY, "trPr") &&
						!nameMatches(rqst->pName, NS_W_KEY, "tcPr");
	} else if (nameMatches(rqst->pName, NS_W_KEY, "sz")) {
		if(m_szValZero)
		{
			rqst->handled = true;
		}
		m_szValZero = false;
	}
}

void OXMLi_ListenerState_Styles::charData (OXMLi_CharDataRequest * /*rqst*/)
{
	UT_ASSERT ( UT_SHOULD_NOT_HAPPEN );
}

