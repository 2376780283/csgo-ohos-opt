#!/usr/bin/env python3
"""Expand a PAN/ZIP resource pack for the existing development loose-UI path.

Does not authenticate the pack or change engine signature checks. Use only a
trusted local resource pack. Existing loose files are preserved in a backup.
"""
import argparse
import io
import re
from pathlib import Path, PurePosixPath
import shutil
import tempfile
import zipfile


def install_touch_hud(game):
    root = game / 'panorama'
    overlay = Path(__file__).resolve().parents[1] / 'ohos/overlay/csgo/panorama'
    for relative in ('layout/hud/touch_controls.xml', 'styles/hud/touch_controls.css', 'scripts/hud/touch_controls.js'):
        source = overlay / relative
        target = root / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(source.read_bytes())
    hud = root / 'layout/hud/hud.xml'
    data = hud.read_bytes()
    updated = data
    if b'touch_controls.css' not in updated:
        updated = re.sub(rb'(</styles>)', lambda match: b'<include src="file://{resources}/styles/hud/touch_controls.css" />' + match.group(1), updated, count=1)
    # The touch layout owns this script. Running it in the outer HUD context
    # either finds no root or initializes the same controls a second time.
    updated = re.sub(rb'<include\s+src="file://\{resources\}/scripts/hud/touch_controls\.js"\s*/>', b'', updated)
    if b'<CSGOTouchHud id="TouchHud"' not in updated:
        updated = re.sub(rb'(</CSGOHud>)', lambda match: b'<CSGOTouchHud id="TouchHud" hittest="false" hittestchildren="false" />' + match.group(1), updated, count=1)
    if updated == data:
        print('Android Panorama touch HUD is already installed.')
    else:
        if b'<CSGOHud' not in updated or b'touch_controls.css' not in updated or b'<CSGOTouchHud id="TouchHud"' not in updated:
            raise ValueError('Could not inject touch HUD resources into ' + str(hud))
        backup = game / 'panorama-before-touch-hud' / 'layout/hud/hud.xml'
        backup.parent.mkdir(parents=True, exist_ok=True)
        if not backup.exists():
            shutil.copy2(hud, backup)
        hud.write_bytes(updated)
    print('Installed Android Panorama touch HUD resources.')


def prepare(source, game):
    data = source.read_bytes()
    if len(data) < 580 or data[:4] != b'PAN\x01' or data[-1:] != b'\x01':
        raise ValueError('Expected PAN version 1 resource container')
    target = game / 'panorama'
    with zipfile.ZipFile(io.BytesIO(data[516:-1])) as archive:
        entries = []
        total = 0
        seen = set()
        for entry in archive.infolist():
            name = entry.filename.replace('\\', '/').lower()
            path = PurePosixPath(name)
            if path.is_absolute() or '..' in path.parts or ':' in name:
                raise ValueError('Unsafe resource path: ' + name)
            if not name.startswith('panorama/') or entry.is_dir():
                continue
            relative = Path(*path.parts[1:])
            if not relative.parts or relative in seen:
                raise ValueError('Duplicate or empty resource path: ' + name)
            seen.add(relative)
            total += entry.file_size
            if total > 256 * 1024 * 1024:
                raise ValueError('Resource pack exceeds 256 MiB expanded limit')
            entries.append((entry, relative))
        if not entries or archive.testzip() is not None:
            raise ValueError('Empty or corrupt resource archive')
        target.mkdir(parents=True, exist_ok=True)
        backup = game / 'panorama-before-loose-import'
        packed = target / 'code.pbin'
        saved_pack = game / 'code.pbin.before-loose-import'
        if backup.exists() or saved_pack.exists():
            raise ValueError('Previous import backup exists; preserve it before importing again')
        with tempfile.TemporaryDirectory(prefix='panorama-') as temporary:
            staging = Path(temporary)
            for entry, relative in entries:
                path = staging / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(archive.read(entry))
            for _, relative in entries:
                destination = target / relative
                if destination.exists():
                    saved = backup / relative
                    saved.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(destination, saved)
                destination.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(staging / relative, destination)
    if packed.exists():
        packed.rename(saved_pack)
    repair_hud(game)
    print(f'Expanded {len(entries)} resources into {target}; original pack preserved.')
    print('Requires an Android APK with release loose-resource support; build 9db683bb2367bfcec5b6 lacks it.')


def repair_hud(game):
    """Adapt audited retail types absent from this source snapshot, preserving IDs."""
    missing = (b'CCSGOTabletPanoLayer', b'CSGORadialRadio',
               b'CSGOHudPassiveItems', b'CCSGORadialMenuBase', b'ControlLibTestPanel')
    pattern = rb'(</?)(?:' + b'|'.join(missing) + rb')(?=[\s/>])'
    root = game / 'panorama/layout'
    count = 0
    for path in sorted(root.rglob('*.xml')):
        original = path.read_bytes()
        parts = re.split(rb'(<!--.*?-->)', original, flags=re.S)
        updated = b''.join(part if part.startswith(b'<!--') else re.sub(pattern, rb'\1Panel', part) for part in parts)
        if updated == original:
            continue
        backup = game / 'panorama-layout-before-compat' / path.relative_to(root)
        if backup.exists():
            raise ValueError('Layout backup already exists: ' + str(backup))
        backup.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, backup)
        path.write_bytes(updated)
        count += 1
        print('Adapted unsupported types:', path.relative_to(root))
    print(f'Adapted {count} layouts; original IDs and children preserved.')


def install_retail_fallback(game):
    """Install offline API fallbacks and the visible local profile editor."""
    import json
    root = game / 'panorama'
    apis = {'UiToolkitAPI'}
    for path in root.rglob('*'):
        if path.suffix in ('.js', '.xml') and path.name != 'android_retail_fallback.js':
            apis.update(re.findall(r'\b([A-Za-z]\w*API)\s*\.', path.read_text(errors='replace')))
    source_root = Path(__file__).resolve().parents[1] / 'ohos/overlay/csgo/panorama'
    for relative in ('scripts/offline_profile_menu.js', 'layout/popups/popup_offline_profile.xml'):
        apis.update(re.findall(r'\b([A-Za-z]\w*API)\s*\.', (source_root / relative).read_text()))
    template = Path(__file__).resolve().parent / 'android_retail_fallback.js'
    fallback = root / 'scripts/android_retail_fallback.js'
    maps = sorted(p.stem for p in (game / 'maps').glob('*.bsp') if re.fullmatch(r'[A-Za-z0-9_]+', p.stem))
    fallback.write_text('this.__offlineRetailAPIs = ' + json.dumps(sorted(apis)) + ';\n' + 'this.__offlineRetailMaps = ' + json.dumps(maps) + ';\n' + template.read_text())
    menu = root / 'layout/mainmenu.xml'
    menu_data = menu.read_bytes()
    source_root = Path(__file__).resolve().parents[1] / 'ohos/overlay/csgo/panorama'
    shutil.copy2(source_root / 'scripts/mainmenu_play.js', root / 'scripts/mainmenu_play.js')
    scoreboard = root / 'scripts/scoreboard.js'
    if scoreboard.exists():
        data = scoreboard.read_text()
        source = (source_root / 'scripts/scoreboard.js').read_text()
        # Update only the avatar identity block, retaining the user's retail script.
        pattern = r"\t+if \( GameStateAPI\.IsXuidValid\( oPlayer\.m_xuid \) \).*?(?=\t+var elPlayerColor = elAvatarImage)"
        replacement = re.search(r"\t+var offlineLocal = typeof OfflineProfileAPI.*?(?=\t+var elPlayerColor = elAvatarImage)", source, re.S)
        if 'var offlineLocal = typeof OfflineProfileAPI' not in data and replacement:
            updated, count = re.subn(pattern, lambda _: replacement.group(0), data, count=1, flags=re.S)
            if count:
                saved = game / 'panorama-before-retail-fallback/scripts/scoreboard.js'
                if not saved.exists():
                    saved.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(scoreboard, saved)
                scoreboard.write_text(updated)
    profile_script_source = source_root / 'scripts/offline_profile_menu.js'
    profile_style_source = source_root / 'styles/offline_profile_menu.css'
    profile_popup_source = source_root / 'layout/popups/popup_offline_profile.xml'
    context_card = root / 'layout/context_menus/context_menu_playercard.xml'
    context_script = root / 'scripts/context_menus/context_menu_playercard.js'
    if context_card.exists():
        card_data = context_card.read_bytes()
        if b'offline_profile_menu.js' not in card_data:
            card_data = re.sub(rb'(</scripts>)', b'<include src="file://{resources}/scripts/offline_profile_menu.js" /></scripts>', card_data, count=1)
        context_card.write_bytes(card_data)
    if context_script.exists():
        # This script contains only retail player-card actions plus the local edit
        # route; install its tracked source so upgrades replace earlier injections cleanly.
        shutil.copy2(source_root / 'scripts/context_menus/context_menu_playercard.js', context_script)
    playercard_path = root / 'layout/playercard.xml'
    if playercard_path.exists():
        playercard_data = playercard_path.read_bytes()
        playercard_data = re.sub(rb'<Button\b[^>]*id="OfflineProfileEditButton"[^>]*>.*?</Button>', b'', playercard_data, flags=re.S)
        playercard_data = re.sub(rb'<include\b[^>]*offline_profile_menu\.js[^>]*/>', b'', playercard_data)
        playercard_path.write_bytes(playercard_data)
        playercard_css = root / 'styles/playercard.css'
        if playercard_css.exists():
            css_data = playercard_css.read_bytes()
            css_data = re.sub(rb'\.player-card-edit-button(?:__icon)?(?:\s*:[^{]+)?\s*\{[^}]*\}', b'', css_data)
            css_data = re.sub(rb'\.player-card-edit-button:hover\s+\.player-card-edit-button__icon\s*\{[^}]*\}', b'', css_data)
            playercard_css.write_bytes(css_data)
    menu_data = re.sub(rb'<include\b[^>]*offline_profile_menu\.css[^>]*/>', b'', menu_data)
    menu_data = re.sub(rb'<include\b[^>]*offline_profile_menu\.js[^>]*/>', b'', menu_data)
    # Migrate both earlier profile entries without replacing the retail layout.
    menu_data = re.sub(rb'<Panel\b[^>]*id="OfflineProfileEditor"[^>]*>.*?</Panel>', b'', menu_data, flags=re.S)
    menu_data = re.sub(rb'<Button\b[^>]*id="MainMenuNavBarProfile"[^>]*>.*?</Button>', b'', menu_data, flags=re.S)
    menu_data = re.sub(rb'<Button\b[^>]*id="OfflineProfileSidebarButton"[^>]*>.*?</Button>', b'', menu_data, flags=re.S)
    menu_updated = re.sub(rb'(</?)(CSGOChat)(?=[\s/>])', rb'\1Panel', menu_data)
    (root / 'scripts').mkdir(parents=True, exist_ok=True)
    (root / 'styles').mkdir(parents=True, exist_ok=True)
    (root / 'layout/popups').mkdir(parents=True, exist_ok=True)
    shutil.copy2(profile_script_source, root / 'scripts/offline_profile_menu.js')
    shutil.copy2(profile_style_source, root / 'styles/offline_profile_menu.css')
    shutil.copy2(profile_popup_source, root / 'layout/popups/popup_offline_profile.xml')
    (root / 'layout/popups/popup_offline_profile.xml').write_bytes(re.sub(rb'<scripts>', b'<scripts><include src="file://{resources}/scripts/android_retail_fallback.js" />', (root / 'layout/popups/popup_offline_profile.xml').read_bytes(), count=1))
    if menu_updated != menu.read_bytes():
        saved = game / 'panorama-mainmenu-before-chat-fallback.xml'
        if not saved.exists():
            shutil.copy2(menu, saved)
        menu.write_bytes(menu_updated)
    include = b'<include src="file://{resources}/scripts/android_retail_fallback.js" />'
    backup_root = game / 'panorama-before-retail-fallback'
    changed = 0
    for path in (root / 'layout').rglob('*.xml'):
        data = path.read_bytes()
        if include in data:
            continue
        updated = re.sub(rb'<scripts>', b'<scripts>' + include, data, count=1)
        if updated == data:
            updated = re.sub(rb'(<root[^>]*>)', rb'\1<scripts>' + include + b'</scripts>', data, count=1)
        if updated != data:
            backup = backup_root / path.relative_to(root)
            if not backup.exists():
                backup.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(path, backup)
            path.write_bytes(updated)
            changed += 1
    print(f'Retail fallback: {len(apis)} API names, {changed} layouts updated; online services remain TODO.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, help='PAN resource pack, unused for repair-only operations')
    parser.add_argument('game', type=Path, help='Game directory containing panorama, e.g. Games/CSGO/csgo')
    parser.add_argument('--repair-hud-only', action='store_true', help='Repair audited unsupported types in all expanded layouts without reimporting')
    parser.add_argument('--retail-fallback-only', action='store_true', help='Install offline API fallbacks into existing loose retail layouts')
    args = parser.parse_args()
    if args.retail_fallback_only:
        install_retail_fallback(args.game)
        install_touch_hud(args.game)
    elif args.repair_hud_only:
        repair_hud(args.game)
        install_touch_hud(args.game)
    else:
        prepare(args.source, args.game)
        install_touch_hud(args.game)
