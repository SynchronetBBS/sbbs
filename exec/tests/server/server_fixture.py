"""Private Synchronet control directory for native listener tests."""
from pathlib import Path
import re
import shutil

ROOT = Path(__file__).resolve().parents[3]


def create_ctrl(root):
    ctrl = root / 'ctrl'
    for name in ['ctrl', 'data/user', 'node1', 'temp', 'text', 'mods']:
        (root / name).mkdir(parents=True, exist_ok=True)
    for name in ['main.ini', 'msgs.ini', 'file.ini', 'xtrn.ini', 'chat.ini', 'text.dat']:
        shutil.copyfile(ROOT / 'ctrl' / name, ctrl / name)
    shutil.copyfile(ROOT / 'node1/node.ini', root / 'node1/node.ini')
    ini = (ctrl / 'main.ini').read_text(encoding='latin1')
    ini = re.sub(r'(?m)^password=.*$', 'password=TestSystem', ini)
    first, last = ini.index('[node_dir]'), ini.index('[daily_event]')
    dirs = {'exec': ROOT / 'exec', 'data': root / 'data', 'text': root / 'text',
            'mods': root / 'mods', 'logs': root / 'data'}
    ini = (ini[:first] + '[node_dir]\n1=../node1/\n[dir]\n'
           + ''.join(f'{key}={value}/\n' for key, value in dirs.items()) + ini[last:])
    (ctrl / 'main.ini').write_text(ini, encoding='latin1')
    return ctrl
