#!/usr/bin/env node
'use strict';
// Exercise the real popup's SavePopup, not a copy of its name validation.
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');
const child = require('child_process');
const os = require('os');
const root = path.resolve(__dirname, '..');
const panels = { '#OfflineProfileName': { text: '' }, '#OfflineProfileStatus': { text: '' } };
let saves = 0;
const $ = id => panels[id];
$.DispatchEvent = () => {};
const context = vm.createContext({ $, OfflineProfileAPI: {
    SaveProfile: () => { ++saves; return true; },
    GetLocalAccountId: () => 'local-0123456789abcdef'
} });
vm.runInContext(fs.readFileSync(path.join(root, 'ohos/overlay/csgo/panorama/scripts/offline_profile_menu.js'), 'utf8'), context);
const cases = [
    ['a'.repeat(63), true], ['a'.repeat(64), false],
    ['中'.repeat(21), true], ['中'.repeat(22), false],
    ['😀'.repeat(15) + '中', true], ['😀'.repeat(16), false],
    ['', false], ['   ', false], ['玩家 One', true],
    ['a=b', false], ['a\nb', false], ['a\x7fb', false],
    ['a\u0085b', false], ['\ud800', false], ['\udc00', false]
];
for (const [name, valid] of cases) {
    panels['#OfflineProfileName'].text = name;
    const before = saves;
    context.OfflineProfileMenu.SavePopup();
    assert.strictEqual(saves > before, valid, JSON.stringify(name));
}
assert(context.OfflineProfileMenu.IsLocalProfileCard('local-0123456789abcdef'));
for (const id of ['', '0', 'local-other', undefined]) assert(!context.OfflineProfileMenu.IsLocalProfileCard(id));
// Execute the real editprofile visibility predicate with a different Steam identity.
const cardSource = fs.readFileSync(path.join(root, 'ohos/overlay/csgo/panorama/scripts/context_menus/context_menu_playercard.js'), 'utf8');
const editVisibility = cardSource.match(/name: 'editprofile',[\s\S]*?AvailableForItem: function\s*\(\s*id\s*\)\s*\{([\s\S]*?)\}/);
assert(editVisibility, 'editprofile visibility predicate');
context._IsSelf = id => id === 'steam-self';
context.cardVisible = vm.runInContext('(function(id) {' + editVisibility[1] + '})', context);
assert(context.cardVisible('local-0123456789abcdef'));
assert(context.cardVisible('steam-self'));
for (const id of ['', '0', 'local-other']) assert(!context.cardVisible(id));
// Compile the actual dependency-free native validators and share valid UTF-8 cases.
const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'offline-profile-'));
try {
    const assertions = cases.filter(([name]) => !/[\ud800-\udfff]/u.test(name)).map(([name, valid]) => {
        const bytes = Array.from(Buffer.from(name)).map(b => '\\x' + b.toString(16).padStart(2, '0')).join('');
        return `assert(OfflineProfileValidName("${bytes}") == ${valid});`;
    });
    fs.writeFileSync(path.join(temp, 'test.cpp'), `#include <assert.h>
#include "offlineprofile_validation.h"
int main() {
${assertions.join('\n')}
assert(!OfflineProfileValidName("\\xc0\\xaf"));
assert(!OfflineProfileValidName("\\xed\\xa0\\x80"));
assert(!OfflineProfileValidName("\\xf4\\x90\\x80\\x80"));
assert(!OfflineProfileValidName("\\xe4\\xb8"));
assert(OfflineProfileValidAccountId("local-0123456789abcdef"));
assert(!OfflineProfileValidAccountId("local-csgo-default"));
assert(!OfflineProfileValidAccountId("local-0123456789abcdeg"));
assert(OfflineProfileValidAvatarId("player.PNG"));
assert(OfflineProfileValidAvatarId("default"));
assert(!OfflineProfileValidAvatarId("../player.png"));
assert(!OfflineProfileValidAvatarId(".player.png"));
assert(!OfflineProfileValidAvatarId("player.jpg"));
}`);
    child.execFileSync(process.env.CXX || 'clang++', ['-std=c++11', '-I', path.join(root, 'src/game/client/cstrike15/uicomponents'), path.join(temp, 'test.cpp'), '-o', path.join(temp, 'test')], { stdio: 'inherit' });
    child.execFileSync(path.join(temp, 'test'), [], { stdio: 'inherit' });
    // Compile the actual native persistence methods with only engine services stubbed.
    const native = fs.readFileSync(path.join(root, 'src/game/client/cstrike15/uicomponents/uicomponent_offlineprofile.cpp'), 'utf8');
    const persistence = native.slice(native.indexOf('static const char *OfflineProfilePath('), native.indexOf('const char *CUiComponent_OfflineProfile::SessionStateValue()'));
    assert(persistence.includes('bool CUiComponent_OfflineProfile::Save()'));
    fs.writeFileSync(path.join(temp, 'persistence.cpp'), `
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <string>
#include "offlineprofile_validation.h"
#define V_snprintf snprintf
#define V_strcmp strcmp
static void V_strncpy(char *out, const char *in, size_t size) { snprintf(out, size, "%s", in); }
static double Plat_FloatTime() { return 1234.0; }
using CRC32_t = unsigned int;
static CRC32_t CRC32_ProcessSingleBuffer(const void *, size_t) { return 12345; }
struct FileSystem {
    bool FileExists(const char *, const char *) { return true; }
    void CreateDirHierarchy(const char *path) { std::error_code error; std::filesystem::create_directories(path, error); }
} filesystemStub, *g_pFullFileSystem = &filesystemStub;
static const char *CFmtStr(const char *, const char *) { return "unused-avatar-path"; }
static const char *V_GetFileExtension(const char *) { return "png"; }
#define V_stricmp strcasecmp
class CUiComponent_OfflineProfile {
public:
    bool m_loaded;
    char m_sessionState[32], m_accountId[40], m_playerName[64], m_avatarId[64];
    double m_launchRequestedAt;
    CUiComponent_OfflineProfile();
    ~CUiComponent_OfflineProfile();
    bool Load();
    bool Save();
    bool SaveProfile(const char *, const char *);
    void ApplyLocalPlayerName() {}
};
${persistence}
${native.slice(native.indexOf('bool CUiComponent_OfflineProfile::SaveProfile('), native.indexOf('UI_COMPONENT_FUNCTION_IMPL( CUiComponent_OfflineProfile, GetLicenseType )'))}
static std::string readProfile() {
    std::ifstream file(OfflineProfilePath(false));
    return std::string(std::istreambuf_iterator<char>(file), {});
}
int main(int argc, char **argv) {
    assert(argc == 2);
    const std::string directory = std::string(argv[1]) + "/missing/nested";
    setenv("CSGO_OFFLINE_PROFILE_DIR", directory.c_str(), 1);
    CUiComponent_OfflineProfile first;
    assert(first.Load());
    assert(OfflineProfileValidAccountId(first.m_accountId));
    assert(readProfile().find(first.m_accountId) != std::string::npos);
    const std::string identity = first.m_accountId;
    strcpy(first.m_playerName, "玩家 One");
    strcpy(first.m_avatarId, "player.png");
    assert(first.Save());
    CUiComponent_OfflineProfile restarted;
    assert(restarted.Load());
    assert(identity == restarted.m_accountId);
    assert(!strcmp(restarted.m_playerName, "玩家 One"));
    assert(!strcmp(restarted.m_avatarId, "player.png"));
    const std::string previous = readProfile();
    // A blocked temporary path must leave the previous file intact.
    std::filesystem::create_directory(OfflineProfilePath(true));
    strcpy(first.m_playerName, "Unsaved");
    assert(!first.Save());
    assert(readProfile() == previous);
    assert(!restarted.SaveProfile("Rolled Back", "default"));
    assert(!strcmp(restarted.m_playerName, "玩家 One"));
    assert(!strcmp(restarted.m_avatarId, "player.png"));
    assert(readProfile() == previous);
    std::filesystem::remove(OfflineProfilePath(true));
    // Reject invalid records and migrate the old shared identity.
    {
        std::ofstream file(OfflineProfilePath(false));
        file << "account_id=local-csgo-default\\nplayer_name=Valid Name\\navatar_id=../bad.png\\n";
        file << "ignored=" << std::string(247, 'x') << "player_name=Injected\\n";
    }
    CUiComponent_OfflineProfile migrated;
    assert(migrated.Load());
    assert(OfflineProfileValidAccountId(migrated.m_accountId));
    assert(!strcmp(migrated.m_playerName, "Valid Name"));
    assert(!strcmp(migrated.m_avatarId, "default"));
    CUiComponent_OfflineProfile migratedRestart;
    assert(migratedRestart.Load());
    assert(!strcmp(migratedRestart.m_accountId, migrated.m_accountId));
    assert(!strcmp(migratedRestart.m_playerName, "Valid Name"));
    // The profile directory can disappear between saves.
    std::filesystem::remove_all(directory);
    assert(migrated.Save());
    assert(readProfile().find(migrated.m_accountId) != std::string::npos);
}
`);
    child.execFileSync(process.env.CXX || 'clang++', ['-std=c++17', '-I', path.join(root, 'src/game/client/cstrike15/uicomponents'), path.join(temp, 'persistence.cpp'), '-o', path.join(temp, 'persistence')], { stdio: 'inherit' });
    child.execFileSync(path.join(temp, 'persistence'), [temp], { stdio: 'inherit' });
} finally { fs.rmSync(temp, { recursive: true, force: true }); }
// Verify the compatibility API delegates license state to native code.
const fallbackSource = fs.readFileSync(path.join(root, 'scripts/android_retail_fallback.js'), 'utf8');
const licenseContext = vm.createContext({ $: { Msg: () => {} }, OfflineProfileAPI: { GetLicenseType: () => 'purchased' } });
vm.runInContext(fallbackSource, licenseContext);
assert.strictEqual(licenseContext.MyPersonaAPI.GetLicenseType(), 'purchased');
const licenseUtilSource = fs.readFileSync(path.join(root, 'ohos/overlay/csgo/panorama/scripts/common/licenseutil.js'), 'utf8');
vm.runInContext(licenseUtilSource, licenseContext);
assert.strictEqual(licenseContext.LicenseUtil.GetCurrentLicenseRestrictions(), false);
licenseContext.OfflineProfileAPI.GetLicenseType = () => '';
assert.strictEqual(licenseContext.MyPersonaAPI.GetLicenseType(), '');
assert.strictEqual(licenseContext.LicenseUtil.GetCurrentLicenseRestrictions().license_msg, '#SFUI_LoginLicenseAssist_NoOnlineLicense');
delete licenseContext.OfflineProfileAPI.GetLicenseType;
assert.strictEqual(licenseContext.MyPersonaAPI.GetLicenseType(), '');
const existingPersona = { GetLicenseType: () => 'existing-license' };
const existingContext = vm.createContext({ $: { Msg: () => {} }, MyPersonaAPI: existingPersona, OfflineProfileAPI: { GetLicenseType: () => 'purchased' } });
vm.runInContext(fallbackSource, existingContext);
assert.strictEqual(existingContext.MyPersonaAPI.GetLicenseType(), 'existing-license');
console.log('Offline profile JS/native validation: PASS');
