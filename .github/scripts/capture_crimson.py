import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import time

root = Path.cwd()
review = root / 'native-menu-review'
review.mkdir(exist_ok=True)
data_home = root / 'native-menu-home'
data_home.mkdir(exist_ok=True)
fifo = root / 'native-menu.fifo'
env = dict(os.environ, XDG_DATA_HOME=str(data_home), SDL_AUDIODRIVER='dummy', LIBGL_ALWAYS_SOFTWARE='1', SDL_MOUSE_RELATIVE_MODE_WARP='1')
log = (review / 'client.log').open('w')
args = [str(root / 'build-native-menu' / 'DDNet'), 'loglevel 2', 'cl_menu_map ""', 'snd_enable 0',
        'cl_show_welcome 0', 'cl_skip_start_menu 1', 'ui_mousesens 100', 'gfx_backend OpenGL', 'gfx_fullscreen 1',
        'gfx_screen_width 1600', 'gfx_screen_height 740', 'cl_refresh_rate 60', 'gfx_refresh_rate 60',
        f'cl_input_fifo {fifo}', 'assist_menu 0']
process = None

def command(text):
    fd = os.open(fifo, os.O_WRONLY | os.O_NONBLOCK)
    try:
        os.write(fd, (text + '\n').encode())
    finally:
        os.close(fd)

def capture(name, commands):
    for value in commands:
        command(value)
    time.sleep(2)
    before = set(data_home.rglob('screenshots/*.png'))
    command('screenshot')
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f'Native client exited with {process.returncode}')
        created = set(data_home.rglob('screenshots/*.png')) - before
        if created:
            screenshot = max(created, key=lambda p: p.stat().st_mtime_ns)
            # The engine writes asynchronously; allow its PNG encoder to finish.
            time.sleep(1)
            shutil.copyfile(screenshot, review / f'{name}.png')
            print('Captured', name, flush=True)
            return
        time.sleep(0.5)
    raise RuntimeError(f'No native screenshot for {name}')

def start_client():
    global process
    offset = (review / 'client.log').stat().st_size
    process = subprocess.Popen(args, cwd=root, env=env, stdout=log, stderr=subprocess.STDOUT)
    deadline = time.monotonic() + 120
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f'Native client exited with {process.returncode}')
        if fifo.exists() and 'fifo: Opened fifo' in (review / 'client.log').read_text(errors='replace')[offset:]:
            time.sleep(1)
            return
        time.sleep(0.5)
    raise RuntimeError('Native client did not initialize its console FIFO')

def query_int(name):
    offset = (review / 'client.log').stat().st_size
    command(name)
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        values = re.findall(r'config: Value: ([0-9]+)', (review / 'client.log').read_text(errors='replace')[offset:])
        if values:
            return int(values[-1])
        time.sleep(0.1)
    raise RuntimeError(f'No console value returned for {name}')

def query_text(name):
    offset = (review / 'client.log').stat().st_size
    command(name)
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        values = re.findall(r'config: Value: ([^\r\n]+)', (review / 'client.log').read_text(errors='replace')[offset:])
        if values:
            return values[-1].strip()
        time.sleep(0.1)
    raise RuntimeError(f'No console value returned for {name}')

def move_cursor(x, y):
    # DDNet uses a relative virtual cursor; bound it at the origin first.
    for _ in range(4):
        subprocess.run(['xdotool', 'mousemove_relative', '--', '-600', '-300'], check=True)
        time.sleep(0.1)
    for step in range(4):
        dx = round(x * (step + 1) / 4) - round(x * step / 4)
        dy = round(y * (step + 1) / 4) - round(y * step / 4)
        subprocess.run(['xdotool', 'mousemove_relative', '--', str(dx), str(dy)], check=True)
        time.sleep(0.1)

def click(x, y):
    move_cursor(x, y)
    time.sleep(0.2)
    subprocess.run(['xdotool', 'mousedown', '1'], check=True)
    time.sleep(0.15)
    subprocess.run(['xdotool', 'mouseup', '1'], check=True)
    time.sleep(0.2)

try:
    start_client()
    assert query_text("cl_languagefile") == "languages/russian.txt"
    assert query_int("cl_assist_style_version") == 6
    for page in range(4):
        capture(f'page-{page}', [f'assist_menu {page}'])
    # Exercise the real commands with the obsolete master disabled.
    command('cl_aim_enabled 0')
    names = ['cl_aim_fire', 'cl_aim_hook', 'cl_laser_aim', 'cl_auto_hammer', 'cl_avoid_freeze']
    binds = ['+assist_fire', '+assist_hook', '+assist_laser', '+assist_hammer', '+assist_freeze']
    for name in names:
        command(f'{name} 0')
    for index, bind in enumerate(binds):
        command(bind)
        assert [query_int(name) for name in names] == [int(i <= index) for i in range(len(names))]
    command('cl_hook_fx_style 3')
    command('+assist_chain')
    assert query_int('cl_hook_fx_style') == 0
    command('+assist_chain')
    assert query_int('cl_hook_fx_style') == 3
    capture('laser-rescue-settings', ['assist_menu 0'])
    assert query_int('cl_laser_rescue') == 1
    click(1285, 418)
    assert query_int('cl_laser_rescue') == 0
    assert query_int('cl_laser_aim') == 1
    capture('laser-rescue-off', [])
    click(1285, 418)
    assert query_int('cl_laser_rescue') == 1
    for page in range(4):
        capture(f'russian-page-{page}', ['cl_languagefile languages/russian.txt', f'assist_menu {page}'])
    for style in range(1, 13):
        capture(f'hook-style-{style}', [f'cl_hook_fx_style {style}', 'cl_assist_visual_page 0', 'assist_menu 2'])
    for expected, x, y in ((6, 998, 538), (7, 1120, 538), (8, 1240, 538), (9, 1120, 580)):
        click(x, y)
        assert query_int('cl_hook_fx_impact_mode') == expected
    command('cl_hook_fx_impact_size 46')
    for mode in range(10):
        capture(f'impact-mode-{mode}', [f'cl_hook_fx_impact_mode {mode}'])
    capture('impact-original-chain', ['cl_hook_fx_style 0', 'cl_hook_fx_impact_mode 6'])
    command('cl_hook_fx_style 12')
    command('cl_hook_fx_impact_size 30')
    command('cl_hook_fx_impact_mode 0')
    capture('indicators', ['cl_assist_visual_page 1'])
    command('cl_assist_visual_page 0')
    capture('kog-settings', ['assist_menu 1', 'cl_avoid_freeze_profile 0'])
    command('cl_avoid_kog_margin 4')
    command('cl_avoid_freeze_margin 12')
    click(790, 318)
    assert query_int('cl_avoid_freeze_profile') == 1
    click(610, 318)
    assert query_int('cl_avoid_freeze_profile') == 0
    click(1180, 330)
    assert query_int('cl_avoid_kog_margin') != 4
    assert query_int('cl_avoid_freeze_margin') == 12
    command('cl_avoid_kog_margin 4')
    capture('defense-settings', ['cl_avoid_freeze_profile 1', 'cl_avoid_freeze_pvp 1', 'cl_avoid_freeze_rescue_hook 1'])
    assert query_int('cl_avoid_kog_margin') == 4
    assert query_int('cl_avoid_freeze_margin') == 12
    command('cl_auto_pvp 0')
    capture('auto-duel-settings', ['assist_menu 1', 'cl_assist_movement_page 1'])
    click(850, 294)
    assert query_int('cl_auto_pvp') == 1
    command('+assist_pvp')
    assert query_int('cl_auto_pvp') == 0
    command('+assist_pvp')
    assert query_int('cl_auto_pvp') == 1
    assert query_int('cl_auto_pvp_full_control') == 1
    click(1285, 284)
    assert query_int('cl_auto_pvp_full_control') == 0
    capture('auto-duel-manual-override', [])
    click(1285, 284)
    assert query_int('cl_auto_pvp_full_control') == 1
    assert query_int('cl_auto_pvp_contain') == 1
    click(1285, 388)
    assert query_int('cl_auto_pvp_contain') == 0
    capture('auto-duel-containment-off', [])
    click(1285, 388)
    assert query_int('cl_auto_pvp_contain') == 1
    assert query_int('cl_auto_pvp_map') == 1
    click(1285, 422)
    assert query_int('cl_auto_pvp_map') == 0
    capture('auto-duel-map-analysis-off', [])
    click(1285, 422)
    assert query_int('cl_auto_pvp_map') == 1
    assert query_int('cl_auto_pvp_transfer') == 1
    click(1285, 457)
    assert query_int('cl_auto_pvp_transfer') == 0
    capture('auto-duel-transfer-off', [])
    click(1285, 457)
    assert query_int('cl_auto_pvp_transfer') == 1
    assert query_int('cl_auto_pvp_motion') == 1
    click(1285, 492)
    assert query_int('cl_auto_pvp_motion') == 0
    click(1285, 492)
    assert query_int('cl_auto_pvp_motion') == 1
    capture('combat-mobility-settings', [])
    assert query_int('cl_auto_pvp_technique') == 1
    click(1285, 527)
    assert query_int('cl_auto_pvp_technique') == 0
    click(1285, 527)
    assert query_int('cl_auto_pvp_technique') == 1
    capture('hook-hammer-settings', [])
    click(850, 476)
    assert query_int('cl_auto_pvp_roam') == 0
    click(850, 476)
    assert query_int('cl_auto_pvp_roam') == 1
    click(850, 511)
    assert query_int('cl_auto_pvp_transit') == 0
    click(850, 511)
    assert query_int('cl_auto_pvp_transit') == 1
    capture('patrol-pvp-settings', [])
    capture('auto-duel-enabled', [])
    command('cl_auto_pvp 0')
    capture('dummy-duel-settings', ['cl_dummy_duel 0', 'cl_assist_movement_page 3'])
    click(850, 294)
    assert query_int('cl_dummy_duel') == 1
    assert query_int('cl_auto_pvp') == 0
    assert query_int('cl_companion') == 0
    click(1285, 284)
    assert query_int('cl_dummy_duel_transit') == 0
    click(1285, 284)
    assert query_int('cl_dummy_duel_transit') == 1
    click(1285, 319)
    assert query_int('cl_dummy_duel_roam') == 0
    click(1285, 319)
    assert query_int('cl_dummy_duel_roam') == 1
    click(806, 385)
    assert query_int('cl_dummy_fleet_count') == 5
    capture('fleet-patrol-settings', [])
    capture('dummy-duel-enabled', [])
    click(850, 294)
    assert query_int('cl_dummy_duel') == 0
    capture('companion-settings', ['cl_companion 0', 'cl_dummy_duel 1', 'cl_companion_target_mode 1', 'cl_assist_movement_page 2'])
    click(850, 294)
    assert query_int('cl_companion') == 1
    assert query_int('cl_dummy_duel') == 0
    assert query_int('cl_auto_pvp') == 0
    assert query_int('cl_companion_target_mode') == 1
    click(1285, 284)
    assert query_int('cl_companion_target_mode') == 0
    capture('companion-follow-mode', [])
    click(1285, 284)
    assert query_int('cl_companion_target_mode') == 1
    for name,y in [('cl_companion_flight',318),('cl_companion_hook',353),('cl_companion_jump',388),('cl_companion_hammer',422),('cl_companion_fast_routes',457),('cl_companion_freeze_transit',492)]:
        previous=query_int(name)
        click(1285,y)
        assert query_int(name) == 1-previous
        click(1285,y)
        assert query_int(name) == previous
    command('cl_companion_flight 0')
    previous=query_int('cl_companion_boost')
    click(1285,457)
    assert query_int('cl_companion_boost') == 1-previous
    click(1285,457)
    assert query_int('cl_companion_boost') == previous
    command('cl_companion_flight 1')
    reserve=query_int('cl_companion_flight_reserve')
    click(720, 435)
    assert query_int('cl_companion_flight_reserve') != reserve
    capture('companion-hover-tuning', [])
    command(f'cl_companion_flight_reserve {reserve}')
    command('cl_companion 0')
    command('cl_assist_movement_page 0')
    for material in range(3):
        capture(f'material-{material}', [f'cl_assist_material {material}', 'assist_menu 0'])
    command('cl_assist_material 1')
    command('assist_menu 0')
    time.sleep(0.5)
    click(863, 232)
    assert [query_int(name) for name in names] == [0, 1, 1, 1, 1]
    capture('independent-switch', [])
    click(863, 232)
    click(1180, 237)
    assert query_int('cl_aim_fov') != 30
    capture('slider-after', [])
    click(916, 122)
    assert query_int('cl_aim_fov') == 30
    assert [query_int(name) for name in names] == [1, 1, 1, 1, 1]
    command('assist_menu 3')
    time.sleep(0.5)
    click(596, 313)
    assert [query_int(name) for name in names] == [0, 1, 1, 1, 1]
    capture('compact-bind-off', [])
    click(596, 313)
    click(1228, 234)
    capture('color-picker', [])
    subprocess.run(['xdotool', 'key', 'Escape'], check=True)
    command('assist_menu 0')
    for material, y in [(0, 458), (1, 501), (2, 544)]:
        click(350, y)
        assert query_int('cl_assist_material') == material
        capture(f'material-mouse-{material}', [])
    click(350, 501)
    color = 0x80facb99
    command(f'cl_hook_fx_color {color}')
    assert query_int('cl_hook_fx_color') == color
    command('quit')
    assert process.wait(timeout=15) == 0
    start_client()
    assert query_int('cl_hook_fx_color') == color, 'Saved color alpha changed after restart'
    assert [query_int(name) for name in names] == [1, 1, 1, 1, 1], 'Independent states changed after restart'
    assert query_int('cl_avoid_freeze_rescue_hook') == 1
    assert query_int('cl_assist_material') == 1
    assert query_int('cl_avoid_kog_margin') == 4
    assert query_int('cl_avoid_freeze_margin') == 12
    assert query_int('cl_avoid_freeze_profile') == 1
    capture('character-effects', ['cl_assist_visual_page 2', 'assist_menu 2', 'cl_cosmetic_spawn 0', 'cl_cosmetic_trail 0', 'cl_cosmetic_cursor 0', 'cl_cosmetic_rainbow 0', 'cl_assist_hide_fov 0'])
    unchanged = [query_int(name) for name in names]
    click(850, 284)
    assert query_int('cl_cosmetic_spawn') == 1
    click(1285, 284)
    assert query_int('cl_cosmetic_cursor') == 1
    click(850, 454)
    assert query_int('cl_cosmetic_trail') == 1
    click(1285, 389)
    assert query_int('cl_assist_hide_fov') == 1
    assert [query_int(name) for name in names] == unchanged
    click(1285, 448)
    assert query_int('cl_cosmetic_rainbow') == 1
    capture('character-effects-enabled', [])
    subprocess.run(['xdotool', 'click', '--repeat', '3', '--delay', '150', '5'], check=True)
    time.sleep(0.5)
    for style in range(8):
        capture(f'movement-trail-{style}', [f'cl_cosmetic_trail_style {style}'])
    subprocess.run(['xdotool', 'click', '--repeat', '10', '--delay', '100', '4'], check=True)
    time.sleep(0.5)
    capture('button-layout-editor', ['cl_assist_interface_page 1', 'assist_menu 3'])
    click(850, 359)
    assert query_int('cl_assist_bind_mask') == 509
    assert [query_int(name) for name in names] == unchanged
    click(850, 359)
    assert query_int('cl_assist_bind_mask') == 511
    configs = list(data_home.rglob('touch_controls.json'))
    baseline_file = max(configs, key=lambda p: p.stat().st_mtime_ns) if configs else root / 'data/touch_controls.json'
    previous_layout = json.loads(baseline_file.read_text())
    previous = next(b for b in previous_layout['touch-buttons'] if b['behavior'].get('command') == '+assist_fire')
    click(796, 400)
    click(750, 446)
    click(806, 492)
    click(700, 532)
    time.sleep(0.5)
    configs = list(data_home.rglob('touch_controls.json'))
    assert configs, 'Button editor did not write the user layout'
    layout_file = max(configs, key=lambda p: p.stat().st_mtime_ns)
    saved_layout = json.loads(layout_file.read_text())
    saved = next(b for b in saved_layout['touch-buttons'] if b['behavior'].get('command') == '+assist_fire')
    assert saved['x'] != previous['x'] and saved['y'] != previous['y'] and saved['w'] != previous['w']
    assert saved['x'] + saved['w'] <= 1000000 and saved['y'] + saved['h'] <= 1000000
    assert previous_layout['touch-buttons'][:20] == saved_layout['touch-buttons'][:20]
    capture('button-layout-saved', [])
    def assist_status():
        offset = (review / 'client.log').stat().st_size
        command('assist_touch_status')
        end = time.monotonic() + 10
        while time.monotonic() < end:
            if process.poll() is not None:
                raise RuntimeError(f'Native client exited during touch reload: {process.returncode}')
            matches = re.findall(r'assist-touch: present=(\d+) visible=(\d+) menu=(\d+) ordinary=(\d+) total=(\d+) touch=(\d+)', (review / 'client.log').read_text(errors='replace')[offset:])
            if matches:
                return dict(zip(('present', 'visible', 'menu', 'ordinary', 'total', 'touch'), map(int, matches[-1])))
            time.sleep(0.1)
        raise RuntimeError('No SILT touch status returned')
    own_commands = {b['behavior'].get('command') for b in saved_layout['touch-buttons'][20:]}
    foreign = dict(saved_layout, **{'touch-buttons': saved_layout['touch-buttons'][:20]})
    command('cl_assist_touch_version 3')
    command('cl_companion_touch_version 1')
    command('cl_touch_controls 0')
    command('cl_assist_quick_binds 1')
    command('cl_assist_bind_mask 511')
    layout_file.write_text(json.dumps(foreign))
    command('assist_touch_reload')
    assert assist_status() == dict(present=9, visible=9, menu=1, ordinary=0, total=29, touch=0)
    restored = json.loads(layout_file.read_text())
    assert restored['touch-buttons'][:20] == foreign['touch-buttons']
    assert next(b for b in restored['touch-buttons'] if b['behavior'].get('command') == '+assist_fire') == saved
    for _ in range(3):
        command('assist_touch_reload')
        assert assist_status()['total'] == 29
    assert all(sum(b['behavior'].get('command') == c for b in restored['touch-buttons']) == 1 for c in own_commands)
    command('cl_assist_quick_binds 0')
    command('cl_assist_bind_mask 0')
    assert assist_status() == dict(present=9, visible=1, menu=1, ordinary=0, total=29, touch=0)
    command('cl_assist_quick_binds 1')
    command('cl_assist_bind_mask 511')
    # A conditional duplicate menu in an imported layout must not hide or block the real menu.
    duplicate = json.loads(json.dumps(restored))
    menu = next(b for b in duplicate['touch-buttons'] if b['behavior'].get('command') == '+assist_menu')
    menu['visibilities'] = ['extra-menu']
    duplicate['touch-buttons'].append(dict(menu))
    layout_file.write_text(json.dumps(duplicate))
    command('assist_touch_reload')
    assert assist_status()['total'] == 29 and assist_status()['menu'] == 1
    assert not next(b for b in json.loads(layout_file.read_text())['touch-buttons'] if b['behavior'].get('command') == '+assist_menu')['visibilities']
    # The half-size editor setting must remain valid when the layout is reloaded.
    small = json.loads(json.dumps(restored))
    fire = next(b for b in small['touch-buttons'] if b['behavior'].get('command') == '+assist_fire')
    fire['w'], fire['h'] = 29000, 30000
    layout_file.write_text(json.dumps(small))
    offset = (review / 'client.log').stat().st_size
    command('assist_touch_reload')
    assert assist_status()['present'] == 9
    assert 'assist-touch: reload=1' in (review / 'client.log').read_text(errors='replace')[offset:]
    layout_file.write_text('{broken')
    offset = (review / 'client.log').stat().st_size
    command('assist_touch_reload')
    assert assist_status()['menu'] == 1
    assert 'assist-touch: reload=0' in (review / 'client.log').read_text(errors='replace')[offset:]
    assert layout_file.read_text() == '{broken'
    # Restart with a foreign layout and already-completed migration flags.
    layout_file.write_text(json.dumps(foreign))
    command('quit')
    assert process.wait(timeout=15) == 0
    start_client()
    assert assist_status() == dict(present=9, visible=9, menu=1, ordinary=0, total=29, touch=0)
    capture('persistent-controls-restored', ['cl_assist_interface_page 0', 'assist_menu 3'])
    before_functions = [query_int(name) for name in names]
    command('cl_assist_panel_hidden 1')
    assert assist_status()['visible'] == 0 and assist_status()['menu'] == 0
    assert [query_int(name) for name in names] == before_functions
    command('cl_assist_panel_hidden 0')
    command('cl_assist_menu_visible 0')
    assert assist_status()['menu'] == 0
    command('assist_buttons_show')
    assert assist_status()['visible'] == 9 and assist_status()['menu'] == 1
    initial = json.loads(layout_file.read_text())
    fire = next(b for b in initial['touch-buttons'] if b['behavior'].get('command') == '+assist_fire')
    source_x = round((fire['x'] + fire['w']/2)*1600/1000000)
    source_y = round((fire['y'] + fire['h']/2)*740/1000000)
    command('assist_float_edit')
    time.sleep(0.7)
    move_cursor(source_x, source_y)
    subprocess.run(['xdotool','mousedown','1'],check=True)
    time.sleep(0.3)
    for step in range(10):
        dx=round((450-source_x)*(step+1)/10)-round((450-source_x)*step/10)
        dy=round((430-source_y)*(step+1)/10)-round((430-source_y)*step/10)
        subprocess.run(['xdotool','mousemove_relative','--',str(dx),str(dy)],check=True)
        time.sleep(0.06)
    subprocess.run(['xdotool','mouseup','1'],check=True)
    time.sleep(0.5)
    final_layout=json.loads(layout_file.read_text())
    moved=next(b for b in final_layout['touch-buttons'] if b['behavior'].get('command')=='+assist_fire')
    assert moved['x']!=fire['x'] and moved['y']!=fire['y']
    assert moved['w']==fire['w'] and moved['h']==fire['h']
    assert final_layout['touch-buttons'][:20]==initial['touch-buttons'][:20]
    assert [query_int(name) for name in names]==before_functions
    capture('floating-buttons-edit',[])
    click(800,707)
    capture('floating-buttons-settings', ['cl_assist_interface_page 1','assist_menu 3'])
    command('assist_menu 0')
    command('cl_hammer_random_timing 1')
    command('cl_hammer_interval_min 700')
    command('cl_hammer_interval_max 1700')
    time.sleep(0.5)
    move_cursor(1050,500)
    subprocess.run(['xdotool','click','--repeat','12','--delay','80','5'],check=True)
    time.sleep(0.8)
    assert query_int('cl_hammer_random_timing')==1
    assert query_int('cl_hammer_interval_min')==700 and query_int('cl_hammer_interval_max')==1700
    capture('random-hammer-timing',[])
    command('quit')
    assert process.wait(timeout=15) == 0
    (review / 'interaction-checks.json').write_text(json.dumps({'slider_mouse_input': True, 'independent_switch_mouse_input': True, 'compact_bind_mouse_input': True, 'material_mouse_input': True, 'reset_preserves_function_states': True, 'independent_function_commands': True, 'chain_style_restored': True, 'color_alpha_round_trip': True, 'profile_mouse_input': True, 'profile_settings_persisted': True, 'cosmic_styles_captured': 12, 'volumetric_impact_mouse_input': True, 'combat_mobility_mouse_input': True, 'dummy_duel_mouse_input': True, 'hook_hammer_mouse_input': True, 'patrol_mouse_input': True, 'active_transit_mouse_input': True, 'fleet_count_mouse_input': True, 'auto_duel_mouse_input': True, 'full_control_mouse_input': True, 'containment_mouse_input': True, 'map_analysis_mouse_input': True, 'transfer_mouse_input': True, 'laser_rescue_mouse_input': True, 'companion_mouse_input': True, 'pair_flight_mouse_input': True, 'hover_tuning_mouse_input': True, 'freeze_crossing_mouse_input': True, 'fast_pair_route_mouse_input': True, 'default_language_russian': True, 'native_exit': 0, 'cosmetic_controls_mouse_input': True, 'fov_hide_preserves_functions': True, 'individual_button_visibility_mouse_input': True, 'button_layout_saved_verified': True, 'foreign_layout_repair_verified': True, 'persistent_menu_with_touch_disabled_verified': True, 'layout_reload_idempotent_verified': True, 'small_bind_reload_verified': True, 'floating_button_drag_saved_verified': True, 'complete_panel_hide_verified': True, 'menu_hide_recovery_verified': True, 'random_hammer_timing_controls_verified': True}, indent=2) + '\n')
finally:
    if process is not None and process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
    log.close()
    print((review / 'client.log').read_text(errors='replace')[-3500:])
