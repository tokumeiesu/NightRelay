"""UE 5.8 Editor automatic import for persistent Sketchfab Free Standard models.

Reads models from C:/Users/syumi/Documents/NightRelay/Data/UserModels (preferring
Blender 5.3 optimized GLBs from Optimized/). Converts GLB/FBX meshes into
/Game/NightRelayGenerated/UserModels/ with Nanite disabled and VRAM-safe texture caps.
"""
import json
import os
import shutil
import struct
from pathlib import Path
import unreal

DEFAULT_SOURCE = Path(
    os.environ.get(
        "NIGHTRELAY_USER_MODELS_DIR",
        r"C:\Users\syumi\Documents\NightRelay\Data\UserModels",
    )
)
DEST_ROOT = "/Game/NightRelayGenerated/UserModels"

# (relative_path, dest_folder, is_skeletal, role, max_texture_size, require_optimized)
TARGETS = [
    ("kaorax.glb", "Kaorax", False, "vehicle", 1024, False),
    ("city_bus.glb", "CityBus", False, "bus", 1024, False),
    ("kei_truck.glb", "KeiTruck", False, "traffic", 1024, False),
    # Rotated (+X forward, -Y left) original fleet from front-03
    ("front03/patrol-q1.glb", "Patrol", False, "vehicle", 1024, False),
    ("front03/taxi-q1.glb", "Taxi", False, "vehicle", 1024, False),
    ("front03/suv-q1.glb", "SUV", False, "vehicle", 1024, False),
    ("front03/hatch-q1.glb", "Hatch", False, "vehicle", 1024, False),
    ("front03/minivan-q1.glb", "Minivan", False, "vehicle", 1024, False),
    ("front03/kei-q1.glb", "KeiCar", False, "vehicle", 1024, False),
    ("front03/ambulance-q1.glb", "AmbulanceCar", False, "vehicle", 1024, False),
    ("front03/box-truck-q1.glb", "BoxTruck", False, "vehicle", 1024, False),
    ("front03/dump-q1.glb", "DumpTruck", False, "vehicle", 1024, False),
    ("front03/fire-engine-q1.glb", "FireEngine", False, "vehicle", 1024, False),
    ("Tram_HessLighTram25/source/brisbane_metro.fbx", "Tram", False, "tram", 1024, False),
    ("Train_TransperthA/source/transperth_a_series_sketchfab.fbx", "Train", False, "rail", 1024, False),
    ("boeing_737-200_white.glb", "B737", False, "aircraft", 1024, False),
    ("boeing_757-300_white_pw2000.glb", "B757", False, "aircraft", 1024, True),
]


def _disable_nanite(mesh):
    if isinstance(mesh, unreal.StaticMesh):
        try:
            opts = mesh.get_editor_property("nanite_settings")
            opts.set_editor_property("enabled", False)
            mesh.set_editor_property("nanite_settings", opts)
        except Exception:
            pass


def _cap_texture(tex, max_size: int):
    if isinstance(tex, unreal.Texture2D) and max_size > 0:
        try:
            cur = tex.get_editor_property("max_texture_size")
            if cur == 0 or cur > max_size:
                tex.set_editor_property("max_texture_size", max_size)
                unreal.EditorAssetLibrary.save_loaded_asset(tex, False)
        except Exception:
            pass


def _opaque_bus_source(source: Path):
    """The supplied Scania shares one transparent material across all exterior parts.
    Interchange otherwise sorts the shell, wheels and cabin as two transparent objects.
    Rewrite only the JSON chunk of an intermediate GLB. Keep the user's binary intact.
    """
    if source.suffix.lower() != ".glb" or not source.is_file():
        return source
    with source.open("rb") as src:
        magic, version, length, size, tag = struct.unpack("<4sIII4s", src.read(20))
        if (magic, version, tag) != (b"glTF", 2, b"JSON") or not 2 <= size <= 16777216:
            return source
        if length != source.stat().st_size or 20 + size > length:
            return source
        doc = json.loads(src.read(size).decode("utf-8").rstrip("\x00 \t\r\n"))
        # Only rewrite legacy single/dual-atlas Scania bus exports; keep custom
        # multi-material buses (e.g. city_bus.glb) with separate glass intact.
        if "scania" not in source.name.lower() and len(doc.get("materials", [])) > 2:
            return source
        changed = False
        transmissive = ("KHR_materials_transmission", "KHR_materials_volume",
                        "KHR_materials_diffuse_transmission")
        for field in ("extensionsRequired", "extensionsUsed"):
            if field in doc:
                doc[field] = [key for key in doc[field] if key not in transmissive]
                if not doc[field]:
                    del doc[field]
        for material in doc.get("materials", []):
            # The bus atlas includes the windows. Retain the livery, dark glazing,
            # normals, UVs, destination display and lamps, but never blend the body.
            material["alphaMode"] = "OPAQUE"
            material["doubleSided"] = True
            material.pop("alphaCutoff", None)
            extensions = material.get("extensions", {})
            for key in transmissive:
                extensions.pop(key, None)
            legacy = extensions.get("KHR_materials_pbrSpecularGlossiness", {})
            if "diffuseTexture" in legacy and "pbrMetallicRoughness" not in material:
                material["pbrMetallicRoughness"] = {
                    "baseColorTexture": legacy["diffuseTexture"],
                    "baseColorFactor": legacy.get("diffuseFactor", [1, 1, 1, 1]),
                    "metallicFactor": 0.06, "roughnessFactor": 0.39
                }
            for block, field in ((legacy, "diffuseFactor"),
                                 (material.get("pbrMetallicRoughness", {}), "baseColorFactor")):
                if len(block.get(field, [])) == 4:
                    block[field][3] = 1.0
            changed = True
        if not changed:
            return source
        data = json.dumps(doc, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        data += b" " * (-len(data) % 4)
        stage = Path(unreal.Paths.project_saved_dir()).resolve() / "NightRelayImports" / "SolidBus"
        stage.mkdir(parents=True, exist_ok=True)
        result = stage / source.name
        with result.open("wb") as dst:
            dst.write(struct.pack("<4sIII4s", magic, version, length - size + len(data), len(data), tag))
            dst.write(data)
            shutil.copyfileobj(src, dst, 1024 * 1024)
        return result


def _import_one(src_path: Path, folder_name: str, is_skeletal: bool, role: str, max_tex: int):
    if not src_path.is_file():
        unreal.log_warning(f"NightRelay UserModel missing: {src_path}")
        return None
    dest = f"{DEST_ROOT}/{folder_name}"
    task = unreal.AssetImportTask()
    task.filename = str(src_path)
    task.destination_path = dest
    task.automated = True
    task.replace_existing = True
    task.save = True

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    assets = unreal.EditorAssetLibrary.list_assets(dest, recursive=True, include_folder=False)

    static_meshes = []
    skeletal_meshes = []
    anim_sequences = []
    for asset_path in assets:
        obj = unreal.EditorAssetLibrary.load_asset(asset_path)
        if isinstance(obj, unreal.StaticMesh):
            _disable_nanite(obj)
            # These shells must retain unmodified LOD0 vertices to separate their
            # moving panels in cooked games. Other fleet meshes remain GPU only.
            if role in ("rail", "tram", "bus", "vehicle"):
                obj.set_editor_property("allow_cpu_access", True)
            unreal.EditorAssetLibrary.save_loaded_asset(obj, False)
            static_meshes.append(obj.get_path_name())
        elif isinstance(obj, unreal.SkeletalMesh):
            skeletal_meshes.append(obj.get_path_name())
        elif isinstance(obj, unreal.AnimSequence):
            anim_sequences.append(obj.get_path_name())
        elif isinstance(obj, unreal.Texture2D):
            _cap_texture(obj, max_tex)

    info = {
        "file": src_path.name,
        "role": role,
        "dest": dest,
        "skeletal": is_skeletal,
        "staticMeshes": sorted(static_meshes),
        "skeletalMeshes": sorted(skeletal_meshes),
        "animations": sorted(anim_sequences),
    }

    if role == "vehicle":
        parts = {
            "doorFL": [], "doorFR": [], "doorRL": [], "doorRR": [],
            "wiperL": [], "wiperR": [], "steer": [], "speedo": [],
            "headlights": [], "brakelights": [], "wheels": [], "body": [],
        }
        for path in info["staticMeshes"]:
            low = path.lower()
            if "door_fl" in low or "doorglass_fl" in low:
                parts["doorFL"].append(path)
            elif "door_fr" in low or "doorglass_fr" in low:
                parts["doorFR"].append(path)
            elif "door_rl" in low or "doorglass_rl" in low:
                parts["doorRL"].append(path)
            elif "door_rr" in low or "doorglass_rr" in low:
                parts["doorRR"].append(path)
            elif "wiperl" in low:
                parts["wiperL"].append(path)
            elif "wiperr" in low:
                parts["wiperR"].append(path)
            elif "pan_steer" in low or "_steer" in low:
                parts["steer"].append(path)
            elif "speedo" in low or "gauge" in low:
                parts["speedo"].append(path)
            elif "headlight" in low:
                parts["headlights"].append(path)
            elif "brakelight" in low or "taillight" in low:
                parts["brakelights"].append(path)
            elif "wheel" in low or "tire" in low or "rim" in low:
                parts["wheels"].append(path)
            else:
                parts["body"].append(path)
        info["parts"] = parts

    unreal.log(
        f"NightRelay UserModel imported {folder_name}: "
        f"static={len(static_meshes)} skeletal={len(skeletal_meshes)} anim={len(anim_sequences)}"
    )
    return info


def main():
    if not DEFAULT_SOURCE.exists():
        unreal.log_warning(f"NightRelay UserModels folder not found: {DEFAULT_SOURCE}")
        return
    manifest = {"source": str(DEFAULT_SOURCE), "models": {}}
    for rel_path, folder, is_skel, role, max_tex, req_opt in TARGETS:
        optimized = DEFAULT_SOURCE / "Optimized" / Path(rel_path).name
        if optimized.is_file() and optimized.stat().st_size > 10000:
            target = optimized
        elif req_opt:
            unreal.log(f"NightRelay UserModel waiting for Blender optimization: {rel_path}")
            continue
        else:
            target = DEFAULT_SOURCE / rel_path
        try:
            if role == "bus":
                try:
                    target = _opaque_bus_source(target)
                except (OSError, ValueError, TypeError, AttributeError, struct.error) as exc:
                    unreal.log_warning(f"NightRelay bus material preparation skipped: {exc}")
            res = _import_one(target, folder, is_skel, role, max_tex)
            if res:
                manifest["models"][folder] = res
        except Exception as exc:
            unreal.log_warning(f"NightRelay UserModel skipped {folder}: {exc}")

    out_dir = Path(unreal.Paths.project_content_dir()) / "NightRelayGenerated" / "UserModels"
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False), encoding="utf-8")

    marker = os.environ.get("NIGHTRELAY_USER_MODELS_MARKER")
    if marker:
        Path(marker).write_text("user-models-ok", encoding="utf-8")
    print("NIGHTRELAY_USER_MODELS_OK")


if __name__ == "__main__":
    main()
