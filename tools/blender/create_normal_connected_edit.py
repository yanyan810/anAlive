"""Derive the welded Blender authoring file from the shipped Normal enemy asset."""
import sys
from pathlib import Path

import bpy

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
# Existing tooling uses both tools/ and Tools/ on disk.
sys.path.insert(0, str(ROOT / 'Tools' / 'blender'))
import yanengine_enemy_parts as addon

ASSETS = ROOT / 'resources' / 'enemy' / 'boss'


def main():
    output = ASSETS / 'normal-connected-edit.blend'
    if output.exists() and '--overwrite' not in sys.argv:
        raise FileExistsError(f'{output} already exists; pass -- --overwrite to replace it')
    bpy.ops.wm.read_factory_settings(use_empty=True)
    addon.register()
    obj, = addon.import_asset(bpy.context, ASSETS / 'normal.enemy.json')
    obj.name = 'Normal Connected'
    obj.data.name = obj.name
    # Pack the reference texture so the editable copy opens outside the repo.
    bpy.ops.file.pack_all()
    bpy.ops.wm.save_as_mainfile(filepath=str(output))


if __name__ == '__main__':
    main()
