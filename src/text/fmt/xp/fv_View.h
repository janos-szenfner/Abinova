/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; indent-tabs-mode: t -*- */
/* Abinova
 * Copyright (C) 1998-2000 AbiSource, Inc.
 * Copyright (c) 2001,2002 Tomas Frydrych
 * Copyright (C) 2016-2022 Hubert Figuière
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

#pragma once

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <memory>
#include <set>
#include <string>
#include <optional>
#include <queue>
#include <vector>

#include "xap_Features.h"
#include "xap_Prefs.h"
#include "ut_types.h"
#include "ut_findpattern.h"
#include "xav_View.h"
#include "pt_Types.h"
#include "pl_Listener.h"
#include "pp_Property.h"
#include "fp_types.h"
#include "fl_PartOfBlock.h"
#ifdef ENABLE_SPELL
#include "fl_Squiggles.h"
#endif
#include "ev_EditBits.h"

// have to include these as they are instantiated in the FV_View
// class definition
#include "fv_FrameEdit.h"
#include "fv_Selection.h"
#include "fv_InlineImage.h"

#include "fv_UnixVisualDrag.h"
#include "fv_UnixFrameEdit.h"
#include "fv_UnixInlineImage.h"
#include "fv_UnixSelectionHandles.h"
#include "fv_UnixPasteTag.h"
#include "fv_SelectionHandles.h"
#include "fv_AutoScroll.h"

#define AUTO_SCROLL_MSECS	100
#define STD_DOUBLE_BUFFERING_FOR_THIS_FUNCTION FV_ViewDoubleBuffering dblBuffObj(this, true, true); dblBuffObj.beginDoubleBuffering();

class FL_DocLayout;
class FV_Caret_Listener;

class fl_DocSectionLayout;
class fl_HdrFtrSectionLayout;
class fl_DocListener;
class fl_BlockLayout;
class fl_EndnoteLayout;
class fl_TOCLayout;

class fp_PageSize;
class fp_Page;
class fp_Run;
class fp_FieldRun;
class fp_HyperlinkRun;
class fp_CellContainer;

class FG_Graphic;

class pf_Frag_Strux;
class pf_Frag_Object;
class PD_Document;
class PP_AttrProp;
class PP_RevisionAttr;

class GR_Graphics;
class FV_ViewDoubleBuffering;
struct dg_DrawArgs;

class UT_Worker;
class UT_Timer;

class AP_TopRulerInfo;
class AP_LeftRulerInfo;
class AP_TopRuler;
class AP_LeftRuler;

class AP_Dialog_Annotation;
class AP_Dialog_SplitCells;

class XAP_App;

class SpellChecker;

class CellLine;

enum AP_CellSplitType: uint8_t
{
	hori_left,
	hori_mid,
	hori_right,
	vert_above,
	vert_mid,
	vert_below
};


enum AP_JumpTarget: uint8_t
{
	AP_JUMPTARGET_PAGE, 			// beginning of page
	AP_JUMPTARGET_LINE,
	AP_JUMPTARGET_BOOKMARK,
//	AP_JUMPTARGET_PICTURE, TODO
    AP_JUMPTARGET_XMLID,
    AP_JUMPTARGET_ANNOTATION
};

struct fv_ChangeState
{
	fv_ChangeState();
	~fv_ChangeState();

	bool				bUndo;
	bool				bRedo;
	bool				bDirty;
	bool				bSelection;
	UT_uint32			iColumn;
	fl_CellLayout *     pCellLayout;
	PP_PropertyVector	propsChar;
	PP_PropertyVector	propsBlock;
	PP_PropertyVector	propsSection;
};

struct FV_DocCount
{
	UT_uint32 word;
	UT_uint32 para;
	UT_uint32 ch_no;
	UT_uint32 ch_sp;
	UT_uint32 line;
	UT_uint32 page;
       // sometimes people want to have a word count without footnotes/endnotes included
	UT_uint32 words_no_notes;
};

// One entry of a generated references section (index, table of
// authorities, bibliography). Page numbers are inserted as live
// page_ref fields onto the listed bookmarks.
struct FV_RefEntry
{
	UT_UTF8String               sText;
	std::vector<std::string>    bookmarks;
	// literal page strings ("5–7" from a page-range bookmark),
	// written as text rather than a live field
	std::vector<UT_UTF8String>  literalPages;
	// "See …" cross-references (index entries marked with a
	// crossReference): rendered after the page numbers
	std::vector<UT_UTF8String>  seeRefs;
	UT_sint32                   iLevel = 1;
	bool                        bCategory = false;
};

// One stored bibliography source (document metadata bib.<n>.*).
struct FV_BibSource
{
	UT_uint32   n = 0;
	std::string author;
	std::string year;
	std::string title;
	std::string publisher;
	std::string type;
};

struct FV_BookmarkSpan;

/* Parameters collected by the Signature Setup dialog and passed to
 * FV_View::insertSignatureLine. Free-text fields are UTF-8. */
struct FV_SignatureSetup
{
	std::string sSigner;
	std::string sTitle;
	std::string sEmail;
	std::string sInstructions;
	bool        bAllowComments = true;
	bool        bShowSignDate  = true;
};

class ABI_EXPORT fv_PropCache
{
public:
	fv_PropCache(void);
	~fv_PropCache(void);
	UT_uint32         getTick(void) const;
	void              setTick(UT_uint32 iTick);
	fl_ContainerLayout * getCurrentCL(void) const;
	void			  setCurrentCL(fl_ContainerLayout* pCL);
	bool			  isValid(void) const {
		return !m_props.empty();
	}
	const PP_PropertyVector & getProps() const {
		return m_props;
	}
	void              fillProps(const PP_PropertyVector & props);
	void              clearProps(void);
private:
	UT_uint32         m_iTick;
	PP_PropertyVector   m_props;
	fl_ContainerLayout* m_pCurrentCL;
};

enum FV_BIDI_Order: uint16_t
{
	FV_Order_Visual = 0,
	FV_Order_Logical_LTR = UT_BIDI_LTR,
	FV_Order_Logical_RTL = UT_BIDI_RTL
};

class ABI_EXPORT fv_CaretProps
{
public:
        fv_CaretProps(FV_View * pView, PT_DocPosition InsPoint);
	virtual ~fv_CaretProps(void);
	PT_DocPosition		m_iInsPoint;
	UT_sint32			m_xPoint;
	UT_sint32			m_yPoint;
	UT_sint32			m_xPoint2;
	UT_sint32			m_yPoint2;
	bool				m_bPointDirection;
	bool				m_bDefaultDirectionRtl;
	bool				m_bUseHebrewContextGlyphs;
	bool				m_bPointEOL;
	UT_uint32			m_iPointHeight;
	UT_RGBColor			m_caretColor;
	FV_Caret_Listener*  m_PropCaretListner;
	GR_Caret*			m_pCaret;
	UT_uint32			m_ListenerID;
	FV_View*			m_pView;
	UT_sint32			m_iAuthorId;
	std::string			m_sCaretID;
};

/**
 * A RAII class for blocking popup bubbles that are used by
 * annotations, RDF and maybe other parts of the system. To get a real
 * one of these use FV_View::getBubbleBlocker() when this object is
 * destroyed the counter is decremented for you. To explicitly
 * decrement, simply assign your FV_View_BubbleBlocker to
 * FV_View_BubbleBlocker().
 *
 * While any real FV_View_BubbleBlocker objects are held, popup
 * bubbles are suspended and not created. This is useful for making
 * dialog windows where you might want to avoid the popup bubbles from
 * overlapping the dialog window.
 *
 * Both AP_Dialog_Modeless and AP_Dialog_Modal obtain and release
 * these BubbleBlocker objects for you automatically, so dialog
 * subclasses of those do not have to worry about this at all.
 */
class ABI_EXPORT FV_View_BubbleBlocker
{
    friend class FV_View;
    FV_View* m_pView;
  public:
    FV_View_BubbleBlocker(FV_View* pView = nullptr);
    FV_View_BubbleBlocker(const FV_View_BubbleBlocker&) = default;
    ~FV_View_BubbleBlocker();
    FV_View_BubbleBlocker& operator=( const FV_View_BubbleBlocker& r );

};

class ABI_EXPORT FV_View : public AV_View,
						   public PL_EditPointTracker
{
	friend class fl_DocListener;
	friend class fl_BlockLayout;
	friend class FL_DocLayout;
	friend class fl_Squiggles;
	friend class fl_DocSectionLayout;
	friend class GR_Caret;
	friend class FV_FrameEdit;
	friend class FV_VisualDragText;
	friend class FV_VisualInlineImage;
	friend class FV_Selection;
	friend class CellLine;
    friend class FV_View_BubbleBlocker;
	friend class FV_ViewDoubleBuffering;
	friend class FV_SelectionHandles;
	friend class FV_UnixPasteTag;
public:
	FV_View(XAP_App*, XAP_Frame*, FL_DocLayout*);
	virtual ~FV_View();

	virtual inline GR_Graphics*    getGraphics(void) const override { return m_pG; }
	void  setGraphics(GR_Graphics *pG);
	void  replaceGraphics(GR_Graphics *pG);

	virtual inline PT_DocPosition   getPoint(void) const override { return m_iInsPoint; }
	PT_DocPosition	getSelectionAnchor(void) const;
	PT_DocPosition	getSelectionLeftAnchor(void) const;
	PT_DocPosition	getSelectionRightAnchor(void) const;
	UT_uint32       getSelectionLength(void) const;
	/* line-box caret rects at the two ends of the current text
	 * selection, in view-window layout units — chrome floating over
	 * the canvas (the mini toolbar) anchors itself on these */
	bool			getSelectionCaretRects(UT_Rect & rStart, UT_Rect & rEnd) const;

	UT_sint32       getFrameMargin(void) const;

	virtual void focusChange(AV_Focus focus) override;
	virtual bool    isActive(void) const override;

	virtual void	setXScrollOffset(UT_sint32) override;
	virtual void	setYScrollOffset(UT_sint32) override;
	virtual void	cmdScroll(AV_ScrollCmd cmd, UT_uint32 iPos = 0) override;
	virtual UT_sint32	getWheelScrollStep(void) const override;

	virtual void	cmdHyperlinkJump(UT_sint32 xPos, UT_sint32 yPos);
	void	        cmdHyperlinkJump(PT_DocPosition pos);
	void			cmdHyperlinkCopyLocation(PT_DocPosition pos);

	virtual void queueDraw(const UT_Rect* pRect = nullptr) override;
	virtual void drawImmediate(const UT_Rect* pRect = nullptr) override;
	virtual void 	drawSelectionBox(UT_Rect & box, bool drawHandles);

	void			setVisualSelectionEnabled(bool bActive);
private:
	inline void 	_drawResizeHandle(UT_Rect & box);
    void getCmdInsertRangeVariables( PT_DocPosition& posStart,
                                     PT_DocPosition& posEnd,
                                     fl_BlockLayout*& pBL1,
                                     fl_BlockLayout*& pBL2 );
	void _updateSelectionHandles (void);


public:
	const PP_AttrProp * getAttrPropForPoint() const;

	virtual bool	notifyListeners(const AV_ChangeMask hint,
									void * pPrivateData = nullptr) override;

	virtual bool	canDo(bool bUndo) const override;
	virtual UT_uint32 undoCount (bool bUndo) const;
	virtual void	cmdUndo(UT_uint32 count) override;
	virtual void	cmdRedo(UT_uint32 count) override;
	//! undo/redo counted in user-level ops (the undo dropdown's
	//! "undo N steps"), unlike cmdUndo's change-record budget
	void			cmdUndoOps(UT_uint32 opCount);
	void			cmdRedoOps(UT_uint32 opCount);
	//! labels for the undo/redo history dropdown, nearest first;
	//! returns the total number of ops on that side of the history
	UT_sint32		getHistoryLabels(std::vector<std::string>& labels,
									 bool bUndo, UT_sint32 maxOps = 0) const;
	virtual UT_Error	cmdSave(void) override;
	virtual UT_Error	cmdSaveAs(const char * szFilename, int ieft) override;
	virtual UT_Error		cmdSaveAs(const char * szFilename, int ieft, bool cpy) override;

	UT_Error		cmdInsertField(const char* szName, const PP_PropertyVector & extra_attrs = PP_NOPROPS, const PP_PropertyVector & extra_props = PP_NOPROPS);

	//! Word-style content controls (w:sdt). The control is a
	//! "content_control" field object carrying sdt-* attributes.
	//! Its value/properties are read-only while SDT design mode is
	//! off; turning design mode on allows edits via the cmd* methods.
	bool			isSDTDesignMode(void) const { return m_bSDTDesignMode; }
	void			setSDTDesignMode(bool b);
	UT_Error		cmdInsertContentControl(const char* szCtlType,
											const char* szTitle,
											const char* szTag,
											const char* szValue,
											const char* szItems,
											const char* szPlaceholder);
	bool			cmdContentControlSetProps(const PP_PropertyVector & attrs);
	bool			cmdContentControlToggle(void);
	bool			cmdContentControlRemove(void);
	//! finds the content-control object adjacent to pos (object at
	//! pos, or object ending at pos); returns its frag + doc position
	bool			getContentControlAt(PT_DocPosition pos,
										pf_Frag_Object ** ppObj,
										PT_DocPosition * pObjPos) const;
	//! reads one sdt-* attribute off the control object, nullptr if
	//! pos is not on a control or the attr is unset
	const gchar *	getContentControlAttr(PT_DocPosition pos,
										  const char* szAttr) const;

	//! Zotero citations: a "zotero" field object carries zotero-key/
	//! -style/-mode/-text attributes; the text is the last-fetched
	//! CSL-formatted output (citation or bibliography entry)
	UT_Error		cmdInsertZoteroCitation(const char* szKey,
										const char* szStyle,
										const char* szMode,
										const char* szText);
	//! re-fetch every zotero field's formatted text from the local
	//! service; counts updated + failed fields (fail-soft per field)
	bool			cmdZoteroRefresh(UT_uint32 & nUpdated,
									 UT_uint32 & nFailed);

	UT_Error		cmdInsertBookmark(const char* szName);
	UT_Error		cmdDeleteBookmark(const char* szName);
	UT_Error		cmdInsertHyperlink(const char* szName, const char* szTitle = nullptr);
	UT_Error		cmdInsertXMLID(const std::string& name);
	UT_Error		cmdDeleteXMLID(const std::string& name);

	fp_Run *        getHyperLinkRun(PT_DocPosition pos);
	fp_FieldRun *   getFieldRun(PT_DocPosition pos);
	bool			cmdUpdateField(void);
	UT_Error		cmdDeleteHyperlink();
	bool                    cmdInsertMathML(const char * szFileName,
						PT_DocPosition pos);
	bool	        cmdInsertEmbed(const UT_ConstByteBufPtr & pBuf,PT_DocPosition pos,const char * szMime,const char * szProps,
							   const UT_ConstByteBufPtr & pSnapshot = nullptr, const char * szSnapshotMime = nullptr);
	bool            cmdUpdateEmbed(const UT_ConstByteBufPtr & pBuf, const char * szMime, const char * szProps);
	bool	        cmdUpdateEmbed(fp_Run * pRun, const UT_ConstByteBufPtr & pBuf, const char * szMime, const char * szProps);
	bool	        cmdDeleteEmbed(fp_Run * pRun);

	bool                    cmdInsertLatexMath(UT_UTF8String & sLatex,
						   UT_UTF8String & sMath, bool compact);

	UT_Error		cmdInsertTOC(void);
	UT_Error		cmdInsertTOCStyled(const char * szPreset);
	fl_TOCLayout *	findTOCAtPoint(void) const;
	UT_Error		cmdInsertTOCManual(const char * szPreset = nullptr);
	bool			cmdUpdateTOC(void);
	bool			cmdRemoveTOC(void);
	bool			hasTOC(void) const;
	UT_Error		cmdInsertCoverPage(const char * szPreset);
	bool			cmdRemoveCoverPage(void);
	bool			hasCoverPage(void) const;
	UT_Error		cmdInsertHeaderPreset(const char * szPreset,
										  HdrFtrType hfType);
	UT_sint32		getTocLevel(void) const;
	void			setTocLevel(UT_sint32 iLevel);
	bool			nextNote(bool bFootnote, bool bForward);
	void			cmdShowNotes(void);

	UT_Error		cmdInsertCaption(const char * szLabel, bool bAbove,
								 const char * szFormat, const char * szText,
								 bool bExcludeLabel, UT_uint32 iChapter,
								 const char * szSeparator);
	UT_Error		cmdInsertTableOfFigures(const char * szLabel);
	UT_Error		cmdInsertCrossReference(const char * szTo,
										const char * szTarget,
										const char * szShow);
	void			getXRefBookmarks(std::vector<std::string> & names) const;
	void			getXRefTargets(const char * szTo,
								   std::vector<std::string> & targets) const;
	void			getXRefCaptionLabels(std::vector<std::string> & labels) const;
	UT_Error		cmdMarkIndexEntry(const char * szEntry, const char * szSub,
								  const char * szSee, const char * szRange,
								  bool bBold, bool bItalic, bool bAll);
	UT_Error		cmdMarkCitation(const char * szCategory, const char * szCitation);
	UT_Error		cmdInsertIndex(void);
	UT_Error		cmdInsertTOA(void);
	UT_Error		cmdInsertCitation(const char * szFields);
	UT_Error		cmdInsertBibliography(const char * szStyle);
	void			getBibSources(std::vector<FV_BibSource> & sources) const;
	void			cmdDeleteBibSource(UT_uint32 n);
	bool			cmdRemoveRefSection(const char * szMarker);
	bool			hasRefSection(const char * szMarker) const;

	UT_Error		cmdHyperlinkStatusBar(UT_sint32 xPos, UT_sint32 yPos);

	UT_Error		cmdInsertGraphic(const FG_ConstGraphicPtr&);
	UT_Error        cmdInsertGraphicAtStrux(const FG_ConstGraphicPtr& pFG, PT_DocPosition iPos, PTStruxType iStruxType);
	virtual void	toggleCase(ToggleCase c);
	virtual void	setPaperColor(const gchar * clr);

	virtual bool    isDocumentPresent(void) const override;
	virtual void	cmdCopy(bool bToClipboard = true) override;
	virtual void	cmdCut(void) override;
	virtual void	cmdPaste(bool bHonorFormatting = true) override;
	void			cmdPasteAs(const char * szMimeType);
	virtual void	cmdPasteSelectionAt(UT_sint32 xPos, UT_sint32 yPos) override;

	/* paste-options smart tag (the Word "(Ctrl)" button): cmdPaste
	 * arms it with the pasted range; any edit, caret move, scroll or
	 * new paste disarms it */
	enum PasteTagOption : uint8_t {
		PASTETAG_KEEP_SOURCE,
		PASTETAG_MERGE,
		PASTETAG_TEXT_ONLY,
		PASTETAG_SPECIAL
	};
	bool			hasPasteTag(void) const { return m_bPasteTagArmed; }
	void			dismissPasteTag(void);
	void			popupPasteTagMenu(void);
	bool			pasteTagCtrlPending(void) const { return m_bPasteTagCtrlPending; }
	void			setPasteTagCtrlPending(bool b) { m_bPasteTagCtrlPending = b; }
	void			applyPasteTagOption(PasteTagOption opt);

	void            pasteFromLocalTo(PT_DocPosition pos);
	void            _pasteFromLocalTo(PT_DocPosition pos);
	void            copyToLocal(PT_DocPosition pos1, PT_DocPosition pos2);
	void		copyTextToClipboard(const UT_UCS4String sIncoming, bool useClipboard=true);

	virtual void	getTopRulerInfo(AP_TopRulerInfo * pInfo);
	virtual void	getTopRulerInfo(PT_DocPosition pos, AP_TopRulerInfo * pInfo);
	virtual void	getLeftRulerInfo(AP_LeftRulerInfo * pInfo);
	virtual void	getLeftRulerInfo(PT_DocPosition pos, AP_LeftRulerInfo * pInfo);
	virtual void    setCursorWait(void) override;
	virtual void    clearCursorWait(void) override;
	virtual void    setCursorToContext(void) override;
	EV_EditMouseContext         getLastMouseContext(void);
	void                getMousePos(UT_sint32 * x, UT_sint32 * y);

	virtual EV_EditMouseContext getMouseContext(UT_sint32 xPos, UT_sint32 yPos) override;
	virtual bool	cmdDoubleClick(UT_sint32 xPos, UT_sint32 yPos) override;
	EV_EditMouseContext _getMouseContext(UT_sint32 xPos, UT_sint32 yPos);
	virtual EV_EditMouseContext getInsertionPointContext(UT_sint32 * pxPos, UT_sint32 * pyPos);
	void                setPrevMouseContext(EV_EditMouseContext  emc)
	{m_prevMouseContext = emc;}

	virtual void        updateLayout(void) override;
	virtual void        rebuildLayout(void) override;
	virtual void        remeasureCharsWithoutRebuild() override;
	virtual void        fontMetricsChange() override;
	virtual bool		isSelectionEmpty(void) const override;
	bool                isSelectAll(void) const
	{ return m_Selection.isSelectAll();}
	virtual void		cmdUnselectSelection(void) override;
	void				getDocumentRangeOfCurrentSelection(PD_DocumentRange * pdr) const;
	PT_DocPosition		mapDocPos( FV_DocPos dp ) const;
	PT_DocPosition		mapDocPosSimple( FV_DocPos dp ) const;
	PT_DocPosition saveSelectedImage (const char * toFile );
	PT_DocPosition saveSelectedImage(UT_ConstByteBufPtr & outByteBuf);
	PT_DocPosition getSelectedImage(const char **dataId) const;
	PT_DocPosition getSelectedImage(const char **dataId,const fp_Run **pImRun) const;
	fp_Run *getSelectedObject(void) const;

	void            getTextInCurrentBlock(UT_GrowBuf & buf) const;
	void            getTextInCurrentSection(UT_GrowBuf & buf) const;
	void            getTextInDocument(UT_GrowBuf & buf) const;
	bool            getLineBounds(PT_DocPosition pos, PT_DocPosition *start, PT_DocPosition *end) const;
	UT_UCS4Char getChar(PT_DocPosition pos, UT_sint32 *x = nullptr, UT_sint32 *y = nullptr, UT_uint32 *width = nullptr, UT_uint32 *height = nullptr) const;

// ----------------------
	FL_DocLayout*	getLayout() const;
	UT_uint32		getCurrentPageNumForStatusBar(void) const;
	fp_Page*		getCurrentPage(void) const;
	fl_BlockLayout* getCurrentBlock(void) const;

	void drawPage(int page, dg_DrawArgs* da);

	// TODO some of these functions should move into protected

	void	getPageScreenOffsets(const fp_Page* pPage, UT_sint32& xoff, UT_sint32& yoff) const;
	void	getPageYOffset(const fp_Page* pPage, UT_sint32& yoff) const;
	virtual UT_sint32 getPageViewLeftMargin(void) const;
	virtual UT_sint32 getPageViewTopMargin(void) const;
	virtual UT_sint32 getPageViewSep(void) const;

	bool	setSectionFormat(const PP_PropertyVector & properties);
	/* apply to every section in the document ("Apply to: Whole document") */
	bool	setDocWideSectionFormat(const PP_PropertyVector & properties);
	bool	getSectionFormat(PP_PropertyVector & properties) const;

	bool	setBlockIndents(bool doLists, double indentChange, double page_size);
	bool    setCollapsedRange(PT_DocPosition posLow,PT_DocPosition posHigh, const PP_PropertyVector & properties);
	bool	setBlockFormat(const PP_PropertyVector & properties);
	bool	getBlockFormat(PP_PropertyVector & properties, bool bExpandStyles=true) const;
	bool    removeStruxAttrProps(PT_DocPosition ipos1, PT_DocPosition ipos2, PTStruxType iStrux, const PP_PropertyVector & attributes, const PP_PropertyVector & properties);
	bool    isImageAtStrux(PT_DocPosition ipos1, PTStruxType iStrux);

	bool	processPageNumber(HdrFtrType hfType, const PP_PropertyVector & atts);
	bool	removePageNumbers(void);
	/* Word-style drop cap: first char of the paragraph in a
	 * borderless wrapped-to-right frame spanning iLines lines */
	bool	insertDropCap(UT_sint32 iLines, const std::string & sFont,
						  double dDistCm, bool bInMargin);
	bool	removeDropCap(void);
	bool	hasDropCap(void);
	/* Word-style signature line: a marked textbox frame holding the
	 * X rule, suggested signer name/title and an optional date line.
	 * The signature-* frame props make the object identifiable (DOCX
	 * export maps them to o:signatureline) and are the target for a
	 * later "sign" gesture. */
	bool	insertSignatureLine(const FV_SignatureSetup & sig);

#ifdef ENABLE_SPELL
	bool	isTextMisspelled()const ;
#endif
	bool	isTabListBehindPoint(UT_sint32 & iNumToDelete) const;
	bool	isTabListAheadPoint(void) const;
	void	processSelectedBlocks(FL_ListType listType,
								bool bRetypeExisting = false);
	bool	cmdApplyListType(FL_ListType listType,
							 const char * szDecimal,
							 const char * szDelim);
	bool	cmdRemoveListFormat();
	void	getBlocksInSelection(std::vector<fl_BlockLayout*> * vBlock, bool bAllBlocks = true) const;
	UT_sint32 getNumColumnsInSelection(void) const;
	UT_sint32 getNumRowsInSelection(void) const;
	void	getAllBlocksInList(std::vector<fl_BlockLayout *> * vBlock) const;
	bool	isPointBeforeListLabel(void) const;
	bool	isCurrentListBlockEmpty(void) const;
	bool	cmdStartList(const gchar * style);
	bool	cmdStopList(void);
	void	changeListStyle(const fl_AutoNumPtr & pAuto,
							FL_ListType lType,
							UT_uint32 startv,
							const gchar* pszDelim,
							const gchar* pszDecimal,
							const gchar* pszFormat,
							float Aligm,
							float Indent);

	void	setDontChangeInsPoint(void);
	void	allowChangeInsPoint(void);

	bool    getAttributes(const PP_AttrProp ** ppSpanAP, const PP_AttrProp ** ppBlockAP = nullptr, PT_DocPosition posStart = 0) const;

	/* Experimental, for the moment; use with caution. - fjf, 24th Oct. '04
	 */
	// - begin
	bool    getAllAttrProp(const PP_AttrProp *& pSpanAP, const PP_AttrProp *& pBlockAP, const PP_AttrProp *& pSectionAP, const PP_AttrProp *& pDocAP) const;
	bool	queryCharFormat(const gchar * szProperty, UT_UTF8String & szValue, bool & bExplicitlyDefined, bool & bMixedSelection) const;
	bool	queryCharFormat(const gchar * szProperty, UT_UTF8String & szValue, bool & bExplicitlyDefined, PT_DocPosition position) const;
	// - end

	bool	setCharFormat(const PP_PropertyVector & properties,
                          const PP_PropertyVector & attribs = PP_NOPROPS);
	bool	resetCharFormat(bool bAll);
	bool	resetBlockFormat();
	bool	getCharFormat(PP_PropertyVector & properties, bool bExpandStyles = true) const;
	bool	getCharFormat(PP_PropertyVector & properties, bool bExpandStyles, PT_DocPosition posStart) const;
	fl_BlockLayout * getBlockFromStrux(const pf_Frag_Strux* pfs);
	bool	setStyle(const gchar * style, bool bDontGeneralUpdate=false);
	bool	setStyleAtPos(const gchar * style, PT_DocPosition posStart, PT_DocPosition posEnd, bool bDontGeneralUpdate=false);
	bool    isNumberedHeadingHere(fl_BlockLayout * pBlock) const;
	bool	getStyle(const gchar ** style) const;
	bool appendStyle(const PP_PropertyVector & style);

	UT_uint32		getCurrentPageNumber(void) const;

	bool	getEditableBounds(bool bEnd, PT_DocPosition & docPos, bool bOverride=false)const;

	bool    isParaBreakNeededAtPos(PT_DocPosition pos) const;
	bool    insertParaBreakIfNeededAtPos(PT_DocPosition pos);
	void	insertParagraphBreak(void);
	void	insertParagraphBreaknoListUpdate(void);
	void	insertSectionBreak( BreakSectionType type);
	void	insertSectionBreak(void);
	void	insertSymbol(UT_UCS4Char c, const gchar * symfont);

	// ----------------------
	bool			isLeftMargin(UT_sint32 xPos, UT_sint32 yPos) const;
    void            selectRange( PT_DocPosition start, PT_DocPosition end );
    void            selectRange( const std::pair< PT_DocPosition, PT_DocPosition >& range );
	void			cmdSelect(UT_sint32 xPos, UT_sint32 yPos, FV_DocPos dpBeg, FV_DocPos dpEnd);
	void			cmdSelectTOC(UT_sint32 xPos, UT_sint32 yPos);
	bool			cmdGoToTOCEntry(UT_sint32 xPos, UT_sint32 yPos);
	bool			cmdGoBack(void);
	virtual void	recordEditPoint(const PX_ChangeRecord * pcr) override;
	bool            isTOCSelected(void) const;
	bool            setTOCProps(PT_DocPosition pos, const char * szProps);

	bool			cmdSelectNoNotify(PT_DocPosition dpBeg, PT_DocPosition dpEnd);
	void			cmdSelect(PT_DocPosition dpBeg, PT_DocPosition dpEnd);
	void			cmdSelect( const std::pair< PT_DocPosition, PT_DocPosition >& range );
	void			cmdCharMotion(bool bForward, UT_uint32 count);
	bool			cmdCharInsert(const UT_UCS4Char * text, UT_uint32 count, bool bForce = false);
	bool			cmdCharInsert(const std::string& s, bool bForce = false);
	void			cmdCharDelete(bool bForward, UT_uint32 count);
	void			delTo(FV_DocPos dp);
	void            getSelectionText(UT_UCS4Char *& text) const;

	UT_UCS4Char *	getTextBetweenPos(PT_DocPosition pos1, PT_DocPosition pos2) const;
	inline PT_DocPosition  getInsPoint () const { return m_iInsPoint; }
	void			warpInsPtToXY(UT_sint32 xPos, UT_sint32 yPos, bool bClick);
	void			moveInsPtTo(FV_DocPos dp, bool bClearSelection = true);
	void			moveInsPtTo(PT_DocPosition dp);
	void			warpInsPtNextPrevPage(bool bNext);
	void			warpInsPtNextPrevLine(bool bNext);
	void            warpInsPtNextPrevScreen(bool bNext);
	void			extSelHorizontal(bool bForward, UT_uint32 count);
	void			extSelToXY(UT_sint32 xPos, UT_sint32 yPos, bool bDrag);
	void			extSelToXYword(UT_sint32 xPos, UT_sint32 yPos, bool bDrag);
	void			extSelTo(FV_DocPos dp);
	void			swapSelectionOrientation(void);

#ifdef ENABLE_SPELL
	SpellChecker * getDictForSelection () const;
#endif
	void			extSelNextPrevLine(bool bNext);
	void            extSelNextPrevPage(bool bNext);
	void            extSelNextPrevScreen(bool bNext);
	void			endDrag(UT_sint32 xPos, UT_sint32 yPos);

	void endDragSelection(UT_sint32 xPos, UT_sint32 yPos);

	/* true while the autoscroll worker armed by _autoScroll is still
	 * alive — read-only, for tests verifying drag-release teardown */
	bool            hasPendingScrollWorker(void) const
	  { return m_autoScroll.workerRunning(); }

	PT_DocPosition  getDocPositionFromXY(UT_sint32 xpos, UT_sint32 ypos, bool bNotFrames = false);
	PT_DocPosition  getDocPositionFromLastXY(void);

	fl_BlockLayout* getBlockAtPosition(PT_DocPosition pos) const {return _findBlockAtPosition(pos);};
	virtual void updateScreen(bool bDirtyRunsOnly) override;
	bool            isInDocSection(PT_DocPosition pos = 0) const;

//---------
//Visual Drag stuff
//
	void            cutVisualText(UT_sint32 x, UT_sint32 y);
	void            copyVisualText(UT_sint32 x, UT_sint32 y);
	void            dragVisualText(UT_sint32 x, UT_sint32 y);
	void            pasteVisualText(UT_sint32 x, UT_sint32 y);
	void            btn0VisualDrag(UT_sint32 x, UT_sint32 y);
	const FV_VisualDragText * getVisualText(void) const
	  { return &m_VisualDragText;}
	FV_VisualDragText * getVisualText(void)
	  { return &m_VisualDragText;}
	const UT_ByteBuf * getLocalBuf(void) const;

//---------
//Visual Inline Image Drag stuff
//
	void            btn0InlineImage(UT_sint32 x, UT_sint32 y);
	void            btn1InlineImage(UT_sint32 x, UT_sint32 y);
	void            btn1CopyImage(UT_sint32 x, UT_sint32 y);
	void            dragInlineImage(UT_sint32 x, UT_sint32 y);
	void            releaseInlineImage(UT_sint32 x, UT_sint32 y);

// -------
// Frame stuff
//
	FV_FrameEdit *  getFrameEdit(void);
	void            btn0Frame(UT_sint32 x, UT_sint32 y);
	void            btn1Frame(UT_sint32 x, UT_sint32 y);
	void            dragFrame(UT_sint32 x, UT_sint32 y);
	void            releaseFrame(UT_sint32 x, UT_sint32 y);
	bool            isInFrame(PT_DocPosition pos) const;
	void            deleteFrame(void);
	void            copyFrame(bool b_keepFrame = true);
	void            selectFrame(void);
	bool            isFrameSelected(void) const;
	void            activateFrame(void);
	fl_FrameLayout * getFrameLayout(PT_DocPosition pos) const;
	fl_FrameLayout * getFrameLayout(void) const;
	void            setFrameFormat(const PP_PropertyVector & props);
	void            setFrameFormat(const PP_PropertyVector & attribs, const PP_PropertyVector & props,
								   fl_BlockLayout * pNewBL = nullptr);
	void            setFrameFormat(const PP_PropertyVector & props, const FG_ConstGraphicPtr & pFG, const std::string & dataID,
								   fl_BlockLayout * pNewBL = nullptr);
	bool            getFrameStrings_view(UT_sint32 x, UT_sint32 y,fv_FrameStrings & FrameStrings,
										 fl_BlockLayout ** pCloseBL,fp_Page ** ppPage);
	void            convertInLineToPositioned(PT_DocPosition pos,
											const PP_PropertyVector & attribs);

	bool            convertPositionedToInLine(fl_FrameLayout * pFrame);
	/* Z-order on the selected/caret frame: +1 forward, -1 back,
	 * +2 to front, -2 to back */
	bool            restackFrame(int iDir);
	/* same, on an explicit frame (Selection pane) */
	bool            restackFrame(fl_FrameLayout * pFL, int iDir);
	bool            frameSetTextLayer(bool bAboveText);
	/* Selection pane support: object enumeration, programmatic
	 * frame selection and targeted undoable property writes */
	void            getFrameLayouts(std::vector<fl_FrameLayout *> & vec) const;
	bool            selectFrameObject(fl_FrameLayout * pFL);
	bool            setFrameProp(fl_FrameLayout * pFL,
								 const char * szName, const char * szVal);
	bool            setFrameProps(fl_FrameLayout * pFL,
								  const PP_PropertyVector & props);
	/* Group/Rotate: rotation and flips are persisted frame props
	 * applied as a cairo transform at draw time; grouping links
	 * frames via a shared "frame-group" id so they move and restack
	 * as one unit */
	bool            rotateFrame(fl_FrameLayout * pFL, double dDegrees);
	bool            setFrameRotation(fl_FrameLayout * pFL, double degrees);
	bool            flipFrame(fl_FrameLayout * pFL, bool bHorizontal);
	void            getGroupMembers(fl_FrameLayout * pFL,
									std::vector<fl_FrameLayout *> & vec) const;
	bool            groupFrames(std::vector<fl_FrameLayout *> & vecSel);
	bool            ungroupFrames(std::vector<fl_FrameLayout *> & vecSel);
	/* shifts every group-mate of pMoved by the same delta (inches) -
	 * group drag; caller must be inside an undo glob */
	bool            shiftFrameGroup(fl_FrameLayout * pMoved,
									double dXin, double dYin);
	/* multi-frame selection used by the Selection pane checkboxes
	 * and the Group command - Abinova's canvas only tracks one
	 * selected frame, so the extra picks live here */
	void            toggleGroupSel(fl_FrameLayout * pFL, bool bOn);
	bool            isInGroupSel(fl_FrameLayout * pFL) const;
	UT_sint32       groupSelCount(void);
	void            getGroupSel(std::vector<fl_FrameLayout *> & vec);
	void            clearGroupSel(void);
	/* Shape Format commands: fill/outline/effects galleries plus the
	 * in-shape text controls.  All act on the currently selected or
	 * caret-resident frame, in one undoable write each */
	bool            shapeFill(const char * szColor);
	bool            shapeOutline(const char * szColor, double dWidthPt);
	bool            shapeShadow(const char * szPreset);
	bool            shapeTextDirection(const char * szDir);
	bool            shapeAlignText(const char * szAlign);
	/* Align/Distribute over the multi-object selection (ticked frames
	 * plus the active frame); a single object aligns to the page
	 * margins.  distribute needs at least three objects */
	bool            alignObjects(const char * szHow);
	/* Wrap Text gallery: engine wrap-mode tokens plus the Word-side
	 * names (square/tight/through/topAndBottom/behindText/
	 * inFrontOfText); tight/through also set the tight-wrap flag */
	bool            setObjectWrap(const char * szMode);
	/* Position gallery presets (topLeft..bottomRight) - lands the
	 * frame at the slot of the text area with square wrapping */
	bool            positionObject(const char * szPreset);
	/* Wrap Text > Move with Text (true) / Fix Position on Page
	 * (false): re-anchors the frame keeping its current position */
	bool            objectMoveWithText(bool bMove);

	/* Draw/ink overlay (wordcraft draw.*): a modal pen tool paints
	 * freeform strokes over the page; each stroke persists as a
	 * custGeom frame (shape-path prop) tagged frame-ink-tool so the
	 * eraser, lasso and Hide Ink can find it. */
	enum FV_DrawMode { FV_DRAW_SELECT = 0,
					   FV_DRAW_PEN, FV_DRAW_PENCIL,
					   FV_DRAW_HIGHLIGHTER,
					   FV_DRAW_ERASER, FV_DRAW_LASSO };
	FV_DrawMode     getDrawMode(void) const { return m_eDrawMode; }
	void            setDrawMode(FV_DrawMode m) { m_eDrawMode = m; }
	bool            isInkHidden(void) const { return m_bHideInk; }
	void            setInkHidden(bool b) { m_bHideInk = b; }
	/* pen settings per tool (index by FV_DrawMode 1..3): hex color
	 * and width in points */
	void            setInkPen(FV_DrawMode tool, const char * szColor,
							  double dWidthPt);
	const char *    getInkColor(FV_DrawMode tool) const;
	double          getInkWidth(FV_DrawMode tool) const;
	/* document-changing ops — also the drawStroke/drawErase/
	 * drawLassoDelete edit-method backends.  Points are page-space
	 * logical units; page is a 0-based page number */
	bool            drawStroke(int iPage,
							   const std::vector<std::pair<UT_sint32,UT_sint32>> & pts,
							   const char * szTool, const char * szColor,
							   double dWidthPt);
	bool            drawEraseAt(int iPage, UT_sint32 x, UT_sint32 y);
	UT_sint32       drawLasso(int iPage,
							  const std::vector<std::pair<UT_sint32,UT_sint32>> & poly);
	bool            drawLassoDelete(void);
	UT_sint32       lassoSelCount(void) const { return (UT_sint32)m_lassoSel.size(); }
	virtual bool    cmdDrawPointer(int op, UT_sint32 xPos, UT_sint32 yPos) override;
	void            _paintInkOverlay(dg_DrawArgs * da, fp_Page * pPage);

	UT_Error        cmdInsertPositionedGraphic(const FG_ConstGraphicPtr& pFG, UT_sint32 mouseX, UT_sint32 mouseY);
	UT_Error        cmdInsertPositionedGraphic(const FG_ConstGraphicPtr& pFG);

// ----------------------

	bool			isPosSelected(PT_DocPosition pos) const;
	bool			isXYSelected(UT_sint32 xPos, UT_sint32 yPos) const;
	FV_SelectionMode getSelectionMode(void) const;
	FV_SelectionMode getPrevSelectionMode(void) const;
	PD_DocumentRange * getNthSelection(UT_sint32 i) const;
	UT_sint32          getNumSelections(void) const;
	void            setSelectionMode(FV_SelectionMode selMode);
#ifdef ENABLE_SPELL
// ----------------------
// Stuff for spellcheck context menu
//
	UT_UCS4Char *	getContextSuggest(UT_uint32 ndx);
	void			cmdContextSuggest(UT_uint32 ndx, fl_BlockLayout * ppBL = nullptr, const fl_PartOfBlockPtr& ppPOB = fl_PartOfBlockPtr());
	void			cmdContextIgnoreAll(void);
	void			cmdContextAdd(void);
#endif
// ----------------------
// Stuff for edittable Headers/Footers
//
	bool                isInHdrFtr(PT_DocPosition pos) const;
	void				setHdrFtrEdit(fl_HdrFtrShadow * pShadow);
	void				clearHdrFtrEdit(void);
	bool				isHdrFtrEdit(void) const;
	fl_HdrFtrShadow *	getEditShadow(void) const;
	void				rememberCurrentPosition(void);
	PT_DocPosition		getSavedPosition(void) const;
	void				clearSavedPosition(void);
	void				markSavedPositionAsNeeded(void);
	bool				needSavedPosition(void) const;
	void				insertHeaderFooter(HdrFtrType hfType, fp_Page * pPage = nullptr);
	bool				insertHeaderFooter(const PP_PropertyVector & props, HdrFtrType hfType, fl_DocSectionLayout * pDSL = nullptr);

	void				cmdEditHeader(void);
	void				cmdEditFooter(void);

	void                cmdRemoveHdrFtr(bool isHeader);
	bool                isFooterOnPage(void) const;
	bool                isHeaderOnPage(void) const;

	void                SetupSavePieceTableState(void);
	void                RestoreSavedPieceTableState(void);
    void                removeThisHdrFtr(HdrFtrType hfType, bool bSkipPTSaves = false);
	void                createThisHdrFtr(HdrFtrType hfType, bool bSkipPTSaves = false);
	void                populateThisHdrFtr(HdrFtrType hfType, bool bSkipPTSaves = false);
	void                _populateThisHdrFtr(fl_HdrFtrSectionLayout * pHdrFtrSrc, fl_HdrFtrSectionLayout * pHdrFtrDest);

//
// ----------------------
// Stuff for edittable Footnote/Endnotes
//
	bool	            insertFootnote(bool bFootnote);
	bool	            insertFootnoteSection(bool bFootnote,const gchar * enpid);
	bool                convertNotes(bool bFootnotes);
	bool                swapNotes(void);
	bool                isInFootnote(PT_DocPosition pos) const;
	bool                isInFootnote(void) const;
	bool                isInEndnote(PT_DocPosition pos) const;
	bool                isInEndnote(void) const;
	bool                isInAnnotation(PT_DocPosition pos) const;
	bool                isInAnnotation(void) const;
	bool                isInMath(PT_DocPosition pos) const;
	bool                isInMath(void) const;
	fl_FootnoteLayout * getClosestFootnote(PT_DocPosition pos) const;
	fl_EndnoteLayout *  getClosestEndnote(PT_DocPosition pos) const;
	fl_AnnotationLayout *  getClosestAnnotation(PT_DocPosition pos) const;
	UT_sint32           getEmbedDepth(PT_DocPosition pos) const;
	//
	// ----------------------------------
	// Stuff for Annotaions
	//
	bool				insertAnnotation(UT_sint32 iAnnotation,
										 const std::string & sDescr,
										 const std::string & sAuthor,
										 const std::string & sTitle,
										 bool bReplace);
	bool                getAnnotationText(UT_uint32 iAnnotation, std::string & sText) const;
    std::string         getAnnotationText(UT_uint32 iAnnotation) const;
	bool                setAnnotationText(UT_uint32 iAnnotation, const std::string & sText);
	bool                setAnnotationText(UT_uint32 iAnnotation, const std::string & sText,
                                          const std::string & sAuthor, const std::string & sTitle);
	bool                getAnnotationRichText(UT_uint32 iAnnotation, std::string & sRTF) const;
    bool                setAnnotationRichText(UT_uint32 iAnnotation, const std::string & sRTF);
	// TODO getters and setters to implement/change/add as judged necessary
	bool                getAnnotationTitle(UT_uint32 iAnnotation, std::string & sTitle) const;
    std::string         getAnnotationTitle(UT_uint32 iAnnotation) const;
	bool                setAnnotationTitle(UT_uint32 iAnnotation, const std::string & sTitle);
	bool                getAnnotationAuthor(UT_uint32 iAnnotation, std::string & sAuthor) const;
    std::string         getAnnotationAuthor(UT_uint32 iAnnotation) const;
	bool                setAnnotationAuthor(UT_uint32 iAnnotation, const std::string & sAuthor);

	bool                isAnnotationPreviewActive(void) const { return m_bAnnotationPreviewActive;}
	void                setAnnotationPreviewActive(bool b) { m_bAnnotationPreviewActive = b;}
	UT_uint32			getActivePreviewAnnotationID() const { return m_iAnnPviewID;}
	void				setActivePreviewAnnotationID(UT_uint32 iID) { m_iAnnPviewID = iID;}
	void				killAnnotationPreview();
	bool				cmdEditAnnotationWithDialog(UT_uint32 aID);
	fl_AnnotationLayout * insertAnnotationDescription(UT_uint32 aID, AP_Dialog_Annotation *pDialog);
	fl_AnnotationLayout * getAnnotationLayout(UT_uint32 iAnnotation) const;
	bool                selectAnnotation(fl_AnnotationLayout * pAL);
	UT_uint32           countAnnotations(void) const;
	//
	// Word-style comment commands
	//
	bool                cmdInsertComment(void);
	bool                nextComment(bool bForward);
	bool                delAnnotation(void);
	bool                delAllAnnotations(void);
	bool                resolveAnnotation(void);
	bool                resolveAnnotation(fl_AnnotationLayout * pAL);
	bool                replyAnnotation(fl_AnnotationLayout * pAL);
	bool                delAnnotationLayout(fl_AnnotationLayout * pAL);
	fl_AnnotationLayout * getNthAnnotation(UT_sint32 i) const;
	bool                isAnnotationResolved(UT_uint32 iAnnotation) const;

	/* thesaurus: the word at the insertion point (or the selected
	 * text) and case-preserving replacement of it */
	bool                getThesaurusWord(UT_UCS4String & sWord) const;
	bool                replaceThesaurusWord(const UT_UCS4Char * szWord,
											 UT_uint32 len);

    FV_View_BubbleBlocker getBubbleBlocker();
    bool                  bubblesAreBlocked() const;
// ----------------------

	bool		gotoTarget(AP_JumpTarget type, const UT_UCS4Char * data);
	bool		gotoTarget(AP_JumpTarget type, const char *numberString);

	void			changeNumColumns(UT_uint32 iNumColumns);

// ----------------------

	// find and replace

	void			findSetFindString	(const UT_UCS4Char* string);
	void			findSetReplaceString(const UT_UCS4Char* string);
	void			findSetReverseFind	(bool newValue);
	void			findSetMatchCase	(bool newValue);
	void			findSetWholeWord	(bool newValue);
	void			findSetPatternKind	(UT_FindPatternKind kind);
	UT_UCS4Char *	findGetFindString   (void);
	UT_UCS4Char *	findGetReplaceString(void);
	bool			findGetReverseFind	();
	bool			findGetMatchCase	();
	bool			findGetWholeWord	();
	UT_FindPatternKind findGetPatternKind	();

	bool			findAgain(void);

	void			findSetStartAt(PT_DocPosition pos);
	void			findSetStartAtInsPoint(void);

	bool			findNext(bool& bDoneEntireDocument);
	bool			findNext(const UT_UCS4Char* pFind, bool& bDoneEntireDocument);

	UT_uint32*		_computeFindPrefix(const UT_UCS4Char* pFind);

	bool			_findNext(UT_uint32* pPrefix,
							 bool& bDoneEntireDocument);
	bool			_findNextPattern(bool& bDoneEntireDocument);

	bool			findPrev(bool& bDoneEntireDocument);
	bool			findPrev(const UT_UCS4Char* pFind, bool& bDoneEntireDocument);

	bool			_findPrev(UT_uint32* pPrefix,
							  bool& bDoneEntireDocument);
	bool			_findPrevPattern(bool& bDoneEntireDocument);

	GRegex *		_findGetPattern(void);
	const UT_UCS4Char *	_findCurrentReplace(void);

	bool			findReplaceReverse(bool& bDoneEntireDocument);

	bool			_findReplaceReverse(UT_uint32* pPrefix,
										bool& bDoneEntireDocument,
										bool bNoUpdate);

	bool			_findReplace(UT_uint32* pPrefix,
								 bool& bDoneEntireDocument,
								 bool bNoUpdate);


	bool			findReplace(bool& bDoneEntireDocument);

	UT_uint32		findReplaceAll();

// ----------------------

#if defined(PT_TEST) || defined(FMT_TEST) || defined(UT_TEST)
	void			Test_Dump(void);
#endif

// ----------------------

	FV_DocCount 		countWords(bool bActuallyCountWords = true) const;

// -----------------------

	bool				insertPageNum(const PP_PropertyVector & props, HdrFtrType hfType);
	virtual void        setPoint(UT_uint32 pt) override;
	void                ensureInsertionPointOnScreen(void);
    void                removeCaret(const std::string& sCaretID);
	void                addCaret(PT_DocPosition docPos,UT_sint32 iAuthorId);
	void                setPointRemote(PT_DocPosition docPos);
	void                updateCarets(PT_DocPosition docPos, UT_sint32 iLen);
	void		    fixInsertionPointCoords(void);

// -----------------------
	void                killBlink(void);
	void				setShowPara(bool);
	inline bool 	getShowPara(void) const { return m_bShowPara; };

	const fp_PageSize&	getPageSize(void) const;
	virtual UT_uint32	calculateZoomPercentForPageWidth() const override;
	virtual UT_uint32	calculateZoomPercentForPageHeight() const override;
	virtual UT_uint32	calculateZoomPercentForWholePage() const override;
	void 			    setViewMode (ViewMode vm);
	ViewMode 			getViewMode (void) const  {return m_viewMode;}

	/* Outline view (VIEW_OUTLINE): the document as a flattened
	 * heading outline.  What's collapsed and the Show Level filter
	 * are view state only — never stored in the document — and are
	 * realized as FP_HIDDEN_OUTLINE visibility on the affected
	 * container layouts (blocks keep no containers while hidden). */
	struct FV_OutlineItem {
		fl_ContainerLayout * pL;    /*!< top-level flow layout (block/table/TOC) */
		UT_sint32            iLevel;/*!< 1-9 heading level, 10 = body text */
		bool                 bHeading;
	};
	bool				isOutlineView(void) const {return m_viewMode == VIEW_OUTLINE;}
	UT_sint32			getOutlineShowLevel(void) const {return m_iOutlineShowLevel;}
	void				getOutlineItems(std::vector<FV_OutlineItem> & items) const;
	bool				isOutlineCollapsed(const fl_ContainerLayout * pCL) const;
	UT_sint32			getOutlineIndentDepth(const fl_BlockLayout * pBL) const;
	bool				cmdOutlineStep(bool bPromote);
	bool				cmdOutlineSetLevel(UT_sint32 iLevel);
	bool				cmdOutlineMove(bool bUp);
	bool				cmdOutlineCollapse(bool bAll);
	bool				cmdOutlineExpand(bool bAll);
	bool				cmdOutlineToggle(void);
	bool				cmdOutlineShowLevel(UT_sint32 iLevel);
	bool				cmdOutlineSelectSubtree(void);
	bool				cmdMoveParagraph(bool bUp);
	bool				cmdToggleUnicodeChar(void);
	bool				isPreview(void) const {return VIEW_PREVIEW == m_viewMode;}
	void				setPreviewMode(PreViewMode pre) {m_previewMode = pre;}
	PreViewMode 		getPreviewMode(void) const { return m_previewMode;}

	UT_uint32           getTabToggleAreaWidth() const;
	UT_sint32           getNormalModeXOffset() const;

	void				setScreenUpdateOnGeneralUpdate( bool bDoit)
		{m_bDontUpdateScreenOnGeneralUpdate = !bDoit;}
	bool				shouldScreenUpdateOnGeneralUpdate(void) const
		{ return !m_bDontUpdateScreenOnGeneralUpdate;}

	inline PD_Document * getDocument (void) const {return m_pDoc;}

	/* Revision related functions */
	void                toggleMarkRevisions();
	void                cmdAcceptRejectRevision(bool bReject, UT_sint32 x, UT_sint32 y);
	// NB: 'mark revisions' state is document-wide
	bool                isMarkRevisions() const;
	// NB: 'show revisions' state is view-specific
	bool                isShowRevisions() const {return m_bShowRevisions;}
	void                toggleShowRevisions();
	void                setShowRevisions(bool bShow);
	/* revision-kind display filter (Track Changes Options); stored on
	 * the document, applied through here so the view rebuilds */
	UT_uint32           getRevisionShowMask() const;
	void                setRevisionShowMask(UT_uint32 iMask);
	// 'simple markup' display - margin bars on changed lines instead
	// of inline revision marks; view-specific, drawing only
	bool                isShowRevBars() const {return m_bShowRevBars;}
	void                setShowRevBars(bool bShow);

	void                cmdSetRevisionLevel(UT_uint32 i);
	UT_uint32           getRevisionLevel()const;
	UT_uint32           getRevisionOpsLevel()const;
	void                setRevisionLevel(UT_uint32 i);

	bool                cmdFindRevision(bool bNext, UT_sint32 xPos, UT_sint32 yPos);
	bool                doesSelectionContainRevision() const;

	void                updateRevisionMode();
  protected:
	void                _fixInsertionPointAfterRevision();
	bool                _makePointLegal(void);
  public:

	/* Table related functions */
	bool                isPointLegal(PT_DocPosition pos) const;
	bool                isPointLegal(void) const;
	bool				isInTable() const;
	fl_TableLayout *    getTableAtPos(PT_DocPosition) const;
	bool				isInTable(PT_DocPosition pos) const;
	bool                cmdAutoSizeCols(void);
	bool                cmdTableColResize(bool bWider);
	bool                cmdTableRowResize(bool bTaller);
	bool                cmdSortParagraphs(bool bAscending);
	bool                cmdParaBorder(const char * szWhich);
	bool                cmdAutoSizeRows(void);
	bool                cmdAdvanceNextPrevCell(bool bGoNext);
	fp_CellContainer *  getCellAtPos(PT_DocPosition pos) const;
	PT_DocPosition      findCellPosAt(PT_DocPosition posTable, UT_sint32 row, UT_sint32 col) const;
	bool                _deleteCellAt(PT_DocPosition posTable,UT_sint32 row, UT_sint32 col);
	bool                _restoreCellParams(PT_DocPosition posTable, const pf_Frag_Strux* tableSDH);
	bool                _changeCellParams(PT_DocPosition posTable, const pf_Frag_Strux* tableSDH );
	UT_sint32           _cellsInSelection(std::vector<const pf_Frag_Strux*> & vCells) const;
	bool                deleteCellAt(PT_DocPosition posTable,UT_sint32 row, UT_sint32 col);
	bool                cmdDeleteCell(PT_DocPosition pos);
	bool                cmdDeleteCol(PT_DocPosition pos);
	bool                cmdDeleteRow(PT_DocPosition pos);
	bool                cmdDeleteTable(PT_DocPosition pos, bool bDontNotify=false);
	bool                cmdInsertRow(PT_DocPosition posTable, bool bBfore);
	bool                cmdInsertCol(PT_DocPosition posTable, bool bBefore);
	bool                cmdSplitCells(AP_CellSplitType iSplitType);
	bool                cmdSplitCellsInto(UT_sint32 nRows, UT_sint32 nCols);
	bool                cmdTextToTable(const char * szSep, UT_UCS4Char sepChar,
									   UT_sint32 nCols);
	bool                cmdSelectColumn(PT_DocPosition posOfColumn);
	bool                cmdAutoFitTable(void);
	bool                cmdMergeCells(PT_DocPosition posSource, PT_DocPosition posDestination);
	bool                cmdMergeCellsDir(UT_sint32 iDir);
	bool                cmdTableToText(PT_DocPosition posSource,UT_sint32 iSepType);
	bool                cmdSplitTable(void);
	bool                cmdInsertPageBreak(void);
	bool                cmdTableCellAlign(UT_sint32 iVert, const char * szAlign);
	bool                cmdCellTextDirection(const char * szDir);
	bool                cmdSetCellMargins(const char * szTop,
										const char * szRight,
										const char * szBottom,
										const char * szLeft);
	bool                cmdAutoFitWindow(void);
	bool                cmdFixColumnWidths(void);
	bool                cmdDistributeCols(void);
	bool                cmdDistributeRows(void);
	bool                cmdTableColWidth(const char * szDim,
										PT_DocPosition posCell = 0);
	bool                cmdTableRowHeight(const char * szDim,
										PT_DocPosition posCell = 0);
	bool                getTableCellDims(UT_Dimension unit,
										 double & dHeight,
										 double & dWidth);
	enum TableSortType
	{
		TABLE_SORT_AUTO = 0,	/* numeric when both keys parse, else text */
		TABLE_SORT_TEXT,
		TABLE_SORT_NUMBER,
		TABLE_SORT_DATE
	};
	bool                cmdSortTableRows(bool bAsc, UT_sint32 iSortCol, bool bSkipHeader,
										UT_sint32 iSortType = TABLE_SORT_AUTO);
	bool                cmdToggleRepeatHeader(void);
	bool                isRepeatHeaderOn(void) const;
	bool                cmdEraseTableBorder(UT_sint32 xPos, UT_sint32 yPos);

	bool                _MergeCells( PT_DocPosition posDestination,PT_DocPosition posSource, bool bBefore);
	bool                getCellParams(PT_DocPosition posCol, UT_sint32 *iLeft,
									  UT_sint32 *iRight,UT_sint32 *iTop, UT_sint32 *iBot) const;
	bool                getTableRowsCols(UT_sint32 * numRows,
										 UT_sint32 * numCols) const;
	bool				getCellLineStyle(PT_DocPosition posCell, UT_sint32 * pLeft, UT_sint32 * pRight,
										 UT_sint32 * pTop, UT_sint32 * pBot) const;
	bool				setCellFormat(const PP_PropertyVector & properties, FormatTable applyTo, const FG_ConstGraphicPtr & pFG, const std::string& sDataID);
	bool				getCellProperty(PT_DocPosition pos, const gchar * szPropName, gchar * &szPropValue) const;
	bool	            setTableFormat(const PP_PropertyVector & properties);
	bool	            setTableFormat(PT_DocPosition pos,const PP_PropertyVector & properties);
	bool                getCellFormat(PT_DocPosition pos, std::string & sCellProps) const;

	/* Table Design tab (fl_TableStyles recipes) */
	bool				cmdTableSetStyle(const char * szStyleId);
	bool				cmdTableClearStyle(void);
	bool				cmdTableSetStyleOption(UT_sint32 iOption, bool bOn);
	bool				cmdTableBorderPreset(UT_sint32 iPreset);
	bool				cmdTableCellShading(const char * szColor);
	void				setTablePen(const char * szStyle, const char * szThickness,
									const char * szColor);
	std::string			getTableStyleId(void) const;
	std::string			getTableStyleLook(void) const;
	bool				cmdTableStylePreviewBegin(const char * szStyleId);
	void				cmdTableStylePreviewEnd(void);
	void				setBorderPainterMode(bool bOn);
	bool				isBorderPainterMode(void) const { return m_bBorderPainter; }
	void				setBorderSamplerMode(bool bOn);
	bool				isBorderSamplerMode(void) const { return m_bBorderSampler; }
	bool				cmdBorderPaintAt(UT_sint32 xPos, UT_sint32 yPos);
	bool				cmdBorderSampleAt(UT_sint32 xPos, UT_sint32 yPos);
	bool				_borderEdgeAtXY(UT_sint32 xPos, UT_sint32 yPos,
									PT_DocPosition & posCell, int & iEdge);
	bool				getTablePen(std::string & sStyle, std::string & sThickness,
									std::string & sColor) const;

	UT_Error            cmdInsertTable(UT_sint32 numRows, UT_sint32 numCols,
									   const PP_PropertyVector & pPropsArray);
	void				_generalUpdate(void);

	UT_RGBColor			getColorShowPara(void) const { return m_colorShowPara; }
#ifdef ENABLE_SPELL
	UT_RGBColor			getColorSquiggle(FL_SQUIGGLE_TYPE iSquiggleType) const;
#endif
	UT_RGBColor			getColorMargin(void) const { return m_colorMargin; }
	UT_RGBColor			getColorSelBackground(void);
	UT_RGBColor			getColorSelForeground(void) const;
	UT_RGBColor			getColorFieldOffset(void) const { return m_colorFieldOffset; }
	UT_RGBColor			getColorImage(void) const { return m_colorImage; }
	UT_RGBColor			getColorImageResize(void) const { return m_colorImageResize; }
	UT_RGBColor			getColorHyperLink(void) const { return m_colorHyperLink; }
	UT_RGBColor			getColorAnnotation(const fp_Run * pRun) const;
	UT_RGBColor			getColorAnnotation(fp_Page * pPage,UT_uint32 pid) const;
	UT_RGBColor			getColorRDFAnchor(const fp_Run * pRun) const;
	UT_RGBColor			getColorRevisions(int rev) const {
		if ((rev < 0) || (rev > 9)) rev = 9;
		return m_colorRevisions[rev]; }
	UT_RGBColor			getColorHdrFtr(void) const { return m_colorHdrFtr; }
	UT_RGBColor			getColorColumnLine(void) const { return m_colorColumnLine; }

	void                getVisibleDocumentPagesAndRectangles(std::vector<UT_Rect> &vRect,
															 std::vector<fp_Page*> &vPages) const;

	//
	// image selection && resizing && dragging functions
	//
	UT_sint32			getImageSelInfo() const;
	GR_Graphics::Cursor getImageSelCursor() const;
	bool                isImageSelected(void) const;

//
// Table resizing
//
	void                setDragTableLine(bool bSet)
                        { m_bDragTableLine = bSet;}
	bool                getDragTableLine(void) const
		                { return m_bDragTableLine;}
	bool                getShowTableGridlines(void) const
		                { return m_bShowTableGridlines;}
	void                setShowTableGridlines(bool bSet);
	bool                getDrawTableMode(void) const
		                { return m_bDrawTableMode;}
	void                setDrawTableMode(bool bSet);
	bool                getEraserMode(void) const
		                { return m_bEraserMode;}
	void                setEraserMode(bool bSet);
	void                beginTableDraw(UT_sint32 xPos, UT_sint32 yPos);
	void                dragTableDraw(UT_sint32 xPos, UT_sint32 yPos);
	void                endTableDraw(UT_sint32 xPos, UT_sint32 yPos);
	bool                getTableDrawRect(UT_Rect * pRect) const;
	void                setTopRuler(AP_TopRuler * pRuler)
                        { m_pTopRuler = pRuler;}
	AP_TopRuler *       getTopRuler(void) const
		                { return m_pTopRuler;}
	void                setLeftRuler(AP_LeftRuler * pRuler)
                        { m_pLeftRuler = pRuler;}
	AP_LeftRuler *       getLeftRuler(void) const
		                { return m_pLeftRuler;}


	PP_PropertyVector   getViewPersistentProps() const;
	FV_BIDI_Order	    getBidiOrder()const {return m_eBidiOrder;}
	void                setBidiOrder(FV_BIDI_Order o) {m_eBidiOrder = o;}

	bool                isMathSelected(UT_sint32 x, UT_sint32 y, PT_DocPosition & pos) const;
	// -- plugins
        bool                isMathLoaded(void) const;
	bool                isGrammarLoaded(void) const;
	// --

	UT_uint32			getNumHorizPages(void) const; //////////////////////////////////
	void				calculateNumHorizPages(void);
	UT_uint32			getMaxHeight(UT_uint32 iRow) const;
	UT_uint32			getWidthPrevPagesInRow(UT_uint32 iPageNumber) const;
	UT_uint32			getWidthPagesInRow(fp_Page *page) const;
	UT_sint32			getMaxPageRowWidth(void) const;
	UT_uint32			getHorizPageSpacing(void) const;
	bool				rtlPages(void) const;

protected:
	void				_updateDatesBeforeSave(bool bOverwriteCreated);
	void				_saveAndNotifyPieceTableChange(void);
	void				_restorePieceTableState(void);
	bool				_convertNotes(bool bDoFootnotes, bool bDoEndnotes);

	void				_draw(UT_sint32, UT_sint32, UT_sint32, UT_sint32, bool bDirtyRunsOnly, bool bClip=false);

	void				_drawBetweenPositions(PT_DocPosition left, PT_DocPosition right);
	bool				_clearBetweenPositions(PT_DocPosition left, PT_DocPosition right, bool bFullLineHeightRect);
	bool                		_drawOrClearBetweenPositions(PT_DocPosition iPos1, PT_DocPosition iPos2, bool bClear, bool bFullLineHeight);
	bool				_ensureInsertionPointOnScreen();
	void				_moveInsPtNextPrevPage(bool bNext);
	void				_moveInsPtNextPrevScreen(bool bNext, bool bClearSelection);
	void				_moveInsPtNextPrevLine(bool bNext);
	fp_Line *           _getNextLineInDoc(fp_Container * pCon) const;
	fp_Page *			_getCurrentPage(void) const;
	void				_moveInsPtNthPage(UT_sint32 n);
	void				_moveInsPtToPage(fp_Page *page);
	void				_insertSectionBreak(void);
	void				_getPageXandYOffset(const fp_Page* pPage, UT_sint32& xoff, UT_sint32& yoff, bool bYOnly) const;

	PT_DocPosition		_getDocPosFromPoint(PT_DocPosition iPoint, FV_DocPos dp, bool bKeepLooking=true) const;
	PT_DocPosition		_getDocPos(FV_DocPos dp, bool bKeepLooking=true) const;
	void				_findPositionCoords(PT_DocPosition pos,
											bool b,
											UT_sint32& x,
											UT_sint32& y,
											UT_sint32& x2, //these are needed for BiDi split carret
											UT_sint32& y2,

											UT_uint32& height,
											bool& bDirection,
											fl_BlockLayout** ppBlock,
											fp_Run** ppRun)const;

	fl_BlockLayout* 	_findBlockAtPosition(PT_DocPosition pos) const;

	fp_Page*			_getPageForXY(UT_sint32 xPos,
									  UT_sint32 yPos,
									  UT_sint32& xClick,
									  UT_sint32& yClick) const;
	bool                _insertField(const char* szName,
									 const PP_PropertyVector & extra_attrs = PP_NOPROPS,
									 const PP_PropertyVector & extra_props = PP_NOPROPS);
	bool                _rangeHasContentControl(PT_DocPosition pos1,
												PT_DocPosition pos2) const;
	void				_moveToSelectionEnd(bool bForward);
	void				_eraseSelection(void);
	void				_clearSelection(bool bRedraw = true);
	void				_resetSelection(void);
	void				_setSelectionAnchor(void);
	void				_deleteSelection(PP_AttrProp *p_AttrProp_Before = nullptr,
							 bool bNoUpdate = false,
							 bool bCaretLeft = false);
	bool				_insertFormatPair(const gchar * szName, const gchar * properties[]);
	void				_updateInsertionPoint();
	void				_fixInsertionPointCoords(bool bIgnoreAll = false);
	void				_fixInsertionPointCoords(fv_CaretProps * pCP) const;
	void				_fixAllInsertionPointCoords(void) const;
	UT_uint64			_caretViewKey(void) const;

	void				_drawSelection();
	void				_extSel(UT_uint32 iOldPoint);
	void				_extSelToPos(PT_DocPosition pos);
	UT_Error			_insertGraphic(const FG_ConstGraphicPtr&, const char*);
	UT_Error			_insertGraphic(const FG_ConstGraphicPtr&, const char*, PT_DocPosition pos);

	UT_UCS4Char *		_lookupSuggestion(fl_BlockLayout* pBL, const fl_PartOfBlockPtr& pPOB, UT_sint32 ndx);

	static void 		_autoScroll(UT_Worker * pTimer);
	static void 		_actuallyScroll(UT_Worker * pTimer);
	void				_stopPendingScrollWorker(void);

	// localize handling of insertion point logic
	void				_setPoint(PT_DocPosition pt, bool bEOL = false);
	void				_setPoint(fv_CaretProps * pCP, PT_DocPosition pt, UT_sint32 iLen) const;
	UT_uint32			_getDataCount(UT_uint32 pt1, UT_uint32 pt2) const;
	bool				_charMotion(bool bForward,UT_uint32 countChars, bool bSkipCannotContainPoint = true);
	void				_doPaste(bool bUseClipboard, bool bHonorFormatting = true,
								 const char * szMimeType = nullptr,
								 PT_DocPosition * pPosStart = nullptr);
	void				_armPasteTag(PT_DocPosition posStart, PT_DocPosition posEnd);
	void				_disarmPasteTag(void);
	void				_clearIfAtFmtMark(PT_DocPosition dpos);

#ifdef ENABLE_SPELL
	void				_checkPendingWordForSpell(void);
#endif

	bool				_isSpaceBefore(PT_DocPosition pos) const;
	void				_removeThisHdrFtr(fl_HdrFtrSectionLayout * pHdrFtr);
	void 				_cmdEditHdrFtr(HdrFtrType hfType, fp_Page * pPage = nullptr);

	UT_Error			_deleteBookmark(const char* szName, bool bSignal, PT_DocPosition * pos1 = nullptr, PT_DocPosition * pos2 = nullptr);
	UT_Error			_deleteHyperlink(PT_DocPosition &i, bool bSignal);

	UT_Error			_deleteXMLID( const std::string& xmlid, bool bSignal, PT_DocPosition& posStart, PT_DocPosition& posEnd );
	UT_Error			_deleteXMLID( const std::string& xmlid, bool bSignal );
	fp_HyperlinkRun *   _getHyperlinkInRange(PT_DocPosition &posStart,
											 PT_DocPosition &posEnd);
	bool			    _charInsert(const UT_UCS4Char * text, UT_uint32 count, bool bForce = false);

	void                _adjustDeletePosition(UT_uint32 &iDocPos, UT_uint32 &iCount);


    void                incremenetBubbleBlockerCount();
    void                decremenetBubbleBlockerCount();
	bool                _changeCellTo(PT_DocPosition posTable,UT_sint32 rowOld,
									  UT_sint32 colOld, UT_sint32 left, UT_sint32 right,
									  UT_sint32 top, UT_sint32 bot);
	bool                _insertCellAt(PT_DocPosition posCell, UT_sint32 left, UT_sint32 right, UT_sint32 top,
									  UT_sint32 bot,
									  const PP_PropertyVector & attrsBlock,
									  const PP_PropertyVector & propsBlock);
	bool                _changeCellAttach(PT_DocPosition posCell, UT_sint32 left, UT_sint32 right,
									  UT_sint32 top, UT_sint32 bot);
	/* raw frame-strux property writes - no glob/notify, callers wrap
	 * them in beginUserAtomicGlob for multi-frame operations */
	bool                _writeFrameProp(fl_FrameLayout * pFL,
										const char * szName,
										const char * szVal);
	bool                _writeFrameProps(fl_FrameLayout * pFL,
										 const PP_PropertyVector & props);
	void                _renumberFrameLayer(fp_Page * pPage, bool bAbove);
	bool                _shiftFrame(fl_FrameLayout * pFL,
									double dXin, double dYin);
	void                _groupTransform(std::vector<fl_FrameLayout *> & members,
										double dDegrees,
										bool bFlipH, bool bFlipV);
	/* one undoable glob: add-props then remove-props on a frame */
	bool                _shapeFormatFrame(fl_FrameLayout * pFL,
										  const PP_PropertyVector & addProps,
										  const std::vector<const char *> & remProps);


private:

	void				_applyTOCStyleProps(const char * szStyle, const char * szProps);
	UT_Error			_insertTOCWithProps(const char * szProps);

	bool				_findBookmarkSpan(const char * szName, FV_BookmarkSpan & span) const;
	bool				_getBookmarkText(const char * szName, UT_UTF8String & sText) const;
	void				_getBookmarksWithPrefix(const char * szPrefix, std::vector<std::string> & names) const;
	UT_uint32			_nextBookmarkSuffix(const char * szPrefix) const;
	void				_ensureRefStyle(const char * szName, const char * szProps) const;
	void				_insertPageRefField(const char * szBookmark,
										bool bBold = false, bool bItalic = false);
	void				_insertBookmarkRefField(const char * szBookmark,
										const char * szKind);
	bool				_blockHeadingLevel(const fl_BlockLayout * pBlock,
										UT_sint32 & iLevel) const;
	fl_BlockLayout *	_findXRefBlock(const char * szTo,
										const char * szTarget) const;
	UT_Error			_ensureRefBookmark(fl_BlockLayout * pBlock,
										bool bNumberOnly, std::string & sName);
	UT_Error			_bookmarkRange(PT_DocPosition posStart,
									   PT_DocPosition posEnd,
									   const char * szName);
	UT_uint32			_pageOfDocPosition(PT_DocPosition pos) const;
	bool				_getIdxMeta(const std::string & sBookmark,
									const char * szKey, std::string & sVal) const;
	void				_setIdxMeta(const std::string & sBookmark,
									const char * szKey, const char * szVal);
	PT_DocPosition		_deleteGeneratedSection(const char * szMarker);
	void				_writeGeneratedSection(const char * szMarker, const char * szHeading, const char * szHeadingStyle, const std::vector<FV_RefEntry> & entries);
	void				_regenerateSection(const char * szMarker, const char * szHeading, const char * szHeadingStyle, const std::vector<FV_RefEntry> & entries);
	UT_Error			_markTextAsBookmark(const char * szText, const char * szBookmark);
	void				_collectMarkedEntries(const char * szPrefix, std::vector<FV_RefEntry> & entries) const;

	// Markdown-style "+---+---+" auto-table on paragraph break
	bool				_autoFormatTableOnEnter(void);

	// Word-style "=rand(p,s)" / "=lorem(p,s)" expansion on break
	bool				_expandSampleTextOnEnter(void);

	// Word-style AutoCorrect/AutoFormat-as-you-type on a trigger char
	// or paragraph break (fv_AutoCorrect.cpp)
	void				_autoCorrectAfterInsert(const UT_UCS4Char * text, UT_uint32 count);
	void				_autoCorrectOnEnter(void);
	bool				_autoCorrectRun(bool bOnEnter);
	void				_autoCorrectAddException(const UT_UCS4Char * pWord, UT_uint32 iLen);

	// position + typed form of the last automatic case fix; used to
	// detect the user reverting it (which adds an exception, Word
	// parity)
	PT_DocPosition		m_posLastAutoCapFix = 0;
	UT_UCS4String		m_typedLastAutoCapFix;
	bool				m_bLastAutoCapFixValid = false;

	// words that keep two initial capitals: session additions,
	// persisted via the AutoCorrectExceptions pref
	std::vector<std::string> m_vecAutoCapExceptions;
	bool				m_bAutoCapExceptionsLoaded = false;

	UT_uint32			m_iNumHorizPages; /////////////////////////////////////////////////
	UT_uint32			m_getNumHorizPagesCachedWindowWidth;
	bool				m_autoNumHorizPages;
	UT_uint32			m_horizPageSpacing;

	PT_DocPosition		m_iInsPoint;
	UT_sint32			m_xPoint;
	UT_sint32			m_yPoint;
	//the followingare BiDi specific, but need to be in place because of the
	//change to the signature of findPointCoords
	UT_sint32			m_xPoint2;
	UT_sint32			m_yPoint2;
	bool			    m_bPointDirection;
	bool				m_bDefaultDirectionRtl;
	bool				m_bUseHebrewContextGlyphs;
	UT_uint32			m_iPointHeight;
	UT_sint32			m_xPointSticky; 	// used only for _moveInsPtNextPrevLine()

	bool				m_bPointVisible;
	bool				m_bPointEOL;
	FL_DocLayout*		m_pLayout;
	PD_Document*		m_pDoc;
	GR_Graphics*		m_pG;

	// autoscroll stuff
	FV_AutoScroll		m_autoScroll;
	UT_sint32			m_xLastMouse;
	UT_sint32			m_yLastMouse;

	bool				m_bCursorIsOn;
	bool				m_bEraseSaysStopBlinking;
	bool				m_bCursorBlink;

	bool				m_bdontSpellCheckRightNow;
	fv_ChangeState		m_chg;

	// find and replace stuff
	bool				m_wrappedEnd;
	PT_DocPosition		m_startPosition;

	bool				m_doneFind;

	bool				m_bEditHdrFtr;
	fl_HdrFtrShadow *	m_pEditShadow;
	PT_DocPosition		m_iSavedPosition;
	bool				m_bNeedSavedPosition;
	PT_DocPosition		_BlockOffsetToPos(fl_BlockLayout * block, PT_DocPosition offset) const;

	fl_BlockLayout *	_findGetCurrentBlock(void) const;
	PT_DocPosition		_findGetCurrentOffset(void) const;
	UT_UCS4Char *		_findGetNextBlockBuffer(fl_BlockLayout ** block, PT_DocPosition *offset);
	UT_UCS4Char *		_findGetPrevBlockBuffer(fl_BlockLayout ** block, PT_DocPosition *offset, UT_sint32& endIndex);

	bool				m_bReverseFind;
	bool				m_bWholeWord;
	bool				m_bMatchCase;
	UT_FindPatternKind	m_eFindPatternKind;
	UT_UCS4Char *		m_sFind;
	UT_UCS4Char *		m_sReplace;

	// pattern-search state (UFP_WILDCARD/UFP_REGEX): compiled-pattern
	// cache, the last match's length in UCS4 chars, its capture groups
	// as UTF-8 strings and the expanded replacement scratch buffer
	GRegex *			m_pFindPattern;
	std::string			m_findPatternKey;
	UT_uint32			m_iLastMatchLen;
	std::vector<std::string> m_vecMatchGroups;
	UT_UCS4Char *		m_sReplaceExpanded;

	UT_sint32			_findBlockSearchRegexp(const UT_UCS4Char * haystack, const UT_UCS4Char * needle);

	// prefs listener - to change cursor blink on/off (and possibly others)
	static void _prefsListener( XAP_Prefs *, const XAP_PrefsChangeSet*, void *);

	bool				 m_bShowPara;
	ViewMode			 m_viewMode;

	/* outline view state (see cmdOutline* above) */
	UT_sint32			 m_iOutlineShowLevel;	/*!< 0 = all, 1-9 = Show Level filter */
	std::set<const fl_ContainerLayout*> m_outlineCollapsed;	/*!< collapsed headings */
	void				_applyOutlineVisibility(void);
	void				_restoreOutlineVisibility(void);
	void				_outlineRelayout(void);
	UT_sint32			_outlineItemAt(PT_DocPosition pos) const;
	bool				_moveDocRangeBefore(PT_DocPosition posStart,
											PT_DocPosition posEnd,
											PT_DocPosition posBefore);
	PreViewMode 		 m_previewMode;
	bool				 m_bDontUpdateScreenOnGeneralUpdate;
	//#TF had to change the whole logic of storing PT state, since
	//the earlier implementation did not work with nested calls to
	//_saveAndNotifyPieceTableChange();
	UT_uint32			m_iPieceTableState;

	UT_sint32           m_iMouseX;
	UT_sint32           m_iMouseY;

	UT_uint32           m_iViewRevision;

	bool				m_bWarnedThatRestartNeeded;

	// properties for image selection
	UT_Rect				m_selImageRect;
	GR_Graphics::Cursor	m_imageSelCursor;
	UT_sint32			m_ixResizeOrigin;
	UT_sint32			m_iyResizeOrigin;
	bool				m_bIsResizingImage;
	UT_Rect				m_curImageSel;
	// properties for image dragging
	bool				m_bIsDraggingImage;
	fp_Run *			m_pDraggedImageRun;
	UT_Rect				m_dragImageRect;
	UT_sint32			m_ixDragOrigin;
	UT_sint32			m_iyDragOrigin;

	// default color values
	UT_RGBColor			m_colorShowPara;
	UT_RGBColor			m_colorSpellSquiggle;
	UT_RGBColor			m_colorGrammarSquiggle;
	UT_RGBColor			m_colorMargin;
	UT_RGBColor			m_colorFieldOffset;
	UT_RGBColor			m_colorImage;
	UT_RGBColor			m_colorImageResize;
	UT_RGBColor			m_colorHyperLink;
	UT_RGBColor         m_colorRevisions[10];
	UT_RGBColor			m_colorHdrFtr;
	UT_RGBColor			m_colorColumnLine;
	UT_RGBColor         m_colorAnnotations[10];
	UT_RGBColor         m_colorRDFAnchors[10];

	UT_uint32 m_countDisable; // cursor disable count
	bool                m_bDragTableLine;
	bool                m_bShowTableGridlines;
	bool                m_bDrawTableMode;
	bool                m_bEraserMode;
	bool                m_bTableDrawDragging;
	UT_Rect             m_rectTableDraw;
	EV_EditMouseContext m_prevMouseContext;
	AP_TopRuler *       m_pTopRuler;
	AP_LeftRuler *      m_pLeftRuler;
	bool                m_bInFootnote;

	FV_Caret_Listener * m_caretListener;
	bool m_bgColorInitted;
	PT_DocPosition      m_iLowDrawPoint;
	PT_DocPosition      m_iHighDrawPoint;
	mutable fv_PropCache        m_CharProps;
	mutable fv_PropCache        m_BlockProps;
	mutable fv_PropCache        m_SecProps;
	AV_ListenerId       m_CaretListID;
	FV_UnixFrameEdit    m_FrameEdit;
	FV_UnixVisualDrag   m_VisualDragText;
	FV_Selection        m_Selection;
	bool                m_bShowRevisions;
	bool                m_bShowRevBars;

	FV_BIDI_Order       m_eBidiOrder;
	UT_uint32           m_iFreePass;
	bool                m_bDontNotifyListeners;
	UT_ByteBuf *        m_pLocalBuf;
	UT_sint32           m_iGrabCell;
	FV_UnixVisualInlineImage  m_InlineImage;
	bool                m_bInsertAtTablePending;
	PT_DocPosition      m_iPosAtTable;
	std::vector<std::unique_ptr<fv_CaretProps>> m_vecCarets;
	std::vector<fl_FrameLayout *> m_vecGroupSel;
	std::string       m_sDocUUID;
	bool				m_bBorderPainter = false;
	bool				m_bBorderSampler = false;
	bool				m_bAnnotationPreviewActive;
	UT_uint32			m_iAnnPviewID;
	bool                m_bSDTDesignMode;
	bool                m_bAllowSmartQuoteReplacement;  // Enable/disable replacing of quote with smart quote
														// This allows temporarily disabling smart quotes to allow inserting ANSI quote.
    int                 m_bubbleBlockerCount;
	UT_sint32           m_iOldPageCount;

	FV_UnixSelectionHandles m_SelectionHandles;
	FV_UnixPasteTag      m_PasteTag;
	bool                 m_bPasteTagArmed;
	bool                 m_bPasteTagCtrlPending;
	PT_DocPosition       m_posPasteTagStart;
	PT_DocPosition       m_posPasteTagEnd;

	/* formatting carried by a single-character backward delete: typing
	 * at the exact position where the deletion ended takes the deleted
	 * character's formatting instead of the point's; any caret move
	 * (or intervening edit, which shifts the caret off the position)
	 * voids it by position mismatch */
	bool                m_bCarriedDelFmt;
	PP_AttrProp         m_apCarriedDelFmt;
	PT_DocPosition      m_posCarriedDelFmt;

public:
	bool registerDoubleBufferingObject(FV_ViewDoubleBuffering *obj);
	bool unregisterDoubleBufferingObject(FV_ViewDoubleBuffering *obj);
private:
	FV_ViewDoubleBuffering *m_pViewDoubleBufferingObject;

	std::queue<std::optional<UT_Rect>> m_drawQueue;

	/* Word "Go Back" (Shift+F5): the last few positions where the
	 * piece table reported a content edit, shifted as later edits
	 * move them.  m_posEditBurstEnd marks the end of the contiguous
	 * burst so continued typing merges into one remembered spot;
	 * m_posGoBackAnchor/m_posGoBackLast drive the repeat-press cycle. */
	std::vector<PT_DocPosition>	m_vecEditPoints;
	PT_DocPosition		m_posEditBurstEnd;
	UT_sint32			m_iGoBackIndex;
	PT_DocPosition		m_posGoBackAnchor;
	PT_DocPosition		m_posGoBackLast;

	// Draw/ink overlay state (wordcraft draw.*)
	FV_DrawMode         m_eDrawMode;
	bool                m_bHideInk;
	std::string         m_sInkColor[4];   /* indexed by FV_DrawMode */
	double              m_dInkWidth[4];   /* points */
	bool                m_bDrawDown;      /* gesture in progress */
	UT_sint32           m_iInkPage;       /* page the gesture started on */
	std::vector<std::pair<UT_sint32,UT_sint32>> m_inkPts;  /* page lu */
	std::vector<fl_FrameLayout *> m_lassoSel;
};
