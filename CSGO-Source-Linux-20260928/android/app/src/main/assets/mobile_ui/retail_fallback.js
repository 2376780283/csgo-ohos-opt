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
    function consoleCommand(command) {
        var menu = $.GetContextPanel();
        while (menu && typeof menu.OfflineConsoleCommand !== 'function') menu = menu.GetParent();
        if (!menu) { todo('OfflineConsoleCommand.unavailable'); return false; }
        menu.OfflineConsoleCommand(command);
        return true;
    }
    function launchMap() {
        var group = config.mapgroups[String(session.game.mapgroupname).split(',')[0]];
        var map = group ? Object.keys(group.maps)[0] : session.game.map;
        if (maps.indexOf(map) < 0) { todo('LobbyAPI.missingLocalMap'); return false; }
        var modes = {casual:[0,0],competitive:[0,1],scrimcomp2v2:[0,2],deathmatch:[1,2],armsrace:[1,0],demolition:[1,1]};
        var mode = modes[session.game.mode] || modes.casual;
        return consoleCommand('disconnect; game_type ' + mode[0] + '; game_mode ' + mode[1] + '; mp_warmup_pausetimer 0; mp_warmuptime 5; mp_warmuptime_all_players_connected 0; bot_quota_mode fill; bot_quota 10; map ' + map);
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
                    if (method === 'BIsHost' || method === 'IsSessionActive' || method === 'CreateSession') return true;
                    if (method === 'GetSessionSettings') return session;
                    if (method === 'StartMatchmaking' || method === 'LaunchTrainingMap') return launchMap();
                    if (method === 'UpdateSessionSettings') {
                        var update = arguments[0] && arguments[0].update || {};
                        var changed = false;
                        Object.keys(update).forEach(function (section) {
                            var key = section.toLowerCase();
                            if (!session[key]) session[key] = {};
                            Object.keys(update[section]).forEach(function (field) {
                                if (session[key][field] !== update[section][field]) changed = true;
                                session[key][field] = update[section][field];
                            });
                        });
                        // Offline sessions always launch a local listen server.
                        session.options.server = 'listen';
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
