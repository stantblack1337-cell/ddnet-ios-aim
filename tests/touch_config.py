import json
from pathlib import Path

config = json.loads(Path('data/touch_controls.json').read_text())
assert config['direct-touch-ingame'] == 'disabled'
assert config['direct-touch-spectate'] == 'aim'
buttons = config['touch-buttons']
assert len(buttons) == 21
menu = [b for b in buttons if b['behavior'].get('command') == '+assist_menu']
assert len(menu) == 1 and menu[0]['behavior']['label'] == 'CHEAT'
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
