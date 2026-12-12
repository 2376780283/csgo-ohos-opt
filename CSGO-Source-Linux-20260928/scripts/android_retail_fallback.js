// Offline compatibility for the retail menu. TODO: implement Steam/GC services.
// Preserve native bindings; normalize missing setting values at the boundary.
// Unsupported calls are reported once.
(function (global) {
    if (global.__offlineRetailInstalled) return;
    global.__offlineRetailInstalled = true;
    var reported = {};
    function todo(name) {
        if (!reported[name]) { reported[name] = true; $.Msg('OFFLINE_TODO: ' + name); }
    }
    // Native event registration throws when an omitted component owns the event.
    // Keep native events intact; allocate local handles only for missing events.
    var localEvents = {}, nextHandle = 0x70000000;
    var nativeRegister = $.RegisterForUnhandledEvent;
    var nativeUnregister = $.UnregisterForUnhandledEvent;
    $.RegisterForUnhandledEvent = function (name, callback) {
        try { return nativeRegister(name, callback); }
        catch (error) {
            if (String(error).indexOf('not a valid event type') < 0) throw error;
            todo('event.' + name);
            var handle = nextHandle++;
            localEvents[handle] = {name:name, callback:callback};
            return handle;
        }
    };
    $.UnregisterForUnhandledEvent = function (name, handle) {
        if (localEvents[handle]) { delete localEvents[handle]; return; }
        return nativeUnregister(name, handle);
    };
    var nativeDispatch = $.DispatchEvent;
    $.DispatchEvent = function (name) {
        try { return nativeDispatch.apply($, arguments); }
        catch (error) {
            if (String(error).indexOf('not a valid event type') < 0 &&
                String(error).indexOf('Invalid event name to DispatchEvent') < 0) throw error;
            todo('event.' + name);
            var args = Array.prototype.slice.call(arguments, 1);
            Object.keys(localEvents).forEach(function (key) {
                if (localEvents[key] && localEvents[key].name === name)
                    localEvents[key].callback.apply(null, args);
            });
        }
    };
    var maps = global.__offlineRetailMaps || [];
    var config = {gameTypes:{classic:{gameModes:{}},gungame:{gameModes:{}}}, mapgroups:{}};
    maps.forEach(function (map) {
        var entries = {}; entries[map] = '';
        config.mapgroups['mg_' + map] = {nameID:map, maps:entries,
            icon_image_path:'map_icons/map_icon_' + map, image:'map_icons/screenshots/1080p/' + map};
    });
    ['casual','competitive','scrimcomp2v2','deathmatch','armsrace','demolition'].forEach(function (mode) {
        var groups = {};
        maps.filter(function (map) { return /^(armsrace|demolition)$/.test(mode) ? /^ar_/.test(map) : /^(de_|cs_)/.test(map); })
            .forEach(function (map) { groups['mg_' + map] = ''; });
        config.gameTypes[/^(armsrace|demolition|deathmatch)$/.test(mode)?'gungame':'classic'].gameModes[mode] = {mapgroupsSP:groups, mapgroupsMP:groups};
    });
    var firstMap = maps.indexOf('de_dust2') >= 0 ? 'de_dust2' : maps[0] || '';
    var session = { options:{server:'listen',action:'custommatch'}, game: { mode: 'casual', type: 'classic', mapgroupname: 'mg_' + firstMap, map: firstMap }, system: { network: 'offline', access: 'private' }, members: { numPlayers: 1 } };
    // This is a local configuration session, not a Steam/GC matchmaking session.
    var sessionActive = false;
    var sessionState = 'idle';
    var sessionError = '';
    function readSessionState() {
        if (global.OfflineProfileAPI && typeof global.OfflineProfileAPI.GetSessionState === 'function')
            sessionState = global.OfflineProfileAPI.GetSessionState();
        sessionActive = sessionState !== 'idle';
        return sessionState;
    }
    function writeSessionState(state) {
        sessionState = state;
        sessionActive = state !== 'idle';
        if (global.OfflineProfileAPI && typeof global.OfflineProfileAPI.SetSessionState === 'function')
            global.OfflineProfileAPI.SetSessionState(state);
    }
    function notifySession() {
        $.Schedule(0, function () {
            $.DispatchEvent('PanoramaComponent_Lobby_MatchmakingSessionUpdate', 'updated');
        });
    }
    function consoleCommand(command) {
        var menu = $.GetContextPanel();
        while (menu && typeof menu.OfflineConsoleCommand !== 'function') menu = menu.GetParent();
        if (!menu) { todo('OfflineConsoleCommand.unavailable'); return false; }
        menu.OfflineConsoleCommand(command);
        return true;
    }
    function launchMap() {
        var selectedGroups = String(session.game.mapgroupname).split(',');
        var group = config.mapgroups[selectedGroups[0]];
        var map = group ? Object.keys(group.maps)[0] : session.game.map;
        var modes = {casual:[0,0],competitive:[0,1],scrimcomp2v2:[0,2],deathmatch:[1,2],armsrace:[1,0],demolition:[1,1]};
        var mode = modes[session.game.mode];
        var type = /^(armsrace|demolition|deathmatch)$/.test(session.game.mode) ? 'gungame' : 'classic';
        var modeConfig = config.gameTypes[type].gameModes[session.game.mode];
        if (!group || !modeConfig || selectedGroups.some(function (name) {
            return !Object.prototype.hasOwnProperty.call(modeConfig.mapgroupsSP, name);
        })) map = '';
        if (typeof map !== 'string' || !/^[A-Za-z0-9_]+$/.test(map) || maps.indexOf(map) < 0 || !Array.isArray(mode)) {
            sessionError = 'Local map or game mode is unavailable.';
            writeSessionState('configuration');
            $.Msg('OFFLINE_SESSION: ' + sessionError);
            return false;
        }
        var difficulty = Number(session.game.bot_difficulty === undefined ? 1 : session.game.bot_difficulty);
        var quota = Number(session.game.bot_quota === undefined ? 10 : session.game.bot_quota);
        if (!isFinite(difficulty) || !isFinite(quota) || difficulty < 0 || difficulty > 3 || quota < 0 || quota > 32) {
            sessionError = 'Invalid local bot configuration.';
            writeSessionState('configuration');
            notifySession();
            return false;
        }
        var submitted = consoleCommand('disconnect; game_type ' + mode[0] + '; game_mode ' + mode[1] + '; mp_warmup_pausetimer 0; mp_warmuptime 5; mp_warmuptime_all_players_connected 0; bot_difficulty ' + Math.floor(difficulty) + '; bot_quota_mode fill; bot_quota ' + Math.floor(quota) + '; map ' + map);
        sessionError = submitted ? '' : 'Local command bridge is unavailable.';
        sessionActive = true;
        writeSessionState(submitted ? 'launch-requested' : 'configuration');
        $.Msg('OFFLINE_SESSION: ' + sessionState + (sessionError ? ': ' + sessionError : ''));
        notifySession();
        return submitted;
    }
    var exact = {
        GetLauncherType: 'default', GetXuid: '0', GetName: 'Player', GetMyName: 'Player',
        GetClientLogonFatalError: '', GetMyNotifications: '', GetAssignedCaseDescription: '',
        GetCooldownReason: '', GetCooldownType: '', GetSessionSettings: session,
        GetUnacknowledgedPromotedSettings: [], GetInventoryItems: [],
        IsInventoryValid: false, IsConnectedToGC: false, IsSessionActive: false,
        GetTimePlayedTrackingState: 0, GetCooldownSecondsRemaining: 0,
        IsVacBanned: false, IsNewClientAvailable: false
    };
    var settings = {};
    function fallback(api) {
        return new Proxy({}, {get: function (object, method) {
            if (method === 'then' || typeof method !== 'string') return undefined;
            if (object[method]) return object[method];
            object[method] = function () {
                todo(api + '.' + method);
                if (api === 'GameTypesAPI') {
                    if (method === 'GetConfig') return config;
                    if (method === 'GetMapGroupAttribute') {
                        var group = config.mapgroups[arguments[0]];
                        return group && group[arguments[1]] || '';
                    }
                }
                if (api === 'LobbyAPI') {
                    if (method === 'BIsHost') return true; // The local user owns the offline configuration, including after disconnect.
                    if (method === 'IsSessionActive') { readSessionState(); return sessionActive; }
                    if (method === 'CreateSession') {
                        if (readSessionState() === 'idle') writeSessionState('configuration');
                        sessionError = ''; notifySession(); return true;
                    }
                    if (method === 'CloseSession') {
                        writeSessionState('idle'); sessionError = ''; notifySession(); return;
                    }
                    if (method === 'GetOfflineSessionState') return readSessionState();
                    if (method === 'GetOfflineSessionError') return sessionError;
                    if (method === 'GetMatchmakingStatusString') return ''; // Never claim to be searching online.
                    if (method === 'StopMatchmaking') {
                        readSessionState();
                        if (sessionState === 'launch-requested') writeSessionState('configuration');
                        notifySession(); return;
                    }
                    if (method === 'GetSessionSettings') return session;
                    if (method === 'LaunchTrainingMap') {
                        if (maps.indexOf('training1') < 0) {
                            sessionError = 'Training map training1 is not installed.';
                            writeSessionState('configuration'); notifySession(); return false;
                        }
                        var submitted = consoleCommand('disconnect; game_type 2; game_mode 0; map training1');
                        sessionError = submitted ? '' : 'Local command bridge is unavailable.';
                        writeSessionState(submitted ? 'launch-requested' : 'configuration');
                        notifySession(); return submitted;
                    }
                    if (method === 'StartMatchmaking') return launchMap();
                    if (method === 'UpdateSessionSettings') {
                        var update = arguments[0] && arguments[0].update || {};
                        var previousMode = session.game.mode;
                        var changed = false;
                        Object.keys(update).forEach(function (section) {
                            var key = section.toLowerCase();
                            if (['options','game','system','members'].indexOf(key) < 0 || !update[section] || typeof update[section] !== 'object') return;
                            Object.keys(update[section]).forEach(function (field) {
                                if (field === '__proto__' || field === 'constructor' || field === 'prototype') return;
                                if (session[key][field] !== update[section][field]) changed = true;
                                session[key][field] = update[section][field];
                            });
                        });
                        // Offline sessions always launch a local listen server.
                        session.options.server = 'listen';
                        session.system.network = 'offline';
                        session.system.access = 'private';
                        var type = /^(armsrace|demolition|deathmatch)$/.test(session.game.mode) ? 'gungame' : 'classic';
                        var modeConfig = config.gameTypes[type].gameModes[session.game.mode];
                        if (modeConfig) {
                            session.game.type = type;
                            var selected = String(session.game.mapgroupname).split(',');
                            if (previousMode !== session.game.mode) {
                                selected = selected.filter(function (name) {
                                    return Object.prototype.hasOwnProperty.call(modeConfig.mapgroupsSP, name);
                                });
                                session.game.mapgroupname = selected.length ? selected.join(',') : Object.keys(modeConfig.mapgroupsSP)[0] || '';
                            }
                            var group = config.mapgroups[String(session.game.mapgroupname).split(',')[0]];
                            session.game.map = group ? Object.keys(group.maps)[0] : '';
                        }
                        if (changed) $.Schedule(0, function () {
                            $.DispatchEvent('PanoramaComponent_Lobby_MatchmakingSessionUpdate', 'updated');
                        });
                        return;
                    }
                }
                if (api === 'GameInterfaceAPI') {
                    if (method === 'ConsoleCommand') {
                        consoleCommand(String(arguments[0]));
                        return;
                    }
                    if (method === 'SetSettingString' || method === 'SetSettingFloat' || method === 'SetSettingInt') { settings[arguments[0]] = arguments[1]; return; }
                    if (method === 'GetSettingString') return String(settings[arguments[0]] || '');
                    if (method === 'GetSettingFloat' || method === 'GetSettingInt') return Number(settings[arguments[0]] || 0);
                }
                if (Object.prototype.hasOwnProperty.call(exact, method)) return exact[method];
                if (/^(Is|Has|Can|BIs)/.test(method)) return false;
                if (/(Count|Num|Seconds|Time|Level|Rank|Index|Score|Percent|Balance)/.test(method)) return 0;
                if (/(List|Items|Entries)$/.test(method)) return [];
                if (/(Settings|Data|Info)$/.test(method)) return {};
                return '';
            };
            return object[method];
        }});
    }
    // Use the native persistent local profile for offline persona fields.
    if (typeof global.MyPersonaAPI === 'undefined' && global.OfflineProfileAPI) {
        global.MyPersonaAPI = fallback('MyPersonaAPI');
        global.MyPersonaAPI.GetLicenseType = function () {
            return typeof global.OfflineProfileAPI.GetLicenseType === 'function' ? global.OfflineProfileAPI.GetLicenseType() : '';
        };
        global.MyPersonaAPI.GetXuid = function () { return global.OfflineProfileAPI.GetLocalAccountId(); };
        global.MyPersonaAPI.GetName = function () { return global.OfflineProfileAPI.GetPlayerName(); };
        global.MyPersonaAPI.GetMyName = global.MyPersonaAPI.GetName;
        global.MyPersonaAPI.SetName = function (name) { return global.OfflineProfileAPI.SaveProfile(String(name), global.OfflineProfileAPI.GetAvatarId()); };
    }
    // Generated from static API references in the shipped retail resources.
    var apis = global.__offlineRetailAPIs || [];
    apis.forEach(function (api) { if (typeof global[api] === 'undefined') global[api] = fallback(api); });
    // Native GameInterfaceAPI exists in this build, but absent cvars return
    // undefined. Retail callers require strings/numbers, including .split().
    ['GetSettingString', 'GetSettingFloat', 'GetSettingInt'].forEach(function (method) {
        var native = global.GameInterfaceAPI && global.GameInterfaceAPI[method];
        if (typeof native !== 'function') return;
        global.GameInterfaceAPI[method] = function () {
            var value = native.apply(global.GameInterfaceAPI, arguments);
            if (value === undefined || value === null) {
                todo('GameInterfaceAPI.' + method + '(' + arguments[0] + ')');
                return method === 'GetSettingString' ? '' : 0;
            }
            return value;
        };
    });
    $.Msg('OFFLINE_RETAIL: missing API fallbacks installed; online services unavailable');
})(this);
