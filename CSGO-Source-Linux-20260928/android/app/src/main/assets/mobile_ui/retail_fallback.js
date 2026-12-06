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
    var session = { game: { mode: 'casual', type: 'classic', mapgroupname: 'mg_active', map: 'de_dust2' }, system: { network: 'offline', access: 'private' }, members: { numPlayers: 1 } };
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
                if (api === 'GameInterfaceAPI') {
                    if (method === 'ConsoleCommand') {
                        var menu = $.GetContextPanel();
                        while (menu && typeof menu.OfflineConsoleCommand !== 'function') menu = menu.GetParent();
                        if (menu) menu.OfflineConsoleCommand(String(arguments[0]));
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
