import hashlib
import json
from pathlib import Path

config = json.loads(Path('data/touch_controls.json').read_text())
assert config['direct-touch-ingame'] == 'disabled'
assert config['direct-touch-spectate'] == 'aim'
buttons = config['touch-buttons']
assert len(buttons) == 29
menu = [b for b in buttons if b['behavior'].get('command') == '+assist_menu']
assert len(menu) == 1 and menu[0]['behavior']['label'] == 'MENU'
assert menu[0]['behavior']['type'] == 'bind'
assert menu[0]['behavior']['label-type'] == 'plain'
for b in buttons:
    for key in ('x', 'y', 'w', 'h'):
        assert isinstance(b[key], int) and 0 <= b[key] <= 1_000_000
    assert b['x'] + b['w'] <= 1_000_000
    assert b['y'] + b['h'] <= 1_000_000
assert any(b['behavior'].get('id') == 'joystick-aim' for b in buttons)
assert all(any(b['behavior'].get('command') == cmd for b in buttons) for cmd in ('+left', '+right', '+jump', '+fire', '+hook'))
print('Touch configuration: bounds, menu bind and existing movement controls verified')

expected = ['+assist_menu', '+assist_fire', '+assist_hook', '+assist_laser', '+assist_hammer', '+assist_freeze', '+assist_chain', '+assist_pvp', '+companion_target']
for cmd in expected:
    found = [b for b in buttons if b['behavior'].get('command') == cmd]
    assert len(found) == 1
    assert found[0]['w'] == 58000 and found[0]['h'] == 60000
    b = found[0]
    for other in buttons[:20]:
        assert not (b['x'] < other['x'] + other['w'] and b['x'] + b['w'] > other['x'] and b['y'] < other['y'] + other['h'] and b['y'] + b['h'] > other['y'])
assert hashlib.sha256(json.dumps(buttons[:20],sort_keys=True,separators=(',',':'),ensure_ascii=False).encode()).hexdigest() == 'de51207a69f86acf8637d1d0e0e6b2cee66ccc164ba683978472cc83fe1faa53'
