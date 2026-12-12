var OfflineProfileMenu = ( function ()
{
	var m_selectedAvatar = 'default';
	var m_previewUrls = {};
	var m_failedPreviews = 0;

	function _PreviewUrl( avatarId )
	{
		if ( avatarId === 'default' ) return 'file://{images}/icons/ui/player.svg';
		if ( m_previewUrls[avatarId] !== undefined ) return m_previewUrls[avatarId];
		var url = '';
		if ( typeof OfflineProfileAPI.GetAvatarPreview === 'function' )
			url = OfflineProfileAPI.GetAvatarPreview( avatarId );
		if ( !url ) ++m_failedPreviews;
		m_previewUrls[avatarId] = url || 'file://{images}/icons/ui/player.svg';
		return m_previewUrls[avatarId];
	}

	function _SetPreview( avatarId )
	{
		m_selectedAvatar = avatarId;
		var preview = $( '#OfflineProfilePreview' );
		if ( preview ) preview.SetImage( _PreviewUrl( avatarId ) );
		var grid = $( '#OfflineProfileGrid' );
		if ( grid )
		{
			var children = grid.Children();
			for ( var i = 0; i < children.length; ++i )
				children[i].SetHasClass( 'selected', children[i].GetAttributeString( 'avatar-id', '' ) === avatarId );
		}
	}

	function _AddAvatar( id, filename )
	{
		var grid = $( '#OfflineProfileGrid' );
		var button = $.CreatePanel( 'Button', grid, 'OfflineAvatar_' + id );
		button.AddClass( 'offline-profile-popup__tile' );
		button.SetAttributeString( 'avatar-id', filename );
		button.SetPanelEvent( 'onactivate', function() { _SetPreview( filename ); } );
		var image = $.CreatePanel( 'Image', button, '' );
		image.AddClass( 'offline-profile-popup__tile-image' );
		image.SetImage( _PreviewUrl( filename ) );
		var label = $.CreatePanel( 'Label', button, '' );
		label.AddClass( 'offline-profile-popup__tile-name' );
		label.text = filename;
	}

	function InitPopup()
	{
		if ( typeof OfflineProfileAPI === 'undefined' )
		{
			$( '#OfflineProfileGridStatus' ).text = 'Local profile service is unavailable.';
			return;
		}
		m_previewUrls = {};
		m_failedPreviews = 0;
		$( '#OfflineProfileName' ).text = OfflineProfileAPI.GetPlayerName();
		$( '#OfflineProfilePopupName' ).text = OfflineProfileAPI.GetPlayerName();
		$( '#OfflineProfileName' ).SetPanelEvent( 'ontextentrychange', function() { $( '#OfflineProfilePopupName' ).text = $( '#OfflineProfileName' ).text; } );
		m_selectedAvatar = OfflineProfileAPI.GetAvatarId();
		_AddAvatar( 'default', 'default' );
		var files = OfflineProfileAPI.GetAvatarFiles().split( /\r?\n/ );
		var added = 1;
		for ( var i = 0; i < files.length; ++i )
		{
			if ( !/^[A-Za-z0-9_-][A-Za-z0-9_.-]*\.(png|vtf)$/i.test( files[i] ) || files[i].indexOf( '..' ) !== -1 ) continue;
			_AddAvatar( 'file' + i, files[i] );
			++added;
		}
		$( '#OfflineProfileGridStatus' ).text = added > 1 ? ( added - 1 ) + ' local avatar files · PNG / VTF' : 'No PNG or VTF files found in materials/vgui/logo.';
		_SetPreview( m_selectedAvatar );
		if ( m_failedPreviews ) $( '#OfflineProfileGridStatus' ).text += ' · ' + m_failedPreviews + ' previews unavailable';
	}

	function _ValidName( name )
	{
		if ( !name || /^[ ]*$/.test( name ) || /[\u0000-\u001f\u007f-\u009f=]/.test( name ) ) return false;
		// encodeURIComponent rejects unpaired UTF-16 surrogates, just as native
		// validation rejects malformed UTF-8. The userinfo limit is bytes, not glyphs.
		try { return encodeURIComponent( name ).replace( /%[0-9A-F]{2}/g, 'x' ).length <= 63; }
		catch ( error ) { return false; }
	}

	function SavePopup()
	{
		var name = $( '#OfflineProfileName' ).text;
		var status = $( '#OfflineProfileStatus' );
		if ( typeof OfflineProfileAPI === 'undefined' ) return;
		if ( !/^[A-Za-z0-9_-][A-Za-z0-9_.-]*\.(png|vtf)$/i.test( m_selectedAvatar ) && m_selectedAvatar !== 'default' )
		{
			status.text = 'Select a valid PNG or VTF avatar first.';
			return;
		}
		if ( !_ValidName( name ) )
		{
			status.text = 'Name must fit in 63 UTF-8 bytes (e.g. 21 Chinese characters), without control characters or =.';
			return;
		}
		if ( OfflineProfileAPI.SaveProfile( name, m_selectedAvatar ) )
		{
			$.DispatchEvent( 'ReloadAllAvatarImages' );
			$.DispatchEvent( 'PlaySoundEffect', 'mainmenu_press', 'MOUSE' );
			$.DispatchEvent( 'UIPopupButtonClicked', '' );
		}
		else status.text = 'Could not save profile. Check the name and try again.';
	}

	function IsLocalProfileCard( xuid )
	{
		if ( typeof OfflineProfileAPI === 'undefined' || typeof OfflineProfileAPI.GetLocalAccountId !== 'function' ) return false;
		var localId = OfflineProfileAPI.GetLocalAccountId();
		return !!localId && xuid === localId;
	}

	function Open()
	{
		$.Msg( 'OFFLINE_PROFILE: opening local profile popup' );
		UiToolkitAPI.ShowCustomLayoutPopup( 'offline_profile', 'file://{resources}/layout/popups/popup_offline_profile.xml' );
	}

	return { InitPopup: InitPopup, SavePopup: SavePopup, Open: Open, IsLocalProfileCard: IsLocalProfileCard };
})();
