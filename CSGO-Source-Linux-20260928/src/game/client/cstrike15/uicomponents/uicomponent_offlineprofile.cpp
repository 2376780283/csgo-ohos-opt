#include "cbase.h"
#include "uicomponent_offlineprofile.h"
#include "uicomponent_gamestate.h"
#include "imageutils.h"
#include "vtf/vtf.h"
#include "tier1/checksum_crc.h"
#include "inetchannelinfo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>

#include <tier0/memdbgon.h>

PANORAMA_COMPONENT_API_DEF_BEGIN( CUiComponent_OfflineProfile )
#define OFFLINE_PROFILE_API( result, method ) PANORAMA_COMPONENT_MARSHALL_HELPER_FUNCTION_API_DEF( result, method, CUiComponent_OfflineProfile )
OFFLINE_PROFILE_API( string, GetLicenseType )
OFFLINE_PROFILE_API( string, GetLocalAccountId )
OFFLINE_PROFILE_API( string, GetPlayerName )
OFFLINE_PROFILE_API( string, GetAvatarId )
OFFLINE_PROFILE_API( string, GetAvatarFiles )
OFFLINE_PROFILE_API( string, GetAvatarPreview )
OFFLINE_PROFILE_API( bool, SaveProfile )
OFFLINE_PROFILE_API( bool, IsLocalPlayerRow )
OFFLINE_PROFILE_API( string, GetSessionState )
OFFLINE_PROFILE_API( bool, SetSessionState )
#undef OFFLINE_PROFILE_API
PANORAMA_COMPONENT_API_DEF_END( CUiComponent_OfflineProfile )

UI_COMPONENT_API_DEF_COMMON( CUiComponent_OfflineProfile, OfflineProfile )

#include "offlineprofile_validation.h"

static const char *OfflineProfilePath( bool temporary )
{
	static char path[ 1024 ];
	const char *root = getenv( "CSGO_OFFLINE_PROFILE_DIR" );
	if ( !root || !root[ 0 ] ) root = getenv( "USRLOCALCSGO" );
	if ( !root || !root[ 0 ] ) root = "csgo/local";
	V_snprintf( path, sizeof( path ), "%s/offline_profile%s.kv", root, temporary ? ".tmp" : "" );
	return path;
}

CUiComponent_OfflineProfile::CUiComponent_OfflineProfile() : m_loaded( false )
{
	V_strncpy( m_sessionState, "idle", sizeof( m_sessionState ) );
	m_launchRequestedAt = 0;
	V_strncpy( m_accountId, "local-csgo-default", sizeof( m_accountId ) );
	V_strncpy( m_playerName, "Local Player", sizeof( m_playerName ) );
	V_strncpy( m_avatarId, "default", sizeof( m_avatarId ) );
}

CUiComponent_OfflineProfile::~CUiComponent_OfflineProfile() {}

bool CUiComponent_OfflineProfile::Load()
{
	if ( m_loaded ) return true;
	m_loaded = true;
	FILE *file = fopen( OfflineProfilePath( false ), "r" );
	if ( !file )
	{
		unsigned char randomId[ 8 ] = {};
		FILE *random = fopen( "/dev/urandom", "rb" );
		if ( random ) { const bool readId = fread( randomId, 1, sizeof( randomId ), random ) == sizeof( randomId ); fclose( random ); if ( !readId ) memset( randomId, 0, sizeof( randomId ) ); }
		bool allZero = true;
		for ( int i = 0; i < sizeof( randomId ); ++i ) if ( randomId[i] ) allZero = false;
		if ( !random || allZero )
		{
			const unsigned int seed = (unsigned int)Plat_FloatTime() ^ (unsigned int)getpid() ^ (unsigned int)(uintptr_t)this;
			const CRC32_t fallbackId = CRC32_ProcessSingleBuffer( &seed, sizeof( seed ) );
			memcpy( randomId, &fallbackId, sizeof( fallbackId ) );
			memcpy( randomId + sizeof( fallbackId ), &seed, sizeof( seed ) );
		}
		V_snprintf( m_accountId, sizeof( m_accountId ), "local-%02x%02x%02x%02x%02x%02x%02x%02x", randomId[0], randomId[1], randomId[2], randomId[3], randomId[4], randomId[5], randomId[6], randomId[7] );
		Save();
		return true;
	}
	char line[ 256 ];
	while ( fgets( line, sizeof( line ), file ) )
	{
		// Discard the entire oversized record, including any apparent keys in its tail.
		if ( !strchr( line, '\n' ) && !feof( file ) )
		{
			int c;
			while ( ( c = fgetc( file ) ) != '\n' && c != EOF ) {}
			continue;
		}
		char *equal = strchr( line, '=' );
		if ( !equal ) continue;
		*equal++ = '\0';
		char *end = equal + strlen( equal );
		while ( end > equal && ( end[-1] == '\n' || end[-1] == '\r' ) ) *--end = '\0';
		if ( !strcmp( line, "account_id" ) && OfflineProfileValidAccountId( equal ) ) V_strncpy( m_accountId, equal, sizeof( m_accountId ) );
		else if ( !strcmp( line, "player_name" ) && OfflineProfileValidName( equal ) ) V_strncpy( m_playerName, equal, sizeof( m_playerName ) );
		else if ( !strcmp( line, "avatar_id" ) && OfflineProfileValidAvatarId( equal ) ) V_strncpy( m_avatarId, equal, sizeof( m_avatarId ) );
	}
	fclose( file );
	if ( !V_strcmp( m_accountId, "local-csgo-default" ) )
	{
		unsigned int seed = (unsigned int)Plat_FloatTime() ^ (unsigned int)getpid() ^ (unsigned int)(uintptr_t)this;
		CRC32_t identity = CRC32_ProcessSingleBuffer( &seed, sizeof( seed ) );
		V_snprintf( m_accountId, sizeof( m_accountId ), "local-%08x%08x", (unsigned int)identity, seed );
		Save();
	}
	return true;
}

bool CUiComponent_OfflineProfile::Save()
{
	char directory[1024];
	V_strncpy( directory, OfflineProfilePath( false ), sizeof( directory ) );
	char *separator = strrchr( directory, '/' );
	if ( separator )
	{
		*separator = '\0';
		if ( directory[0] && g_pFullFileSystem ) g_pFullFileSystem->CreateDirHierarchy( directory );
	}
	FILE *file = fopen( OfflineProfilePath( true ), "w" );
	if ( !file ) return false;
	const int written = fprintf( file, "version=1\naccount_id=%s\nplayer_name=%s\navatar_id=%s\n", m_accountId, m_playerName, m_avatarId );
	const bool flushed = written > 0 && fflush( file ) == 0;
	const bool closed = fclose( file ) == 0;
	if ( !flushed || !closed ) return false;
	char temporary[1024];
	V_strncpy( temporary, OfflineProfilePath( true ), sizeof( temporary ) );
	return rename( temporary, OfflineProfilePath( false ) ) == 0;
}

const char *CUiComponent_OfflineProfile::SessionStateValue()
{
	if ( engine && engine->IsInGame() )
	{
		INetChannelInfo *channel = engine->GetNetChannelInfo();
		const bool local = channel && channel->IsLoopback() && !engine->IsPlayingDemo() && !engine->IsHLTV();
		V_strncpy( m_sessionState, local ? "in-game" : "idle", sizeof( m_sessionState ) );
		m_launchRequestedAt = 0;
	}
	else if ( engine && engine->IsDrawingLoadingImage() && m_launchRequestedAt > 0 )
	{
		V_strncpy( m_sessionState, "loading", sizeof( m_sessionState ) );
	}
	else if ( !V_strcmp( m_sessionState, "in-game" ) || !V_strcmp( m_sessionState, "loading" ) )
	{
		V_strncpy( m_sessionState, "configuration", sizeof( m_sessionState ) );
		m_launchRequestedAt = 0;
	}
	else if ( m_launchRequestedAt > 0 && Plat_FloatTime() - m_launchRequestedAt > 30.0 )
	{
		// A submitted command is not proof that a map was loaded.
		V_strncpy( m_sessionState, "configuration", sizeof( m_sessionState ) );
		m_launchRequestedAt = 0;
	}
	return m_sessionState;
}

bool CUiComponent_OfflineProfile::SetSessionStateValue( const char *state )
{
	if ( !state || !getenv( "CSGO_OFFLINE_PROFILE_DIR" ) ) return false;
	if ( V_strcmp( state, "idle" ) && V_strcmp( state, "configuration" ) && V_strcmp( state, "launch-requested" ) ) return false;
	V_strncpy( m_sessionState, state, sizeof( m_sessionState ) );
	m_launchRequestedAt = !V_strcmp( state, "launch-requested" ) ? Plat_FloatTime() : 0;
	return true;
}

UI_COMPONENT_FUNCTION_IMPL( CUiComponent_OfflineProfile, GetSessionState )
{ pui->Params_SetResult( obj, GetInstance()->SessionStateValue() ); }
UI_COMPONENT_FUNCTION_IMPL( CUiComponent_OfflineProfile, SetSessionState )
{
	if ( pui->Params_GetNumArgs( obj ) != 1 || pui->Params_GetArgType( obj, 0 ) != IUIMarshalHelper::VT_String ) { pui->Params_SetResult( obj, false ); return; }
	pui->Params_SetResult( obj, GetInstance()->SetSessionStateValue( pui->Params_GetArgAsString( obj, 0 ) ) );
}

void CUiComponent_OfflineProfile::ApplyLocalPlayerName()
{
	// Do not change identity on a remote server. This is local userinfo, not Steam authentication.
	const char *offlineRoot = getenv( "CSGO_OFFLINE_PROFILE_DIR" );
	if ( !engine || !offlineRoot || !offlineRoot[0] ) return;
	INetChannelInfo *channel = engine->GetNetChannelInfo();
	if ( engine->IsConnected() && ( !channel || !channel->IsLoopback() ) ) return;
	Load();
	ConVarRef name( "name" );
	if ( name.IsValid() && V_strcmp( name.GetString(), m_playerName ) ) name.SetValue( m_playerName );
}

const char *CUiComponent_OfflineProfile::LocalAccountIdValue() { Load(); return m_accountId; }
const char *CUiComponent_OfflineProfile::PlayerNameValue() { Load(); return m_playerName; }
const char *CUiComponent_OfflineProfile::AvatarIdValue() { Load(); return m_avatarId; }

const char *CUiComponent_OfflineProfile::GetAvatarFilesValue()
{
	m_avatarFiles[ 0 ] = '\0';
	FileFindHandle_t handle = FILESYSTEM_INVALID_FIND_HANDLE;
	const char *file = g_pFullFileSystem->FindFirstEx( "materials/vgui/logo/*", "GAME", &handle );
	for ( ; file; file = g_pFullFileSystem->FindNext( handle ) )
	{
		if ( g_pFullFileSystem->FindIsDirectory( handle ) ) continue;
		const char *extension = V_GetFileExtension( file );
		if ( !extension || ( V_stricmp( extension, "png" ) && V_stricmp( extension, "vtf" ) ) ) continue;
		bool valid = file[ 0 ] != '\0';
		for ( const char *p = file; *p; ++p ) if ( !isalnum( (unsigned char)*p ) && *p != '_' && *p != '-' && *p != '.' ) valid = false;
		if ( !valid || V_strstr( file, ".." ) || V_strlen( file ) >= sizeof( m_avatarId ) ) continue;
		const int used = V_strlen( m_avatarFiles );
		const int length = V_strlen( file );
		if ( used + length + 2 >= sizeof( m_avatarFiles ) ) break;
		if ( used ) V_strncat( m_avatarFiles, "\n", sizeof( m_avatarFiles ), COPY_ALL_CHARACTERS );
		V_strncat( m_avatarFiles, file, sizeof( m_avatarFiles ), COPY_ALL_CHARACTERS );
	}
	if ( handle != FILESYSTEM_INVALID_FIND_HANDLE ) g_pFullFileSystem->FindClose( handle );
	return m_avatarFiles;
}


bool CUiComponent_OfflineProfile::SaveProfile( const char *name, const char *avatarId )
{
	Load();
	if ( !OfflineProfileValidName( name ) || !OfflineProfileValidAvatarId( avatarId ) ) return false;
	if ( V_strcmp( avatarId, "default" ) )
	{
		const char *ext = V_GetFileExtension( avatarId );
		if ( !ext || ( V_stricmp( ext, "png" ) && V_stricmp( ext, "vtf" ) ) ) return false;
		if ( !g_pFullFileSystem->FileExists( CFmtStr( "materials/vgui/logo/%s", avatarId ), "GAME" ) ) return false;
	}
	char previous[ sizeof( m_playerName ) ];
	char previousAvatar[ sizeof( m_avatarId ) ];
	V_strncpy( previousAvatar, m_avatarId, sizeof( previousAvatar ) );
	V_strncpy( previous, m_playerName, sizeof( previous ) );
	V_strncpy( m_playerName, name, sizeof( m_playerName ) );
	V_strncpy( m_avatarId, avatarId, sizeof( m_avatarId ) );
	if ( Save() )
	{
		ApplyLocalPlayerName();
		return true;
	}
	V_strncpy( m_playerName, previous, sizeof( m_playerName ) );
	V_strncpy( m_avatarId, previousAvatar, sizeof( m_avatarId ) );
	return false;
}

UI_COMPONENT_FUNCTION_IMPL( CUiComponent_OfflineProfile, GetLicenseType )
{
	// UI compatibility for local play only; this does not grant Steam or GC access.
	const char *root = getenv( "CSGO_OFFLINE_PROFILE_DIR" );
	pui->Params_SetResult( obj, root && root[0] ? "purchased" : "" );
}

UI_COMPONENT_FUNCTION_IMPL( CUiComponent_OfflineProfile, GetLocalAccountId )
{ pui->Params_SetResult( obj, GetInstance()->LocalAccountIdValue() ); }
UI_COMPONENT_FUNCTION_IMPL( CUiComponent_OfflineProfile, GetPlayerName )
{ pui->Params_SetResult( obj, GetInstance()->PlayerNameValue() ); }
UI_COMPONENT_FUNCTION_IMPL( CUiComponent_OfflineProfile, GetAvatarId )
{ pui->Params_SetResult( obj, GetInstance()->AvatarIdValue() ); }
UI_COMPONENT_FUNCTION_IMPL( CUiComponent_OfflineProfile, GetAvatarFiles )
{ pui->Params_SetResult( obj, GetInstance()->GetAvatarFilesValue() ); }
// raw:// bypasses compiled-image fixup; the S1 local image loader prepends materials/.
// Keep cache output under GAME so this works without absolute paths or named-path changes.
const char *CUiComponent_OfflineProfile::AvatarPreviewValue( const char *avatarId )
{
	m_previewUrl[0] = '\0';
	if ( !avatarId || !avatarId[0] || V_strlen( avatarId ) >= sizeof( m_avatarId ) || V_strstr( avatarId, ".." ) ) return m_previewUrl;
	for ( const char *p = avatarId; *p; ++p )
		if ( !( ( *p >= 'a' && *p <= 'z' ) || ( *p >= 'A' && *p <= 'Z' ) || ( *p >= '0' && *p <= '9' ) || *p == '_' || *p == '-' || *p == '.' ) ) return m_previewUrl;
	const char *ext = V_GetFileExtension( avatarId );
	if ( !ext || ( V_stricmp( ext, "png" ) && V_stricmp( ext, "vtf" ) ) ) return m_previewUrl;
	CFmtStr source( "materials/vgui/logo/%s", avatarId );
	const int size = g_pFullFileSystem->Size( source, "GAME" );
	if ( size <= 0 || size > 8 * 1024 * 1024 ) return m_previewUrl;
	if ( !V_stricmp( ext, "png" ) )
	{
		// Reject truncated or unreasonable PNGs before handing them to Panorama.
		CUtlBuffer pngInput;
		if ( !g_pFullFileSystem->ReadFile( source, "GAME", pngInput ) || pngInput.TellPut() < 24 ) return m_previewUrl;
		const unsigned char *bytes = (const unsigned char *)pngInput.Base();
		static const unsigned char signature[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
		const uint32 width = ( (uint32)bytes[16] << 24 ) | ( (uint32)bytes[17] << 16 ) | ( (uint32)bytes[18] << 8 ) | bytes[19];
		const uint32 height = ( (uint32)bytes[20] << 24 ) | ( (uint32)bytes[21] << 16 ) | ( (uint32)bytes[22] << 8 ) | bytes[23];
		if ( memcmp( bytes, signature, sizeof( signature ) ) || !width || !height || width > 1024 || height > 1024 ) return m_previewUrl;
		V_snprintf( m_previewUrl, sizeof( m_previewUrl ), "raw://vgui/logo/%s", avatarId );
		return m_previewUrl;
	}
	CUtlBuffer input;
	if ( !g_pFullFileSystem->ReadFile( source, "GAME", input ) ) return m_previewUrl;
	CRC32_t crc = CRC32_ProcessSingleBuffer( input.Base(), input.TellPut() );
	CFmtStr cache( "materials/panorama/images/offline_profile_cache/%08x.png", (unsigned int)crc );
	if ( !g_pFullFileSystem->FileExists( cache, "GAME" ) )
	{
		IVTFTexture *texture = CreateVTFTexture();
		if ( !texture ) return m_previewUrl;
		// Check dimensions before allocating decoded pixels, including animated/cubemap data.
		bool valid = texture->Unserialize( input, true );
		valid = valid && texture->Width() > 0 && texture->Width() <= 1024 && texture->Height() > 0 && texture->Height() <= 1024 && texture->Depth() == 1 && texture->FrameCount() == 1 && texture->FaceCount() == 1;
		input.SeekGet( CUtlBuffer::SEEK_HEAD, 0 );
		if ( valid ) valid = texture->Unserialize( input );
		bool saved = false;
		if ( valid )
		{
			texture->ConvertImageFormat( IMAGE_FORMAT_RGBA8888, false );
			CUtlBuffer png;
			if ( ImgUtl_WriteRGBAAsPNGToBuffer( texture->ImageData(), texture->Width(), texture->Height(), png ) == CE_SUCCESS )
			{
				g_pFullFileSystem->CreateDirHierarchy( "materials/panorama/images/offline_profile_cache", "GAME" );
				saved = g_pFullFileSystem->WriteFile( cache, "GAME", png );
			}
		}
		DestroyVTFTexture( texture );
		if ( !saved ) return m_previewUrl;
	}
	V_snprintf( m_previewUrl, sizeof( m_previewUrl ), "raw://panorama/images/offline_profile_cache/%08x.png", (unsigned int)crc );
	return m_previewUrl;
}

UI_COMPONENT_FUNCTION_IMPL( CUiComponent_OfflineProfile, GetAvatarPreview )
{
	if ( pui->Params_GetNumArgs( obj ) != 1 || pui->Params_GetArgType( obj, 0 ) != IUIMarshalHelper::VT_String ) { pui->Params_SetResult( obj, "" ); return; }
	pui->Params_SetResult( obj, GetInstance()->AvatarPreviewValue( pui->Params_GetArgAsString( obj, 0 ) ) );
}

UI_COMPONENT_FUNCTION_IMPL( CUiComponent_OfflineProfile, IsLocalPlayerRow )
{
	if ( pui->Params_GetNumArgs( obj ) != 1 || pui->Params_GetArgType( obj, 0 ) != IUIMarshalHelper::VT_String ) { pui->Params_SetResult( obj, false ); return; }
	pui->Params_SetResult( obj, CUiComponent_GameState::GetInstance()->IsOfflineLocalPlayerRow( pui->Params_GetArgAsString( obj, 0 ) ) );
}

UI_COMPONENT_FUNCTION_IMPL( CUiComponent_OfflineProfile, SaveProfile )
{
	if ( pui->Params_GetNumArgs( obj ) != 2 || pui->Params_GetArgType( obj, 0 ) != IUIMarshalHelper::VT_String || pui->Params_GetArgType( obj, 1 ) != IUIMarshalHelper::VT_String ) { pui->Params_SetResult( obj, false ); return; }
	const char *name = pui->Params_GetArgAsString( obj, 0 );
	const char *avatar = pui->Params_GetArgAsString( obj, 1 );
	pui->Params_SetResult( obj, GetInstance()->SaveProfile( name, avatar ) );
}
