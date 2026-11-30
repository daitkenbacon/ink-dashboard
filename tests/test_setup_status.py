"""A USB status poll must not erase a save result before the browser sees it."""
import ast
from pathlib import Path
import time

tree = ast.parse((Path(__file__).parents[1] / 'tools/setup.py').read_text())
function = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == 'update_state')
scope = {'state': {}, 'settings': {}, 'time': time}
exec(compile(ast.Module(body=[function], type_ignores=[]), 'setup.py', 'exec'), scope)
update, state, settings = scope['update_state'], scope['state'], scope['settings']
for result in (True, False):
    update({'settings_saved': result})
    update({'vpn': 'connected', 'uptime': 10, 'temporary': True})
    update({'vpn': 'connected', 'uptime': 14})
    update({'calendars': [{'enabled': True, 'key_saved': True}]})
    assert state['settings_saved'] is result
    assert state['uptime'] == 14 and 'temporary' not in state
    assert settings['calendars'][0]['key_saved']
    state.pop('settings_saved', None)  # Next submission clears the old result.
    update({'vpn': 'connected', 'uptime': 18})
    assert 'settings_saved' not in state
print('Setup save acknowledgement regression passed')
