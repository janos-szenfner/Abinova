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

#ifndef ODE_TEXT_LISTENER_H_
#define ODE_TEXT_LISTENER_H_

// Internal includes
#include "../../common/xp/ODc_util.h"
#include "ODe_AbiDocListenerImpl.h"

// Abiword includes
#include "ut_string_class.h"

// External includes
#include <stdio.h>

// Internal classes
class ODe_AutomaticStyles;
class ODe_AuxiliaryData;
class ODe_ListenerAction;
class ODe_Styles;
class ODe_Style_List;

// Abinova classes
class PP_AttrProp;


/**
 * Writes basic stuff like paragraphs, inlined images, etc.
 */
class PD_Document;

class ODe_Text_Listener : public ODe_AbiDocListenerImpl {
public:

    ODe_Text_Listener(ODe_Styles& rStyles,
                      ODe_AutomaticStyles& rAutomatiStyles,
                      GsfOutput* pTextOutput,
                      ODe_AuxiliaryData& rAuxiliaryData,
                      UT_uint8 zIndex,
                      UT_uint8 spacesOffset,
                      PD_Document* pDocument = nullptr);

    ODe_Text_Listener(ODe_Styles& rStyles,
                      ODe_AutomaticStyles& rAutomatiStyles,
                      GsfOutput* pTextOutput,
                      ODe_AuxiliaryData& rAuxiliaryData,
                      UT_uint8 zIndex,
                      UT_uint8 spacesOffset,
                      const UT_UTF8String& rPendingMasterPageStyleName,
                      PD_Document* pDocument = nullptr);

    ~ODe_Text_Listener();

    // Listener methods

    virtual void openTable(const PP_AttrProp* pAP, ODe_ListenerAction& rAction) override;

    virtual void closeCell(ODe_ListenerAction& rAction) override;
    virtual void closeSection(ODe_ListenerAction& rAction) override;

    virtual void openBlock(const PP_AttrProp* pAP, ODe_ListenerAction& rAction) override;
    virtual void closeBlock() override;

    virtual void openSpan(const PP_AttrProp* pAP) override;
    virtual void closeSpan() override;

    virtual void openFrame(const PP_AttrProp* pAP, ODe_ListenerAction& rAction) override;
    virtual void closeFrame(ODe_ListenerAction& rAction) override;

    virtual void openField(const fd_Field* field, const UT_UTF8String& fieldType, const UT_UTF8String& fieldValue) override;
    virtual void closeField(const UT_UTF8String& fieldType) override;

    virtual void openFootnote(const PP_AttrProp* pAP, ODe_ListenerAction& rAction) override;
    virtual void closeFootnote(ODe_ListenerAction& rAction) override;

    virtual void openEndnote(const PP_AttrProp* pAP, ODe_ListenerAction& rAction) override;
    virtual void closeEndnote(ODe_ListenerAction& rAction) override;

    virtual void openAnnotation(const PP_AttrProp* pAP, const std::string& name, PD_Document* doc, ODe_ListenerAction& rAction) override;
    virtual void closeAnnotation(const std::string& name, ODe_ListenerAction& rAction) override;
    virtual void endAnnotation(const std::string& name) override;

    virtual void openTOC(const PP_AttrProp* pAP) override;
    virtual void closeTOC() override;

    virtual void openBookmark(const PP_AttrProp* pAP) override;
    virtual void closeBookmark(const PP_AttrProp* pAP) override;
    virtual void closeBookmark(UT_UTF8String &sBookmarkName) override;

    virtual void openHyperlink(const PP_AttrProp* pAP) override;
    virtual void closeHyperlink() override;

    virtual void openRDFAnchor(const PP_AttrProp* pAP) override;
    virtual void closeRDFAnchor(const PP_AttrProp* pAP) override;

    virtual void insertText(const UT_UTF8String& rText) override;

    virtual void insertLineBreak() override;
    virtual void insertColumnBreak() override;
    virtual void insertPageBreak() override;
    virtual void insertTabChar() override;

    virtual void insertInlinedImage(const gchar* pImageName,
                                    const PP_AttrProp* pAP) override;
    virtual void insertOdfChart(const gchar* pObjectPath,
                                const PP_AttrProp* pAP) override;

    virtual void insertChangeMark(const UT_UTF8String& rMarkup) override;
    virtual void setChangeCapture(GsfOutput* pStream) override;

    virtual void insertPositionedImage(const gchar* pImageName,
                                    const PP_AttrProp* pAP);
    void setOpenedODNote(bool b)
    { m_openedODNote = b;}
    void setIgnoreFirstTab(bool b)
    { m_bIgoreFirstTab = b;}
    void setAnnotationBody(bool b)
    { m_bAnnotationBody = b;}

private:
    void _initDefaultHeadingStyles();
    void _openODListItem(const PP_AttrProp* pAP);
    void _openODParagraph(const PP_AttrProp* pAP);
    void _closeODParagraph();
    void _closeODList();
    void _openParagraphDelayed();
    
    const PP_AttrProp* m_delayedAP;
    ODe_Style_List*    m_delayedListStyle;
    bool               m_delayedPendingMasterPageStyleChange;
    bool               m_delayedPageBreak;
    bool               m_delayedColumnBreak;
    std::string        m_delayedMasterPageStyleName;
    UT_uint32          m_delayedSpacesOffset;

    bool m_openedODParagraph;
    bool m_openedODSpan;
    bool m_isFirstCharOnParagraph;
    bool m_openedODTextboxFrame;
    bool m_openedODNote;
    bool m_bIgoreFirstTab;
    /* True when this listener was pushed to render an
     * office:annotation's body blocks — its paragraph state is then
     * independent of the host paragraph the annotation anchors in. */
    bool m_bAnnotationBody;

    // Content of the current paragraph.
    GsfOutput* m_pParagraphContent;

    /* While a deletion change-scope is open, paragraph content is
     * captured here instead of the live output so it can be stored as
     * the changed-region's <text:deletion> payload. */
    GsfOutput* m_pChangeCapture;
    GsfOutput* _contentSink() {
        return m_pChangeCapture ? m_pChangeCapture : m_pParagraphContent;
    }

    // The number of currently nested <text:list> tags
    // (meaning the current list level).
    UT_uint8 m_currentListLevel;
    ODe_Style_List* m_pCurrentListStyle;

    bool m_pendingColumnBreak;
    bool m_pendingPageBreak;
    PD_Document* m_pDocument = nullptr;
    bool m_bAfter;

    bool m_pendingMasterPageStyleChange;
    UT_UTF8String m_masterPageStyleName;

	ODe_Styles& m_rStyles;
    ODe_AutomaticStyles& m_rAutomatiStyles;
    GsfOutput* m_pTextOutput;
    ODe_AuxiliaryData& m_rAuxiliaryData;
    UT_uint8 m_zIndex;

    // The number of TOCs (Table of Confents) already added to the document.
    UT_sint32 m_iCurrentTOC;

    UT_UTF8String& appendAttribute( UT_UTF8String& ret, const char* key, const char* value );
};

#endif /*ODE_TEXT_LISTENER_H_*/
