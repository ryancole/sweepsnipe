"""Points Epic's crouch animations at our copy of the mannequin, and exports the rig. Run by scripts/restore-epic-content.ps1
in a project of its own, whose redirects do the pointing: loading and saving the animations is enough to keep it.
"""
import os
import runpy

import unreal

CROUCH = "/Game/Characters/Mannequins/Anims/Crouch"
SKELETON = "/Game/Characters/Mannequins/Meshes/SK_Mannequin.SK_Mannequin"

unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game"], True)
skeleton = unreal.load_asset(SKELETON)
paths = unreal.EditorAssetLibrary.list_assets(CROUCH)
if skeleton is None or not paths:
    raise RuntimeError("The mannequin or its crouch animations aren't in the project")
for path in paths:
    anim = unreal.load_asset(path)
    if anim is None or anim.get_editor_property("skeleton") != skeleton:
        raise RuntimeError(f"{path} doesn't use our mannequin")
    if not unreal.EditorAssetLibrary.save_loaded_asset(anim, only_if_is_dirty=False):
        raise RuntimeError(f"Couldn't save {path}")
runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), "export_soldier_rig.py"))
unreal.log(f"EPIC CONTENT READY: {len(paths)} crouch animations")
