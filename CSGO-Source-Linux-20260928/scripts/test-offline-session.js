'use strict';
// Host-side contract test; does not claim a real map has loaded.
const vm = require('vm');
const fs = require('fs');
const path = require('path');
const assert = require('assert');
const commands = [];
const scheduled = [];
const $ = {
    Msg() {},
    RegisterForUnhandledEvent() { return 1; },
    UnregisterForUnhandledEvent() {},
    DispatchEvent() {},
    Schedule(delay, callback) { scheduled.push(callback); },
    GetContextPanel() { return { OfflineConsoleCommand(command) { commands.push(command); } }; }
};
const context = { $, __offlineRetailAPIs: ['LobbyAPI'], __offlineRetailMaps: ['de_dust2', 'ar_shoots'] };
vm.createContext(context);
vm.runInContext(fs.readFileSync(path.join(__dirname, 'android_retail_fallback.js'), 'utf8'), context);
const lobby = context.LobbyAPI;
assert.strictEqual(lobby.IsSessionActive(), false);
lobby.CreateSession();
assert.strictEqual(lobby.GetOfflineSessionState(), 'configuration');
assert.strictEqual(lobby.StartMatchmaking(), true);
assert(commands[0].endsWith('map de_dust2'));
assert.strictEqual(lobby.GetOfflineSessionState(), 'launch-requested');
assert.strictEqual(lobby.GetMatchmakingStatusString(), '');
lobby.UpdateSessionSettings({ update: { Game: { mode: 'competitive', bot_quota: 5, bot_difficulty: 3 }, System: { network: 'LIVE' } } });
assert.strictEqual(lobby.GetSessionSettings().system.network, 'offline');
assert.strictEqual(lobby.StartMatchmaking(), true);
assert(commands[1].includes('bot_quota 5'));
lobby.UpdateSessionSettings({ update: { Game: { mode: 'bad;quit' } } });
assert.strictEqual(lobby.StartMatchmaking(), false);
assert.strictEqual(commands.length, 2);
lobby.UpdateSessionSettings({ update: { Game: { mode: 'casual', bot_quota: -1 } } });
assert.strictEqual(lobby.StartMatchmaking(), false);
assert.strictEqual(commands.length, 2);
// Switching modes must replace an incompatible map and submit the matching engine mode.
for (const [mode, type, value, map] of [
    ['armsrace', 'gungame', '1; game_mode 0', 'ar_shoots'],
    ['demolition', 'gungame', '1; game_mode 1', 'ar_shoots'],
    ['deathmatch', 'gungame', '1; game_mode 2', 'de_dust2'],
    ['scrimcomp2v2', 'classic', '0; game_mode 2', 'de_dust2'],
    ['casual', 'classic', '0; game_mode 0', 'de_dust2']
]) {
    lobby.UpdateSessionSettings({ update: { Game: { mode, bot_quota: 5 } } });
    assert.strictEqual(lobby.GetSessionSettings().game.type, type);
    assert.strictEqual(lobby.GetSessionSettings().game.map, map);
    assert.strictEqual(lobby.StartMatchmaking(), true);
    assert(commands[commands.length - 1].includes('game_type ' + value));
    assert(commands[commands.length - 1].endsWith('map ' + map));
}
lobby.UpdateSessionSettings({ update: { Game: { mode: 'casual', mapgroupname: 'mg_de_dust2,mg_ar_shoots' } } });
assert.strictEqual(lobby.StartMatchmaking(), false, 'reject incompatible trailing map group');
lobby.UpdateSessionSettings({ update: { Game: { mapgroupname: 'mg_missing' } } });
assert.strictEqual(lobby.StartMatchmaking(), false, 'do not silently replace an explicit invalid selection');
lobby.UpdateSessionSettings({ update: { Game: { mapgroupname: 'mg_de_dust2' } } });
assert.strictEqual(lobby.StartMatchmaking(), true);
assert.strictEqual(lobby.GetSessionSettings().game.map, 'de_dust2');
lobby.CloseSession();
assert.strictEqual(lobby.IsSessionActive(), false);
assert.strictEqual(lobby.GetOfflineSessionState(), 'idle');
// Simulate the same native component shared by independent Panorama contexts.
let nativeState = 'idle';
const native = {
    GetSessionState() { return nativeState; },
    SetSessionState(state) { nativeState = state; return true; }
};
function makeContext() {
    const result = { $, OfflineProfileAPI: native, __offlineRetailAPIs: ['LobbyAPI'], __offlineRetailMaps: ['de_dust2'] };
    vm.createContext(result);
    vm.runInContext(fs.readFileSync(path.join(__dirname, 'android_retail_fallback.js'), 'utf8'), result);
    return result.LobbyAPI;
}
const first = makeContext(), second = makeContext();
first.CreateSession();
assert.strictEqual(second.IsSessionActive(), true);
first.StartMatchmaking();
assert.strictEqual(second.GetOfflineSessionState(), 'launch-requested');
nativeState = 'in-game';
assert.strictEqual(first.GetOfflineSessionState(), 'in-game');
assert.strictEqual(second.GetOfflineSessionState(), 'in-game');
second.CloseSession();
assert.strictEqual(first.IsSessionActive(), false);
console.log('Local session lifecycle, validation, bot settings, native cross-context state: PASS');
