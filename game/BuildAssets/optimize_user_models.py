"""Blender 5.3 headless batch optimizer for high-poly Sketchfab GLB models.

Reduces heavy vehicle GLBs into VRAM-friendly ~40K-80K triangle GLBs with
max 1024px textures in C:\\Users\\syumi\\Documents\\NightRelay\\Data\\UserModels\\Optimized\\.

Usage on Windows:
  "C:\\Program Files\\Blender Foundation\\Blender 5.3\\blender.exe" --background --python optimize_user_models.py
"""
from pathlib import Path
import bpy

SOURCE_DIR = Path(r"C:\Users\syumi\Documents\NightRelay\Data\UserModels")
OUT_DIR = SOURCE_DIR / "Optimized"
# (filename, decimate_ratio, max_tex_px)
TARGETS = [
    ("boeing_757-300_white_pw2000.glb", 0.70, 1024),
]


def optimize_one(name: str, ratio: float, max_tex: int):
    src = SOURCE_DIR / name
    if not src.is_file():
        print(f"[SKIP] Missing: {src}", flush=True)
        return
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    dst = OUT_DIR / name
    if dst.is_file() and dst.stat().st_size > 10000 and dst.stat().st_mtime >= src.stat().st_mtime:
        print(f"[CACHED] {name} ({dst.stat().st_size / 1e6:.2f} MB)", flush=True)
        return

    bpy.ops.wm.read_factory_settings(use_empty=True)
    try:
        bpy.ops.import_scene.gltf(filepath=str(src))
    except Exception as exc:
        print(f"[ERR] Import failed for {name}: {exc}", flush=True)
        return

    for obj in list(bpy.context.scene.objects):
        if obj.type != "MESH" or not obj.data or len(obj.data.polygons) < 300:
            continue
        if ratio < 0.99:
            mod = obj.modifiers.new(name="NRDecimate", type="DECIMATE")
            mod.ratio = ratio
            mod.use_collapse_triangulate = True
            bpy.context.view_layer.objects.active = obj
            try:
                bpy.ops.object.modifier_apply(modifier=mod.name)
            except Exception as exc:
                print(f"[WARN] Decimate failed on {obj.name}: {exc}", flush=True)

    for img in bpy.data.images:
        try:
            w, h = img.size[0], img.size[1]
            if w > max_tex or h > max_tex:
                scale = min(max_tex / float(max(1, w)), max_tex / float(max(1, h)))
                nw = max(16, int(w * scale))
                nh = max(16, int(h * scale))
                img.scale(nw, nh)
        except Exception:
            pass

    bpy.ops.export_scene.gltf(
        filepath=str(dst),
        export_format="GLB",
        export_apply=True,
        export_texcoords=True,
        export_normals=True,
        export_materials="EXPORT",
    )
    print(f"[OK] {name} -> {dst.name} ({src.stat().st_size / 1e6:.1f} -> {dst.stat().st_size / 1e6:.2f} MB)", flush=True)


def main():
    for fname, ratio, max_tex in TARGETS:
        optimize_one(fname, ratio, max_tex)
    print("[DONE] All user models processed.", flush=True)


if __name__ == "__main__":
    main()
