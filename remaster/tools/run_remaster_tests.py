#!/usr/bin/env python3
"""Sequential, fixture-free remaster correctness gate (Python standard library)."""

import argparse
import contextlib
import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
import time


ROOT = Path(__file__).resolve().parents[2]
PROFILE = "remaster/profiles/ALttP/alttp-profile.toml"
# Explicit curation, not discovery: new probes/capture-dependent tests must not
# silently become part of the gate. All assertions remain enabled, including O2.
QUICK = (
    ("dungeon_transition_attributes", "Read-only pre-scroll complete collision, stairs, objects and doors"),
    ("dungeon_departure_geometry", "EndFrame outgoing snapshot, both BGs, local ramps, retirement/reset"),
    ("dungeon_transition_cache", "EndFrame partial construction, source retention, independent planes"),
    ("dungeon_shutter_lifecycle", "EndFrame immutable dungeon datums, uploaded PPU ownership, live lighting geometry and room lifetime negatives"),
    ("dungeon_stair_lifecycle", "EndFrame same-room stairs: immutable planes, attested PPU channels and live Link ramp"),
    ("dungeon_geometry_cache", "EndFrame animation reuse versus full solve/maps/serialized packet"),
    ("dungeon_entry_lifecycle", "EndFrame signed entry continuity; ROM/profile/defrost and warp rejection"),
    ("dungeon_scroll_ownership", "Cardinal scrolling, 16-bit wrap, uploaded producer and flip rejection"),
    ("dungeon_background_ownership", "Independent BG/plane seams, authored transforms and effective offsets"),
    ("dungeon_mixed_floor", "Effective mixed-foot heights, H/V flips, slopes and ambiguous support"),
    ("dungeon_disconnected_plane", "Unobserved overlapping planes stay unresolved; BG character bases"),
    ("offscreen_continuity", "Exact signed sources across camera edges, HUD recovery and hidden clusters"),
    ("held_lamp", "Lamp anchor/state and actual HUD ink versus transparent/world pixels"),
    ("sprite_obstacle", "Progressive OBJ layers, support isolation, sparse interior-contact rejection"),
    ("sprite_obstacle_clipping", "Exact actor/latched-OAM clipped children, signed bases and ownership rejection"),
    ("scene_subscreen_wall", "Physical authored subscreen floor/wall/stair receivers, transforms, priority and mask rejection"),
    ("obstacle_group_editor", "Repeated OBJ occurrences, reviewed footprint completion and H/V/Z preservation"),
    ("paused_obstacle", "EndFrame paused handoff, retained support, effective pixels and exact bulk Z refresh"),
    ("dungeon_current_observations", "Finalized stock/scene field observations: explicit zero, signed local sources, flips, and ambiguous/absent coverage"),
)
FULL_EXTRA = (
    ("supported_floor_witness", "Actual map support witness versus generic static resolution, unknown/zero/overwritten/conflicting bases and capture replay"),
    ("solved_floor_channels", "Supported opaque floor datum/flat normals, both BGs/HV, openings, explicit zeros and unresolved fallback"),
    ("thin_rail_ownership", "Complete ROM thin-rail runs and unique floor support across overlapping planes"),
    ("dungeon_small_chest", "Verified small chest words, collision-plane ownership and complete floor contact"),
    ("static_room_normal_only_projection", "Publish solved wall heights while preserving occurrence-local authored normals"),
    ("profile_save", "Validated unchanged-disk fast save, external merges and retained conflict retry"),
    ("profile_water", "Floor water flag profile preservation, default and role validation"),
    ("lighting_parallel", "Eight-worker disjoint field update versus frozen serial oracle, emission-only and sparse dirty states"),
    ("hybrid_direct_settings", "Opt-in hybrid profile/frame roundtrip, old defaults, strict ranges and scene-settings undo"),
    ("retired_sample_accumulation", "Retired profile key and strict byte-preserving capture compatibility"),
    ("retired_emitter_patch", "Retired profile key/wire slot and hidden-source power compatibility"),
    ("capture_path", "Portable unique capture names, sidecar collision and no overwrite"),
    ("inspector_height", "Authored/effective signed height separation and local preview contrast"),
	("dungeon_graphics_dependencies", "Exact both-map and all prospective replacement graphics bytes, bases/wraps and unknown fallback"),
	("dungeon_classification_artwork", "Exact bounded artwork classification across plane/support changes; full map/placement/packet parity and revocation"),
	("dungeon_seed_restore", "Ordered movement seeds: resident and unchanged-art full EndFrame cold parity with disconnected floors/thresholds/stairs"),
	("dungeon_input_collision", "Deliberately colliding solve-input digests retain exact dependency comparison and changed-input solve boundary"),
	("dungeon_classification_plane", "Plane-only classification independence and signed movement scratch parity"),
	("placement_offset_editor", "Exact world-coordinate scalar transactions, strict input, dedup, bounds and preview"),
	("terrain_offset", "Sparse coordinate terrain height/normal composition, detail rotation, flips, cache and frame evidence"),
	("placement_offset_type_selection", "Current-scene visible type expansion, flips, dedup, atomic coordinate edits and viewport pruning"),
	("placement_offset_debug", "Saved scalar-only signed view, default/unsupported isolation and frame transport"),
	("overworld_offsets", "Strict scalar schema, independent world lookup, native save merge and production EndFrame"),
	("surface_mesh", "Independent ramp, domain, silhouette and incremental/full mesh geometry oracles"),
	("backdrop_ground", "ALTTP transparent ground with exact signed BG2 cell datum, cache invalidation and same-level welding"),
	("scalar_floor_ramp", "Tile-wide floor/wall datum interpolation, preserved wall relief and hard ledges, cached mesh parity"),
	("surface_mesh_build_work", "Exact connected vertex welding and bounded generic root searches; frozen differential optional"),
	("held_lamp_hud_lookup", "Shared production indexed HUD and scene-color parity, first-match duplicates and malformed owners"),
	("dungeon_emitter_compartment", "Validated full/half/quarter source membership, fail-open legacy evidence and production EndFrame intra-room continuity"),
	("dungeon_layout_evidence", "Raw USA layout extraction, explicit absence, first-frame ownership, bounded scroll dispatch and packet/recording parity"),
	("offscreen_representatives", "Independent hidden quality, exhaustive inheritance, exact zeros, strict replay and production publication"),
	("frame_recording", "Versioned dedup recordings, revisions, pause/resume and production transition EndFrame"),
	("height_source", "Compact borrowed height sources versus full geometry and frozen selection; allocation work bound"),
	("visible_face_work", "Frozen complete visible-face outputs, occurrence precedence, invocation-local sources and bounded allocation"),
	("dungeon_visible_solution_cache", "Exact two-plane/exposure visual solution reuse, mutations, forced ordered packet/CPU parity"),
	("visible_face_annotation_work", "Invocation-local annotation identity work, multi-occurrence eviction and cross-cell isolation"),
	("static_projection", "Retained room-cell projection versus uncached consumer, BG/HV/masks/mixed/overlap/legacy"),
	("context_location_accumulation", "Exact legacy location/serialized binding parity and occurrence-bounded map publication"),
	("profile_match_memo", "Invocation-local rule matching parity, complete keys, misses, ties, groups and profile replacement"),
	("dungeon_visible_face_template", "Complete ROM section aliases, BG swaps, transforms, owner/plane conflicts and overwrites"),
	("dungeon_visible_face_solver", "Independent signed visible-region equations, floors and physical-plane isolation"),
	("dungeon_visible_face_runtime", "Two-BG exposed face, occupied floor and selected-scene publication"),
	("dungeon_static_wall_order", "Default EndFrame signed two-wall competition, CPU/inspector and stock ownership"),
	("dungeon_placed_floor_support", "Transformed ROM apron, independent support planes, transparent/overwritten/ambiguous contacts"),
	("dungeon_ingress", "Closed cardinal door, actual plane, current Link and incomplete evidence"),
	("dungeon_door_seed", "All actual door interiors in the physical solve: directions, closed/locked/shutter, split planes, exit alias, special trigger and no Link"),
	("static_room_publication_parity", "Static raster publication across wrapped, partial and changing cameras, exact clone and channel parity"),
	("dungeon_wall_band", "Complete-room wall bands, offscreen anchors and doorway-interior exclusion"),
	("dungeon_clipped_fold", "Two ROM-owned clipped corner facings and independent support agreement"),
	("dungeon_out_of_bounds", "Explicit role-only boundary sheets, structural room offset, physical isolation and serialization"),
	("dungeon_oob_diagnostics", "Signed wall equation diagnostics preserve solve and distinguish anchor/cycle/seam failures"),
	("dungeon_oob_minimum", "Checked structural OOB room maximum, signed limits and producer/plane evidence"),
	("dungeon_oob_nonuniform", "Preserved OOB local relief across axes/flips/BGs/planes/signed bases and local origins"),
	("dungeon_oob_signed_source", "Occurrence context applicability and preserved signed nonflat OOB relief across transforms"),
	("dungeon_oob_signed_endframe", "Actual EndFrame common offset, signed relief, normal preservation and replay; optional complete capture prefix"),
	("dungeon_out_of_bounds_end_to_end", "Research VRAM/ROM/profile inputs through classifier, physical solver and actual EndFrame; optional pinned external fixture"),
	("dungeon_visible_shell", "Complementary shell contacts without physical support or cross-plane substitution"),
	("visible_channel_integration", "Common range/emission/replay/raster donors and alternate solved-datum conservation"),
	("lighting_selection_cache", "Exact selection/occurrence cache invalidation, authored zeros and switchback"),
	("lighting_local_selection", "Frozen step-1 and fresh consumer parity, complete candidate-local dependencies and bounded selection work"),
	("lighting_material_lookup_work", "Invocation-local material lookup bound, duplicate names/selectors, empty/missing names and switchbacks"),
	("visible_channel_policy", "Game-independent visible-first independent channel donors and contextual bases"),
    ("dungeon_pot_scene", "Exact SinglePot occurrence admission, BG/plane/HV sources, overwrite and channelwise presence"),
    ("scene_channel_transport", "Channelwise physical scene transport, authored zero, opaque owners and HUD occluders"),
    ("dungeon_wall_mount_contact", "ROM mount contact-edge sections, corners, axes/HV/BGs, plane ambiguity and overwrite rejection"),
    ("tile_semantics", "Wall/corner and optional cardinal Door semantics, strict profile save/reload and capture role IDs"),
    ("dungeon_opening_owner", "Exact terminal opening ownership, stair relief, flips, overwritten and ambiguous-source rejection"),
    ("dungeon_closed_door", "Complete final closed dispatch ownership, leaf band and cap mask, all axes/flips and overwrite negatives"),
    ("dungeon_semantic_diagonal", "Placed diagonal extents publish derived sources, all flips, overwritten feet and ambiguous boundaries"),
    ("dungeon_diagonal_candidate_work", "Sparse exact-word diagonal candidates; transformed BGs, partial strips, and priority overwrite rejection"),
    ("npc_transition_floor", "Proven transition-marker floor support without movement ownership, transforms and unsafe-source rejection"),
    ("npc_floor_support", "Follower producer-body contacts, delayed gameplay plane and clipped/contradictory support rejection"),
    ("dungeon_doorway_column", "Surviving directional doorway columns, transforms, per-plane support and cache invalidation"),
    ("dungeon_doorway_propagation", "Doorway frame bands, non-support members, flips, split-BG relations and ownership rejection"),
    ("doorway_metadata", "Doorway/Door versioned migration, directional support metadata and capture roundtrip"),
    ("dungeon_door_foot", "Explicit doorway support directions, flips, signed bases and conflicting assembly contacts"),
    ("dungeon_stair_assembly_support", "Complete stair ownership, signed landing datums, transforms and ambiguous-source/plane rejection"),
    ("dungeon_authored_stair", "Owned stair producer offsets preserve authored arrays; ordinary unowned stairs retain zero-offset policy"),
    ("dungeon_corner_cap_region", "Ordered high-corner cap/face contacts, transforms, authored preservation and ownership rejection"),
    ("layer_view", "Background inspection masks, subscreen-only exposure, OBJ exclusion and frame-boundary latching"),
    ("tile_selection_highlight", "BG1/BG2 selection highlights follow visible main/subscreen picking, not lighting ownership"),
    ("context_location_publication", "EndFrame preserves selectable BG locations before contexts exist and across capture roundtrip"),
    ("context_editor", "Production inspector model preserves explicit targets through context choice, assignment and replay"),
    ("context_room", "Complete same-frame room decoding, offscreen context filters and atomic durable assignments"),
    ("paused_capture_lifecycle", "Production paused request/take/completion scheduling, replacement and cancellation interleavings"),
    ("dungeon_wall_obstacle_seam", "Exact authored wall tangent seams to supported assemblies, flips, overwrite and ambiguous/underpass rejection"),
    ("dungeon_wall_floor_contact", "Direct authored wall feet on occupied Floor, transformed relief and independent overlap/ownership rejection"),
    ("dungeon_low_wall_support", "Signed LOW wall/floor bases, exact dual-BG landings, graphics/cache changes and active-plane/source rejection"),
    ("dungeon_wall_stack", "Complete ROM wall-stack ownership, sculpted tangent edges, special bands, transformations and ambiguity/plane conflicts"),
    ("tile_type_overlay", "Authored metadata colors, unknown tiles, OBJ/HUD ownership and GI view cycle"),
    ("dungeon_oriented_obstacle", "Horizontal footprint support direction and mirrored/V-symmetric ownership"),
    ("link_stair_height", "Continuous Link assembly stair support, both orientations/planes and ambiguous landing rejection"),
    ("overworld_link_support", "Overworld floor sampling and continuous ladder support shared by Link's assembly"),
    ("dungeon_floor_continuity", "Cardinal same-BG floor relief bases, narrow strips, barriers and plane/level conflicts"),
    ("dungeon_threshold_support", "Traversed oriented threshold terminal support, independent planes and immutable relief"),
    ("door_opening_height", "Doorframe versus connected landing bases, signed heights, flips and plane ownership"),
    ("dungeon_frame_recognition", "Complete ordinary/stair frame ownership, all directions/flips/split BGs, opening independence and ambiguity rejection"),
    ("dungeon_door_work", "Known-inexact doorway candidates never scan collision thresholds"),
    ("dungeon_graph_membership", "Exact current-traversal parent membership replaces linear queue scans"),
    ("dungeon_direction_cache", "Invocation-local authored direction and diagonal predicate memoization"),
    ("dungeon_corner_work", "Absent mandatory corner words never enumerate strip origins"),
    ("dungeon_corner_candidate_parity", "Corner strips retain exact priority, axes, BGs, edges, transforms and ambiguous ownership"),
    ("dungeon_door_index", "Bounded exact mandatory-word origin index, deterministic order and repeated-word fallback"),
    ("dungeon_jamb_candidate_parity", "Partial jamb classifier candidate order, source equivalence, priority and overwrite negatives"),
    ("dungeon_door_candidate_parity", "Exact collision-only frames, missing thresholds, priority mask, early/late overwrites and split/base routing"),
    ("dungeon_placement_reuse", "EndFrame relation transport and placement-cache invalidation"),
    ("dungeon_semantic_cache", "EndFrame semantic activation, facing, context and door-mask invalidation"),
    ("dungeon_producer_writes", "Live CPU Nx4 source/part/BG witnesses and equal-word/byte overwrite revocation"),
    ("dungeon_static_assembly", "Offline declaration research stays unresolved; no production geometry grants"),
    ("dungeon_terrain_lifecycle", "Pickup/carried/thrown/landed support, OAM ownership and ambiguity"),
    ("dungeon_movable_replacement", "Owned opt-in replacement surfaces, authored-zero semantics, slots, BG planes, flips and secret rejection"),
    ("dungeon_persistent_support_rejection", "Dual-owner body rejection without component/constraint corruption"),
    ("emitter_patches", "Production visible source clustering, area, transforms and animation links"),
    ("emitter_preselected", "Exact production emission donors without repeated full-frame selection"),
    ("lighting_trace", "Producing-frame timer lineage and exclusive wait accounting"),
    ("benchmark_route", "Bounded deterministic stress input scripts and normal joypad frame boundaries"),
    ("frame_consumer_work", "Lightweight inspection preserves solves, full consumers and producer-owned packet reuse"),
    ("live_trace", "Bounded per-frame lifecycle, skipped frames, pacing and asynchronous presentation evidence"),
    ("profiling_disabled", "Compile-time disabled profiling cannot activate timers or capture"),
    ("dungeon_trace_reasons", "Observed room/classification invalidation reasons, short circuits and per-frame dispositions"),
    ("lighting_projection_work", "Invocation-local projection avoids repeated ordinary placement decisions"),
    ("lighting_projection_parity", "Pixel-dependent doorway compensation stays fresh across H/V and BGs"),
    ("sphere_samples", "Production distance-based sphere sample budgets and invalid-input defaults"),
)
BASE_FLAGS = ["-std=c++17", "-Wall", "-Wextra", "-pedantic", "-O0", "-g", "-UNDEBUG"]
SANITIZER_FLAGS = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                   "-fno-sanitize-recover=all"]
# These activate optional external fixtures or shader variants in existing tests.
# Pin the synthetic/default variant instead of allowing shell state to change scope.
OPTIONAL_ENV = ("ALTTP_TERRAIN_TEST_EVIDENCE", "S9X_HUD_WRITE_REPLAY",
                "S9X_REMASTER_TEST_ADAPTIVE_DEPTH", "S9X_REMASTER_TEST_BATCHED",
                "S9X_REMASTER_EDGE_SWEEP", "S9X_REMASTER_EDGE_CLUSTERED",
                "S9X_REMASTER_EDGE_ASSERT_CONTINUITY")


def test_specs(args):
    specs = [dict(name=n, source=f"remaster/tests/{n}_test.cpp", description=d,
                  flags=[], arguments=[], kind="portable") for n, d in QUICK]
    if args.suite == "full":
        specs += [dict(name=n, source=f"remaster/tests/{n}_test.cpp", description=d,
                       flags=["-I."] if n == "tile_type_overlay" else [], arguments=[], kind="portable") for n, d in FULL_EXTRA]
        specs.append(dict(name="alttp_room_editor_visual_guard",
                          source="remaster/tests/alttp_room_editor_visual_guard_probe.cpp",
                          description="Synthetic editor adapter: conditional masks, identity, doorway and mixed-floor pin guards",
                          flags=[], arguments=[], kind="portable",
                          source_inputs=["remaster/tools/ALttP/alttp_editor_room.cpp", "sha256.cpp", "sha256.h"]))
        # Exhaustive 1,536-case full-room classifier: O0 passes but exceeds the
        # 180s process limit (~245s). Keep every case/assertion, as with the
        # optimized small-stack variant below; this does not define NDEBUG or
        # remove sanitizer flags. O0 remains available via direct compilation.
        for spec in specs:
            if spec["name"] == "dungeon_corner_candidate_parity":
                spec["flags"].append("-O2")
        for mode, flags in (("debug", ["-pthread"]),
                            ("optimized", ["-pthread", "-O2"])):
            specs.append(dict(name=f"dungeon_small_stack_{mode}",
                              source="remaster/tests/dungeon_small_stack_test.cpp",
                              description="Solver/apply/EndFrame on 512/544 KiB pthread stacks",
                              flags=flags, arguments=[PROFILE], kind="portable"))
    if args.legacy_smoke:
        specs.append(dict(name="legacy_remaster_smoke", source="remaster/tests/remaster_test.cpp",
                          description="Opt-in stale monolithic fixture; failure is a real gate failure",
                          flags=[], arguments=[], kind="legacy"))
    if args.metal:
        specs.append(dict(name="metal_placement_offset_renderer", source="remaster/tests/placement_offset_renderer_metal_test.mm",
                          description="Actual renderer saved scalar upload/readback and unchanged Height switchback",
                          flags=["-O2", "-fobjc-arc", "-D__MACOSX__", "-DHAVE_STDINT_H", "-I.", "-Imacosx",
                                 "-Iapu", "-Ifilter", "-Iapu/bapu", "-Imacosx/snes9x framework",
                                 "-ffunction-sections", "-fdata-sections", "-Wl,-dead_strip",
                                 "-framework", "Cocoa", "-framework", "Metal", "-framework", "MetalKit",
                                 "-framework", "QuartzCore", "-framework", "Carbon"], arguments=[], kind="metal"))
        specs.append(dict(name="metal_placement_offsets", source="macosx/remaster-placement-offset-metal-test.mm",
                          description="Production saved scalar debug shader signed/default/unsupported readback",
                          flags=["-fobjc-arc", "-I.", "-framework", "Foundation", "-framework", "Metal"],
                          arguments=[], kind="metal"))
        specs.append(dict(name="metal_lighting_slots", source="remaster/tests/lighting_slot_metal_test.mm",
                          description="Actual renderer completion-gated slots, delayed GPU byte readback and buffer growth/reset",
                          flags=["-O2", "-fobjc-arc", "-D__MACOSX__", "-DHAVE_STDINT_H", "-I.", "-Imacosx",
                                 "-Iapu", "-Ifilter", "-Iapu/bapu", "-Imacosx/snes9x framework",
                                 "-ffunction-sections", "-fdata-sections", "-Wl,-dead_strip",
                                 "-framework", "Cocoa", "-framework", "Metal", "-framework", "MetalKit",
                                 "-framework", "QuartzCore", "-framework", "Carbon"], arguments=[], kind="metal"))
        specs.append(dict(name="metal_visibility_atlas", source="remaster/tests/visibility_atlas_metal_test.mm",
                          description="Conservative finite-mesh atlas, partial blocks, signed bounds and exact known-opacity",
                          flags=["-fobjc-arc", "-framework", "Foundation", "-framework", "Metal"],
                          arguments=[], kind="metal"))
        specs.append(dict(name="metal_direct_reuse", source="remaster/tests/direct_reuse_metal_test.mm",
                          description="Actual renderer exact Direct reuse, invalidation and pending-completion gates",
                          flags=["-O2", "-fobjc-arc", "-D__MACOSX__", "-DHAVE_STDINT_H", "-I.", "-Imacosx",
                                 "-Iapu", "-Ifilter", "-Iapu/bapu", "-Imacosx/snes9x framework",
                                 "-ffunction-sections", "-fdata-sections", "-Wl,-dead_strip",
                                 "-framework", "Cocoa", "-framework", "Metal", "-framework", "MetalKit",
                                 "-framework", "QuartzCore", "-framework", "Carbon"], arguments=[], kind="metal"))
        specs.append(dict(name="metal_lighting", source="macosx/remaster-lighting-test.mm",
                          description="Production shaders, synthetic GPU transport/visibility comparisons",
                          flags=["-fobjc-arc", "-framework", "Foundation", "-framework", "Metal"],
                           arguments=[], kind="metal"))
        specs.append(dict(name="metal_per_ray_visibility", source="remaster/tests/per_ray_visibility_metal_test.mm",
                          description="Shared queue-ordered exact visibility cache, cap, kill switch and lifecycle resets",
                          flags=["-O2", "-fobjc-arc", "-D__MACOSX__", "-DHAVE_STDINT_H", "-I.", "-Imacosx",
                                 "-Iapu", "-Ifilter", "-Iapu/bapu", "-Imacosx/snes9x framework",
                                 "-ffunction-sections", "-fdata-sections", "-Wl,-dead_strip",
                                 "-framework", "Cocoa", "-framework", "Metal", "-framework", "MetalKit",
                                 "-framework", "QuartzCore", "-framework", "Carbon"], arguments=[], kind="metal"))
    return specs


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def source_snapshot(spec):
    # Conservative dependency superset: local remaster headers are header-based
    # production code. Include untracked/dirty headers, not just git's HEAD.
    paths = set(ROOT.joinpath("remaster").rglob("*.h"))
    paths.update((ROOT / spec["source"], Path(__file__).resolve()))
    paths.update(ROOT / p for p in spec.get("source_inputs", ()))
    if spec["arguments"]:
        paths.add(ROOT / PROFILE)
    if spec["kind"] == "metal":
        if spec["name"] in ("metal_lighting_slots", "metal_placement_offset_renderer", "metal_direct_reuse", "metal_per_ray_visibility"):
            paths.add(ROOT / "macosx/mac-render.mm")
            paths.add(ROOT / "macosx/remaster-per-ray-cache.h")
            paths.add(ROOT / "remaster/tools/lighting_critical_path_probe.mm")
        paths.add(ROOT / "macosx/shaders.metal")
        paths.add(ROOT / "macosx/remaster-debug-pixels-test.h")
    files = {str(p.relative_to(ROOT)): sha256(p) for p in sorted(paths)}
    digest = hashlib.sha256(json.dumps(files, sort_keys=True).encode()).hexdigest()
    return {"sha256": digest, "files": files,
            "scope": "test + runner + all remaster/**/*.h + explicit runtime inputs"}


def command_to_log(command, log_path, timeout, env):
    start = time.monotonic()
    result = {"command": command, "cwd": str(ROOT), "log": str(log_path),
              "returncode": None, "status": "error"}
    with log_path.open("w", encoding="utf-8") as log:
        log.write("$ " + shlex.join(command) + "\n")
        log.flush()
        try:
            process = subprocess.Popen(command, cwd=ROOT, env=env, stdout=log,
                                       stderr=subprocess.STDOUT, start_new_session=True)
            try:
                result["returncode"] = process.wait(timeout=timeout)
                result["status"] = "passed" if process.returncode == 0 else "failed"
            except (subprocess.TimeoutExpired, KeyboardInterrupt) as exc:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()
                result["returncode"] = process.returncode
                result["status"] = "timeout" if isinstance(exc, subprocess.TimeoutExpired) else "interrupted"
                log.write(f"\nRunner: {result['status']} (limit {timeout}s)\n")
        except OSError as exc:
            result["error"] = str(exc)
            log.write(f"\nRunner: {exc}\n")
    result["seconds"] = round(time.monotonic() - start, 6)
    return result


def git_text(*arguments):
    try:
        p = subprocess.run(["git", *arguments], cwd=ROOT, capture_output=True,
                           text=True, timeout=10)
        return p.stdout.strip() if p.returncode == 0 else None
    except (OSError, subprocess.TimeoutExpired):
        return None


def write_report(path, report):
    temporary = path.with_suffix(".json.tmp")
    temporary.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    temporary.replace(path)


def dependency_snapshot(depfile):
    """Clang/GCC -MD includes transitive local AND system headers."""
    text = depfile.read_text().replace("\\\n", " ")
    dependencies = shlex.split(text.split(":", 1)[1])
    if not dependencies:
        raise ValueError("empty compiler dependency file")
    # Preserve symlink paths: retargeting a header link must invalidate reuse.
    return {os.path.abspath(ROOT / p): sha256(ROOT / p) for p in dependencies}


@contextlib.contextmanager
def build_lock(path):
    # Separate invocations may share a cache. Never replace a slot while another
    # invocation is validating/copying it. Test execution stays outside the lock.
    import fcntl
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        yield


def incremental_compile(command, binary, directory, slot, identity, timeout, env, rebuild=False):
    start = time.monotonic()
    manifest = slot / "manifest.json"
    cached_binary = slot / "test"
    with build_lock(slot / "build.lock"):
        if not rebuild:
            try:
                saved = json.loads(manifest.read_text())
                if (saved["identity"] == identity and saved["binary_sha256"] == sha256(cached_binary)
                        and saved["dependencies"]
                        and all(sha256(Path(p)) == digest for p, digest in saved["dependencies"].items())):
                    shutil.copy2(cached_binary, binary)
                    (directory / "compile.log").write_text(
                        "Incremental build: reused verified executable\n$ " + shlex.join(command) + "\n")
                    return {"command": command, "cwd": str(ROOT), "log": str(directory / "compile.log"),
                            "status": "passed", "returncode": 0, "cache_hit": True,
                            "seconds": round(time.monotonic() - start, 6)}
            except (OSError, ValueError, KeyError, TypeError):
                pass  # Missing, obsolete or corrupt cache: rebuild, never pass stale code.
        depfile = directory / "dependencies.d"
        command = command[:-3] + ["-MD", "-MF", str(depfile)] + command[-3:]
        # Refuse reuse of the previous artifact even if this compilation fails.
        manifest.unlink(missing_ok=True)
        compile_started = time.time_ns()
        result = command_to_log(command, directory / "compile.log", timeout, env)
        result["cache_hit"] = False
        if result["status"] == "passed":
            try:
                dependencies = dependency_snapshot(depfile)
                # Headers modified while the compiler was reading them must not
                # become an apparently valid cache entry. Conservatively reject
                # files touched after compilation began, including system headers.
                if any(Path(p).stat().st_mtime_ns >= compile_started for p in dependencies):
                    raise ValueError("dependency changed during compilation")
                shutil.copy2(binary, cached_binary.with_suffix(".tmp"))
                cached_binary.with_suffix(".tmp").replace(cached_binary)
                write_report(manifest, {"identity": identity, "dependencies": dependencies,
                                        "binary_sha256": sha256(binary)})
            except (OSError, ValueError, IndexError) as exc:
                result["cache_note"] = f"Executable not cached: {exc}"
        return result


def timing_summary(report):
    """Summarize process wall time, including failed/partial attempts."""
    groups = {}
    slowest = []
    for test in report.get("tests", []):
        group = groups.setdefault(test.get("kind", "unknown"),
                                  {"tests": 0, "compile_seconds": 0.0, "run_seconds": 0.0})
        group["tests"] += 1
        phases = {phase: test.get(phase, {}).get("seconds", 0.0)
                  for phase in ("compile", "run")}
        for phase, seconds in phases.items():
            group[f"{phase}_seconds"] += seconds
        slowest.append({"name": test["name"], "status": test["status"],
                        "compile_seconds": phases["compile"], "run_seconds": phases["run"],
                        "total_seconds": sum(phases.values())})
    compile_seconds = sum(g["compile_seconds"] for g in groups.values())
    run_seconds = sum(g["run_seconds"] for g in groups.values())
    wall = report.get("seconds")
    return {"compile_seconds": compile_seconds, "run_seconds": run_seconds,
            "reused_builds": sum(t.get("compile", {}).get("cache_hit", False) for t in report.get("tests", [])),
            "overhead_seconds": None if wall is None else wall - compile_seconds - run_seconds,
            "groups": groups,
            "slowest": sorted(slowest, key=lambda t: (-t["total_seconds"], t["name"]))}


def print_timings(report, top=10):
    summary = timing_summary(report)
    print("\nTiming breakdown (seconds; includes failed attempts)")
    print(f"{'Portion':20} {'Tests':>6} {'Compile':>10} {'Run':>10} {'Total':>10}")
    for kind, group in sorted(summary["groups"].items()):
        compile_seconds, run_seconds = group["compile_seconds"], group["run_seconds"]
        print(f"{kind:20} {group['tests']:6} {compile_seconds:10.2f} {run_seconds:10.2f} {compile_seconds + run_seconds:10.2f}")
    print(f"Compile: {summary['compile_seconds']:.2f}s; test execution: {summary['run_seconds']:.2f}s")
    print(f"Incremental executables reused: {summary['reused_builds']}")
    if summary["overhead_seconds"] is not None:
        print(f"Runner/setup/reporting overhead: {summary['overhead_seconds']:.2f}s; elapsed: {report['seconds']:.2f}s")
    print(f"\nSlowest {min(top, len(summary['slowest']))} tests by compile + run time:")
    print(f"{'Test':42} {'Compile':>10} {'Run':>10} {'Total':>10}  Status")
    for test in summary["slowest"][:top]:
        print(f"{test['name']:42} {test['compile_seconds']:10.2f} {test['run_seconds']:10.2f} {test['total_seconds']:10.2f}  {test['status']}")
    if report.get("counts", {}).get("not_executed", 0) or report.get("status") == "running":
        print("Partial report: timings cover executed phases only.")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--suite", choices=("quick", "full"), default="quick")
    parser.add_argument("--profile", type=Path, help="Explicit immutable profile fixture; never overwrite the canonical authoring file")
    parser.add_argument("--metal", action="store_true", help="Append macOS Metal GPU regressions; unavailable is failure")
    parser.add_argument("--sanitize", action="store_true", help="Compile with ASan + UBSan, fatal on findings")
    parser.add_argument("--output", type=Path, default=ROOT / "build/remaster-tests",
                        help="Result parent directory (a unique run subdirectory is created)")
    parser.add_argument("--list", action="store_true", help="List selected tests without compiling or writing results")
    parser.add_argument("--legacy-smoke", action="store_true", help="Also run known-stale remaster_test (not expected-pass)")
    parser.add_argument("--cxx", default=os.environ.get("CXX", "c++"), help="Compiler command (default CXX or c++)")
    parser.add_argument("--timeout", type=int, default=180, help="Seconds per compile or test process (default 180)")
    parser.add_argument("--timings", type=Path, metavar="RESULTS_JSON",
                        help="Summarize an existing report without compiling or running tests")
    parser.add_argument("--top", type=int, default=10, help="Number of slowest tests to show (default 10)")
    parser.add_argument("--rebuild", action="store_true", help="Force compilation instead of reusing incremental builds")
    args = parser.parse_args(argv)
    if args.top <= 0:
        parser.error("--top must be positive")
    if args.timings:
        try:
            existing = json.loads(args.timings.read_text(encoding="utf-8"))
        except (OSError, ValueError) as exc:
            parser.error(f"cannot read timing report: {exc}")
        print(f"{existing.get('status', 'unknown')}: {args.timings}")
        print_timings(existing, args.top)
        return 0  # Inspection only; does not turn a failed report into a pass.
    global PROFILE
    if args.profile:
        pinned = args.profile.resolve()
        if not pinned.is_file():
            parser.error("--profile must name an existing file")
        try:
            PROFILE = str(pinned.relative_to(ROOT))
        except ValueError:
            parser.error("--profile must be inside the repository for provenance")
    if args.timeout <= 0:
        parser.error("--timeout must be positive")
    compiler = shlex.split(args.cxx)
    if not compiler:
        parser.error("--cxx must be a nonempty compiler command")
    specs = test_specs(args)
    if args.list:
        for spec in specs:
            print(f"{spec['name']:38} {spec['source']}\n  {spec['description']}")
        print(f"{len(specs)} selected; no tests executed")
        return 0

    start = time.monotonic()
    args.output.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix=datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ-"),
                               dir=args.output.resolve()))
    report_path = run / "results.json"
    env = os.environ.copy()
    removed = {key: env.pop(key) for key in OPTIONAL_ENV if key in env}
    if args.sanitize:
        for key in ("ASAN_OPTIONS", "UBSAN_OPTIONS"):
            env[key] = env.get(key, "") + ":halt_on_error=1:abort_on_error=1"
    report = {"schema_version": 1, "status": "running", "suite": args.suite,
              "incremental": not args.rebuild,
              "metal": args.metal, "sanitize": args.sanitize, "legacy_smoke": args.legacy_smoke,
              "started_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
              "root": str(ROOT), "result_directory": str(run),
              "platform": platform.platform(), "machine": platform.machine(),
              "python": sys.version, "git_head": git_text("rev-parse", "HEAD"),
              "git_status_before": git_text("status", "--short"),
              "environment": {"removed_optional_test_variables": removed,
                              "sanitizer_options": {k: env[k] for k in ("ASAN_OPTIONS", "UBSAN_OPTIONS") if k in env}},
              "selected": [s["name"] for s in specs], "tests": [], "errors": [],
              "limitations": ["Synthetic inputs, not a captured transition corpus",
                              "Not complete-room validation or room-height approval",
                              "Wall-clock timings are diagnostics, not benchmark thresholds"]}
    version = command_to_log(compiler + ["--version"], run / "compiler.log", args.timeout, env)
    resolved = shutil.which(compiler[0])
    version_text = (run / "compiler.log").read_text()
    report["compiler"] = {**version, "resolved_executable": resolved,
                          "version_text": version_text,
                          "version_sha256": hashlib.sha256(version_text.encode()).hexdigest(),
                          "executable_sha256": sha256(Path(resolved)) if resolved else None}
    if version["status"] != "passed":
        report["errors"].append("Compiler fingerprint command failed; see compiler.log")
    write_report(report_path, report)
    initial_inputs = {}
    for spec in specs:
        try:
            initial_inputs[spec["name"]] = source_snapshot(spec)
        except OSError as exc:
            report["errors"].append(f"{spec['name']}: cannot fingerprint initial inputs: {exc}")
    for spec in specs:
        print(f"[{len(report['tests']) + 1}/{len(specs)}] {spec['name']}", flush=True)
        directory = run / spec["name"]
        directory.mkdir()
        result = {**spec, "status": "error"}
        try:
            result["source_fingerprint"] = source_snapshot(spec)
            if result["source_fingerprint"] != initial_inputs.get(spec["name"]):
                raise RuntimeError("Sources changed since suite start or initial fingerprint unavailable; rerun")
            if spec["kind"] == "metal" and sys.platform != "darwin":
                raise RuntimeError("--metal requires macOS, Foundation/Metal SDK and a Metal device; not skipped")
            binary = directory / "test"
            flags = BASE_FLAGS + spec["flags"] + (SANITIZER_FLAGS if args.sanitize else [])
            compile_command = compiler + flags + [spec["source"], "-o", str(binary)]
            identity = {"schema": 1, "compiler": compiler, "flags": flags,
                        "runner_sha256": sha256(Path(__file__)),
                        "source": spec["source"], "root": str(ROOT),
                        "compiler_fingerprint": report["compiler"]["executable_sha256"],
                        "compiler_version": report["compiler"]["version_sha256"],
                        "platform": platform.platform(),
                        "environment_sha256": hashlib.sha256(json.dumps(env, sort_keys=True).encode()).hexdigest()}
            # One retained binary per test/flag variant, not an unbounded cache
            # of historical source revisions. Unique run copies are disposable.
            variant = hashlib.sha256(json.dumps([compiler, flags], sort_keys=True).encode()).hexdigest()[:16]
            slot = args.output.resolve() / ".build-cache" / spec["name"] / variant
            result["compile"] = incremental_compile(
                compile_command, binary, directory, slot, identity, args.timeout, env,
                rebuild=args.rebuild or version["status"] != "passed")
            result["status"] = "compile_failed"
            if result["compile"]["status"] == "passed":
                result["binary_sha256"] = sha256(binary)
                result["run"] = command_to_log([str(binary), *spec["arguments"]], directory / "run.log", args.timeout, env)
                result["status"] = "passed" if result["run"]["status"] == "passed" else "run_failed"
            after = source_snapshot(spec)
            if after != result["source_fingerprint"]:
                result["source_fingerprint_after"] = after
                result["status"] = "inputs_changed"
                result["error"] = "Sources changed during compile/run; rerun on stable inputs"
                with build_lock(slot / "build.lock"):
                    (slot / "manifest.json").unlink(missing_ok=True)
        except (OSError, RuntimeError) as exc:
            result["error"] = str(exc)
            (directory / "runner.log").write_text(str(exc) + "\n")
        finally:
            # Keep reports/logs/hashes, not another historical executable copy.
            (directory / "test").unlink(missing_ok=True)
        report["tests"].append(result)
        write_report(report_path, report)
        print(f"  {result['status']}", flush=True)
        if any(result.get(phase, {}).get("status") == "interrupted" for phase in ("compile", "run")):
            report["errors"].append("Interrupted; remaining selected tests were not executed")
            break
    report["counts"] = {"selected": len(specs), "executed": len(report["tests"]),
                        "passed": sum(t["status"] == "passed" for t in report["tests"])}
    report["counts"]["failed"] = len(report["tests"]) - report["counts"]["passed"]
    report["counts"]["not_executed"] = len(specs) - len(report["tests"])
    for spec in specs:
        try:
            if source_snapshot(spec) != initial_inputs.get(spec["name"]):
                report["errors"].append(f"{spec['name']}: inputs changed during suite; results are not a stable-source gate")
        except OSError as exc:
            report["errors"].append(f"{spec['name']}: final fingerprint failed: {exc}")
    report["status"] = "passed" if (not report["errors"] and report["counts"]["passed"] == len(specs)) else "failed"
    report["seconds"] = round(time.monotonic() - start, 6)
    report["git_status_after"] = git_text("status", "--short")
    report["timing_summary"] = timing_summary(report)
    write_report(report_path, report)
    print(f"{report['status']}: {report['counts']['passed']}/{len(specs)} tests, {report['seconds']:.2f}s\n{report_path}")
    print_timings(report, args.top)
    return 0 if report["status"] == "passed" else 1


if __name__ == "__main__":
    sys.exit(main())
