//
// circle/string.h - Circle's CString on std::string (Linux host build)
//
#ifndef _circle_string_h
#define _circle_string_h

#include <circle/types.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <string>

class CString
{
public:
	CString (void)				{}
	CString (const char *pString)		: m_String (pString ? pString : "") {}

	operator const char * (void) const	{ return m_String.c_str (); }
	CString &operator = (const char *pString) { m_String = pString ? pString : ""; return *this; }

	size_t GetLength (void) const		{ return m_String.size (); }
	void Append (const char *pString)	{ m_String += pString; }
	int Compare (const char *pString) const	{ return strcmp (m_String.c_str (), pString); }

	void Format (const char *pFormat, ...) __attribute__ ((format (printf, 2, 3)))
	{
		va_list Args;
		va_start (Args, pFormat);
		FormatV (pFormat, Args);
		va_end (Args);
	}

	void FormatV (const char *pFormat, va_list Args)
	{
		char Buffer[1024];
		vsnprintf (Buffer, sizeof Buffer, pFormat, Args);
		m_String = Buffer;
	}

private:
	std::string m_String;
};

#endif
