#!/usr/bin/env python3
"""Install the a71Pkg UEFI platform into the Mu-Silicium checkout.

Runs as a firmware preflight with UNIXNU_UEFI set. The package lives in this
repository so the platform stays reviewable next to the board data.
"""
import os
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
# The assembled tree omits uefi/, so read the package from the device repository.
DEVICE = Path(os.environ.get('UNIXNU_DEVICE') or HERE)
UEFI = Path(os.environ['UNIXNU_UEFI'])
SOURCE = DEVICE / 'uefi' / 'Platforms' / 'Samsung' / 'a71Pkg'
TARGET = UEFI / 'Platforms' / 'Samsung' / 'a71Pkg'
CONFIG = DEVICE / 'uefi' / 'Resources' / 'Configs' / 'a71.toml'

if not (UEFI / 'Resources/Scripts/mkbootimg.py').is_file():
    sys.exit(f'{UEFI} is not a Mu-Silicium checkout')

shutil.copytree(SOURCE, TARGET, dirs_exist_ok=True)
shutil.copyfile(CONFIG, UEFI / 'Resources/Configs/a71.toml')
print(f'a71Pkg -> {TARGET}')
