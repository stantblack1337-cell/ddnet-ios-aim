import os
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
env = dict(os.environ, XDG_DATA_HOME=str(data_home), SDL_AUDIODRIVER='dummy', LIBGL_ALWAYS_SOFTWARE='1')
log = (review / 'client.log').open('w')
args = [str(root / 'build-native-menu' / 'DDNet'), 'loglevel 2', 'cl_menu_map ""', 'snd_enable 0',
        'cl_show_welcome 0', 'cl_skip_start_menu 1', 'gfx_backend OpenGL', 'gfx_fullscreen 1',
        'gfx_screen_width 1600', 'gfx_screen_height 740', 'cl_refresh_rate 60', 'gfx_refresh_rate 60',
        f'cl_input_fifo {fifo}', 'assist_menu 0']
process = subprocess.Popen(args, cwd=root, env=env, stdout=log, stderr=subprocess.STDOUT)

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

try:
    deadline = time.monotonic() + 120
    while not fifo.exists():
        if process.poll() is not None or time.monotonic() > deadline:
            raise RuntimeError('Native client did not initialize its console FIFO')
        time.sleep(0.5)
    time.sleep(2)
    for page in range(7):
        capture(f'page-{page}', [f'assist_menu {page}'])
    for style in (2, 3):
        capture(f'hook-style-{style}', [f'cl_hook_fx_style {style}', 'assist_menu 4'])
    for page in (0, 3, 4):
        capture(f'russian-page-{page}', ['cl_languagefile languages/russian.txt', f'assist_menu {page}'])
    command('quit')
    process.wait(timeout=15)
finally:
    if process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
    log.close()
    print((review / 'client.log').read_text(errors='replace')[-3500:])
