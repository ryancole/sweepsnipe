"""Export the mannequin to etc/art/soldier/Rig.fbx, which scripts/blender/create_soldier.py reads for its skeleton and skin
weights. Run inside the editor (Python); only needed again if the mannequin's skeleton changes.
"""

import os

import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.normpath(os.path.join(PROJECT, "..", "..", "etc", "art", "soldier", "Rig.fbx"))

options = unreal.FbxExportOption()
options.set_editor_property("level_of_detail", False)
options.set_editor_property("collision", False)
task = unreal.AssetExportTask()
task.set_editor_property("object", unreal.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"))
task.set_editor_property("filename", OUT)
task.set_editor_property("automated", True)
task.set_editor_property("prompt", False)
task.set_editor_property("replace_identical", True)
task.set_editor_property("options", options)
if not unreal.Exporter.run_asset_export_task(task):
    raise RuntimeError(f"Export failed: {list(task.get_editor_property('errors'))}")
unreal.log(f"SOLDIER rig written to {OUT}")
