"""Deliver a source-bound IPA and UI evidence without the Actions artifact service."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

mode, tag = sys.argv[1:]
repo = os.environ['GH_REPO']
source = os.environ.get('SILT_DELIVERY_SOURCE', os.environ['GITHUB_SHA'])
checks_required = ('slider_mouse_input', 'independent_switch_mouse_input', 'compact_bind_mouse_input',
                   'material_mouse_input', 'reset_preserves_function_states', 'independent_function_commands',
                   'chain_style_restored', 'color_alpha_round_trip', 'default_language_russian', 'profile_settings_persisted', 'profile_mouse_input', 'auto_duel_mouse_input', 'full_control_mouse_input', 'containment_mouse_input', 'map_analysis_mouse_input', 'transfer_mouse_input', 'laser_rescue_mouse_input', 'companion_mouse_input', 'pair_flight_mouse_input', 'hover_tuning_mouse_input', 'freeze_crossing_mouse_input', 'fast_pair_route_mouse_input', 'volumetric_impact_mouse_input', 'combat_mobility_mouse_input', 'dummy_duel_mouse_input', 'hook_hammer_mouse_input', 'patrol_mouse_input', 'active_transit_mouse_input', 'fleet_count_mouse_input', 'fleet_network_verified', 'cosmetic_controls_mouse_input', 'fov_hide_preserves_functions', 'individual_button_visibility_mouse_input', 'button_layout_saved_verified', 'foreign_layout_repair_verified', 'persistent_menu_with_touch_disabled_verified', 'layout_reload_idempotent_verified', 'small_bind_reload_verified', 'assist_layer_visible_with_touch_disabled', 'floating_button_drag_saved_verified', 'complete_panel_hide_verified', 'menu_hide_recovery_verified', 'random_hammer_timing_controls_verified')

def gh(*args, optional=False):
    for attempt in range(3):
        result = subprocess.run(['gh', *args], capture_output=True, text=True)
        if result.returncode == 0:
            return result.stdout
        if attempt < 2:
            time.sleep(2)
    if optional:
        return None
    raise RuntimeError(result.stderr.strip() or 'GitHub request failed')

def release_data():
    info = json.loads(gh('release', 'view', tag, '--repo', repo, '--json', 'apiUrl'))
    return json.loads(gh('api', info['apiUrl']))

def download(name, directory):
    result = gh('release', 'download', tag, '--repo', repo, '--pattern', name,
                '--dir', str(directory), '--clobber', optional=True)
    return None if result is None else json.loads((directory / name).read_text())

def validate_pair(package, menu, assets):
    assert package['source_commit'] == menu['source_commit'] == source
    assert package['architecture'] == 'arm64' and package['platform'] == 'iOS device'
    assert package['russian_menu_verified'] is True and package['touch_buttons'] == 29
    assert package.get('laser_rescue_physics_verified') is True
    assert package.get('companion_physics_verified') is True
    assert package.get('pair_flight_physics_verified') is True
    assert package.get('hover_rescue_physics_verified') is True
    assert package.get('freeze_transit_physics_verified') is True
    assert package.get('combat_mobility_physics_verified') is True
    assert package.get('dummy_duel_physics_verified') is True
    assert package.get('patrol_physics_verified') is True
    assert package.get('active_pvp_transit_verified') is True
    assert package.get('fleet_agents_physics_verified') is True
    assert package.get('hook_hammer_capture_verified') is True
    assert package.get('duel_physics_verified') is True and package.get('duel_physics_source') == source
    assert any(asset['name'] == 'physics-checks.txt' for asset in assets)
    assert all(menu.get(key) is True for key in checks_required)
    ipa = next(asset for asset in assets if asset['name'] == 'DDNet.ipa')
    assert ipa['size'] == package['size_bytes'] and ipa['digest'] == 'sha256:' + package['sha256']

def main():
    ref = gh('api', f'repos/{repo}/git/ref/tags/{tag}', optional=True)
    if ref is None or json.loads(ref)['object']['sha'] != source:
        print('Direct delivery skipped: release tag does not identify this exact source.')
        return
    release = release_data()
    if not release['draft']:
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary)
            package, menu = download('validation.json', folder), download('menu-checks.json', folder)
            assert package is not None and menu is not None
            validate_pair(package, menu, release['assets'])
        print('The verified release is already public; retaining its first successful package.')
        uploaded()
        return

    folder = Path('direct-delivery')
    folder.mkdir(exist_ok=True)
    if mode == 'menu':
        menu = json.loads(Path('native-menu-review/interaction-checks.json').read_text())
        network = json.loads(Path('native-menu-review/fleet-network-checks.json').read_text())
        assert network['source_commit'] == source and network['dummies'] == 5 and network['owned_connections'] == 6
        assert network['all_five_pvp_targets_verified'] is True and network['extra_bot_authoritative_movement_verified'] is True
        assert network.get('standard_dummy_independent_snapshot_verified') is True
        assert network.get('assist_layer_visible_with_touch_disabled') is True
        menu['assist_layer_visible_with_touch_disabled'] = True
        menu['fleet_network_verified'] = network['fleet_network_verified'] is True
        for name in ('character-effects-enabled', 'button-layout-saved', 'persistent-controls-restored', 'persistent-controls-ingame', 'floating-buttons-edit', 'floating-buttons-settings', 'random-hammer-timing'):
            shutil.copyfile(f'native-menu-review/{name}.png', folder / f'{name}.png')
        shutil.copyfile('native-menu-review/fleet-network-checks.json', folder / 'fleet-network-checks.json')
        shutil.copyfile('native-menu-review/fleet-patrol-settings.png', folder / 'fleet-patrol-preview.png')
        shutil.copyfile('native-menu-review/patrol-pvp-settings.png', folder / 'patrol-pvp-preview.png')
        assert all(menu.get(key) is True for key in checks_required)
        menu['source_commit'] = source
        menu['ui_run'] = os.environ.get('SILT_UI_RUN', os.environ['GITHUB_RUN_ID'])
        (folder / 'menu-checks.json').write_text(json.dumps(menu, indent=2) + '\n')
        shutil.copyfile('native-menu-review/russian-page-0.png', folder / 'menu-preview.png')
        shutil.copyfile('native-menu-review/hook-style-5.png', folder / 'hook-preview.png')
        shutil.copyfile('native-menu-review/companion-settings.png', folder / 'companion-preview.png')
        shutil.copyfile('native-menu-review/combat-mobility-settings.png', folder / 'combat-mobility-preview.png')
        shutil.copyfile('native-menu-review/dummy-duel-enabled.png', folder / 'dummy-duel-preview.png')
        shutil.copyfile('native-menu-review/hook-hammer-settings.png', folder / 'hook-hammer-preview.png')
        for impact in range(6, 10):
            shutil.copyfile(f'native-menu-review/impact-mode-{impact}.png', folder / f'wall-impact-{impact}.png')
    elif mode == 'package':
        env = dict(os.environ, BUILD_COMMIT=source, BUILD_RUN=os.environ.get('SILT_BUILD_RUN', os.environ['GITHUB_RUN_ID']))
        subprocess.run([sys.executable, '.github/scripts/validate_device_package.py', 'artifacts/DDNet.ipa',
                        str(folder / 'validation.json'), 'data/touch_controls.json'], env=env, check=True)
        package = json.loads((folder / 'validation.json').read_text())
        physics = Path('build-duel-physics-results.txt').read_text()
        assert 'source_commit=' + source in physics and 'physics_result=passed' in physics and 'laser_rescue=passed' in physics and 'companion_physics=passed' in physics and 'pair_flight_physics=passed' in physics and 'flight_camera_state=passed' in physics and 'pair_hover_rescue=passed' in physics and 'freeze_transit_physics=passed' in physics and 'fast_pair_route=passed' in physics and 'combat_mobility_physics=passed' in physics and 'dummy_duel_physics=passed' in physics and 'hook_hammer_capture=passed' in physics and 'patrol_physics=passed' in physics and 'active_pvp_transit=passed' in physics and 'fleet_agents_physics=passed' in physics
        package['duel_physics_verified'] = True
        package['laser_rescue_physics_verified'] = True
        package['companion_physics_verified'] = True
        package['pair_flight_physics_verified'] = True
        package['hover_rescue_physics_verified'] = True
        package['freeze_transit_physics_verified'] = True
        package['combat_mobility_physics_verified'] = True
        package['dummy_duel_physics_verified'] = True
        package['patrol_physics_verified'] = True
        package['active_pvp_transit_verified'] = True
        package['fleet_agents_physics_verified'] = True
        package['hook_hammer_capture_verified'] = True
        package['duel_physics_source'] = source
        (folder / 'validation.json').write_text(json.dumps(package, indent=2) + '\n')
        (folder / 'physics-checks.txt').write_text(physics)

        shutil.copyfile('artifacts/DDNet.ipa', folder / 'DDNet.ipa')
        shutil.copyfile('data/touch_controls.json', folder / 'touch_controls.json')
        (folder / 'SHA256SUMS').write_text(package['sha256'] + '  DDNet.ipa\n')
    else:
        raise ValueError('Unknown delivery mode')
    gh('release', 'upload', tag, '--repo', repo, *[str(p) for p in sorted(folder.iterdir())], '--clobber')
    uploaded()
    with tempfile.TemporaryDirectory() as temporary:
        directory = Path(temporary)
        package, menu = download('validation.json', directory), download('menu-checks.json', directory)
        if package is None or menu is None:
            print('Source-bound files uploaded; waiting for the other verification result.')
            return
        release = release_data()
        validate_pair(package, menu, release['assets'])
    gh('release', 'edit', tag, '--repo', repo, '--draft=false', '--latest')
    print('Published the verified Russian SILT IPA and native interface evidence.')

def uploaded():
    output = os.environ.get('GITHUB_OUTPUT')
    if output:
        with open(output, 'a') as stream:
            stream.write('uploaded=true\n')

if __name__ == '__main__':
    main()
