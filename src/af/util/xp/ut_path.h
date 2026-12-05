/* AbiSource Program Utilities
 * Copyright (C) 1998-2000 AbiSource, Inc.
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

#include <glib.h>
#include <time.h>

#if defined(MAXPATHLEN) && !defined(PATH_MAX)
#define PATH_MAX MAXPATHLEN
#else
#include <limits.h>
#endif

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

/* GTK build supports platforms without PATH_MAX; we leave the warning in for
 * other platforms to avoid headaches
 */

#include "ut_types.h"
#include "ut_string_class.h"
#include "ut_go_file.h"
#include "ut_rand.h"

class UT_UTF8String;

// todo: deprecate me
ABI_EXPORT const char* UT_basename(const char* path);
/* non-const overload: basename of mutable storage is itself mutable */
inline char* UT_basename(char* path) {
	return const_cast<char*>(UT_basename(static_cast<const char*>(path)));  // NOSONAR cpp:S859 — const-overload idiom
}

ABI_EXPORT UT_UTF8String UT_go_basename(const char* uri);

// useful for win32, since we can't use the glib functions that return
// a file descriptor in msvc (not unless someone adds a g_close() function
// to glib
ABI_EXPORT std::string UT_createTmpFile(const std::string& prefix, const std::string& extension);

/* Map a document-controlled name (e.g. a data-item id or a strux id)
 * to a filesystem- and container-safe base name for use when exporting
 * it as a file name, zip member name, MIME header value or XML
 * attribute value: path separators, control bytes and quote/markup
 * characters are replaced, a leading '.' (hidden-file/parent-dir) is
 * neutralized, and the result is guaranteed non-empty. */
ABI_EXPORT std::string UT_sanitizeFileName(const char *name);

ABI_EXPORT bool UT_directoryExists(const char* dir);

ABI_EXPORT bool UT_isRegularFile(const char* filename);

ABI_EXPORT size_t UT_fileSize(const char * filename);

ABI_EXPORT time_t UT_mTime(const char* path);

ABI_EXPORT bool UT_legalizeFileName(std::string &filename);

