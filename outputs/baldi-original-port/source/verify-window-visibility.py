#!/usr/bin/env python3
"""玻璃能看到对面，人不能穿过去。透光、可见性和碰撞得分开验。"""

import argparse
import json
import pathlib

from school_bsp import BSP, SOLID, add, dot, mul, sub


def original_windows(manifest):
    groups = {}
    for g in manifest["geometry"]:
        if not any(m in ("Window", "Dark_Window") for m in g["materials"]):
            continue
        key = tuple(round(v, 3) for pair in g["bounds"] for v in pair)
        d = groups.setdefault(key, {"bounds": g["bounds"], "source_mesh_objects": [], "materials": []})
        d["source_mesh_objects"].append(g["game_object"])
        d["materials"].extend(g["materials"])
    for d in groups.values():
        d["targetname"] = "original_window_" + str(min(d["source_mesh_objects"]))
    return sorted(groups.values(), key=lambda x: x["targetname"])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--map-dir", default="work/original-map")
    parser.add_argument("--report")
    parser.add_argument(
        "--probes",
        help="Optional updated scene manifest used to test before/after BSPs against identical probes",
    )
    args = parser.parse_args()
    root = pathlib.Path(args.map_dir)
    bsp = BSP(root / "baldi_original.bsp")
    manifest = json.loads(pathlib.Path(args.probes or root / "scene-manifest.json").read_text("utf8"))
    windows = original_windows(manifest)
    out = {
        "bsp_version": 30,
        "bsp_path": str((root / "baldi_original.bsp").resolve()),
        "verification": "Compiled BSP hull-0 visibility, PVS, masked texture texels, hull-1 collision, and rendered seam faces; no UI automation.",
        "visibility_lump_bytes": bsp.lumps[4][1],
        "pvs_available": bool(bsp.lumps[4][1]),
        "source_window_renderers": sum(len(w["source_mesh_objects"]) for w in windows),
        "windows": [],
        "seams": [],
        "skybox": {},
        "errors": [],
    }
    if not out["pvs_available"]:
        out["errors"].append(
            "Missing compiled VIS lump: PVS verification cannot pass before successful visibility compilation."
        )
    if len(windows) != 13 or out["source_window_renderers"] != 18:
        out["errors"].append("Original scene must contain 18 window renderers at 13 unique planes.")
    grass_names = {t["name"] for t in manifest["textures"] if "grass" in t["source_name"].lower()}
    window_names = {t["name"] for t in manifest["textures"] if t["source_name"] == "Window"}
    exterior = []
    for w in windows:
        bounds = w["bounds"]
        axis = min(range(3), key=lambda i: bounds[i][1] - bounds[i][0])
        tangent = [i for i in range(3) if i != axis]
        center = [sum(v) / 2 for v in bounds]
        entry = bsp.named.get(w["targetname"])
        model = int(entry["model"][1:]) if entry and entry.get("model", "").startswith("*") else None
        r = {
            "targetname": w["targetname"],
            "source_mesh_objects": w["source_mesh_objects"],
            "kind": "internal" if len(w["source_mesh_objects"]) > 1 else "external",
            "bounds": bounds,
            "entity_class": entry.get("classname") if entry else None,
            "render_mode": entry.get("rendermode") if entry else None,
            "render_amount": entry.get("renderamt") if entry else None,
            "alpha_transparent": False,
            "world_clear": False,
            "both_sides_pvs": False,
            "player_blocked": False,
            "transparent_samples": 0,
            "clear_samples": 0,
            "pvs_samples": 0,
            "probes": [],
        }
        legacy_faces = None
        if model is None:
            legacy_faces = [
                f["id"]
                for f in bsp.faces[: bsp.models[0][15]]
                if f["texture"]
                and f["texture"]["name"] in window_names
                and all(
                    f["bounds"][k][1] >= bounds[k][0] - 2 and f["bounds"][k][0] <= bounds[k][1] + 2
                    for k in range(3)
                )
            ]
        transparent_points = []
        if model is not None or legacy_faces:
            for u in range(1, 20):
                for v in range(1, 20):
                    p = center.copy()
                    for k, fraction in zip(tangent, (u / 20, v / 20)):
                        p[k] = bounds[k][0] + (bounds[k][1] - bounds[k][0]) * fraction
                    a = p.copy()
                    b = p.copy()
                    a[axis] -= 4
                    b[axis] += 4
                    faces = bsp.ray_faces(a, b, model or 0, legacy_faces)
                    if not faces or not all(f["transparent"] for f in faces):
                        continue
                    r["transparent_samples"] += 1
                    transparent_points.append(p)
                    crossed = bsp.world_line(a, b)
                    clear = all(c != SOLID for start_fraction, end_fraction, leaf, c in crossed)
                    la, lb = bsp.leaf(a), bsp.leaf(b)
                    visible = bsp.visible(la, lb) and bsp.visible(lb, la)
                    blocked = bsp.hull_content(p, model or 0, 1) == SOLID
                    r["clear_samples"] += int(clear)
                    r["pvs_samples"] += int(visible)
                    if len(r["probes"]) < 5:
                        r["probes"].append(
                            {
                                "point": p,
                                "leaf_pair": [la, lb],
                                "world_clear": clear,
                                "both_sides_pvs": visible,
                                "player_blocked": blocked,
                                "masked_faces": [
                                    {"texture": f["texture"], "texel": f["texel"]} for f in faces
                                ],
                            }
                        )
                    if not blocked:
                        r.setdefault("collision_failures", []).append(p)
            r["alpha_transparent"] = r["transparent_samples"] > 0
            r["world_clear"] = r["alpha_transparent"] and r["clear_samples"] == r["transparent_samples"]
            r["both_sides_pvs"] = r["alpha_transparent"] and r["pvs_samples"] == r["transparent_samples"]
            r["player_blocked"] = r["alpha_transparent"] and not r.get("collision_failures")
        if model is None:
            a = center.copy()
            b = center.copy()
            a[axis] -= 32
            b[axis] += 32
            r["legacy_center_world_clear"] = all(
                c != SOLID for start_fraction, end_fraction, leaf, c in bsp.world_line(a, b)
            )
            r["legacy_world_masked_textures"] = [
                f["texture"]
                for f in bsp.ray_faces(a, b)
                if f["texture"] and f["texture"].startswith("{")
            ]
        r["all_valid"] = (
            entry is not None
            and r["entity_class"] == "func_wall"
            and r["render_mode"] == "4"
            and r["render_amount"] == "255"
            and all(
                r[k] for k in ("alpha_transparent", "world_clear", "both_sides_pvs", "player_blocked")
            )
        )
        if not r["all_valid"]:
            out["errors"].append(
                {
                    "window": w["targetname"],
                    "failed": [
                        k
                        for k in ("alpha_transparent", "world_clear", "both_sides_pvs", "player_blocked")
                        if not r[k]
                    ],
                }
            )
        out["windows"].append(r)
        if r["kind"] == "external":
            exterior.append(
                (
                    w,
                    center,
                    axis,
                    r,
                    model,
                    sorted(
                        transparent_points, key=lambda p: sum((p[k] - center[k]) ** 2 for k in range(3))
                    ),
                )
            )
    sky_faces = [f for f in bsp.faces if f["texture"] and f["texture"]["name"].lower().startswith("sky")]
    worldspawn = next((e for e in bsp.entities if e.get("classname") == "worldspawn"), {})
    out["skybox"] = {
        "skyname": worldspawn.get("skyname"),
        "compiled_sky_faces": len(sky_faces),
        "external_windows": [],
        "original_grass_textures": sorted(grass_names),
    }
    for w, center, axis, r, model, transparent_points in exterior:
        candidates = []
        for sign in (-1, 1):
            sky_hit = None
            sky_probe = None
            # 从室内往外看，窗框正反两面都得打中透明像素，再看后面有没有天空。
            if model is not None:
                for p in transparent_points:
                    direction = [0.0, 0.0, 0.5]
                    direction[axis] = sign
                    start = sub(p, mul(direction, 4))
                    target = add(p, mul(direction, 8192))
                    glass = bsp.ray_faces(start, target, model)
                    if not glass or not all(f["transparent"] for f in glass):
                        continue
                    first = next((f for f in bsp.ray_faces(start, target) if not f["transparent"]), None)
                    if first and first["texture"].lower().startswith("sky"):
                        sky_hit = first
                        sky_probe = {
                            "start": start,
                            "through_window": p,
                            "sky_point": first["point"],
                            "masked_texels": [f["texel"] for f in glass],
                        }
                        break
                    # 第一处开口看见的是室内，这个方向就不用逐像素试了。
                    if first:
                        break
            down = center.copy()
            down[axis] += 96 * sign
            end = down.copy()
            end[2] -= 512
            ground = next((f for f in bsp.ray_faces(down, end) if not f["transparent"]), None)
            candidates.append(
                {
                    "side": sign,
                    "first_upward_surface": sky_hit["texture"] if sky_hit else None,
                    "sky_visible": bool(sky_hit),
                    "sky_probe": sky_probe,
                    "ground_texture": ground["texture"] if ground else None,
                    "original_grass_visible": bool(ground and ground["texture"] in grass_names),
                }
            )
        valid = next((c for c in candidates if c["sky_visible"] and c["original_grass_visible"]), None)
        probe = {
            "targetname": w["targetname"],
            "all_valid": valid is not None,
            "outside": valid,
            "side_candidates": candidates,
        }
        out["skybox"]["external_windows"].append(probe)
        if not valid:
            out["errors"].append({"external_window_scenery": w["targetname"]})
    out["skybox"]["all_valid"] = bool(
        out["skybox"]["skyname"]
        and sky_faces
        and len(exterior) == 8
        and all(p["all_valid"] for p in out["skybox"]["external_windows"])
    )
    if not out["skybox"]["all_valid"]:
        out["errors"].append(
            "Original outdoor sky and grass must be visible from all eight exterior windows."
        )
    source_models = {
        source: int(bsp.named[w["targetname"]]["model"][1:])
        for w in windows
        if w["targetname"] in bsp.named
        for source in w["source_mesh_objects"]
    }
    seams = manifest.get("wall_seams", [])
    for seam in seams:
        p = seam["bridge_sample"]
        n = seam["front_normal"]
        start = add(p, mul(n, 4))
        end = sub(p, mul(n, 4))
        faces = bsp.ray_faces(start, end)
        for model in {
            source_models[s]
            for s in [seam["source_object"]] + seam["join_sources"]
            if s in source_models
        }:
            faces.extend(bsp.ray_faces(start, end, model))
        faces.sort(key=lambda f: f["t"])
        rendered = [
            f
            for f in faces
            if f["texture"]
            and f["texture"].lower() not in ("null", "clip", "skip", "hint", "sky")
            and not f["transparent"]
            and dot(f["normal"], n) > 0.01
        ]
        covered = bsp.hull_content(start, 0, 0) == SOLID and bsp.hull_content(p, 0, 0) == SOLID
        r = {
            "source_object": seam["source_object"],
            "join_sources": seam["join_sources"],
            "bridge_sample": p,
            "original_edge": seam["original_edge"],
            "extended_edge": seam["extended_edge"],
            "rendered_surface_closed": bool(rendered),
            "structural_overlap_closed": covered,
            "surface": rendered[0] if rendered else None,
            "all_valid": bool(rendered) or covered,
        }
        if not r["all_valid"]:
            out["errors"].append({"wall_seam": seam["source_object"], "bridge_sample": p})
        out["seams"].append(r)
    if not seams:
        out["errors"].append("No original wall-junction seam probes present in scene manifest.")
    out["seam_count"] = len(out["seams"])
    out["all_valid"] = not out["errors"]
    report = pathlib.Path(args.report or root / "window-visibility-validation.json")
    report.write_text(json.dumps(out, ensure_ascii=False, indent=2), encoding="utf8")
    print(
        json.dumps(
            {
                "all_valid": out["all_valid"],
                "window_planes": len(out["windows"]),
                "source_renderers": out["source_window_renderers"],
                "transparent_samples": sum(w["transparent_samples"] for w in out["windows"]),
                "seam_count": out["seam_count"],
                "open_seams": sum(not s["all_valid"] for s in out["seams"]),
                "sky_valid": out["skybox"]["all_valid"],
                "error_count": len(out["errors"]),
                "errors": out["errors"][:20],
                "report": str(report),
            },
            ensure_ascii=False,
            indent=2,
        )
    )
    return 0 if out["all_valid"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
