/* -*- mode: C++; tab-width: 4; c-basic-offset: 4; -*- */

/* Abinova: ie_imp_MHT - plugin for Multipart [X]HTML
 * 
 * Copyright (C) 2002 Francis James Franklin <fjf@alinameridon.com>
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


#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include <string>
#include <utility>
#include <vector>

// Abinova includes

#include "ut_assert.h"
#include "ut_debugmsg.h"
#include "ut_base64.h"
#include "ut_bytebuf.h"
#include "ut_hash.h"
#include "ut_vector.h"

#include "pd_Document.h"

#include "ie_impGraphic.h"
#include "ie_imp_MHT.h"
#include "ie_impexp_HTML.h"

#ifdef XHTML_HTML_TIDY_SUPPORTED
#include "tidyReader.h"
#endif
#ifdef XHTML_HTML_XML2_SUPPORTED
#include "ut_html.h"
#endif

/*****************************************************************/
/*****************************************************************/

IE_Imp_MHT_Sniffer::IE_Imp_MHT_Sniffer () :
	IE_ImpSniffer("AbiMHT::MHTML")
{
	// 
}

// supported suffixes
static IE_SuffixConfidence IE_Imp_MHT_Sniffer__SuffixConfidence[] = {
	{ "mht", 	UT_CONFIDENCE_GOOD 		},
	{ "mhtm", 	UT_CONFIDENCE_GOOD 		},
	{ "mhtml", 	UT_CONFIDENCE_GOOD 		},
	{ "", 	UT_CONFIDENCE_ZILCH 	}
};

const IE_SuffixConfidence * IE_Imp_MHT_Sniffer::getSuffixConfidence ()
{
	return IE_Imp_MHT_Sniffer__SuffixConfidence;
}

// supported mimetypes
static IE_MimeConfidence IE_Imp_MHT_Sniffer__MimeConfidence[] = {
	{ IE_MIME_MATCH_FULL, 	IE_MIMETYPE_RELATED, 	UT_CONFIDENCE_GOOD 	},
	{ IE_MIME_MATCH_FULL, 	"application/x-mimearchive", 	UT_CONFIDENCE_GOOD 	},
	{ IE_MIME_MATCH_FULL, 	"message/rfc822", 	UT_CONFIDENCE_SOSO 	},
	{ IE_MIME_MATCH_BOGUS, 	"", 					UT_CONFIDENCE_ZILCH }
};

const IE_MimeConfidence * IE_Imp_MHT_Sniffer::getMimeConfidence ()
{
	return IE_Imp_MHT_Sniffer__MimeConfidence;
}

static const char * s_strnstr (const char * haystack, UT_uint32 iNumbytes, const char * needle)
{
	UT_uint32 needle_length = static_cast<UT_uint32>(strlen (needle));  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction
	UT_uint32 i = 0;

	if (needle_length > iNumbytes) return nullptr;

	const char * ptr = haystack;
	const char * match = nullptr;

	while (i <= (iNumbytes - needle_length))
		{
			if (*ptr == *needle)
				if (strncmp (ptr, needle, needle_length) == 0)
					{
						match = ptr;
						break;
					}
			ptr++;
			i++;
		}
	return match;
}

static int s_hexval (char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

static std::string s_urlDecode (const char * s)
{
	std::string out;
	while (*s)
		{
			if (s[0] == '%' && s_hexval (s[1]) >= 0 && s_hexval (s[2]) >= 0)
				{
					out += static_cast<char>((s_hexval (s[1]) << 4) | s_hexval (s[2]));
					s += 3;
				}
			else out += *s++;
		}
	return out;
}

/* Normalize a Content-ID header value or a cid: reference for comparison:
 * trim surrounding whitespace and strip the RFC 2392 "<...>" msg-id
 * brackets that Content-ID values carry (and cid: URLs omit).
 */
static std::string s_normalizeCID (const char * s)
{
	while (*s == ' ' || *s == '\t') s++;
	std::string out (s);
	while (!out.empty() && (out.back() == ' ' || out.back() == '\t')) out.pop_back();
	if (out.size() >= 2 && out.front() == '<' && out.back() == '>')
		{
			out = out.substr (1, out.size() - 2);
			while (!out.empty() && (out.front() == ' ' || out.front() == '\t')) out.erase (0, 1);
			while (!out.empty() && (out.back() == ' ' || out.back() == '\t')) out.pop_back();
		}
	return out;
}

/* Scan the RFC 822 header block at the top of the buffer: a run of
 * "Field-Name: value" lines (folded continuations start with WSP) ended by
 * a blank line. Returns true and sets blockLen when every line before the
 * first blank line has a valid header shape — i.e. the buffer really is a
 * MIME message and not text that merely mentions MIME strings.
 */
static bool s_mimeHeaderBlock (const char * szBuf, UT_uint32 iNumbytes,
							   UT_uint32 & blockLen)
{
	blockLen = 0;
	UT_uint32 pos = 0;
	bool bSawHeader = false;

	while (pos < iNumbytes)
		{
			UT_uint32 linelen = 0;
			while (pos + linelen < iNumbytes &&
				   szBuf[pos + linelen] != '\r' && szBuf[pos + linelen] != '\n')
				linelen++;
			const char * line = szBuf + pos;

			if (linelen == 0)
				{
					blockLen = pos;
					return bSawHeader;
				}
			if (line[0] == ' ' || line[0] == '\t')
				{
					// folded continuation of the previous header
					if (!bSawHeader) return false;
				}
			else
				{
					const char * colon = static_cast<const char *>
						(memchr (line, ':', linelen));
					if (!colon || colon == line) return false;

					// header name: alnum + '-', tolerating stray WSP
					// before the colon (non-strict writers produce it)
					for (const char * p = line; p < colon; p++)
						if (!isalnum (static_cast<unsigned char>(*p)) &&
							*p != '-' && *p != ' ' && *p != '\t')
							return false;
					bSawHeader = true;
				}

			pos += linelen;
			if (pos < iNumbytes && szBuf[pos] == '\r') pos++;
			if (pos < iNumbytes && szBuf[pos] == '\n') pos++;
		}
	return false;
}

/* UT_MHTStream - self-contained MIME multipart parser for MHTML files
 * (RFC 2045/2046 multipart/related), replacing the obsolete libeps dependency.
 */

class UT_MHTStream
{
public:
	UT_MHTStream () :
		m_input(nullptr),
		m_size(0),
		m_rdPos(0),
		m_rdBase(0),
		m_partHeaderIdx(0),
		m_multipart(false),
		m_pendingBoundary(false),
		m_pendingClosing(false),
		m_pendingLevel(0)
	{
		//
	}

	bool open (GsfInput * input);
	void close ();

	const std::vector<std::pair<std::string,std::string> > & headers () const { return m_headers; }
	bool isMultipart () const { return m_multipart; }

	bool nextPart ();
	bool nextHeader (std::string & name, std::string & value);
	bool nextBody (gsf_off_t & start, gsf_off_t & len);
	bool pushNestedBoundary (const char * contentType);

private:
	bool readLine (std::string & out);
	bool isBoundaryLine (const std::string & line, size_t & lvl, bool & closing) const;
	void parseHeaders (std::vector<std::pair<std::string,std::string> > & out);
	static std::string getMIMEParam (const std::string & header, const char * param);

	// raw-input access -----------------------------------------------------
	// The archive is never slurped into memory: readLine serves header lines
	// from a small read-ahead window over the input, and part bodies are
	// located by scanning for delimiter lines (see scanBoundary) and returned
	// as input byte ranges.

	bool		fillReadBuf ();
	gsf_off_t	curPos () const { return m_rdBase + static_cast<gsf_off_t>(m_rdPos); }
	void		rewindTo (gsf_off_t off);
	gsf_off_t	readAt (gsf_off_t off, char * buf, gsf_off_t len);
	bool		matchAt (gsf_off_t pos, size_t lvl, gsf_off_t & end, bool & closing);
	bool		matchAny (gsf_off_t pos, size_t & lvl, gsf_off_t & end, bool & closing);
	bool		scanBoundary (gsf_off_t from, gsf_off_t & dStart, gsf_off_t & dEnd,
							  size_t & lvl, bool & closing);

	GsfInput *	m_input;	// borrowed — owned by the importer
	gsf_off_t	m_size;

	std::string	m_rd;			// read-ahead window [m_rdBase, m_rdBase+size)
	size_t		m_rdPos;		// consumed prefix of m_rd
	gsf_off_t	m_rdBase;		// absolute input offset of m_rd[0]

	std::vector<std::pair<std::string,std::string> > m_headers;
	std::vector<std::pair<std::string,std::string> > m_partHeaders;
	size_t m_partHeaderIdx;

	// delimiter stack ("--"+boundary), outermost first; back() is the
	// innermost multipart context — nested multipart parts push theirs
	std::vector<std::string> m_stack;
	bool m_multipart;

	bool m_pendingBoundary;
	bool m_pendingClosing;
	size_t m_pendingLevel;	// stack level the pending delimiter belongs to
};

static const gsf_off_t RD_CHUNK = 8192;
static const gsf_off_t SCAN_CHUNK = 65536;

/* Unbuffered absolute read: up to len bytes of the input at off.
 * Returns the byte count actually obtained. Seeks explicitly so it is
 * safe to interleave with the buffered line reader.
 */
gsf_off_t UT_MHTStream::readAt (gsf_off_t off, char * buf, gsf_off_t len)
{
	if (off < 0 || off >= m_size || len <= 0) return 0;
	if (len > m_size - off) len = m_size - off;

	gsf_input_seek (m_input, off, G_SEEK_SET);
	gsf_off_t got = 0;
	while (got < len)
		{
			gsf_off_t before = gsf_input_remaining (m_input);
			if (!gsf_input_read (m_input, static_cast<size_t>(len - got),
								 reinterpret_cast<guint8 *>(buf) + got)) break;
			gsf_off_t now = gsf_input_remaining (m_input);
			if (now >= before) break;
			got += before - now;
		}
	return got;
}

/* Refill the line-reader window with the next RD_CHUNK bytes when it is
 * fully consumed.
 */
bool UT_MHTStream::fillReadBuf ()
{
	if (m_rdPos < m_rd.size()) return true;

	gsf_off_t at = curPos ();
	if (at >= m_size) return false;

	gsf_off_t want = RD_CHUNK;
	if (want > m_size - at) want = m_size - at;

	m_rd.resize (static_cast<size_t>(want));
	m_rdPos = 0;
	gsf_off_t got = readAt (at, &m_rd[0], want);
	m_rd.resize (static_cast<size_t>(got));
	m_rdBase = at;
	return got > 0;
}

void UT_MHTStream::rewindTo (gsf_off_t off)
{
	m_rd.clear ();
	m_rdPos = 0;
	m_rdBase = off;
}

bool UT_MHTStream::open (GsfInput * input)
{
	m_input = input;
	gsf_input_seek (input, 0, G_SEEK_SET);

	m_size = gsf_input_remaining (input);
	if (m_size <= 0)
		{
			m_input = nullptr;
			return false;
		}

	rewindTo (0);
	parseHeaders (m_headers);

	for (auto & h : m_headers)
		{
			if (g_ascii_strcasecmp (h.first.c_str(), "content-type") != 0) continue;

			const std::string & ct = h.second;
			if (s_strnstr (ct.c_str(), static_cast<UT_uint32>(ct.size()), "multipart/"))
				{
					std::string b = getMIMEParam (ct, "boundary");
					if (!b.empty())
						{
							m_stack.push_back ("--" + b);
							m_multipart = true;
						}
				}
			break;
		}
	return true;
}

void UT_MHTStream::close ()
{
	m_input = nullptr;
	m_size = 0;
	m_rd.clear ();
	m_rdPos = 0;
	m_rdBase = 0;
	m_headers.clear ();
	m_partHeaders.clear ();
	m_stack.clear ();
	m_partHeaderIdx = 0;
	m_multipart = false;
	m_pendingBoundary = false;
	m_pendingClosing = false;
	m_pendingLevel = 0;
}

bool UT_MHTStream::readLine (std::string & out)
{
	out.clear ();
	while (true)
		{
			if (m_rdPos >= m_rd.size() && !fillReadBuf ())
				return !out.empty();

			size_t nl = m_rd.find ('\n', m_rdPos);
			if (nl == std::string::npos)
				{
					out.append (m_rd, m_rdPos, m_rd.size() - m_rdPos);
					m_rdPos = m_rd.size();
					continue;
				}
			out.append (m_rd, m_rdPos, nl - m_rdPos);
			m_rdPos = nl + 1;
			if (!out.empty() && out.back() == '\r') out.pop_back();
			return true;
		}
}

/* Check `line` against every boundary on the stack. When several levels
 * could match (a nested boundary string that begins with an ancestor's),
 * the longest delimiter wins — it is the more specific context.
 */
bool UT_MHTStream::isBoundaryLine (const std::string & line, size_t & lvl, bool & closing) const
{
	bool found = false;
	size_t best = 0;

	for (size_t i = 0; i < m_stack.size(); i++)
		{
			const std::string & boundary = m_stack[i];
			if (found && boundary.size() <= best) continue;
			if (line.size() < boundary.size()) continue;
			if (line.compare (0, boundary.size(), boundary) != 0) continue;

			bool c = false;
			const char * rest = line.c_str() + boundary.size();
			if (rest[0] == '-' && rest[1] == '-')
				{
					c = true;
					rest += 2;
				}
			while (*rest == ' ' || *rest == '\t') rest++;
			if (*rest != '\0') continue;

			lvl = i;
			closing = c;
			best = boundary.size();
			found = true;
		}
	return found;
}

void UT_MHTStream::parseHeaders (std::vector<std::pair<std::string,std::string> > & out)
{
	out.clear ();
	std::string line;

	while (true)
		{
			if (!readLine (line)) break;
			if (line.empty()) break;

			bool closing = false;
			size_t lvl = 0;
			if (isBoundaryLine (line, lvl, closing))
				{
					// a delimiter directly after headers (no blank line):
					// this part has no body — remember the already-consumed
					// delimiter so nextPart can pick it up
					m_pendingBoundary = true;
					m_pendingClosing = closing;
					m_pendingLevel = lvl;
					break;
				}

			if ((line[0] == ' ' || line[0] == '\t') && !out.empty())
				{
					// folded continuation line
					size_t i = 0;
					while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) i++;
					out.back().second += " ";
					out.back().second += line.substr (i);
					continue;
				}

			size_t colon = line.find (':');
			if (colon == std::string::npos) break;

			std::string name = line.substr (0, colon);
			std::string value = line.substr (colon + 1);

			while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) name.pop_back();
			size_t v = 0;
			while (v < value.size() && (value[v] == ' ' || value[v] == '\t')) v++;
			value.erase (0, v);

			out.emplace_back (name, value);
		}
}

std::string UT_MHTStream::getMIMEParam (const std::string & header, const char * param)
{
	size_t plen = strlen (param);  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction
	size_t i = 0;

	while (i + plen < header.size())
		{
			i = header.find (';', i);
			if (i == std::string::npos) break;
			i++;

			while (i < header.size() && (header[i] == ' ' || header[i] == '\t')) i++;
			if (i + plen >= header.size()) break;
			if (g_ascii_strncasecmp (header.c_str() + i, param, plen) != 0) continue;
			if (header[i + plen] != '=') continue;

			i += plen + 1;
			while (i < header.size() && (header[i] == ' ' || header[i] == '\t')) i++;

			if (i < header.size() && header[i] == '"')
				{
					size_t end = header.find ('"', i + 1);
					if (end == std::string::npos) end = header.size();
					return header.substr (i + 1, end - i - 1);
				}
			size_t end = i;
			while (end < header.size() && header[end] != ';' && header[end] != ' ' && header[end] != '\t') end++;
			return header.substr (i, end - i);
		}
	return std::string ();
}

/* Verify a delimiter line at absolute offset pos against stack level
 * `lvl`: the boundary string followed by an optional "--" close marker,
 * optional transport-padding WSP, then EOL or EOF. On success end is the
 * offset just past the line's EOL.
 */
bool UT_MHTStream::matchAt (gsf_off_t pos, size_t lvl, gsf_off_t & end, bool & closing)
{
	closing = false;
	const std::string & boundary = m_stack[lvl];
	const gsf_off_t blen = static_cast<gsf_off_t>(boundary.size());

	// compare the boundary bytes in bounded slabs (producer-chosen length)
	char buf[256];
	gsf_off_t off = 0;
	while (off < blen)
		{
			gsf_off_t n = blen - off;
			if (n > static_cast<gsf_off_t>(sizeof (buf))) n = sizeof (buf);
			if (readAt (pos + off, buf, n) != n) return false;
			if (memcmp (buf, boundary.data() + off, static_cast<size_t>(n)) != 0) return false;
			off += n;
		}

	gsf_off_t q = pos + blen;
	char c[2];
	if (readAt (q, c, 2) == 2 && c[0] == '-' && c[1] == '-')
		{
			closing = true;
			q += 2;
		}
	while (true)
		{
			if (readAt (q, c, 1) != 1)
				{
					end = q; // EOF right after the delimiter
					return true;
				}
			if (c[0] == ' ' || c[0] == '\t')
				{
					q++;
					continue;
				}
			if (c[0] == '\r')
				{
					q++;
					if (readAt (q, c, 1) == 1 && c[0] == '\n') q++;
					end = q;
					return true;
				}
			if (c[0] == '\n')
				{
					end = q + 1;
					return true;
				}
			return false;
		}
}

/* Try every boundary level at pos; when several match (a nested boundary
 * string that begins with an ancestor's), the LONGEST delimiter wins —
 * it is the more specific context. Equal-length matches keep the
 * outermost level (the parent context governs, per RFC 2046 5.1.1's
 * encapsulation rule).
 */
bool UT_MHTStream::matchAny (gsf_off_t pos, size_t & lvl, gsf_off_t & end, bool & closing)
{
	bool found = false;
	size_t best = 0;

	for (size_t i = 0; i < m_stack.size(); i++)
		{
			if (found && m_stack[i].size() <= best) continue;
			gsf_off_t e = pos;
			bool c = false;
			if (!matchAt (pos, i, e, c)) continue;
			lvl = i;
			end = e;
			closing = c;
			best = m_stack[i].size();
			found = true;
		}
	return found;
}

/* Scan the input from `from` for the next delimiter line of ANY stacked
 * boundary — a boundary string at a line start (first byte of the
 * archive counts) with a valid tail per matchAt. Returns the earliest
 * match: dStart = offset of the boundary bytes, dEnd = offset just past
 * the delimiter line's EOL, lvl = the stack level it belongs to; the
 * '\n' ending the previous line is left for the caller's body-end
 * computation.
 */
bool UT_MHTStream::scanBoundary (gsf_off_t from, gsf_off_t & dStart,
								 gsf_off_t & dEnd, size_t & lvl, bool & closing)
{
	gsf_off_t base = from;
	bool candidateNext = (from == 0);
	if (!candidateNext)
		{
			// `from` itself is a line start iff the preceding byte is '\n'
			char c;
			candidateNext = (readAt (from - 1, &c, 1) == 1 && c == '\n');
		}

	std::string chunk (static_cast<size_t>(SCAN_CHUNK), '\0');
	while (base < m_size)
		{
			gsf_off_t want = SCAN_CHUNK;
			if (want > m_size - base) want = m_size - base;

			gsf_off_t got = readAt (base, &chunk[0], want);
			if (got <= 0) break;

			const char * d = chunk.data();
			// every delimiter starts with "--"
			if (candidateNext && d[0] == '-' &&
				matchAny (base, lvl, dEnd, closing))
				{
					dStart = base;
					return true;
				}
			for (gsf_off_t i = 0; i < got; i++)
				{
					if (d[i] != '\n') continue;
					gsf_off_t cand = base + i + 1;
					if (cand >= m_size) break;
					if (i + 1 < got && d[i + 1] != '-') continue;
					if (matchAny (cand, lvl, dEnd, closing))
						{
							dStart = cand;
							return true;
						}
				}
			candidateNext = (d[got - 1] == '\n');
			base += got;
		}
	return false;
}

/* The current part's Content-Type is a multipart/* type — push its
 * boundary onto the stack so the nextPart walk descends into the nested
 * part list instead of skipping the whole body as one opaque blob
 * (Outlook/Word nest multipart/alternative inside multipart/related).
 * Returns false for non-multipart types and for a missing boundary
 * parameter (malformed — the body then scans past like any other
 * unrecognized part).
 */
bool UT_MHTStream::pushNestedBoundary (const char * contentType)
{
	if (contentType == nullptr) return false;
	if (strlen (contentType) < 10) return false;  // NOSONAR cpp:S5813 — audited safe: argument is terminated by construction
	if (g_ascii_strncasecmp (contentType, "multipart/", 10) != 0) return false;

	std::string b = getMIMEParam (contentType, "boundary");
	if (b.empty()) return false;

	m_stack.push_back ("--" + b);
	return true;
}

bool UT_MHTStream::nextPart ()
{
	if (!m_multipart) return false;

	while (true)
		{
			if (m_stack.empty()) return false;

			bool closing;
			size_t lvl;

			if (m_pendingBoundary)
				{
					// delimiter already consumed by parseHeaders/nextBody
					closing = m_pendingClosing;
					lvl = m_pendingLevel;
					m_pendingBoundary = false;
				}
			else
				{
					// scan for the next delimiter line (skips preamble /
					// skipped part bodies) — any stacked level may match
					gsf_off_t dStart, dEnd;
					if (!scanBoundary (curPos (), dStart, dEnd, lvl, closing))
						return false;
					rewindTo (dEnd);
				}

			// the delimiter belongs to context `lvl`; per RFC 2046 it
			// implicitly closes any deeper nested contexts
			m_stack.resize (lvl + 1);
			if (closing)
				{
					// this context ended — resume the walk at the parent
					m_stack.pop_back ();
					continue;
				}
			// separator at level lvl — a new part begins there
			m_partHeaders.clear ();
			m_partHeaderIdx = 0;
			parseHeaders (m_partHeaders);
			return true;
		}
}

bool UT_MHTStream::nextHeader (std::string & name, std::string & value)
{
	if (m_partHeaderIdx >= m_partHeaders.size()) return false;
	const auto & h = m_partHeaders[m_partHeaderIdx++];
	name = h.first;
	value = h.second;
	return true;
}

/* Return the current part's raw (undecoded) body as a byte range into the
 * archive input — no bytes are copied or held. Consumes the terminating
 * delimiter.
 */
bool UT_MHTStream::nextBody (gsf_off_t & start, gsf_off_t & len)
{
	start = -1;
	len = 0;
	if (!m_multipart || m_stack.empty() || m_pendingBoundary) return false;

	gsf_off_t bodystart = curPos ();

	gsf_off_t dStart, dEnd;
	size_t lvl;
	bool closing;
	if (!scanBoundary (bodystart, dStart, dEnd, lvl, closing))
		{
			// no further boundary — the rest of the archive is the body
			// (malformed input)
			start = bodystart;
			len = m_size - bodystart;
			rewindTo (m_size);
			return true;
		}

	// the CRLF preceding the delimiter belongs to it (RFC 2046 5.1.1)
	gsf_off_t bodyEnd = dStart;
	char c;
	if (bodyEnd > bodystart && readAt (bodyEnd - 1, &c, 1) == 1 && c == '\n')
		{
			bodyEnd--;
			if (bodyEnd > bodystart && readAt (bodyEnd - 1, &c, 1) == 1 && c == '\r')
				bodyEnd--;
		}

	start = bodystart;
	len = bodyEnd - bodystart;
	rewindTo (dEnd);
	m_pendingBoundary = true;
	m_pendingClosing = closing;
	m_pendingLevel = lvl;
	return true;
}

UT_Confidence_t IE_Imp_MHT_Sniffer::recognizeContents (const char * szBuf, UT_uint32 iNumbytes)
{
	// A well-formed RFC 822 header block declaring multipart/related with an
	// (x)html document type is definitive MHTML — plain-text matchers (text,
	// markdown) must not win over it just because a boundary string or
	// escaped markup happens to look like their syntax.
	UT_uint32 hdrLen = 0;
	if (s_mimeHeaderBlock (szBuf, iNumbytes, hdrLen) &&
		s_strnstr (szBuf, hdrLen, IE_MIMETYPE_RELATED) &&
		(s_strnstr (szBuf, hdrLen, IE_MIMETYPE_HTML) ||
		 s_strnstr (szBuf, hdrLen, IE_MIMETYPE_XHTML)))
		{
			return UT_CONFIDENCE_PERFECT;
		}

	if (s_strnstr (szBuf, iNumbytes, IE_MIMETYPE_RELATED))
		if (s_strnstr (szBuf, iNumbytes, IE_MIMETYPE_HTML) ||
			s_strnstr (szBuf, iNumbytes, IE_MIMETYPE_XHTML))
			{
				return UT_CONFIDENCE_GOOD;
			}
	return UT_CONFIDENCE_ZILCH;
}

UT_Error IE_Imp_MHT_Sniffer::constructImporter (PD_Document * pDocument, IE_Imp ** ppie)
{
	IE_Imp_MHT * p = new IE_Imp_MHT (pDocument);
	*ppie = p;
	return UT_OK;
}

bool IE_Imp_MHT_Sniffer::getDlgLabels (const char ** pszDesc, const char ** pszSuffixList,
										IEFileType * ft)
{
	*pszDesc = "MHTML (.mht, .mhtm, .mhtml)";
	*pszSuffixList = "*.mht;*.mhtm;*.mhtml";
	*ft = getFileType ();
	return true;
}

/*****************************************************************/
/*****************************************************************/

IE_Imp_MHT::IE_Imp_MHT (PD_Document * pDocument) :
	IE_Imp_XHTML(pDocument),
	m_document(0)
{
	//
}

IE_Imp_MHT::~IE_Imp_MHT ()
{
	for (UT_Multipart * _utv_p : m_parts) { if (_utv_p) delete(_utv_p); };
}

UT_Error IE_Imp_MHT::_loadFile (GsfInput * input)
{
	UT_MHTStream stream;

	// the input must outlive the part walk — part bodies are read lazily
	// from it during the XHTML/HTML4 import below
	if (m_input.get() != input)
		{
			g_object_ref (input);
			m_input.reset (input);
		}

	if (!stream.open (input))
		{
			UT_DEBUGMSG(("Unable to read MHTML stream!\n"));
			return UT_IE_BOGUSDOCUMENT;
		}

	bool bValid = false;

	for (const auto & h : stream.headers ())
		{
			const char * name = h.first.c_str();
			const char * data = h.second.c_str();

			if (g_ascii_strcasecmp (name, "content-type") == 0)
				{
					UT_uint32 length = static_cast<UT_uint32>(h.second.size());
					if (s_strnstr (data, length, IE_MIMETYPE_RELATED))
						if (s_strnstr (data, length, IE_MIMETYPE_HTML) ||
							s_strnstr (data, length, IE_MIMETYPE_XHTML))
							{
								bValid = true;
							}
				}
		}
	if (!stream.isMultipart ()) bValid = false;

	UT_Error import_status = UT_OK;

	if (bValid)
		{
			while (stream.nextPart ())
				{
					UT_Multipart * part = importMultipart (stream);
					if (part == 0) break;

					if (part->isXHTML () || part->isHTML4 ())
						{
							if (m_document)
								{
									UT_DEBUGMSG(("Multipart HTML document has multiple HTML regions!\n"));
									DELETEP(part);
									import_status = UT_IE_BOGUSDOCUMENT;
									break;
								}
							m_document = part;
						}
					m_parts.push_back (part);
				}
		}
	stream.close ();

	if (m_document == 0)
		{
			UT_DEBUGMSG(("Multipart HTML document has no HTML regions!\n"));
			import_status = UT_IE_BOGUSDOCUMENT;
		}
	if (import_status == UT_OK)
		{
			if (m_document->isXHTML ())
				{
					import_status = importXHTML ();
				}
			else if (m_document->isHTML4 ())
				{
					import_status = importHTML4 ();
				}
			else import_status = UT_ERROR;
		}
	return import_status;
}

FG_ConstGraphicPtr IE_Imp_MHT::importImage(const gchar * szSrc)
{
	bool bContentID = (g_ascii_strncasecmp (szSrc, "cid:", 4) == 0);

	// decode %-escapes in the reference — cid: and location URLs arrive
	// URL-encoded per RFC 2392 / RFC 2557
	const std::string wanted = s_urlDecode (szSrc + (bContentID ? 4 : 0));

	UT_Multipart * part = 0;

	UT_uint32 count = static_cast<UT_uint32>(m_parts.size ());
	for (UT_uint32 i = 0; i < count; i++)
		{
			UT_Multipart * ptr = m_parts[i];
			if (!ptr->isImage ()) continue;

			if (bContentID && ptr->contentID ())
				{
					// Content-ID is a msg-id ("<id>"), the cid: reference
					// drops the brackets — compare full normalized strings
					if (wanted == s_normalizeCID (ptr->contentID ()))
						{
							part = ptr;
							break;
						}
				}
			if (ptr->contentLocation ())
				{
					const std::string loc = s_urlDecode (ptr->contentLocation ());
					// exact match, or the part's absolute location ending in
					// the document's relative reference (Word writes
					// file:///... locations against bare filenames)
					if (loc == wanted ||
						(loc.size() > wanted.size() && !wanted.empty() &&
						 loc.compare (loc.size() - wanted.size(), std::string::npos,
									  wanted) == 0 &&
						 loc[loc.size() - wanted.size() - 1] == '/'))
						{
							part = ptr;
							break;
						}
				}
		}
	if (part == 0)
		{
			UT_DEBUGMSG(("Multipart HTML: importImage: `%s' not an image, or not in archive\n",szSrc));
			return 0;
		}

	UT_Multipart * vol_part = part;

	if (!loadPartBody (vol_part))
		{
			UT_DEBUGMSG(("Multipart HTML: importImage: `%s' - image in archive but not (or no longer?) loaded!\n",szSrc));
			return 0;
		}

	const UT_ConstByteBufPtr & pBB = vol_part->getBuffer();
	if (!pBB)
		{
			UT_DEBUGMSG(("Multipart HTML: importImage: `%s' - image in archive but not (or no longer?) loaded!\n",szSrc));
			return 0;
		}
	if (pBB->getLength () == 0)
		{
			UT_DEBUGMSG(("Multipart HTML: importImage: `%s' - image in archive but has no size!\n",szSrc));
			return 0;
		}

	IE_ImpGraphic * pieg = 0;
	if (IE_ImpGraphic::constructImporter (pBB, IEGFT_Unknown, &pieg) != UT_OK)
		{
			UT_DEBUGMSG(("unable to construct image importer!\n"));
			return 0;
		}
	if (pieg == 0) return 0;

	FG_ConstGraphicPtr pfg;
	UT_Error import_status = pieg->importGraphic (vol_part->detachBuffer (), pfg);
	delete pieg;
	if (import_status != UT_OK)
		{
			UT_DEBUGMSG(("unable to import image!\n"));
			return 0;
		}
	UT_DEBUGMSG(("image loaded successfully\n"));

	return pfg;
}

UT_Error IE_Imp_MHT::importXHTML ()
{
	if (!loadPartBody (m_document)) return UT_ERROR;

	// the document part is decoded in memory; IE_Imp_XML parses
	// buffers directly, so no UT_XML::Reader is needed here
	const UT_Byte * buffer = m_document->getBuffer()->getPointer (0);
	UT_uint32 length = m_document->getBuffer()->getLength ();

	return IE_Imp_XHTML::importFile (reinterpret_cast<const char *>(buffer), length);
}

UT_Error IE_Imp_MHT::importHTML4 ()
{
	UT_Error e = UT_ERROR;

	if (!loadPartBody (m_document)) return e;  // NOSONAR cpp:S3923 — identical-outcome artifact of this build config: with both HTML backends compiled out every path returns e; in feature-enabled configs the branches differ

#if defined(XHTML_HTML_TIDY_SUPPORTED) || defined(XHTML_HTML_XML2_SUPPORTED)
	const UT_Byte * buffer = m_document->getBuffer()->getPointer (0);
	UT_uint32 length = m_document->getBuffer()->getLength ();
#endif

#ifdef XHTML_HTML_TIDY_SUPPORTED
	// run libtidy over the buffer, then import the resulting XHTML
	TidyReader reader(buffer,length);
	if (reader.openFile (""))
		{
			std::string tidied;
			char chunk[4096];
			UT_uint32 n;
			while ((n = reader.readBytes (chunk, sizeof (chunk))) > 0)
				tidied.append (chunk, n);
			reader.closeFile ();

			if (!tidied.empty())
				e = IE_Imp_XHTML::importFile (tidied.c_str(), static_cast<UT_uint32>(tidied.size()));
		}
#endif
#ifdef XHTML_HTML_XML2_SUPPORTED
	UT_HTML parser;
	setParser (&parser);

	e = IE_Imp_XHTML::importFile (reinterpret_cast<const char *>(buffer), length);

	setParser (0);
#endif
	return e;
}

/* Materialise a part's recorded body range from the archive input and run
 * it through the Content-Transfer-Encoding decoder. Called lazily — the
 * document part before parsing, image parts when importImage resolves
 * them — so bodies the document never references are never read at all.
 */
bool IE_Imp_MHT::loadPartBody (UT_Multipart * part)
{
	if (part->isLoaded ()) return true;
	part->setLoaded ();

	gsf_off_t start = -1, len = 0;
	if (!part->bodyRange (start, len) || start < 0 || len <= 0) return true;
	if (m_input.get() == nullptr) return false;
	if (len > static_cast<gsf_off_t>(UT_MAX_ARCHIVE_MEMBER_SIZE))
		{
			UT_DEBUGMSG(("Multipart HTML: part body too large (%lld bytes)!\n",
						 static_cast<long long>(len)));
			return false;
		}

	std::string raw (static_cast<size_t>(len), '\0');
	gsf_input_seek (m_input.get(), start, G_SEEK_SET);
	gsf_off_t got = 0;
	while (got < len)
		{
			gsf_off_t before = gsf_input_remaining (m_input.get());
			if (!gsf_input_read (m_input.get(), static_cast<size_t>(len - got),
								 reinterpret_cast<guint8 *>(&raw[got]))) break;
			gsf_off_t now = gsf_input_remaining (m_input.get());
			if (now >= before) break;
			got += before - now;
		}
	raw.resize (static_cast<size_t>(got));
	if (got == 0) return true;

	if (!part->append (raw.data(), static_cast<UT_uint32>(got)))
		{
			UT_DEBUGMSG(("Multipart HTML: loadPartBody: failed to decode part body!\n"));
			return false;
		}
	return true;
}

UT_Multipart * IE_Imp_MHT::importMultipart (UT_MHTStream & stream)
{
	UT_Multipart * part = new UT_Multipart;
	if (part == 0) return 0;

	std::string name, value;

	while (stream.nextHeader (name, value))
		part->insert (name.c_str(), value.c_str());

	if (stream.pushNestedBoundary (part->contentType ()))
		{
			// multipart/* container — its body is itself a part list which
			// the nextPart loop now descends into (Outlook/Word nest
			// multipart/alternative inside multipart/related); the
			// container has no body of its own to store
			return part;
		}

	bool bLoad = (part->isImage () || part->isXHTML () || part->isHTML4 ());

	if (bLoad)
		{
			// remember where the raw body lives in the input; decoding is
			// deferred to loadPartBody
			gsf_off_t start = -1, len = 0;
			if (stream.nextBody (start, len) && len > 0)
				part->setBodyRange (start, len);
		}
	return part;
}

UT_Multipart::UT_Multipart () :
	m_buf(new UT_ByteBuf),
	m_location(0),
	m_id(0),
	m_type(0),
	m_encoding(0),
	m_cte(cte_other),
	m_ct(ct_other),
	m_b64length(0),
	m_bodyStart(-1),
	m_bodyLen(0),
	m_bLoaded(false)
{
	// 
}

UT_Multipart::~UT_Multipart ()
{
	clear ();
}

bool UT_Multipart::insert (const char * name, const char * value)
{
	if (( name == 0) || ( value == 0)) return false;
	if ((*name == 0) || (*value == 0)) return false;

	char * new_value = g_strdup (value);
	if (new_value == 0) return false;

	if (!m_map.emplace (name, new_value).second)
		{
			FREEP(new_value);
			return false;
		}

	if (g_ascii_strcasecmp (name, "content-transfer-encoding") == 0)
		{
			m_encoding = new_value;

			if (g_ascii_strcasecmp (new_value, "base64") == 0)
				{
					m_cte = cte_base64;
				}
			else if (g_ascii_strcasecmp (new_value, "quoted-printable") == 0)
				{
					m_cte = cte_quoted;
				}
			else m_cte = cte_other;
		}
	else if (g_ascii_strcasecmp (name, "content-location") == 0)
		{
			m_location = new_value;
		}
	else if (g_ascii_strcasecmp (name, "content-id") == 0)
		{
			m_id = new_value;
		}
	else if (g_ascii_strcasecmp (name, "content-type") == 0)
		{
			m_type = new_value;

			if (strncmp (new_value, IE_MIMETYPE_HTML, strlen (IE_MIMETYPE_HTML)) == 0)
				{
					m_ct = ct_html4;
				}
			else if (strncmp (new_value, IE_MIMETYPE_XHTML, strlen (IE_MIMETYPE_XHTML)) == 0)
				{
					m_ct = ct_xhtml;
				}
			else if (strncmp (new_value, "image/", 6) == 0)
				{
					m_ct = ct_image;
				}
			else m_ct = ct_other;
		}
	return true;
}

void UT_Multipart::setBodyRange (gsf_off_t start, gsf_off_t len)
{
	m_bodyStart = start;
	m_bodyLen = len;
}

bool UT_Multipart::bodyRange (gsf_off_t & start, gsf_off_t & len) const
{
	start = m_bodyStart;
	len = m_bodyLen;
	return (m_bodyStart >= 0 && m_bodyLen > 0);
}

const char * UT_Multipart::lookup (const char * name)
{
	if ( name == 0) return 0;
	if (*name == 0) return 0;

	auto it = m_map.find (name);
	return (it == m_map.end ()) ? nullptr : it->second;
}

/* Append the raw (undecoded) body of a part; bytes are decoded per the
 * part's Content-Transfer-Encoding. Raw/7bit/8bit/binary bodies are stored
 * verbatim — no line re-wrapping.
 */
bool UT_Multipart::append (const char * buffer, UT_uint32 length)
{
	if (m_buf == 0) return false;

	if ((buffer == 0) || (length == 0)) return true; // ??

	if (isBase64 ()) return append_Base64 (buffer, length);
	if (isQuoted ()) return append_Quoted (buffer, length);

	return m_buf->append (reinterpret_cast<const UT_Byte *>(buffer), length);
}

bool UT_Multipart::append_Base64 (const char * buffer, UT_uint32 length)
{
	bool success = true;

	char binbuffer[60];

	const char * bufptr = buffer;
	const char * bufend = buffer + length;

	while (bufptr < bufend)
		{
			char c = *bufptr++;
			bool bEnd = (c == '=');

			unsigned char u = static_cast<unsigned char>(c);
			if (isspace (static_cast<int>( u))) continue;

			m_b64buffer[m_b64length++] = c;

			bool bFlush = (m_b64length == 80) || bEnd ||
						  ((bufptr == bufend) && m_b64length && ((m_b64length & 0x03) == 0));
			if (bFlush)
				{
					const char * b64bufptr = m_b64buffer;

					char * binbufptr = binbuffer;
					size_t binlength = sizeof (binbuffer);

					if (!UT_UTF8_Base64Decode (binbufptr, binlength, b64bufptr, m_b64length))
						success = false;
					if (m_b64length) memmove (m_b64buffer, b64bufptr, m_b64length);

					if (m_b64length > 3)
						{
							UT_DEBUGMSG(("Multipart HTML: append_Base64: oddness while decoding!\n"));
							success = false;
						}
					if (binlength < sizeof (binbuffer))
						if (!m_buf->append (reinterpret_cast<UT_Byte *>(binbuffer), static_cast<UT_uint32>(sizeof (binbuffer) - binlength))) success = false;
				}
			if (bEnd || !success) break;
		}
	return success;
}

/* Decode a whole quoted-printable body (RFC 2045 6.7): =XX hex escapes and
 * =<CRLF>/=<LF> soft line breaks. A truncated or non-hex escape is emitted
 * literally rather than reading past the buffer.
 */
bool UT_Multipart::append_Quoted (const char * buffer, UT_uint32 length)
{
	std::string out;
	out.reserve (length);

	const char * bufptr = buffer;
	const char * bufend = buffer + length;

	while (bufptr < bufend)
		{
			char c = *bufptr;
			if (c != '=')
				{
					out += c;
					bufptr++;
					continue;
				}
			if (bufptr + 1 == bufend) break; // trailing '=' — soft break at EOF
			if (bufptr[1] == '\r' || bufptr[1] == '\n')
				{
					bufptr++;
					if (*bufptr == '\r')
						{
							bufptr++;
							if (bufptr < bufend && *bufptr == '\n') bufptr++;
						}
					else bufptr++;
					continue; // soft line break
				}
			if (bufptr + 2 >= bufend)
				{
					// '=' followed by a single trailing char — not a valid escape
					out += c;
					bufptr++;
					continue;
				}
			int hi = s_hexval (bufptr[1]);
			int lo = s_hexval (bufptr[2]);
			if (hi < 0 || lo < 0)
				{
					out += c; // invalid escape — literal '='
					bufptr++;
					continue;
				}
			out += static_cast<char>((hi << 4) | lo);
			bufptr += 3;
		}
	return m_buf->append (reinterpret_cast<const UT_Byte *>(out.data()), static_cast<UT_uint32>(out.size()));
}

UT_ByteBufPtr && UT_Multipart::detachBuffer ()
{
    return std::move(m_buf);
}

void UT_Multipart::clear ()
{
	// values are g_strdup'd - must go through g_free, not C++ delete
	for (auto & pair : m_map)
		g_free (pair.second);
	m_map.clear ();

	if (m_buf) m_buf->truncate (0);

	m_bodyStart = -1;
	m_bodyLen = 0;
	m_bLoaded = false;
}
