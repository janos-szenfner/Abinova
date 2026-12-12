/* AbiSource
 *
 * Copyright (C) 2005 Daniel d'Andrada T. de Carvalho
 * Copyright (C) 2025-2026 Abinova contributors
 * <daniel.carvalho@indt.org.br>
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

#include <gsf/gsf.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "ut_types.h"
#include "ut_bytebuf.h"
#include "ODi_XMLRecorder.h"
// Abinova classes
class PD_Document;
class UT_String;

/**
 * One <text:changed-region> from the document's <text:tracked-changes>
 * list.  The region type decides the piece-table revision token
 * (+id/-id/!id) its body marks produce; deletions additionally carry
 * their removed content as recorded XML so it can be replayed at the
 * <text:change> mark position (ODF stores deleted content out-of-line
 * in the change list, unlike OOXML which keeps it inline).
 */
struct ODi_ChangeRegion {

	enum Type {
		Change_Insertion,
		Change_Deletion,
		Change_Format
	};

	Type          type = Change_Insertion;
	UT_uint32     revId = 0;
	// Inner XML of the region's <text:deletion> element (empty for
	// insertions and format changes).
	ODi_XMLRecorder deletion;
};

/**
 * Represents the <data> section of the resulting Abinova document from an
 * OpenDocument file import.
 */
class ODi_Abi_Data {

public:

    ODi_Abi_Data(PD_Document* pDocument, GsfInfile* pGsfInfile);

    /**
     * Adds an data item (<d> tag) in the Abinova document for the specified image.
     *
     * @param rDataId Receives the id that has been given to the added data item.
     * @param ppAtts The attributes of a <draw:image> element.
     */
    bool addImageDataItem(UT_String& rDataId, const gchar** ppAtts);

    bool addImageDataItemFromBuffer(UT_String& rDataId, const UT_ByteBufPtr& img_buf);

    bool addObjectDataItem(UT_String& rDataId, const gchar** ppAtts, int& pto_Type,
                           std::string* chartManifest = nullptr,
                           std::string* objectPath = nullptr);

private:

    bool _createImageDataItem(UT_String& rDataId, const UT_ByteBufPtr& img_buf);
    UT_Error _loadStream(GsfInfile* oo, const char* stream, const UT_ByteBufPtr& buf);
    void _splitDirectoryAndFileName(const gchar* pHRef, UT_String& dirName, UT_String& fileName) const;
    bool _collectObjectParts(GsfInfile* dir, const std::string& prefix,
                             std::vector<std::pair<std::string, UT_ByteBufPtr>>& parts);

    PD_Document* m_pAbiDocument;
    GsfInfile* m_pGsfInfile;

    // Stores all added data items id's, given its hrefs.
    // Used to avoid adding multiple data items for the same picture.
	typedef std::map<std::string, std::string> href_id_map_t;
    href_id_map_t m_href_to_id;

  public:
    std::set< std::string > m_openAnnotationNames;
    std::set< std::string > m_rangedAnnotationNames;

    // <text:tracked-changes> regions keyed by text:change-id, filled by
    // the TrackedChanges listener state and consumed by body marks.
    std::map< std::string, ODi_ChangeRegion > m_changeRegions;
};
