"""Exercise six owned UDP connections against an isolated real DDNet server."""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import time

root = Path.cwd()
review = root / 'native-menu-review'
review.mkdir(exist_ok=True)
server_log = review / 'fleet-server.log'
main_log = review / 'fleet-main.log'
target_log = review / 'fleet-target.log'
fifo = root / 'fleet-input.fifo'
processes = []
streams = []

def launch(args, path, home):
    home.mkdir(exist_ok=True)
    stream = path.open('w')
    streams.append(stream)
    env = dict(os.environ, XDG_DATA_HOME=str(home), SDL_AUDIODRIVER='dummy', LIBGL_ALWAYS_SOFTWARE='1')
    process = subprocess.Popen(args, cwd=root, env=env, stdin=subprocess.DEVNULL, stdout=stream, stderr=subprocess.STDOUT)
    processes.append(process)
    return process

def command(value):
    descriptor = os.open(fifo, os.O_WRONLY | os.O_NONBLOCK)
    try:
        os.write(descriptor, (value + '\n').encode())
    finally:
        os.close(descriptor)

def wait_for(test, seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        for process in processes:
            if process.poll() is not None:
                raise RuntimeError(f'Fleet test process exited: {process.returncode}')
        if test():
            return
        time.sleep(0.25)
    raise RuntimeError('Fleet integration condition timed out')

client = root / 'build-native-menu' / 'DDNet'
server = root / 'build-native-menu' / 'DDNet-Server'
base = [str(client), 'loglevel 2', 'cl_menu_map ""', 'snd_enable 0', 'cl_show_welcome 0',
        'cl_skip_start_menu 1', 'cl_auto_demo_record 1', 'cl_touch_controls 0', 'cl_assist_quick_binds 1', 'cl_assist_bind_mask 511', 'gfx_backend OpenGL', 'gfx_fullscreen 0', 'gfx_screen_width 640',
        'gfx_screen_height 360', 'cl_refresh_rate 120', 'cl_refresh_rate_inactive 120', 'gfx_refresh_rate 120']
try:
    launch([str(server), 'bindaddr 127.0.0.1', 'sv_port 18303', 'sv_register 0', 'sv_name FleetFixture',
            'sv_map dm1', 'sv_max_clients 16', 'sv_max_clients_per_ip 8', 'sv_rcon_password local-only-fixture'],
           server_log, root / 'fleet-server-home')
    time.sleep(2)
    launch(base + ['player_name fleet-target', 'cl_auto_pvp 0', 'cl_dummy_duel 0', 'connect 127.0.0.1:18303'],
           target_log, root / 'fleet-target-home')
    wait_for(lambda: 'player has entered the game' in server_log.read_text(errors='replace'), 40)
    launch(base + ['player_name fleet-main', 'cl_dummy_name fleet-helper', 'cl_auto_pvp 0', 'cl_dummy_duel 1',
                   'cl_dummy_fleet_count 5', f'cl_input_fifo {fifo}', 'connect 127.0.0.1:18303'],
           main_log, root / 'fleet-main-home')
    wait_for(lambda: fifo.exists() and 'fifo: Opened fifo' in main_log.read_text(errors='replace'), 40)
    wait_for(lambda: len(re.findall('player has entered the game', server_log.read_text(errors='replace'))) >= 2, 40)
    wait_for(lambda: 'demo_recorder: Recording to' in main_log.read_text(errors='replace'), 40)
    command('dummy_fleet 5')
    def connected():
        command('dummy_fleet_status')
        return 'connected=5 requested=5' in main_log.read_text(errors='replace')
    wait_for(connected, 75)
    command('cl_dummy 0')
    command('assist_menu 1')
    command('+assist_menu')
    def exercised():
        content = main_log.read_text(errors='replace')
        identities = {int(bot): int(cid) for bot, cid in re.findall(r'dummy=(\d+) id=(\d+) snapshot=\d+ input=\d+', content)}
        targets = {int(bot) for bot, target in re.findall(r'fleet-agent: bot=(\d+) .*?target=(-?\d+)', content) if int(target) == 0}
        travel = {int(bot): float(value) for bot, value in re.findall(r'fleet-agent: bot=(\d+) .*?travel=([0-9.]+)', content)}
        return set(identities) == {2, 3, 4, 5} and targets == {1, 2, 3, 4, 5} and all(travel.get(bot, 0) > 16 for bot in (1, 2, 3, 4, 5))
    wait_for(exercised, 80)
    command('dummy_fleet_status')
    time.sleep(1)
    content = main_log.read_text(errors='replace')
    states = {}
    for bot, cid, snapshot, predicted in re.findall(r'dummy=(\d+) id=(\d+) snapshot=(\d+) input=(\d+)', content):
        states[int(bot)] = dict(client_id=int(cid), snapshot_tick=int(snapshot), input_tick=int(predicted))
    assert re.search(r'fleet-agent: bot=1 .*?independent=1', content)
    assert len({state['client_id'] for state in states.values()}) == 4
    assert all(state['input_tick'] >= state['snapshot_tick'] > 0 for state in states.values())
    command('assist_touch_status')
    wait_for(lambda: re.search(r'assist-touch: present=9 visible=9 menu=1 ordinary=0 total=29 touch=0', main_log.read_text(errors='replace')) is not None, 10)
    before = set((root / 'fleet-main-home').rglob('screenshots/*.png'))
    command('screenshot')
    wait_for(lambda: bool(set((root / 'fleet-main-home').rglob('screenshots/*.png')) - before), 15)
    time.sleep(1)
    shot = max(set((root / 'fleet-main-home').rglob('screenshots/*.png')) - before, key=lambda p: p.stat().st_mtime_ns)
    shutil.copyfile(shot, review / 'persistent-controls-ingame.png')
    report = dict(source_commit=os.environ.get('GITHUB_SHA'), dummies=5, owned_connections=6,
                  total_connections_with_opponent=7, protocol='0.6', isolated_loopback_server=True,
                  fleet_network_verified=True, assist_layer_visible_with_touch_disabled=True, all_five_pvp_targets_verified=True,
                  extra_bot_authoritative_movement_verified=True, standard_dummy_independent_snapshot_verified=True, peer_states=states)
    (review / 'fleet-network-checks.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report), flush=True)
finally:
    for process in reversed(processes):
        if process.poll() is None:
            process.terminate()
    for process in processes:
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
    for stream in streams:
        stream.close()
