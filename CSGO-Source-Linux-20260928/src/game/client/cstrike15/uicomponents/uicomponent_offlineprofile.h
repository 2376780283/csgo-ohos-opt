#pragma once

#include "uicomponent_common.h"

class CUiComponent_OfflineProfile : public CUiComponentGlobalInstanceHelper< CUiComponent_OfflineProfile >
{
	UI_COMPONENT_DECLARE_GLOBAL_INSTANCE_ONLY( CUiComponent_OfflineProfile );
#define UI_COMPONENT_FUNCTIONLIST_ELEMENT( returntype, fnname ) UI_COMPONENT_FUNCTION( returntype, fnname );
	UI_COMPONENT_FUNCTION( string, GetLicenseType );
	UI_COMPONENT_FUNCTION( string, GetLocalAccountId );
	UI_COMPONENT_FUNCTION( string, GetPlayerName );
	UI_COMPONENT_FUNCTION( string, GetAvatarId );
	UI_COMPONENT_FUNCTION( string, GetAvatarFiles );
	UI_COMPONENT_FUNCTION( string, GetAvatarPreview );
	UI_COMPONENT_FUNCTION( bool, SaveProfile );
	UI_COMPONENT_FUNCTION( bool, IsLocalPlayerRow );
	UI_COMPONENT_FUNCTION( string, GetSessionState );
	UI_COMPONENT_FUNCTION( bool, SetSessionState );
#undef UI_COMPONENT_FUNCTIONLIST_ELEMENT

public:
	const char *SessionStateValue();
	bool SetSessionStateValue( const char *state );
	void ApplyLocalPlayerName();
	const char *LocalAccountIdValue();
	const char *PlayerNameValue();
	const char *AvatarIdValue();
	const char *GetAvatarFilesValue();
	const char *AvatarPreviewValue( const char *avatarId );
	char m_previewUrl[ 256 ];
	char m_avatarFiles[ 8192 ];
	bool SaveProfile( const char *name, const char *avatarId );

private:
	bool Load();
	bool Save();
	char m_accountId[ 40 ];
	char m_playerName[ 64 ];
	char m_avatarId[ 64 ];
	bool m_loaded;
	char m_sessionState[32];
	double m_launchRequestedAt;
};
