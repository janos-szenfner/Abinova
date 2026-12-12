/* AbiSource
 *
 * Copyright (C) 2002 Dom Lachowicz <cinamod@hotmail.com>
 * Copyright (C) 2004 Robert Staudinger <robsta@stereolyzer.net>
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

#ifndef _ODE_PICTURESWRITER_H_
#define _ODE_PICTURESWRITER_H_

#include <string>
#include <vector>
#include <utility>

#include <gsf/gsf.h>

// Abiword classes
class PD_Document;

/**
 * Class holding 1 static member. Its sole duty is to write
 * out any pictures from inside the Abi document to the
 * ODT pictures directory
 */
class ODe_PicturesWriter {
public:
    static bool writePictures(PD_Document* pDoc, GsfOutfile* pODT);
    static std::vector<std::string> odfChartObjectPaths(PD_Document* pDoc);
    static std::vector<std::pair<std::string, std::string>>
        odfChartObjectFiles(PD_Document* pDoc);
    static bool isOdfChartInternalItem(const char* name,
                                       const std::string& mimeType);
};

#endif //_ODE_PICTURESWRITER_H_
