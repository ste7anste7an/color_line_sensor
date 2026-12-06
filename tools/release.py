Import("env")
from pathlib import Path
import subprocess
import shutil

def release(source, target, env):
    root = Path(env['PROJECT_DIR'])
    binary = Path(env.subst('$BUILD_DIR/${PROGNAME}.bin'))
    output = root / 'firmware'
    output.mkdir(exist_ok=True)
    shutil.copy2(binary, output / 'color_sensor.bin')
    shutil.copy2(binary.with_suffix('.elf'), output / 'color_sensor.elf')
    subprocess.check_call([env.subst('$PYTHONEXE'), str(root / 'tools/uf2conv.py'),
        '-c', '-f', '0x699b62ec', '-b', '0x08001000', '-o',
        str(output / 'color_sensor.uf2'), str(binary)])

env.AddPostAction('$BUILD_DIR/${PROGNAME}.bin', release)
