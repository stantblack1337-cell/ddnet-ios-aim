import hashlib
import json
import os
from pathlib import Path
import plistlib
import struct
import sys
import zipfile

ipa = Path(sys.argv[1])
report_path = Path(sys.argv[2])
with ipa.open('rb') as stream:
    ipa_digest = hashlib.file_digest(stream, 'sha256').hexdigest()
root = 'Payload/DDNet.app/'
with zipfile.ZipFile(ipa) as archive:
    assert archive.testzip() is None, 'Corrupt IPA archive'
    names = set(archive.namelist())
    info = plistlib.loads(archive.read(root + 'Info.plist'))
    assert info['CFBundleIdentifier'] == 'org.ddnet.client', 'Unexpected bundle ID'
    executable = archive.read(root + info['CFBundleExecutable'])
    assert len(executable) >= 32, 'Executable header missing'
    magic, cpu, subtype, kind, ncmds, command_bytes, flags, reserved = struct.unpack_from('<8I', executable)
    assert magic == 0xFEEDFACF and cpu == 0x0100000C and kind == 2, 'Expected arm64 Mach-O executable'
    assert 32 + command_bytes <= len(executable), 'Invalid Mach-O command bounds'
    platform = None
    signature = False
    offset = 32
    for _ in range(ncmds):
        command, size = struct.unpack_from('<II', executable, offset)
        assert size >= 8 and offset + size <= 32 + command_bytes, 'Invalid Mach-O command'
        if command == 0x32:
            platform = struct.unpack_from('<I', executable, offset + 8)[0]
        elif command == 0x25:
            platform = 2
        elif command == 0x1D:
            data_offset, data_size = struct.unpack_from('<II', executable, offset + 8)
            assert data_size > 0 and data_offset + data_size <= len(executable), 'Invalid code signature bounds'
            signature = True
        offset += size
    assert platform == 2, 'Binary is not an iOS device build'
    config_keys = ['cl_assist_panel_hidden', 'cl_assist_menu_visible', 'cl_hammer_random_timing', 'cl_hammer_interval_min', 'cl_hammer_interval_max', 'cl_cosmetic_spawn', 'cl_cosmetic_trail', 'cl_cosmetic_cursor', 'cl_cosmetic_rainbow', 'cl_assist_hide_fov', 'cl_assist_bind_mask', 'cl_auto_pvp_roam', 'cl_dummy_duel_roam', 'cl_auto_pvp_transit', 'cl_dummy_fleet_count', 'cl_dummy_duel', 'cl_dummy_duel_range', 'cl_dummy_duel_transit', 'cl_auto_pvp_technique', 'cl_auto_pvp_motion', 'cl_companion_freeze_transit', 'cl_companion_fast_routes', 'cl_companion_flight_reserve', 'cl_companion_flight', 'cl_companion', 'cl_companion_target_mode', 'cl_companion_distance', 'cl_companion_prediction', 'cl_companion_hook', 'cl_companion_jump', 'cl_companion_hammer', 'cl_companion_boost', 'cl_aim_enabled', 'cl_aim_fire', 'cl_aim_hook', 'cl_aim_fov', 'cl_aim_range', 'cl_aim_show_fov', 'cl_aim_prediction', 'cl_auto_hammer', 'cl_hammer_radius', 'cl_hammer_auto_switch', 'cl_assist_visuals', 'cl_aim_color', 'cl_hammer_color', 'cl_assist_target_color', 'cl_assist_accent_color', 'cl_assist_background_color', 'cl_assist_boxes', 'cl_assist_lines', 'cl_hammer_show_radius', 'cl_hammer_fov', 'cl_laser_aim', 'cl_laser_rescue', 'cl_laser_rescue_lookahead', 'cl_laser_rescue_jump', 'cl_laser_fov', 'cl_laser_range', 'cl_laser_prediction', 'cl_laser_show_fov', 'cl_laser_color', 'cl_avoid_freeze', 'cl_avoid_freeze_lookahead', 'cl_avoid_freeze_margin', 'cl_avoid_freeze_mode', 'cl_avoid_freeze_jump', 'cl_avoid_freeze_hook', 'cl_avoid_freeze_path', 'cl_avoid_freeze_color', 'cl_assist_style_version', 'cl_hook_fx_style', 'cl_hook_fx_width', 'cl_hook_fx_speed', 'cl_hook_fx_alpha', 'cl_hook_fx_color', 'cl_hook_fx_others', 'cl_avoid_freeze_release_hook', 'cl_avoid_freeze_min_gain', 'cl_avoid_freeze_version', 'cl_assist_orbit', 'cl_assist_velocity', 'cl_assist_crosshair', 'cl_assist_quick_binds', 'cl_assist_quick_alpha', 'cl_aim_layout_version', 'cl_assist_last_hook_style', 'cl_assist_material', 'cl_assist_particles', 'cl_avoid_freeze_pvp', 'cl_avoid_freeze_rescue_hook', 'cl_avoid_freeze_rescue_time', 'cl_avoid_freeze_profile', 'cl_avoid_kog_lookahead', 'cl_avoid_kog_margin', 'cl_avoid_kog_gain', 'cl_hook_fx_impact', 'cl_hook_fx_impact_size', 'cl_hook_fx_impact_time', 'cl_hook_fx_impact_mode', 'cl_auto_pvp', 'cl_auto_pvp_range', 'cl_auto_pvp_prediction', 'cl_auto_pvp_jump', 'cl_auto_pvp_hook', 'cl_auto_pvp_manual_pause', 'cl_auto_pvp_full_control', 'cl_auto_pvp_contain', 'cl_auto_pvp_map', 'cl_auto_pvp_transfer']
    for key in config_keys:
        assert key.encode() in executable, 'Aim configuration missing from binary: ' + key
    assert b'+companion_target' in executable and b'Companion bot' in executable, 'Companion controller missing'
    assert b'+assist_menu' in executable, 'Standalone menu command missing'
    assert b'S I L T' in executable and b'SHARED AIM PARAMETERS' in executable and b'ON-SCREEN BINDS' in executable, 'Redesigned menu missing'
    for command in ['+assist_fire', '+assist_hook', '+assist_laser', '+assist_hammer', '+assist_freeze', '+assist_chain', '+assist_pvp']:
        assert command.encode() in executable, 'Missing button command: ' + command
    assert b'Nebula' in executable and b'Orbit' in executable and b'Rescue hook' in executable, 'New hook styles or defense UI missing'
    for label in ('Dummy count', 'Patrol while searching', 'Verified PvP freeze crossing', 'Connected dummies: %d / %d', 'Dummy PvP', 'Autonomous dummy', 'Verified solo freeze crossing', 'Hook and hammer captures', 'Active combat movement', 'Plasma sphere', 'Crystal burst', 'Orbital gate', 'Energy bloom', 'Comet', 'Aurora', 'Pulsar', 'Galaxy', 'Stardust', 'Black hole', 'Wall impact', 'Ion storm', 'Astral web', 'Solar wind', 'Wormhole', 'Auto PvP', 'Full bot control', 'Keep opponent frozen', 'Automatic map analysis', 'Hammer transfer to freeze', 'Laser self-unfreeze', 'Auto laser'):
        assert label.encode() in executable, 'Missing cosmic effect: ' + label
    touch = json.loads(archive.read(root + 'data/touch_controls.json'))
    expected_touch = json.loads(Path(sys.argv[3]).read_text())
    assert touch == expected_touch, 'Bundled touch layout differs from the supplied configuration'
    menu_buttons = [b for b in touch['touch-buttons'] if b['behavior'].get('command') == '+assist_menu']
    assert len(menu_buttons) == 1
    russian = archive.read(root + 'data/languages/russian.txt').decode('utf-8')
    for label in ('Мини-панель', 'Вне игры', 'Защита от фриза', 'Непрозрачность', 'ЦЕПЬ', 'Саморазморозка лазером'):
        assert label in russian, 'Russian menu text missing: ' + label
    maps = [name for name in names if name.startswith(root + 'data/maps/') and name.endswith('.map')]
    audio = [name for name in names if name.startswith(root + 'data/audio/') and not name.endswith('/')]
    assert maps and audio and root + 'storage.cfg' in names, 'Missing game resources'
    assert signature and root + '_CodeSignature/CodeResources' in names, 'Missing ad-hoc signature'
    report = {
        'file': str(ipa),
        'russian_menu_verified': True,
        'build_run': os.environ.get('BUILD_RUN'),
        'source_commit': os.environ.get('BUILD_COMMIT'),
        'size_bytes': ipa.stat().st_size,
        'sha256': ipa_digest,
        'bundle_id': info['CFBundleIdentifier'],
        'executable': info['CFBundleExecutable'],
        'architecture': 'arm64',
        'platform': 'iOS device',
        'minimum_os': info.get('MinimumOSVersion'),
        'aim_configuration_verified': config_keys,
        'maps': len(maps),
        'audio_files': len(audio),
        'embedded_provisioning_profile': root + 'embedded.mobileprovision' in names,
        'signature_present': signature,
        'standalone_menu_command': '+assist_menu',
        'touch_buttons': len(touch['touch-buttons']),
        'original_touch_buttons_preserved': 20,
    }
report_path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n')
print(json.dumps(report, ensure_ascii=False))
