#ifndef OFFLINEPROFILE_VALIDATION_H
#define OFFLINEPROFILE_VALIDATION_H

#include <stddef.h>
#include <string.h>

// Userinfo stores names in 64 bytes, including the terminator. Reject invalid
// UTF-8 rather than truncating a multibyte sequence on save or profile load.
inline bool OfflineProfileValidName( const char *name )
{
	if ( !name ) return false;
	const size_t length = strlen( name );
	if ( !length || length > 63 ) return false;
	bool visible = false;
	for ( size_t i = 0; i < length; )
	{
		const unsigned char c = (unsigned char)name[i++];
		if ( c < 0x20 || c == 0x7f || c == '=' ) return false;
		if ( c < 0x80 ) { if ( c != ' ' ) visible = true; continue; }
		unsigned int value;
		unsigned int minimum;
		size_t extra;
		if ( c >= 0xc2 && c <= 0xdf ) { value = c & 0x1f; minimum = 0x80; extra = 1; }
		else if ( c >= 0xe0 && c <= 0xef ) { value = c & 0x0f; minimum = 0x800; extra = 2; }
		else if ( c >= 0xf0 && c <= 0xf4 ) { value = c & 7; minimum = 0x10000; extra = 3; }
		else return false;
		if ( i + extra > length ) return false;
		while ( extra-- )
		{
			const unsigned char next = (unsigned char)name[i++];
			if ( ( next & 0xc0 ) != 0x80 ) return false;
			value = ( value << 6 ) | ( next & 0x3f );
		}
		if ( value < minimum || value > 0x10ffff || ( value >= 0xd800 && value <= 0xdfff ) || ( value >= 0x80 && value <= 0x9f ) ) return false;
		visible = true;
	}
	return visible;
}

inline bool OfflineProfileValidAccountId( const char *id )
{
	if ( !id || strlen( id ) != 22 || strncmp( id, "local-", 6 ) ) return false;
	for ( size_t i = 6; i < 22; ++i )
		if ( !( ( id[i] >= '0' && id[i] <= '9' ) || ( id[i] >= 'a' && id[i] <= 'f' ) ) ) return false;
	return true;
}

inline bool OfflineProfileValidAvatarId( const char *id )
{
	if ( !id || !id[0] || strlen( id ) > 63 || strstr( id, ".." ) ) return false;
	for ( const char *p = id; *p; ++p )
		if ( !( ( *p >= 'a' && *p <= 'z' ) || ( *p >= 'A' && *p <= 'Z' ) || ( *p >= '0' && *p <= '9' ) || *p == '_' || *p == '-' || ( p != id && *p == '.' ) ) ) return false;
	if ( !strcmp( id, "default" ) ) return true;
	const char *extension = strrchr( id, '.' );
	if ( !extension ) return false;
	char lower[5] = {};
	if ( strlen( extension ) != 4 ) return false;
	for ( int i = 0; i < 4; ++i ) lower[i] = extension[i] >= 'A' && extension[i] <= 'Z' ? extension[i] + 'a' - 'A' : extension[i];
	return !strcmp( lower, ".png" ) || !strcmp( lower, ".vtf" );
}

#endif
