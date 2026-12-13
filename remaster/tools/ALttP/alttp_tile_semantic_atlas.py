#!/usr/bin/env python3
"""Run Map and Room Tile Editor for ALTTP semantics and placement heights."""

from __future__ import annotations

import argparse
from contextlib import contextmanager
import errno
import json
import os
from pathlib import Path
import select
import signal
import socket
import sqlite3
import stat
import subprocess
import sys
import tempfile
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import threading
import urllib.parse
import webbrowser
import hashlib
import re
import tomllib

from alttp_room_geometry import RoomSnapshot


FORMAT = "alttp-tile-semantics-v1"
ROLES = {"unknown", "floor", "wall", "wall_corner", "stair_top",
         "stair_bottom", "obstacle", "other", "door", "doorway", "particle", "out-of-bounds"}
CARDINAL_NORMALS = {"north", "south", "east", "west"}
NORMALS = CARDINAL_NORMALS | {"north_east", "south_east", "south_west", "north_west"}
CORNER_TYPES = {"inside", "outside"}
MAX_BODY = 64 * 1024
# A full 512×512 world of per-coordinate baked/adjusted values fits below
# 16 MiB, including ordinary JSON whitespace and signed scalar offsets.
# Keep single-artwork metadata/weight requests on the smaller limit.
MAX_OFFSET_BODY = 16 * 1024 * 1024
ROOM_INDEX_FORMAT = "alttp-tile-room-occurrences-v2"


class AtlasError(ValueError):
    pass


def validate_annotation(value: object, allow_incomplete: bool = False) -> dict:
    if not isinstance(value, dict):
        raise AtlasError("annotation must be an object")
    allowed = {"role", "normals", "corner_type", "context_dependent", "note", "water", "doorframe_mask", "doorway_support", "doorway_support_direction"}
    extra = set(value) - allowed
    if extra:
        raise AtlasError("unknown annotation fields: " + ", ".join(sorted(extra)))
    role = value.get("role", "unknown")
    normals = value.get("normals", [])
    corner_type = value.get("corner_type")
    context_dependent = value.get("context_dependent", False)
    note = value.get("note", "")
    if not isinstance(role, str) or role not in ROLES:
        raise AtlasError(f"unknown role: {role}")
    if (not isinstance(normals, list) or any(not isinstance(item, str) or item not in NORMALS for item in normals)
            or len(set(normals)) != len(normals)):
        raise AtlasError("normals must be a list of distinct compass directions")
    # Missing legacy facing is tolerated on reads only; every new save must
    # supply one cardinal facing, independent of doorway floor support data.
    door = role in ("door", "doorway")
    expected = 1 if role == "wall" or door else 2 if role == "wall_corner" else 0
    if door and allow_incomplete and not normals:
        expected = 0
    if len(normals) != expected:
        raise AtlasError(f"{role} requires {expected} wall normal(s)")
    if door and any(normal not in CARDINAL_NORMALS for normal in normals):
        raise AtlasError("door/doorway facing must be a cardinal direction")
    if role == "wall_corner":
        if any(normal not in CARDINAL_NORMALS for normal in normals):
            raise AtlasError("wall_corner normals must be cardinal directions")
        if not isinstance(corner_type, str) or corner_type not in CORNER_TYPES:
            if not allow_incomplete or corner_type not in (None, "unknown"):
                raise AtlasError("wall_corner requires inside or outside corner_type")
            corner_type = "unknown"
    elif corner_type is not None:
        raise AtlasError("corner_type is only valid for wall_corner")
    if not isinstance(context_dependent, bool):
        raise AtlasError("context_dependent must be boolean")
    if not isinstance(note, str) or len(note) > 4000:
        raise AtlasError("note must be a string no longer than 4000 characters")
    result = {"role": role, "normals": normals,
              "context_dependent": context_dependent, "note": note}
    if "water" in value and (role != "floor" or not isinstance(value["water"], bool)):
        raise AtlasError("water requires floor role and a boolean value")
    if role == "floor":
        result["water"] = value.get("water", False)
    if role == "wall_corner":
        result["corner_type"] = corner_type
    if "doorframe_mask" in value:
        mask = value["doorframe_mask"]
        if role != "doorway" or not isinstance(mask, str) or not re.fullmatch(r"[0-9a-f]{16}", mask):
            raise AtlasError("doorframe_mask requires doorway role and exactly 16 lowercase hexadecimal digits")
        result["doorframe_mask"] = mask
    from alttp_doorway_metadata import validate_asset
    try:
        validate_asset(dict(value, tile_role=role))
    except ValueError as error:
        raise AtlasError(str(error)) from error
    if role == 'doorway':
        result['doorway_support'] = value.get('doorway_support', False)
        if result['doorway_support']:
            result['doorway_support_direction'] = value['doorway_support_direction']
    return result


def patch_annotation(base: dict | None, edits: dict) -> dict:
    """Apply only editable semantic fields; authored pixel channels aren't patches."""
    annotation = dict(base or {})
    # Role changes invalidate dependent fields, then explicit new values win
    # regardless of object key insertion order.
    for field in sorted(edits, key=lambda key: key != 'role'):
        value = edits[field]
        if field == 'role':
            if value == annotation.get('role', 'unknown'):
                continue
            if value != 'doorway' and 'doorframe_mask' in annotation:
                raise AtlasError('Cannot change the role of a doorway with an authored pixel mask')
            annotation.update(role=value, normals=[])
            annotation.pop('corner_type', None)
            if value != 'floor':
                annotation.pop('water', None)
            if value != 'doorway':
                annotation.pop('doorway_support', None)
                annotation.pop('doorway_support_direction', None)
        elif field == 'doorway_support_direction':
            if annotation.get('role') != 'doorway':
                raise AtlasError('Support direction requires doorway role')
            if value == '':
                annotation['doorway_support'] = False
                annotation.pop(field, None)
            elif value in ('north', 'east', 'south', 'west'):
                annotation['doorway_support'] = True
                annotation[field] = value
            else:
                raise AtlasError('Support direction must be cardinal or empty')
        elif field in ('normals', 'corner_type', 'context_dependent', 'note', 'water'):
            annotation[field] = value
        else:
            raise AtlasError(f'Unknown semantic edit field: {field}')
    return validate_annotation(annotation)


class AnnotationStore:
    def __init__(self, path: Path, rom_sha256: str, profile_marker: Path | None = None,
                 profile: Path | None = None):
        self.path = path
        self.rom_sha256 = rom_sha256
        self.lock = threading.RLock()
        # An explicit profile takes precedence over the Snes9x-written marker.
        self.explicit_profile = profile.resolve() if profile else None
        self.profile_marker = None if profile else profile_marker
        self.opened_profile = None
        self.profile_path = None
        self.profile_bytes = None
        self._profile_document = None
        self.profile_status = "no profile selected"
        self.sidecar_warning = None
        self._sidecar_snapshot = None
        self._refresh_signature = None
        self.tiles: dict[str, dict] = {}
        if path.exists():
            value = json.loads(path.read_text())
            if value.get("format") != FORMAT:
                raise AtlasError(f"unsupported annotation format in {path}")
            if value.get("rom_sha256") != rom_sha256:
                raise AtlasError(f"annotation ROM fingerprint differs from atlas: {path}")
            raw_tiles = value.get("tiles")
            if not isinstance(raw_tiles, dict):
                raise AtlasError("annotation file tiles must be an object")
            legacy = value.get('metadata_version', 1) < 2
            self.tiles = {key: validate_annotation(dict(item, role='doorway') if legacy and item.get('role') == 'door' else item, allow_incomplete=True)
                          for key, item in raw_tiles.items()}

    def document(self, tiles=None) -> dict:
        tiles = self.tiles if tiles is None else tiles
        return {"format": FORMAT, "metadata_version": 2, "rom_sha256": self.rom_sha256,
                 "tiles": {key: tiles[key] for key in sorted(tiles)}}

    def refresh(self) -> str:
        """Read external edits and reconcile the mirror from the latest profile and sidecar."""
        with self.lock:
            def stamp(path):
                if path is None or not path.exists():
                    return None
                stat = path.stat()
                return (stat.st_mtime_ns, stat.st_size, stat.st_ino)
            selected = self.opened_profile or self.explicit_profile
            marker = None if selected else self.profile_marker
            signature = (stamp(self.path), stamp(marker), stamp(selected), stamp(self.profile_path))
            if signature == self._refresh_signature and not self.sidecar_warning:
                return self.revision()
            sidecar_bytes = self._sidecar_bytes()
            self._sidecar_snapshot = sidecar_bytes
            if sidecar_bytes is not None:
                document = json.loads(sidecar_bytes)
                if document.get("rom_sha256") != self.rom_sha256:
                    raise AtlasError("annotation ROM fingerprint differs from atlas")
                self.tiles = {key: validate_annotation(item, allow_incomplete=True)
                              for key, item in document["tiles"].items()}
            previous_path, previous_bytes = self.profile_path, self.profile_bytes
            previous_document = self._profile_document
            self.profile_path = None
            self.profile_bytes = None
            self._profile_document = None
            path = None
            if selected:
                if not selected.is_file():
                    raise AtlasError(f"profile does not exist: {selected}")
                path, source = selected, "Open Profile" if self.opened_profile else "--profile"
            elif marker and marker.exists():
                path, source = Path(json.loads(marker.read_text())["profile"]), "Snes9x marker"
            else:
                self.profile_status = "no profile selected; edits save to the JSON sidecar only"
            if path is not None:
                snapshot = path.read_bytes()
                from alttp_doorway_metadata import migrate_profile
                # A local save or sidecar edit changes stat signatures without
                # changing the profile bytes we have already parsed/validated.
                document = (previous_document if path == previous_path and snapshot == previous_bytes
                            and previous_document is not None else tomllib.loads(snapshot.decode()))
                profile = migrate_profile(document)
                from alttp_authored_obstacles import validate_groups
                try:
                    validate_groups(profile)
                except ValueError as e:
                    raise AtlasError(str(e)) from e
                if profile.get("game", {}).get("rom_sha256") != self.rom_sha256:
                    if selected:
                        raise AtlasError(f"profile ROM fingerprint differs from atlas: {path}")
                    self.profile_status = f"{path} ignored (different ROM); edits save to the JSON sidecar only"
                else:
                    self.profile_status = f"from {source}"
                    self.profile_path, self.profile_bytes = path, snapshot
                    self._profile_document = document
                    changed = False
                    for asset in profile.get("assets", []):
                        if not asset.get("tile_semantics_authored") and asset.get("tile_role") not in ("doorway", "door"):
                            continue
                        value = {"role": asset.get("tile_role", "unknown"),
                                 "normals": asset.get("tile_semantic_normals", []),
                                 "context_dependent": asset.get("tile_semantic_context_dependent", False),
                                 "note": asset.get("tile_semantic_note", "")}
                        if asset.get("tile_semantic_corner"):
                            value["corner_type"] = asset["tile_semantic_corner"]
                        if "tile_semantic_water" in asset:
                            value["water"] = asset["tile_semantic_water"]
                        if "doorframe_mask" in asset:
                            value["doorframe_mask"] = asset["doorframe_mask"]
                        for field in ('doorway_support', 'doorway_support_direction'):
                            if field in asset:
                                value[field] = asset[field]
                        value = validate_annotation(value, allow_incomplete=True)
                        key = asset["tile_hash"]
                        if self.tiles.get(key) != value:
                            self.tiles[key] = value
                            changed = True
                    if changed or self.sidecar_warning:
                        try:
                            self._write(expected=sidecar_bytes)
                            self.sidecar_warning = None
                        except (OSError, AtlasError) as error:
                            # The selected profile is authoritative for its authored
                            # rows. Retry the mirror from fresh disk inputs next time.
                            self._warn_sidecar(error)
            if self.profile_path is None:
                self.sidecar_warning = None
            self._refresh_signature = (stamp(self.path), stamp(marker), stamp(selected), stamp(self.profile_path))
            if self._sidecar_bytes() != self._sidecar_snapshot or (
                    self.profile_path is not None and self.profile_path.read_bytes() != self.profile_bytes):
                self._refresh_signature = None  # An external writer raced this refresh.
            return self.revision()

    def open_profile(self, path: Path) -> str:
        path = path.resolve()
        if path.suffix.lower() != '.toml' or not path.is_file():
            raise AtlasError('Choose an existing profile TOML file')
        # Load a candidate with the same shared sidecar. Refresh validates all
        # imported annotations before writing the sidecar or publishing the new target.
        with self.lock:
            candidate = AnnotationStore(self.path, self.rom_sha256)
            candidate.opened_profile = path
            revision = candidate.refresh()
            self.opened_profile = path
            self.profile_path = candidate.profile_path
            self.profile_bytes = candidate.profile_bytes
            self._profile_document = candidate._profile_document
            self.profile_status = candidate.profile_status
            self.sidecar_warning = candidate.sidecar_warning
            self._sidecar_snapshot = candidate._sidecar_snapshot
            self.tiles = candidate.tiles
            self._refresh_signature = candidate._refresh_signature
            return revision

    def revision(self) -> str:
        return hashlib.sha256(json.dumps(self.document(), sort_keys=True).encode() +
                              b'\0' + os.fsencode(self.profile_path or '') + b'\0' +
                              (self.profile_bytes or b"")).hexdigest()

    def _prepare_profile_batch(self, annotations: dict[str, dict]):
        if self.profile_path is None:
            return
        if self.profile_path.read_bytes() != self.profile_bytes:
            raise AtlasError("profile changed; refresh before saving")
        text = self.profile_bytes.decode()
        baseline = self._profile_document
        version = baseline["schema_version"]
        needs34 = any(a['role'] in ('door', 'doorway') for a in annotations.values()) or any(a.get('tile_role') in ('door', 'doorway') for a in baseline.get('assets', []))
        text = re.sub(r"(?m)^schema_version\s*=\s*\d+\s*$",
                      f"schema_version = {max(34 if needs34 else 20, version)}", text, count=1)
        if version < 34:
            text = re.sub(r'(?m)^tile_role\s*=\s*"door"\s*$', 'tile_role = "doorway"', text)
        quote = lambda value: '"' + value.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\r', '\\r').replace('\t', '\\t') + '"'
        def fields_for(annotation):
            fields = (f'tile_role = {quote(annotation["role"])}\n'
                  'tile_semantics_authored = true\n'
                  'tile_semantic_normals = [' + ', '.join(map(quote, annotation["normals"])) + ']\n'
                  f'tile_semantic_context_dependent = {str(annotation["context_dependent"]).lower()}\n'
                  f'tile_semantic_note = {quote(annotation["note"])}\n')
            if "corner_type" in annotation:
                fields += f'tile_semantic_corner = {quote(annotation["corner_type"])}\n'
            if annotation['role'] == 'floor':
                fields += f'tile_semantic_water = {str(annotation.get("water", False)).lower()}\n'
            if "doorframe_mask" in annotation:
                fields += f'doorframe_mask = {quote(annotation["doorframe_mask"])}\n'
            if annotation['role'] == 'doorway':
                fields += 'doorway_support = ' + str(annotation.get('doorway_support', False)).lower() + '\n'
                if annotation.get('doorway_support'):
                    fields += f'doorway_support_direction = {quote(annotation["doorway_support_direction"])}\n'
            return fields
        remaining = set(annotations)
        def replace(match):
            block = match.group()
            key = re.search(r'(?m)^tile_hash\s*=\s*"([^"]+)"', block)
            if not key or key[1] not in remaining:
                return block
            remaining.remove(key[1])
            annotation = annotations[key[1]]
            # Omission in a Door annotation edits semantics, not the independent
            # authored pixel mask. Preserve each member's own mask (including
            # explicit empty); replacing it requires an explicit mask field.
            # Leaving Door must still remove the now-inapplicable payload.
            preserve_mask = annotation['role'] == 'doorway' and 'doorframe_mask' not in annotation
            removed = r'tile_role|tile_semantics_authored|tile_semantic_(?:normals|context_dependent|note|corner|water)|doorway_support|doorway_support_direction'
            if not preserve_mask:
                removed += '|doorframe_mask'
            block = re.sub(r'(?m)^(' + removed + r')\s*=.*\n?', '', block)
            return block.rstrip() + '\n' + fields_for(annotation) + '\n'
        text = re.sub(r'(?ms)^\[\[assets\]\]\s*\n.*?(?=^\[|\Z)', replace, text)
        additions = ''.join('\n[[assets]]\ntile_hash = ' + quote(key) + '\n' + fields_for(annotations[key])
                            for key in sorted(remaining))
        rule = re.search(r'(?m)^\[\[rules\]\]', text)
        offset = rule.start() if rule else len(text)
        text = text[:offset] + additions + '\n' + text[offset:]
        parsed = tomllib.loads(text)
        from alttp_authored_obstacles import validate_groups
        try:
            validate_groups(parsed)
        except ValueError as e:
            raise AtlasError(str(e)) from e
        if parsed.get('obstacle_groups') != baseline.get('obstacle_groups'):
            raise AtlasError('semantic edit changed obstacle groups')
        return text.encode(), parsed

    def save(self, content_id: str, value: object) -> dict:
        return self.save_group([content_id], value)

    def save_group(self, content_ids: list[str], value: object, expected_revision: str | None = None) -> dict:
        annotation = validate_annotation(value)
        self.save_batch({key: annotation for key in content_ids}, expected_revision)
        return annotation

    def save_batch(self, values: dict[str, dict], expected_revision: str | None = None) -> dict:
        annotations = {key: validate_annotation(value) for key, value in values.items()}
        if not annotations:
            raise AtlasError('Expected nonempty annotation batch')
        with self.lock:
            if self._refresh_signature is None and self.profile_path is None:
                self.refresh()
            if expected_revision is not None and expected_revision != self.revision():
                raise AtlasError("metadata changed; refresh before saving")
            sidecar_bytes = self._sidecar_snapshot
            profile = self._prepare_profile_batch(annotations)
            next_tiles = self.tiles.copy()
            for content_id, annotation in annotations.items():
                if (profile is None and annotation["role"] == "unknown" and not annotation["note"]
                        and not annotation["context_dependent"]):
                    next_tiles.pop(content_id, None)
                else:
                    next_tiles[content_id] = annotation.copy()
            if profile is None:
                # No profile: the sidecar is authoritative, not a mirror.
                self._write(next_tiles, expected=sidecar_bytes)
                self.tiles = next_tiles
                self.sidecar_warning = None
            else:
                profile_bytes, parsed = profile
                mirror_payload = self._sidecar_payload(next_tiles)
                # Stage both payloads before publishing either. The profile
                # rename is the commit point; never roll it back over external edits.
                with self._stage(self.path, mirror_payload) as mirror, \
                     self._stage(self.profile_path, profile_bytes) as staged_profile:
                    if self._sidecar_bytes() != sidecar_bytes:
                        raise AtlasError('metadata changed; refresh before saving')
                    if self.profile_path.read_bytes() != self.profile_bytes:
                        raise AtlasError('profile changed; refresh before saving')
                    os.replace(staged_profile, self.profile_path)
                    self.profile_bytes, self._profile_document = profile_bytes, parsed
                    self.tiles = next_tiles
                    try:
                        if self.profile_path.read_bytes() != profile_bytes:
                            raise AtlasError('profile changed after commit; mirror will be rebuilt from current data')
                        self._publish_sidecar(mirror, sidecar_bytes, mirror_payload)
                        self.sidecar_warning = None
                    except (OSError, AtlasError) as error:
                        self._warn_sidecar(error)
            self._refresh_signature = None
        return annotations

    def _warn_sidecar(self, error):
        self.sidecar_warning = f'Profile is authoritative; annotation sidecar sync pending: {error}'

    def _sidecar_bytes(self):
        try:
            return self.path.read_bytes()
        except FileNotFoundError:
            return None

    def _sidecar_payload(self, tiles):
        return (json.dumps(self.document(tiles), indent=2) + '\n').encode()

    @staticmethod
    @contextmanager
    def _stage(destination, payload):
        destination.parent.mkdir(parents=True, exist_ok=True)
        fd, name = tempfile.mkstemp(dir=destination.parent, prefix=destination.name + '.', suffix='.tmp')
        temporary = Path(name)
        try:
            with os.fdopen(fd, 'wb') as out:
                try:
                    os.fchmod(out.fileno(), stat.S_IMODE(destination.stat().st_mode))
                except FileNotFoundError:
                    pass
                out.write(payload)
            yield temporary
        finally:
            try:
                temporary.unlink(missing_ok=True)
            except OSError:
                pass  # A cleanup error must not turn a committed write into failure.

    def _publish_sidecar(self, staged, expected, payload):
        if self._sidecar_bytes() != expected:
            raise AtlasError('metadata changed; refresh before saving')
        os.replace(staged, self.path)
        self._sidecar_snapshot = payload

    def _write(self, tiles=None, *, expected):
        payload = self._sidecar_payload(tiles)
        with self._stage(self.path, payload) as staged:
            self._publish_sidecar(staged, expected, payload)


class TileCatalog:
    def __init__(self, database: Path):
        self.database = database
        connection = self.connect()
        try:
            info = dict(connection.execute("SELECT key, value FROM run_info"))
            if info.get("atlas_schema_version") != "1":
                raise AtlasError("unsupported or missing atlas schema version")
            self.rom_sha256 = info.get("rom_sha256", "")
            if len(self.rom_sha256) != 64:
                raise AtlasError("atlas has no valid ROM fingerprint")
            slots: dict[tuple[int, int], set[str]] = {}
            conversions: dict[str, set[str]] = {}
            for row in connection.execute(
                    "SELECT pack_index, tile_index, conversion, content_id "
                    "FROM graphics_source WHERE source_kind='background'"):
                slots.setdefault((row["pack_index"], row["tile_index"]), set()).add(
                    row["content_id"])
                conversions.setdefault(row["content_id"], set()).add(row["conversion"])
            parent = {content_id: content_id for content_id in conversions}

            def root(content_id: str) -> str:
                while parent[content_id] != content_id:
                    parent[content_id] = parent[parent[content_id]]
                    content_id = parent[content_id]
                return content_id

            for members in slots.values():
                first = next(iter(members))
                for member in members:
                    parent[root(member)] = root(first)
            groups: dict[str, list[str]] = {}
            for content_id in parent:
                groups.setdefault(root(content_id), []).append(content_id)
            self.aliases = {content_id: sorted(groups[root(content_id)])
                            for content_id in parent}
            self.conversions = conversions
        finally:
            connection.close()


    def connect(self) -> sqlite3.Connection:
        connection = sqlite3.connect(f"file:{self.database.resolve()}?mode=ro", uri=True)
        connection.row_factory = sqlite3.Row
        return connection

    def contains(self, content_id: str) -> bool:
        connection = self.connect()
        try:
            return connection.execute(
                "SELECT 1 FROM decoded_tile d JOIN graphics_source s USING(content_id) "
                "WHERE d.content_id=? AND s.source_kind='background' LIMIT 1",
                (content_id,)).fetchone() is not None
        finally:
            connection.close()

    def semantic_group(self, content_id: str) -> list[str]:
        return self.aliases.get(content_id, [content_id])

    def annotation(self, content_id: str, annotations: dict[str, dict]) -> dict | None:
        direct = annotations.get(content_id)
        if direct is not None:
            return direct
        return next((annotations[alias] for alias in self.semantic_group(content_id)
                     if alias in annotations), None)

    def tiles(self, annotations: dict[str, dict]) -> list[dict]:
        connection = self.connect()
        try:
            rows = connection.execute("""
                WITH bg AS (
                  SELECT content_id, COUNT(*) source_count,
                         COUNT(DISTINCT pack_index) pack_count,
                         GROUP_CONCAT(DISTINCT pack_index) packs,
                         MIN(pack_index) first_pack, MIN(tile_index) first_tile
                  FROM graphics_source WHERE source_kind='background'
                  GROUP BY content_id
                ), families AS (
                  SELECT content_id, COUNT(DISTINCT source_kind) family_count
                  FROM graphics_source GROUP BY content_id
                ), usage AS (
                  SELECT content_id, COUNT(*) placement_count
                  FROM overworld_base_tile_usage WHERE content_id IS NOT NULL
                  GROUP BY content_id
                )
                SELECT d.content_id, d.bit_depth, d.indices, bg.source_count,
                       bg.pack_count, bg.packs, bg.first_pack, bg.first_tile,
                       families.family_count,
                       COALESCE(usage.placement_count, 0) placement_count
                FROM decoded_tile d JOIN bg USING(content_id)
                JOIN families USING(content_id) LEFT JOIN usage USING(content_id)
                ORDER BY bg.first_pack, bg.first_tile, d.content_id
            """).fetchall()
            return [{"content_id": row["content_id"], "bit_depth": row["bit_depth"],
                     "indices": list(row["indices"]),
                     "source_count": row["source_count"],
                     "pack_count": row["pack_count"],
                     "packs": [int(item) for item in row["packs"].split(",")],
                     "first_pack": row["first_pack"],
                     "first_tile": row["first_tile"],
                     "family_count": row["family_count"],
                     "placement_count": row["placement_count"],
                     "conversions": sorted(self.conversions[row["content_id"]]),
                     "aliases": self.semantic_group(row["content_id"]),
                     "low_variant": (self.conversions[row["content_id"]] == {"low"} and
                                     any("high" in self.conversions[alias]
                                         for alias in self.semantic_group(row["content_id"]))),
                     "annotation": self.annotation(row["content_id"], annotations)}
                    for row in rows]
        finally:
            connection.close()

    def detail(self, content_id: str) -> dict | None:
        connection = self.connect()
        try:
            tile = connection.execute(
                "SELECT content_id, bit_depth, indices FROM decoded_tile WHERE content_id=?",
                (content_id,)).fetchone()
            if tile is None:
                return None
            sources = [dict(row) for row in connection.execute(
                "SELECT source_kind, pack_index, tile_index, conversion, snes_address "
                "FROM graphics_source WHERE content_id=? "
                "ORDER BY source_kind, pack_index, conversion, tile_index", (content_id,))]
            if not any(row["source_kind"] == "background" for row in sources):
                return None
            usages = [dict(row) for row in connection.execute(
                "SELECT area_id, quadrant_index, x, y, tile_word, status "
                "FROM overworld_base_tile_usage WHERE content_id=? "
                "ORDER BY area_id, quadrant_index, y, x LIMIT 200", (content_id,))]
            usage_count = connection.execute(
                "SELECT COUNT(*) FROM overworld_base_tile_usage WHERE content_id=?",
                (content_id,)).fetchone()[0]
            alternatives = [dict(row) for row in connection.execute("""
                SELECT DISTINCT sibling.content_id, sibling.conversion,
                       (SELECT COUNT(*) FROM overworld_base_tile_usage usage
                        WHERE usage.content_id=sibling.content_id) overworld_placements
                FROM graphics_source source JOIN graphics_source sibling
                  ON sibling.source_kind='background'
                 AND sibling.pack_index=source.pack_index
                 AND sibling.tile_index=source.tile_index
                 AND sibling.content_id<>source.content_id
                WHERE source.source_kind='background' AND source.content_id=?
                ORDER BY sibling.content_id
            """, (content_id,))]
            return {"content_id": tile["content_id"], "bit_depth": tile["bit_depth"],
                    "indices": list(tile["indices"]), "sources": sources,
                    "usages": usages, "usage_count": usage_count,
                    "usages_truncated": usage_count > len(usages),
                    "alternatives": alternatives}
        finally:
            connection.close()


class RoomOccurrenceIndex:
    def __init__(self, path: Path, rom_sha256: str, renderer: Path | None = None):
        self.path = path
        self.rom_sha256 = rom_sha256
        if not self._valid():
            if renderer is None or not renderer.is_file():
                raise AtlasError(
                    f"room occurrence index is missing; provide --room-renderer to build {path}")
            self._build(renderer.resolve())

    def connect(self) -> sqlite3.Connection:
        connection = sqlite3.connect(f"file:{self.path.resolve()}?mode=ro", uri=True)
        connection.row_factory = sqlite3.Row
        return connection

    def _valid(self) -> bool:
        if not self.path.is_file():
            return False
        try:
            connection = self.connect()
            info = dict(connection.execute("SELECT key, value FROM metadata"))
            count = connection.execute("SELECT COUNT(*) FROM room_status").fetchone()[0]
            connection.close()
            return (info.get("format") == ROOM_INDEX_FORMAT and
                    info.get("rom_sha256") == self.rom_sha256 and count == 320)
        except sqlite3.Error:
            return False

    def _build(self, renderer: Path) -> None:
        self.path.parent.mkdir(parents=True, exist_ok=True)
        temporary = self.path.with_name(self.path.name + ".tmp")
        temporary.unlink(missing_ok=True)
        connection = sqlite3.connect(temporary)
        try:
            connection.executescript("""
                PRAGMA journal_mode = OFF;
                PRAGMA synchronous = OFF;
                CREATE TABLE metadata (key TEXT PRIMARY KEY, value TEXT NOT NULL);
                CREATE TABLE occurrence (
                  content_id TEXT NOT NULL, room_id INTEGER NOT NULL,
                  layer INTEGER NOT NULL, x INTEGER NOT NULL, y INTEGER NOT NULL,
                  hflip INTEGER NOT NULL, vflip INTEGER NOT NULL
                );
                CREATE TABLE room_status (
                  room_id INTEGER PRIMARY KEY, status TEXT NOT NULL,
                  detail TEXT NOT NULL
                );
                CREATE TABLE loaded_art (
                  content_id TEXT NOT NULL, room_id INTEGER NOT NULL,
                  PRIMARY KEY (content_id, room_id)
                );
            """)
            connection.executemany("INSERT INTO metadata VALUES (?, ?)",
                                   [("format", ROOM_INDEX_FORMAT),
                                    ("rom_sha256", self.rom_sha256)])
            with tempfile.TemporaryDirectory() as directory:
                raw = Path(directory) / "room.raw"
                for room in range(320):
                    result = subprocess.run(
                        [str(renderer), "--linked", hex(room), str(raw),
                         "-1", "0", "0", "0"], cwd=renderer.parent,
                        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
                    if result.returncode:
                        connection.execute("INSERT INTO room_status VALUES (?, ?, ?)",
                                           (room, "unsupported", result.stderr.strip()[-1000:]))
                        continue
                    snapshot = RoomSnapshot.read(raw)
                    connection.executemany(
                        "INSERT INTO occurrence VALUES (?, ?, ?, ?, ?, ?, ?)",
                        ((cell.tile_hash, room, cell.layer, cell.x, cell.y,
                          int(cell.hflip), int(cell.vflip))
                         for layer in snapshot.cells for cell in layer))
                    # Both dungeon BGs use the same 1024-tile 4bpp character
                    # region. Keep loaded-but-unreferenced art distinct from
                    # actual tilemap placements; event code may reveal it later.
                    connection.executemany(
                        "INSERT OR IGNORE INTO loaded_art VALUES (?, ?)",
                        ((snapshot._tile_hash(address), room)
                         for address in range(snapshot.layers[0][1],
                                              snapshot.layers[0][1] + 0x4000, 16)))
                    connection.execute("INSERT INTO room_status VALUES (?, ?, ?)",
                                       (room, "indexed", result.stdout.strip()))
                    for suffix in ("", ".prov", ".attr", ".state.json"):
                        Path(str(raw) + suffix).unlink(missing_ok=True)
                    if (room + 1) % 20 == 0:
                        print(f"Indexed {room + 1}/320 dungeon rooms", flush=True)
            connection.executescript("""
                CREATE INDEX occurrence_content_room ON occurrence(content_id, room_id);
                CREATE INDEX occurrence_room ON occurrence(room_id);
                CREATE INDEX loaded_art_content ON loaded_art(content_id);
            """)
            connection.commit()
        except Exception:
            connection.close()
            temporary.unlink(missing_ok=True)
            raise
        else:
            connection.close()
            os.replace(temporary, self.path)

    def rooms(self, content_id: str) -> list[dict]:
        connection = self.connect()
        try:
            return [dict(row) for row in connection.execute("""
                SELECT room_id, COUNT(*) placement_count,
                       SUM(layer=0) bg1_count, SUM(layer=1) bg2_count
                FROM occurrence WHERE content_id=? GROUP BY room_id
                ORDER BY room_id=27, placement_count DESC, room_id
            """, (content_id,))]
        finally:
            connection.close()

    def loaded_rooms(self, content_id: str) -> list[int]:
        connection = self.connect()
        try:
            return [row[0] for row in connection.execute(
                "SELECT room_id FROM loaded_art WHERE content_id=? ORDER BY room_id=27, room_id",
                (content_id,))]
        finally:
            connection.close()

    def cells(self, content_id: str, room_id: int) -> list[dict]:
        connection = self.connect()
        try:
            return [dict(row) for row in connection.execute(
                "SELECT layer, x, y, hflip, vflip FROM occurrence "
                "WHERE content_id=? AND room_id=? ORDER BY layer, y, x",
                (content_id, room_id))]
        finally:
            connection.close()


PAGE = r'''<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Map and Room Tile Editor</title><style>
:root{color-scheme:dark;--ink:#e8e4da;--muted:#a9a397;--line:#49483f;--panel:#242620;--paper:#171914;--accent:#d6b86c;--blue:#84b9c4;--bad:#d68778}*{box-sizing:border-box}body{margin:0;height:100vh;overflow:hidden;background:var(--paper);color:var(--ink);font:14px/1.35 ui-monospace,SFMono-Regular,Menlo,monospace}button,input,select,textarea{font:inherit;color:inherit}header{height:92px;padding:14px 22px;border-bottom:1px solid var(--line);background:#1d201a;display:flex;align-items:center;justify-content:space-between;gap:20px}h1{font:700 24px/1.1 Georgia,serif;letter-spacing:.03em;margin:0}.sub{color:var(--muted);margin-top:5px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}header>div:first-child{min-width:0}.app{height:calc(100vh - 92px);display:grid;grid-template-columns:250px minmax(350px,1fr) 430px}.filters,.gridPane,.detail{overflow:auto}.filters{padding:18px;border-right:1px solid var(--line);background:#1d201a}.gridPane{padding:16px}.detail{padding:20px;border-left:1px solid var(--line);background:#20221d}label.cap{display:block;color:var(--muted);font-weight:bold;text-transform:uppercase;letter-spacing:.08em;font-size:11px;margin:0 0 6px}.field{margin-bottom:17px}input[type=search],select,textarea{width:100%;background:#11130f;border:1px solid var(--line);border-radius:4px;padding:9px}textarea{resize:vertical;min-height:80px}.checks{display:grid;gap:8px}.checks label{display:flex;align-items:center;gap:8px}.checks input{accent-color:var(--accent)}.stats{padding:10px 0;color:var(--accent)}.hint,.status{color:var(--muted);font-size:12px}.tileGrid{display:grid;grid-template-columns:repeat(auto-fill,minmax(92px,1fr));gap:9px}.tile{background:var(--panel);border:1px solid #383b32;border-radius:5px;padding:8px;min-width:0;text-align:left;cursor:pointer}.tile:hover,.tile.selected{border-color:var(--accent)}.tile canvas{display:block;width:64px;height:64px;margin:auto;image-rendering:pixelated;background:#0d0e0c}.tile .role{height:18px;margin-top:6px;overflow:hidden;color:var(--blue);font-size:11px;text-align:center}.tile .id{overflow:hidden;text-overflow:ellipsis;color:var(--muted);font-size:9px;white-space:nowrap}.badges{height:16px;text-align:center;white-space:nowrap;overflow:hidden}.badge{display:inline-block;color:#171914;background:var(--accent);padding:1px 4px;border-radius:2px;font-size:9px;margin-right:3px}.badge.warn{background:var(--bad)}.big{width:96px;height:96px;image-rendering:pixelated;background:#0d0e0c;border:1px solid var(--line);display:block;margin:0 0 12px}.roomContext{margin-bottom:20px;padding-bottom:18px;border-bottom:1px solid var(--line)}.roomContext canvas{display:block;width:100%;height:auto;aspect-ratio:1;image-rendering:pixelated;background:#0d0e0c;border:1px solid var(--line);margin-top:9px}.roomLegend{display:flex;gap:15px;margin:7px 0;color:var(--muted);font-size:11px}.roomLegend i{display:inline-block;width:10px;height:10px;margin-right:5px}.roleButtons{display:grid;grid-template-columns:1fr 1fr;gap:6px}.roleButtons button,.normalButtons button,.cornerButtons button,.action{background:#30332b;border:1px solid var(--line);border-radius:4px;padding:8px;cursor:pointer}.roleButtons button.on,.normalButtons button.on,.cornerButtons button.on{background:#685c38;border-color:var(--accent)}.normalButtons{display:grid;grid-template-columns:repeat(4,1fr);gap:6px}.cornerButtons{display:grid;grid-template-columns:1fr 1fr;gap:6px}.normalBox{margin-top:16px}.meta{display:grid;grid-template-columns:auto 1fr;gap:5px 12px;margin:16px 0}.meta span{color:var(--muted)}.sources{font-size:11px;border-top:1px solid var(--line);margin-top:15px;padding-top:12px}.source{margin:5px 0;color:var(--muted)}.saveState{min-height:18px;color:var(--blue);margin-top:8px}.empty{color:var(--muted);padding:30px}.context{display:flex;gap:8px;align-items:flex-start;margin-top:14px}.export{background:#30332b;border:1px solid var(--line);border-radius:4px;padding:8px 12px;cursor:pointer}@media(max-width:900px){body{height:auto;overflow:auto}.app{height:auto;display:block}.filters,.gridPane,.detail{overflow:visible}.detail{border-left:0;border-top:1px solid var(--line)}}
summary{cursor:pointer;font-weight:bold}summary:focus-visible{outline:2px solid var(--accent)}
.filters{container-type:inline-size;min-width:0}.app{grid-template-columns:clamp(220px,19vw,290px) minmax(350px,1fr) 430px;grid-template-rows:minmax(0,1fr)}
#worldHeightSidebar{display:none;font-size:12px;font-size:clamp(11px,5.6cqi,14px)}
#worldHeightSidebar button{width:100%;min-width:0;max-width:100%;white-space:normal;padding:4px;font-size:inherit}
#heightViewControls{min-width:0;overflow-wrap:normal}#heightViewControls summary{font-size:inherit}
#heightViewControls .height-view-options{padding-top:8px;min-width:0}
#heightViewControls label{display:grid;grid-template-columns:auto minmax(0,1fr);gap:6px;align-items:center;min-width:0}
#heightViewControls label span{min-width:0}#heightViewControls input[type=checkbox]{margin:0;flex-shrink:0}
#heightViewControls label.height-opacity{grid-template-columns:auto minmax(0,1fr)}
#heightViewControls input[type=range]{width:100%;min-width:0;margin:0}
#heightViewControls .height-reference-controls{display:grid;gap:8px;padding-top:8px;min-width:0}
#heightViewControls .height-reference-controls label{grid-template-columns:minmax(0,1fr) minmax(48px,.65fr)}
#heightViewControls input[type=number]{width:100%;min-width:0;font-size:inherit}
#heightAlgorithm{width:100%;min-width:0;max-width:100%;font-size:inherit}
.tile-layer-previews{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px;margin:12px 0}.tile-layer-previews figure{margin:0;min-width:0}.tile-layer-previews figcaption{font-weight:bold;margin-bottom:4px}.tile-layer-previews canvas{display:block;width:100%;max-width:192px;aspect-ratio:1;image-rendering:pixelated;border:1px solid var(--line)}.tile-layer-previews .hint{font-size:11px;overflow-wrap:anywhere}
.app.room-workspace .detail{overflow-wrap:anywhere;min-width:0}
@media(min-width:901px){.app.room-workspace{grid-template-columns:clamp(160px,18vw,250px) minmax(0,1fr) min(430px,42vw)}}
#roomPixelEditor h3{margin-top:0}#roomPixelEditor input,#roomPixelEditor select{max-width:100%}
.room-pixel-views figure{padding:5px;border:2px solid var(--line);border-radius:4px}
.room-pixel-views figure[data-active]{border-color:var(--blue);background:#273338}
.room-pixel-views figcaption{display:flex;flex-wrap:wrap;gap:2px 6px;justify-content:space-between}
.room-pixel-views figure>.hint{height:3.2em;line-height:1.05;display:-webkit-box;-webkit-line-clamp:3;-webkit-box-orient:vertical;overflow:hidden}
.room-pixel-views canvas{border:0;max-width:none;touch-action:none;cursor:crosshair}
.room-pixel-views canvas:focus-visible{outline:2px dashed white;outline-offset:-2px}
.room-pixel-surface{position:relative}.room-pixel-outline{position:absolute;width:12.5%;height:12.5%;border:2px solid #ffe56b;box-shadow:inset 0 0 0 1px #111;pointer-events:none}
.room-pixel-height-labels{position:absolute;inset:0;display:grid;grid-template:repeat(8,minmax(0,1fr))/repeat(8,minmax(0,1fr));container-type:inline-size;pointer-events:none}
.room-pixel-height-labels span{display:grid;place-items:center;overflow:hidden;color:white;text-shadow:0 1px 1px #000,0 -1px 1px #000,1px 0 1px #000,-1px 0 1px #000;font:600 min(12px,3.15cqi)/1 ui-monospace,monospace;letter-spacing:-.015em}
.room-pixel-height-labels span:is([data-digits="1"],[data-digits="2"],[data-digits="3"]){font-size:min(12px,5.5cqi)}
.room-pixel-height-labels span:is([data-digits="4"],[data-digits="5"]){font-size:min(12px,3.8cqi)}
.room-pixel-settings{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}
#roomPixelEditor[data-batch-only]>:not(#roomPixelToolbar),
#roomPixelEditor[data-batch-only] #roomPixelToolbar>:not(:is(#roomPixelBatchScope,#roomPixelHistory,#roomPixelSaveRow,#roomPixelStatus)),
#roomPixelEditor[data-batch-only] :is(#roomPixelRefresh,#roomPixelCopy){display:none}
#roomPixelToolbar{margin-bottom:16px;padding-bottom:10px;border-bottom:1px solid var(--line)}
.tile-details{margin-top:14px;border-top:1px solid var(--line);padding-top:10px}
.profile-actions{display:flex;gap:8px;white-space:nowrap}
#reviewPanel{margin-bottom:16px}#reviewStatus{overflow-wrap:anywhere}
#reviewDialog{width:min(500px,90vw);background:var(--panel);color:var(--ink);border:1px solid var(--line);border-radius:6px;padding:20px}
#reviewDialog::backdrop{background:#0009}#reviewDialog h2{margin-top:0}#reviewError{color:var(--bad);overflow-wrap:anywhere}
.tile.primary{box-shadow:inset 0 0 0 1px var(--accent)}
</style></head><body><header><div><h1>Map and Room Tile Editor</h1><div class="sub" id="subtitle">Loading canonical background artwork...</div><div class="sub" id="profileLine" aria-live="polite"></div></div><div class="profile-actions"><button class="export" id="openProfile">Open Profile…</button><button class="export" id="export">Export JSON</button></div></header><div class="app">
<aside class="filters">
<section id="reviewPanel"><button type="button" class="action" id="flagForReview" disabled>Flag for review</button><p class="hint" id="reviewSelection"></p><button type="button" class="action" id="clearReviewFlags" disabled>Clear all review flags</button><div class="status" id="reviewStatus" role="status"></div></section>
<details id="tileFilterControls"><summary>Tile filters &amp; search</summary><div style="padding-top:12px"><div class="field"><label class="cap" for="search">Find tile</label><input id="search" type="search" placeholder="hash, role, note"></div><div class="field"><label class="cap" for="roleFilter">Role</label><select id="roleFilter"><option value="">All roles</option><option>unknown</option><option>floor</option><option>wall</option><option>wall_corner</option><option>stair_top</option><option>stair_bottom</option><option>other</option></select></div><div class="field"><label class="cap" for="packFilter">Graphics pack</label><select id="packFilter"><option value="">All packs</option></select></div><div class="checks"><label><input id="reviewed" type="checkbox"> Reviewed only</label><label><input id="reused" type="checkbox"> Reused artwork</label><label><input id="contextOnly" type="checkbox"> Context-dependent</label><label><input id="showLow" type="checkbox"> Show low/grayscale variants</label></div><div class="stats" id="stats"></div><p class="hint">Low and high variants are exact-source aliases created by the game's two 3bpp conversion paths. They share semantics; low variants are hidden by default. Artwork uses a diagnostic palette, not in-game CGRAM colors.</p></div></details><div id="worldHeightSidebar" style="margin-top:16px"></div></aside>
<main class="gridPane"><div class="tileGrid" id="grid"></div></main><section class="detail"><div id="roomPixelHost" hidden></div><div id="detail"><div class="empty">Select a tile to annotate it.</div></div></section></div>
<dialog id="reviewDialog" aria-labelledby="reviewTitle"><form id="reviewForm">
<h2 id="reviewTitle">Flag for review</h2><p id="reviewSummary" class="hint"></p>
<label class="cap" for="reviewMessage">Describe the issue</label>
<textarea id="reviewMessage" required maxlength="4000" rows="5" autofocus></textarea>
<p id="reviewError" role="alert"></p><button type="submit" id="saveReview">Save flag</button>
<button type="button" id="cancelReview">Cancel</button></form></dialog>
<script>
const roles=['unknown','floor','wall','wall_corner','stair_top','stair_bottom','obstacle','other','door','doorway','particle','out-of-bounds'];const labels={unknown:'Unknown',floor:'Floor',wall:'Wall',wall_corner:'Wall corner',stair_top:'Stair top (high)',stair_bottom:'Stair bottom (low)',obstacle:'Obstacle',other:'Other / non-geometry',door:'Door (leaf)',doorway:'Doorway',particle:'Particle','out-of-bounds':'Out of bounds (crest plateau)'};const palette=['#10110f','#36382f','#555747','#74765f','#939579','#b2b894','#d2d7ad','#f0ebcb','#3e5355','#55777a','#6f9da0','#92c5c6','#5d4936','#85633e','#b68b4f','#e1bd70'];let meta,tiles=[],selected=null,detailData=null,saveTimer=null,pendingId=null,pageSize=1000;const roomChoice=new Map(),byId=new Map();const grid=document.getElementById('grid'),detail=document.getElementById('detail');
const obstacleFilter=document.createElement('option');obstacleFilter.value='obstacle';obstacleFilter.textContent=labels.obstacle;document.getElementById('roleFilter').add(obstacleFilter);
const doorFilter=document.createElement('option');doorFilter.value='door';doorFilter.textContent=labels.door;document.getElementById('roleFilter').add(doorFilter);
const doorwayFilter=document.createElement('option');doorwayFilter.value='doorway';doorwayFilter.textContent=labels.doorway;document.getElementById('roleFilter').add(doorwayFilter);
const particleFilter=document.createElement('option');particleFilter.value='particle';particleFilter.textContent=labels.particle;document.getElementById('roleFilter').add(particleFilter);
const plateauFilter=document.createElement('option');plateauFilter.value='out-of-bounds';plateauFilter.textContent=labels['out-of-bounds'];plateauFilter.title='Explicit unreachable flat sheet at the last proved wall crest sample; no +1 or +8. Missing channels use semantic plane/+Z; authored relief is preserved, nonflat or conflicting regions stay unresolved.';document.getElementById('roleFilter').add(plateauFilter);
function draw(canvas,indices){canvas.width=8;canvas.height=8;let c=canvas.getContext('2d'),im=c.createImageData(8,8);for(let i=0;i<64;i++){let color=palette[indices[i]%palette.length],n=parseInt(color.slice(1),16);im.data[i*4]=n>>16;im.data[i*4+1]=(n>>8)&255;im.data[i*4+2]=n&255;im.data[i*4+3]=255}c.putImageData(im,0,0)}
function roleOf(t){return t.annotation?.role||'unknown'}function filtered(){let q=document.getElementById('search').value.trim().toLowerCase(),r=document.getElementById('roleFilter').value,p=document.getElementById('packFilter').value;return tiles.filter(t=>{let a=t.annotation||{};if(t.low_variant&&!document.getElementById('showLow').checked)return false;if(r&&roleOf(t)!==r)return false;if(p&&!t.packs.includes(Number(p)))return false;if(document.getElementById('reviewed').checked&&!t.annotation)return false;if(document.getElementById('reused').checked&&t.source_count<2&&t.family_count<2)return false;if(document.getElementById('contextOnly').checked&&!a.context_dependent)return false;return !q||[t.content_id,...t.aliases,a.role,a.corner_type,a.note,(a.normals||[]).join(' ')].join(' ').toLowerCase().includes(q)})}
const gridReviewSelection=new Set();
function pickGridTile(id,event){
    if(event.metaKey||event.ctrlKey){
        if(gridReviewSelection.has(id)){gridReviewSelection.delete(id);return showGridSelection();}
        gridReviewSelection.add(id);
        return select(id,null,true);
    }
    return select(id);
}
function clearTileDetail(message='Select a tile to annotate it.'){
    ++selectionRequest; selected=null; detailData=null; detail.textContent=message;
}
function showGridSelection(){
    const id=gridReviewSelection.has(selected)?selected:[...gridReviewSelection].at(-1);
    if(id)return select(id,null,true);
    clearTileDetail();renderGrid();
}
function renderGrid(){window.updateReviewSelection?.();let list=filtered(),shown=list.slice(0,pageSize);document.getElementById('stats').textContent=`${shown.length} shown · ${list.length} match · ${tiles.length} runtime identities`;grid.replaceChildren();let f=document.createDocumentFragment();for(let t of shown){let b=document.createElement('button');let picked=gridReviewSelection.has(t.content_id);b.className='tile'+(picked?' selected':'')+(selected===t.content_id?' primary':'');b.setAttribute('aria-pressed',String(picked));b.onclick=e=>pickGridTile(t.content_id,e);let c=document.createElement('canvas');draw(c,t.indices);b.append(c);let badges=document.createElement('div');badges.className='badges';let pack=document.createElement('span');pack.className='badge';pack.textContent='P'+t.first_pack+':'+t.first_tile;badges.append(pack);if(t.low_variant){let x=document.createElement('span');x.className='badge';x.textContent='low alias';badges.append(x)}else if(t.aliases.length===1&&t.source_count>1){let x=document.createElement('span');x.className='badge';x.textContent=t.source_count+' src';badges.append(x)}if(t.family_count>1){let x=document.createElement('span');x.className='badge warn';x.textContent='shared';badges.append(x)}b.append(badges);let role=document.createElement('div');role.className='role';role.textContent=labels[roleOf(t)];b.append(role);let id=document.createElement('div');id.className='id';id.textContent=t.content_id;b.append(id);f.append(b)}grid.append(f);if(shown.length<list.length){let more=document.createElement('button');more.className='action';more.textContent=`Show next ${Math.min(1000,list.length-shown.length)} tiles`;more.onclick=()=>{pageSize+=1000;renderGrid()};grid.append(more)}}
let selectionRequest=0;
async function select(id,cell=null,keepGridGroup=false){
    const request=++selectionRequest;
    if(!cell&&!keepGridGroup){gridReviewSelection.clear();gridReviewSelection.add(id);}
    selected=id;history.replaceState(null,'','?tile='+encodeURIComponent(id));renderGrid();
    const notes=cell && currentRoomNotes();
    if(!notes){detailData=null;detail.innerHTML='<div class="empty">Loading...</div>';}
    try{
        const response=await fetch('/api/tile/'+encodeURIComponent(id)+(cell?'?'+new URLSearchParams(cell):''),{cache:'no-store'}),data=await response.json();
        if(request!==selectionRequest||selected!==id)return;
        if(!response.ok)throw Error(data.error);
        detailData=data;renderDetail();
    }catch(e){
        if(request!==selectionRequest||selected!==id)return;
        const message='Could not load tile: '+e.message;
        if(notes && notes===currentRoomNotes()){
            detail.querySelector('.tile-detail-error')?.remove();
            const error=document.createElement('p');error.className='hint tile-detail-error';error.setAttribute('role','status');
            error.textContent=message;detail.prepend(error);
        }else{detailData=null;detail.textContent=message;}
    }
}
function renderDetail(){let t=byId.get(selected);const notes=currentRoomNotes();if(notes){for(const node of [...detail.childNodes])if(node!==notes)node.remove();}else detail.replaceChildren();renderSharedMetadata(detail);renderRoomContext();let canvas=document.createElement('canvas');canvas.className='big';draw(canvas,t.indices);detail.append(canvas);let title=document.createElement('div');title.textContent=selected;title.style.overflowWrap='anywhere';detail.append(title);let metaBox=document.createElement('div');metaBox.className='meta';for(let [k,v] of [['Bit depth',t.bit_depth],['ROM sources',t.source_count],['Background packs',t.pack_count],['Source families',t.family_count],['Overworld placements',t.placement_count]]){let s=document.createElement('span');s.textContent=k;let b=document.createElement('b');b.textContent=v;metaBox.append(s,b)}detail.append(metaBox);let src=document.createElement('div');src.className='sources';src.innerHTML='<label class="cap">ROM provenance</label>';for(let s of detailData.sources){let d=document.createElement('div');d.className='source';d.textContent=`${s.source_kind} pack ${s.pack_index??'-'} tile ${s.tile_index} ${s.conversion} @ $${s.snes_address.toString(16)}`;src.append(d)}if(detailData.usages_truncated){let d=document.createElement('div');d.className='source';d.textContent=`Showing 200 of ${detailData.usage_count} overworld placements.`;src.append(d)}detail.append(src)}
function renderRoomContext(){let box=document.createElement('div');box.className='roomContext';let cap=document.createElement('label');cap.className='cap';cap.textContent='Dungeon room context';box.append(cap);if(!detailData.rooms.length){let p=document.createElement('div');p.className='hint';let activeAlt=detailData.alternatives.find(a=>a.dungeon_rooms||a.loaded_rooms||a.overworld_placements);if(detailData.loaded_rooms.length)p.textContent=`Loaded in ${detailData.loaded_rooms.length} indexed dungeon graphics context${detailData.loaded_rooms.length===1?'':'s'}, but no default-state BG1/BG2 tilemap references it. It may be event or replacement art revealed by another room state.`;else if(detailData.usage_count)p.textContent=`No indexed dungeon preview. This tile is used ${detailData.usage_count} times in the overworld base tilemap, so it is not unused art.`;else if(activeAlt)p.textContent=`No placement for this palette-half conversion. The same ROM pack/tile slot has an active ${activeAlt.conversion} conversion (${activeAlt.dungeon_rooms} dungeon rooms, ${activeAlt.loaded_rooms} loaded contexts, ${activeAlt.overworld_placements} overworld placements).`;else p.textContent='No indexed dungeon or overworld-base placement was found. It may be unused decoded art, used only in an unsampled state, or referenced by another map system.';box.append(p);detail.append(box);return}let chosen=roomChoice.get(selected);if(!detailData.rooms.some(r=>r.room_id===chosen))chosen=detailData.rooms[0].room_id;roomChoice.set(selected,chosen);let select=document.createElement('select');for(let r of detailData.rooms){let o=document.createElement('option');o.value=r.room_id;o.selected=r.room_id===chosen;o.textContent=`Room 0x${r.room_id.toString(16).padStart(3,'0')} · ${r.placement_count} placements · BG1 ${r.bg1_count} / BG2 ${r.bg2_count}`;select.append(o)}select.onchange=()=>{roomChoice.set(selected,Number(select.value));renderDetail()};box.append(select);let canvas=document.createElement('canvas');canvas.width=512;canvas.height=512;box.append(canvas);let legend=document.createElement('div');legend.className='roomLegend';legend.innerHTML='<span><i style="background:#35e6ff"></i>BG1</span><span><i style="background:#ffd23f"></i>BG2</span>';box.append(legend);let note=document.createElement('div');note.className='hint';note.textContent='Exact 8x8 tilemap placements in the renderer’s default room state. Room 0x01b is placed last because its stairs are initially obscured.';box.append(note);detail.append(box);loadRoom(canvas,chosen)}
async function loadRoom(canvas,room){let id=selected,response=await fetch(`/api/room/${room}/${encodeURIComponent(id)}`),data=await response.json();if(id!==selected)return;let image=new Image();image.onload=()=>{let c=canvas.getContext('2d');c.drawImage(image,0,0,512,512);c.lineWidth=2;for(let cell of data.cells){c.fillStyle=cell.layer?'rgba(255,210,63,.36)':'rgba(53,230,255,.36)';c.strokeStyle=cell.layer?'#ffd23f':'#35e6ff';c.fillRect(cell.x*8,cell.y*8,8,8);c.strokeRect(cell.x*8+1,cell.y*8+1,6,6)}};image.src=`/room-image/${room.toString(16).padStart(3,'0')}.png`}
let saving=false,openingProfile=false;
setInterval(async()=>{
    const defer=()=>openingProfile||pendingId||saving||document.getElementById('reviewDialog').open||
        window.roomTileEditor?.deferProfileReload||window.roomTileEditor?.pixelDraftsPending||document.activeElement?.tagName==='TEXTAREA';
    if(!meta||defer())return;
    const requested=meta.revision, mirrorEpoch=metadataMirrorEpoch;
    try{
        const r=await fetch('/api/revision'),v=await r.json();
        if(!defer()&&r.ok&&meta.revision===requested){
            if(v.revision!==requested)location.reload();
            else if(metadataMirrorEpoch===mirrorEpoch)updateMetadataMirrorWarning(v);
        }
    }catch(e){}
},2000);
const openProfileButton=document.getElementById('openProfile');
openProfileButton.onclick=async()=>{
    const line=document.getElementById('profileLine'),app=document.querySelector('.app');
    const previous=line.textContent,previousTitle=line.title,previousColor=line.style.color;
    const message=(text,color)=>{line.textContent=line.title=text;line.style.color=color;};
    openingProfile=openProfileButton.disabled=app.inert=true;
    try{
        if(window.roomTileEditor?.pixelDraftsPending)throw Error('Save or reset the retained Rooms pixel drafts before opening another profile.');
        if(window.experimentalHeightUI){await window.experimentalHeightUI.prepareProfileSwitch();}
        else{
            if(saving)throw Error('Wait for the current save to finish, then try again.');
            await flushSharedMetadata();
        }
        message('Choose a profile TOML in the macOS file chooser…','var(--accent)');
        const response=await fetch('/api/profile/open',{method:'POST'}),result=await response.json();
        if(!response.ok)throw Error(result.error);
        if(!result.cancelled){location.reload();return;}
        line.textContent=previous;line.title=previousTitle;line.style.color=previousColor;
    }catch(error){message('Profile not opened: '+error.message,'var(--bad)');}
    finally{openingProfile=openProfileButton.disabled=app.inert=false;}
};
for(let id of ['search','roleFilter','packFilter','reviewed','reused','contextOnly','showLow'])document.getElementById(id).addEventListener(id==='search'?'input':'change',()=>{pageSize=1000;renderGrid()});document.getElementById('export').onclick=()=>location.href='/api/export';
const catalogReady = fetch('/api/catalog').then(r=>r.json()).then(data=>{meta=data;tiles=data.tiles;for(let t of tiles)byId.set(t.content_id,t);let packs=[...new Set(tiles.flatMap(t=>t.packs))].sort((a,b)=>a-b),packSelect=document.getElementById('packFilter');for(let pack of packs){let option=document.createElement('option');option.value=pack;option.textContent='Pack '+pack;packSelect.append(option)}document.getElementById('subtitle').textContent=`${tiles.length} unique background tiles · ROM ${data.rom_sha256.slice(0,12)}… · sidecar ${data.annotation_path}`;let pl=document.getElementById('profileLine');if(data.profile_path){pl.textContent=`Editing profile: ${data.profile_path} (${data.profile_status})`;pl.style.color='var(--accent)'}else{pl.textContent=`No profile: ${data.profile_status}`;pl.style.color='var(--bad)'}pl.title=pl.textContent;renderGrid();let wanted=new URLSearchParams(location.search).get('tile');if(wanted&&byId.has(wanted)){gridReviewSelection.add(wanted);if(!(typeof worldActive!=='undefined'&&worldActive)&&!window.roomTileEditor?.active)showGridSelection()}}).catch(e=>{document.getElementById('subtitle').textContent='Could not load atlas: '+e});
 </script></body></html>'''


PREVIEW_FIELDS = ('height', 'normal_xyz', 'occlusion', 'emission_intensity', 'emission_rgba', 'emission_color_mask')


def tile_preview_layers(profile, content_id, cell=None):
    asset = next((row for row in profile.get('assets', []) if row['tile_hash'] == content_id), {})
    fields = {k: asset[k] for k in PREVIEW_FIELDS if k in asset}
    contexts = {row['name']: row for row in profile.get('tile_contexts', []) if row['tile_hash'] == content_id}
    name = None
    variant = None
    if cell is not None:
        if len(contexts) == 1:
            name = next(iter(contexts))
        elif contexts:
            area = cell['room'] if 'room' in cell else 320 if cell['world'] == 'light' else 321
            background = cell.get('background', 1)
            name = next((b['context'] for b in profile.get('context_bindings', [])
                         if (b['area'], b['background'], b['x'], b['y'], b['tile_hash']) ==
                          (area, background, cell['x'], cell['y'], content_id) and b['context'] in contexts), None)
        if name is not None:
            # A context replaces both geometry channels, even if one is absent.
            for k in ('height', 'normal_xyz'):
                fields.pop(k, None)
                if k in contexts[name]:
                    fields[k] = contexts[name][k]
        elif asset.get('geometry_by_flip'):
            flip = ('normal', 'horz', 'vert', 'both')[int(cell['flip_x']) + 2*int(cell['flip_y'])]
            for k in ('height', 'normal_xyz'):
                key = f'flip_{flip}_{k}'
                if key in asset:
                    fields[k] = asset[key]
                    variant = flip
    return dict(content_id=content_id, fields=fields, context=name, flip_variant=variant,
                contexts={n: {k: row[k] for k in ('height', 'normal_xyz') if k in row}
                          for n, row in contexts.items()})


def make_handler(catalog: TileCatalog, store: AnnotationStore,
                 room_index: RoomOccurrenceIndex, room_images: Path, world_cache=None, height_weights=None,
                 room_workspace=None):
    from alttp_tile_height_weights import HeightWeightStore, WeightConflict
    height_weights = height_weights or HeightWeightStore(store, catalog)
    from alttp_tile_height_offsets import HeightOffsetStore, OffsetConflict
    from alttp_calculated_heights import CalculatedHeightStore, CalculatedHeightConflict
    from alttp_tile_review_flags import append_review_flag, clear_review_flags, ReviewProfileConflict
    height_offsets = HeightOffsetStore(store)
    calculated_heights = CalculatedHeightStore(store, height_weights)
    from alttp_pixel_inspector import MAX_PIXEL_BODY, RoomPixels
    room_pixels = RoomPixels(room_workspace) if room_workspace is not None else None
    write_lock = threading.Lock()
    chooser_lock = threading.Lock()
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, pattern: str, *args) -> None:
            print(f"{self.address_string()} - {pattern % args}")

        def json_response(self, value: object, status: HTTPStatus = HTTPStatus.OK,
                          attachment: bool = False) -> None:
            body = json.dumps(value, separators=(",", ":")).encode()
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(body)))
            if attachment:
                self.send_header("Content-Disposition",
                                 'attachment; filename="alttp-tile-semantics-v1.json"')
            self.end_headers()
            self.wfile.write(body)

        def error(self, status: HTTPStatus, message: str) -> None:
            self.json_response({"error": message}, status)

        def room_client_disconnected(self):
            # A page reload can tear down the long POST before its best-effort
            # beacon arrives. Detect EOF without consuming any request bytes.
            try:
                readable, _, _ = select.select([self.connection], [], [], 0)
                return bool(readable) and not self.connection.recv(1, socket.MSG_PEEK)
            except (ConnectionResetError, ConnectionAbortedError, BrokenPipeError):
                return True

        def do_GET(self) -> None:
            url = urllib.parse.urlsplit(self.path)
            path = url.path
            if path.startswith("/api/") and not re.fullmatch(r'/api/rooms/[0-9]+/preview', path):
                try:
                    store.refresh()
                except (OSError, ValueError, KeyError) as exc:
                    self.error(HTTPStatus.CONFLICT, str(exc))
                    return
            if path == "/":
                body = PAGE.replace('</body>', '<script src="/metadata.js"></script><script src="/tile-layers.js"></script><script src="/world.js"></script><script src="/room-normal-picker.js"></script><script src="/room-pixels.js"></script><script src="/rooms.js"></script><script src="/review-flags.js"></script></body>').encode()
                self.send_response(HTTPStatus.OK)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Cache-Control", "no-store")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            elif path in ("/metadata.js", "/world.js", "/rooms.js", "/room-pixels.js", "/room-normal-picker.js", "/height-worker.js", "/height-ui.js", "/tile-layers.js", "/review-flags.js"):
                filename = {'/world.js': 'alttp_tile_semantic_world.js',
                            '/height-worker.js': 'alttp_tile_height_worker.js',
                             '/height-ui.js': 'alttp_tile_height_ui.js',
                              '/tile-layers.js': 'alttp_tile_layer_previews.js',
                               '/review-flags.js': 'alttp_tile_review_flags.js',
                               '/metadata.js': 'alttp_tile_semantic_metadata.js',
                               '/room-pixels.js': 'alttp_pixel_inspector.js',
                               '/room-normal-picker.js': 'alttp_normal_picker.js',
                               '/rooms.js': 'alttp_tile_semantic_rooms.js'}[path]
                body = Path(__file__).with_name(filename).read_bytes()
                self.send_response(HTTPStatus.OK)
                self.send_header('Content-Type', 'text/javascript; charset=utf-8')
                self.send_header('Cache-Control', 'no-store')
                self.send_header('Content-Length', str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            elif path in ('/api/room-pixels', '/api/room-pixel-overlay'):
                status = HTTPStatus.OK
                try:
                    if room_pixels is None:
                        raise ValueError('Room workspace unavailable')
                    query = urllib.parse.parse_qs(url.query, strict_parsing=True)
                    if any(len(v) != 1 for v in query.values()):
                        raise ValueError('Ambiguous placement coordinates')
                    if path == '/api/room-pixel-overlay':
                        if set(query) != {'room','layer','snapshot_key','revision'}:
                            raise ValueError('Expected room, layer, snapshot_key and revision')
                        payload = room_pixels.overlay(int(query['room'][0]), query['layer'][0],query['snapshot_key'][0],query['revision'][0])
                    else:
                        layer = query.pop('layer', ['height'])[0]
                        at = {k: int(v[0]) if k in ('room','background','x','y','word') else v[0] for k,v in query.items()}
                        payload = room_pixels.read(at, layer)
                except OffsetConflict as exc:
                    payload, status = {'error': str(exc)}, HTTPStatus.CONFLICT
                except (ValueError, OSError, KeyError, TypeError, RuntimeError, subprocess.TimeoutExpired) as exc:
                    payload, status = {'error': str(exc)}, HTTPStatus.BAD_REQUEST
                try:
                    self.json_response(payload, status)
                except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
                    pass
            elif path == '/api/rooms' or path.startswith('/api/rooms/'):
                status = HTTPStatus.OK
                try:
                    if room_workspace is None:
                        raise ValueError('Room workspace unavailable; restart the Map and Room Tile Editor server')
                    if path == '/api/rooms':
                        payload = room_workspace.catalog()
                    elif match := re.fullmatch(r'/api/rooms/([0-9]+)/preview', path):
                        payload = room_workspace.preview(int(match[1]))
                    else:
                        room = int(path.removeprefix('/api/rooms/'))
                        payload = room_workspace.calculate(room)
                except (ValueError, OSError, KeyError, RuntimeError, subprocess.TimeoutExpired) as exc:
                    payload, status = {'error': str(exc)}, HTTPStatus.BAD_REQUEST
                try:
                    self.json_response(payload, status)
                except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
                    pass  # A fast room change can abort the preview fetch mid-response.
            elif path == '/api/calculated-heights':
                try:
                    self.json_response(calculated_heights.config())
                except (OSError, ValueError, KeyError) as exc:
                    self.error(HTTPStatus.CONFLICT, str(exc))
            elif path == '/api/height-offsets':
                try:
                    self.json_response(height_offsets.config())
                except (OSError, ValueError, KeyError) as exc:
                    self.error(HTTPStatus.CONFLICT, str(exc))
            elif path == '/api/weights':
                try:
                    self.json_response(height_weights.config())
                except (OSError, ValueError, KeyError) as exc:
                    self.error(HTTPStatus.CONFLICT, str(exc))
            elif path == '/api/world':
                if world_cache is None:
                    self.error(HTTPStatus.NOT_FOUND, 'world cache unavailable')
                else:
                    self.json_response(world_cache.manifest)
            elif path == '/api/world/cell':
                try:
                    if world_cache is None:
                        raise ValueError('world cache unavailable')
                    query = urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query)
                    cell = world_cache.cell(query['world'][0], int(query['x'][0]), int(query['y'][0]))
                    cell['annotation'] = catalog.annotation(cell['content_id'], store.tiles)
                    self.json_response(cell)
                except (ValueError, KeyError) as exc:
                    self.error(HTTPStatus.BAD_REQUEST, str(exc))
            elif path.startswith('/world/'):
                name = path[len('/world/'):]
                if world_cache is None or name not in {'light.png', 'dark.png', 'light.bin', 'dark.bin'}:
                    self.error(HTTPStatus.NOT_FOUND, 'unknown world asset')
                    return
                body = (world_cache.path / name).read_bytes()
                self.send_response(HTTPStatus.OK)
                self.send_header('Content-Type', 'image/png' if name.endswith('.png') else 'application/octet-stream')
                self.send_header('Content-Length', str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            elif path == "/api/status":
                self.json_response({"tool": "alttp-tile-semantics", "name": "Map and Room Tile Editor",
                                    "protocol_version": 3, "rom_sha256": catalog.rom_sha256})
            elif path == "/api/catalog":
                with store.lock:
                    data = {"format": FORMAT, "rom_sha256": catalog.rom_sha256,
                            "revision": store.revision(), "annotation_path": str(store.path),
                            "profile_path": str(store.profile_path) if store.profile_path else None,
                            "profile_status": store.profile_status, "sidecar_warning": store.sidecar_warning,
                            "tiles": catalog.tiles(store.tiles)}
                self.json_response(data)
            elif path == "/api/revision":
                with store.lock:
                    payload = {'revision': store.revision(), 'sidecar_warning': store.sidecar_warning}
                self.json_response(payload)
            elif path == "/api/export":
                self.json_response(store.document(), attachment=True)
            elif path.startswith("/api/tile/"):
                content_id = urllib.parse.unquote(path[len("/api/tile/"):])
                cell = None
                if url.query:
                    try:
                        query = urllib.parse.parse_qs(url.query)
                        if 'room' in query:
                            if room_workspace is None:
                                raise ValueError('Room workspace unavailable')
                            room = room_workspace.room_id(int(query['room'][0]))
                            bg, x, y = (int(query[k][0]) for k in ('background', 'x', 'y'))
                            if bg not in (0, 1) or not 0 <= x < 64 or not 0 <= y < 64:
                                raise ValueError('Invalid room placement coordinates')
                            with room_workspace.lock:
                                _, snapshot = room_workspace._snapshot(room)
                                placed = snapshot.cell(bg, x, y)
                            cell = dict(room=room, background=bg, x=x, y=y, content_id=placed.tile_hash,
                                        flip_x=placed.hflip, flip_y=placed.vflip)
                        else:
                            if world_cache is None:
                                raise ValueError('world cache unavailable')
                            cell = world_cache.cell(query['world'][0], int(query['x'][0]), int(query['y'][0]))
                        if cell['content_id'] not in catalog.semantic_group(content_id):
                            raise ValueError('Tile does not match the selected placement')
                    except (ValueError, KeyError) as exc:
                        self.error(HTTPStatus.BAD_REQUEST, str(exc))
                        return
                detail = catalog.detail(content_id)
                if detail is None:
                    self.error(HTTPStatus.NOT_FOUND, "unknown background tile")
                else:
                    aliases = catalog.semantic_group(content_id)
                    rooms: dict[int, dict] = {}
                    loaded_rooms: set[int] = set()
                    for alias in aliases:
                        for room in room_index.rooms(alias):
                            current = rooms.setdefault(room["room_id"], {
                                "room_id": room["room_id"], "placement_count": 0,
                                "bg1_count": 0, "bg2_count": 0, "content_ids": []})
                            current["placement_count"] += room["placement_count"]
                            current["bg1_count"] += room["bg1_count"]
                            current["bg2_count"] += room["bg2_count"]
                            current["content_ids"].append(alias)
                        loaded_rooms.update(room_index.loaded_rooms(alias))
                    detail["rooms"] = sorted(rooms.values(), key=lambda room: (
                        room["room_id"] == 27, -room["placement_count"], room["room_id"]))
                    detail["loaded_rooms"] = sorted(loaded_rooms)
                    detail["semantic_aliases"] = aliases
                    with store.lock:
                        key = cell['content_id'] if cell else content_id
                        profile = store._profile_document or {}
                        detail['layers'] = tile_preview_layers(profile, key, cell)
                        detail['layers']['aliases'] = sorted({a['tile_hash'] for a in profile.get('assets', [])
                            if a['tile_hash'] != key and a['tile_hash'] in aliases and any(k in a for k in PREVIEW_FIELDS)})
                    if cell:
                        exact = detail if key == content_id else catalog.detail(key)
                        if exact:
                            detail['layers']['indices'] = exact['indices']
                    for alternative in detail["alternatives"]:
                        alternative["dungeon_rooms"] = len(
                            room_index.rooms(alternative["content_id"]))
                        alternative["loaded_rooms"] = len(
                            room_index.loaded_rooms(alternative["content_id"]))
                    self.json_response(detail)
            elif path.startswith("/api/room/"):
                parts = path.split("/", 4)
                try:
                    room_id = int(parts[3])
                    content_id = urllib.parse.unquote(parts[4])
                except (ValueError, IndexError):
                    self.error(HTTPStatus.BAD_REQUEST, "invalid room occurrence request")
                    return
                if not 0 <= room_id < 320 or not catalog.contains(content_id):
                    self.error(HTTPStatus.NOT_FOUND, "unknown room or background tile")
                else:
                    cells = []
                    for alias in catalog.semantic_group(content_id):
                        cells.extend(room_index.cells(alias, room_id))
                    self.json_response({"room_id": room_id, "content_id": content_id,
                                        "cells": cells})
            elif path.startswith("/room-image/") and path.endswith(".png"):
                name = path[len("/room-image/"):]
                if (len(name) != 7 or not name[:3].isalnum() or name[3:] != ".png"):
                    self.error(HTTPStatus.NOT_FOUND, "unknown room image")
                    return
                image = room_images / f"room-{name}"
                if not image.is_file():
                    self.error(HTTPStatus.NOT_FOUND, "room image is unavailable")
                    return
                body = image.read_bytes()
                self.send_response(HTTPStatus.OK)
                self.send_header("Content-Type", "image/png")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            else:
                self.error(HTTPStatus.NOT_FOUND, "not found")

        def do_POST(self) -> None:
            height_path = '/api/room-height-jobs'
            height_job = re.fullmatch(height_path + r'/([A-Za-z0-9_-]{32})/(run|cancel)', self.path)
            if (not height_job and self.path not in
                    ('/api/profile/open', '/api/review-flags', '/api/review-flags/clear', '/api/room-pixels/attest', height_path)):
                self.error(HTTPStatus.NOT_FOUND, 'not found')
                return
            # Only the local editor page may start/cancel jobs, open the chooser or edit flags.
            hosts = {f'{name}:{self.server.server_port}' for name in ('127.0.0.1', 'localhost')}
            host = self.headers.get('Host')
            if host not in hosts or self.headers.get('Origin') != f'http://{host}':
                self.error(HTTPStatus.FORBIDDEN, 'Use this action from the local editor page')
                return
            if self.path == '/api/room-pixels/attest':
                try:
                    if room_pixels is None:
                        raise ValueError('Room workspace unavailable')
                    length = int(self.headers.get('Content-Length', '0'))
                    if not 0 < length <= MAX_PIXEL_BODY:
                        raise ValueError('Invalid room pixel attestation request body size')
                    self.json_response(room_pixels.attest_batch(json.loads(self.rfile.read(length)), self.headers.get('If-Match')))
                except OffsetConflict as exc:
                    self.error(HTTPStatus.CONFLICT, str(exc))
                except (ValueError, OSError, KeyError, TypeError, subprocess.TimeoutExpired) as exc:
                    self.error(HTTPStatus.BAD_REQUEST, str(exc))
                return
            if height_job or self.path == height_path:
                if room_workspace is None:
                    self.error(HTTPStatus.NOT_FOUND, 'Room workspace unavailable')
                    return
                # No profile refresh/write lock here: cancellation must work even
                # when a calculation or authoring validation holds those locks.
                from alttp_tile_semantic_rooms import RoomCalculationCancelled
                status = HTTPStatus.OK
                try:
                    if not height_job:
                        length = int(self.headers.get('Content-Length', '0'))
                        if not 0 < length <= 512:
                            raise ValueError('Invalid room height job request body size')
                        value = json.loads(self.rfile.read(length))
                        if not isinstance(value, dict) or set(value) != {'room', 'revision', 'snapshot_key'}:
                            raise ValueError('Expected room, profile revision and artwork snapshot key')
                        payload = {'token': room_workspace.reserve_heights(**value)}
                        status = HTTPStatus.CREATED
                    elif height_job[2] == 'cancel':
                        room_workspace.cancel_heights(height_job[1])
                        payload = {'cancelled': True}
                    else:
                        payload = room_workspace.run_heights(height_job[1], self.room_client_disconnected)
                except OffsetConflict as exc:
                    payload, status = {'error': str(exc), 'code': 'stale_room_inputs'}, HTTPStatus.CONFLICT
                except RoomCalculationCancelled as exc:
                    payload, status = {'error': str(exc)}, HTTPStatus.CONFLICT
                except (ValueError, OSError, KeyError, RuntimeError, subprocess.TimeoutExpired) as exc:
                    payload, status = {'error': str(exc)}, HTTPStatus.BAD_REQUEST
                try:
                    if not self.room_client_disconnected():
                        self.json_response(payload, status)
                except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
                    pass  # Client left; the request's job has already been released.
                return
            if self.path.startswith('/api/review-flags'):
                try:
                    length = int(self.headers.get('Content-Length', '0'))
                    if not 0 < length <= MAX_OFFSET_BODY:
                        raise ValueError('Invalid review flag request body size')
                    value = json.loads(self.rfile.read(length))
                    with write_lock:
                        if self.path == '/api/review-flags/clear':
                            result = clear_review_flags(store, value)
                            response_status = HTTPStatus.OK
                        else:
                            result = append_review_flag(store, catalog, world_cache, value, room_workspace)
                            response_status = HTTPStatus.CREATED
                    self.json_response(result, response_status)
                except ReviewProfileConflict as exc:
                    self.error(HTTPStatus.CONFLICT, str(exc))
                except (ValueError, OSError, KeyError) as exc:
                    self.error(HTTPStatus.BAD_REQUEST, str(exc))
                return
            if not chooser_lock.acquire(blocking=False):
                self.error(HTTPStatus.CONFLICT, 'A profile chooser is already open')
                return
            try:
                with store.lock:
                    current = store.profile_path
                path = choose_profile(current)
                if path is None:
                    self.json_response({'cancelled': True})
                    return
                with write_lock:
                    revision = store.open_profile(path)
                    profile_path = str(store.profile_path)
                    print(f'Profile: {profile_path} ({store.profile_status})', flush=True)
                self.json_response({'profile_path': profile_path, 'revision': revision})
            except (ValueError, OSError, RuntimeError, KeyError, TypeError, AttributeError) as exc:
                self.error(HTTPStatus.BAD_REQUEST, str(exc))
            finally:
                chooser_lock.release()

        def do_PUT(self) -> None:
            # Keep the editing target stable for the lifetime of a write, including
            # writes to profile-bound sidecars.
            with write_lock:
                self._put()

        def _put(self) -> None:
            path = urllib.parse.urlsplit(self.path).path
            if path in ('/api/room-pixels', '/api/room-offsets', '/api/room-obstacle-groups', '/api/room-obstacle-groups/delete'):
                hosts = {f'{name}:{self.server.server_port}' for name in ('127.0.0.1', 'localhost')}
                host = self.headers.get('Host')
                if host not in hosts or self.headers.get('Origin') != f'http://{host}':
                    self.error(HTTPStatus.FORBIDDEN, 'Use this action from the local editor page')
                    return
                try:
                    if room_workspace is None:
                        raise ValueError('Room workspace unavailable; restart the editor server')
                    length = int(self.headers.get('Content-Length', '0'))
                    if not 0 < length <= (MAX_PIXEL_BODY if path == '/api/room-pixels' else MAX_OFFSET_BODY):
                        raise ValueError('Invalid room edit request body size')
                    action = {'/api/room-offsets': room_workspace.save,
                               '/api/room-pixels': room_pixels.save,
                              '/api/room-obstacle-groups': room_workspace.save_obstacle_group,
                              '/api/room-obstacle-groups/delete': room_workspace.delete_obstacle_group}[path]
                    self.json_response(action(json.loads(self.rfile.read(length)), self.headers.get('If-Match')))
                except OffsetConflict as exc:
                    self.error(HTTPStatus.CONFLICT, str(exc))
                except (ValueError, OSError, KeyError, TypeError, subprocess.TimeoutExpired) as exc:
                    self.error(HTTPStatus.BAD_REQUEST, str(exc))
                return
            if path == '/api/calculated-heights':
                try:
                    length = int(self.headers.get('Content-Length', '0'))
                    if not 0 < length <= MAX_OFFSET_BODY:
                        raise ValueError('invalid calculated height request body size')
                    value = json.loads(self.rfile.read(length))
                    self.json_response(calculated_heights.save(value, self.headers.get('If-Match')))
                except CalculatedHeightConflict as exc:
                    self.error(HTTPStatus.CONFLICT, str(exc))
                except (ValueError, OSError, KeyError, TypeError) as exc:
                    self.error(HTTPStatus.BAD_REQUEST, str(exc))
                return
            if path in ('/api/height-offsets', '/api/backdrop-floors'):
                try:
                    length = int(self.headers.get('Content-Length', '0'))
                    if not 0 < length <= MAX_OFFSET_BODY:
                        raise ValueError('invalid height-offset request body size (expected 1 byte to 16 MiB)')
                    value = json.loads(self.rfile.read(length))
                    if path == '/api/backdrop-floors':
                        result = height_offsets.save_values(value['world'], value['values'], self.headers.get('If-Match'), backdrop=True)
                    elif value.get('action') == 'remove-terrain-heights':
                        result = height_offsets.remove_terrain_heights(value['world'], value['locations'], self.headers.get('If-Match'))
                    elif 'action' in value:
                        raise ValueError('Unknown height-offset action; reload the editor.')
                    elif 'values' in value:
                        result = height_offsets.save_values(value['world'], value['values'], self.headers.get('If-Match'))
                    else:
                        locations = value['locations'] if 'locations' in value else [dict(x=value['x'], y=value['y'])]
                        result = height_offsets.save_group(value['world'], locations, value['offset'], self.headers.get('If-Match'))
                    self.json_response(result)
                except OffsetConflict as exc:
                    self.error(HTTPStatus.CONFLICT, str(exc))
                except (ValueError, OSError, KeyError) as exc:
                    self.error(HTTPStatus.BAD_REQUEST, str(exc))
                return
            if path.startswith('/api/weights/'):
                try:
                    length = int(self.headers.get('Content-Length', '0'))
                    if not 0 < length <= MAX_BODY:
                        raise ValueError('invalid request body size')
                    value = json.loads(self.rfile.read(length))
                    content_id = urllib.parse.unquote(path[len('/api/weights/'):])
                    self.json_response(height_weights.save(content_id, value['weight'], self.headers.get('If-Match')))
                except WeightConflict as exc:
                    self.error(HTTPStatus.CONFLICT, str(exc))
                except (ValueError, OSError, KeyError) as exc:
                    self.error(HTTPStatus.BAD_REQUEST, str(exc))
                return
            if path == '/api/annotations':
                try:
                    length = int(self.headers.get('Content-Length', '0'))
                    if not 0 < length <= MAX_OFFSET_BODY:
                        raise AtlasError('invalid annotation batch body size')
                    body = json.loads(self.rfile.read(length))
                    if 'edits' in body:
                        ids, edits = body['content_ids'], body['edits']
                        if (not isinstance(ids, list) or not 0 < len(ids) <= 512*512 or
                                not all(isinstance(key, str) for key in ids) or
                                not isinstance(edits, dict) or not edits):
                            raise AtlasError('Expected tile IDs and nonempty semantic edits')
                        with store.lock:
                            revision = store.refresh()
                            if self.headers.get('If-Match') != revision:
                                self.error(HTTPStatus.CONFLICT, 'Metadata changed elsewhere; retained edits have not been applied')
                                return
                            values = {}
                            for key in dict.fromkeys(ids):
                                if key in values:
                                    continue  # Already expanded this semantic group.
                                if key not in catalog.aliases:
                                    raise AtlasError('unknown background tile')
                                semantics = None
                                for alias in catalog.semantic_group(key):
                                    base = catalog.annotation(alias, store.tiles)
                                    # Only semantic values participate in alias fallback;
                                    # never promote an inherited pixel mask into new data.
                                    if base is not None and alias not in store.tiles:
                                        base = {k: v for k, v in base.items() if k != 'doorframe_mask'}
                                    annotation = patch_annotation(base, edits)
                                    # Masks are independently authored per runtime identity.
                                    comparable = {k: v for k, v in annotation.items() if k != 'doorframe_mask'}
                                    if semantics is not None and semantics != comparable:
                                        raise AtlasError(f'Conflicting metadata for artwork aliases of {key}; no edits saved')
                                    semantics = comparable
                                    values[alias] = annotation
                            # Distinct IDs can retain different normals/notes;
                            # only members of one alias group must agree.
                            annotations = store.save_batch(values, revision)
                            self.json_response({'annotations': annotations, 'revision': store.revision(),
                                                'sidecar_warning': store.sidecar_warning})
                        return
                    entries = body['entries']
                    if not isinstance(entries, list) or not 0 < len(entries) <= 512*512:
                        raise AtlasError('Expected nonempty annotation entries')
                    values = {}
                    for entry in entries:
                        content_id = entry['content_id']
                        if not catalog.contains(content_id):
                            raise AtlasError('unknown background tile')
                        annotation = validate_annotation(entry['annotation'])
                        for alias in catalog.semantic_group(content_id):
                            if alias in values and values[alias] != annotation:
                                raise AtlasError('Conflicting annotations for shared artwork aliases')
                            values[alias] = annotation
                    revision = store.refresh()
                    if self.headers.get('If-Match') != revision:
                        self.error(HTTPStatus.CONFLICT, 'Metadata changed elsewhere; refresh before saving')
                        return
                    annotations = store.save_batch(values, revision)
                    self.json_response({'annotations': annotations, 'revision': store.revision(),
                                        'sidecar_warning': store.sidecar_warning})
                except (ValueError, OSError, KeyError, TypeError) as exc:
                    self.error(HTTPStatus.BAD_REQUEST, str(exc))
                return
            if not path.startswith("/api/annotation/"):
                self.error(HTTPStatus.NOT_FOUND, "not found")
                return
            content_id = urllib.parse.unquote(path[len("/api/annotation/"):])
            if not catalog.contains(content_id):
                self.error(HTTPStatus.NOT_FOUND, "unknown background tile")
                return
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if length <= 0 or length > MAX_BODY:
                    raise AtlasError("invalid request body size")
                value = json.loads(self.rfile.read(length))
                revision = store.refresh()
                if self.headers.get("If-Match") != revision:
                    self.error(HTTPStatus.CONFLICT, "Metadata changed elsewhere; refresh before saving")
                    return
                aliases = catalog.semantic_group(content_id)
                annotation = store.save_group(aliases, value, revision)
                self.json_response({"annotation": annotation, "content_ids": aliases, "revision": store.revision(),
                                    'sidecar_warning': store.sidecar_warning})
            except (ValueError, OSError, KeyError) as exc:
                self.error(HTTPStatus.BAD_REQUEST, str(exc))

    return Handler


def choose_profile(current: Path | None) -> Path | None:
    if sys.platform != 'darwin':
        raise AtlasError('The Open Profile file chooser requires macOS')
    folder = current.resolve().parent if current else Path.cwd()
    # AppleScript's `choose file of type` can reject TOML based on its registered
    # system type. Filter the filename in AppKit instead, leaving folders navigable.
    script = '''ObjC.import('AppKit');
ObjC.registerSubclass({
    name: 'ALTTPProfilePickerDelegate',
    protocols: ['NSOpenSavePanelDelegate'],
    methods: {
        'panel:shouldEnableURL:': {
            types: ['BOOL', ['id', 'id']],
            implementation: function (panel, url) {
                const isDirectory = Ref();
                $.NSFileManager.defaultManager.fileExistsAtPathIsDirectory(url.path, isDirectory);
                return !!isDirectory[0] || ObjC.unwrap(url.pathExtension).toLowerCase() === 'toml';
            }
        }
    }
});
function run(argv) {
    const app = $.NSApplication.sharedApplication;
    app.setActivationPolicy($.NSApplicationActivationPolicyAccessory);
    const panel = $.NSOpenPanel.openPanel;
    const delegate = $.ALTTPProfilePickerDelegate.alloc.init;
    panel.delegate = delegate;
    panel.directoryURL = $.NSURL.fileURLWithPathIsDirectory(argv[0], true);
    panel.message = 'Open an ALTTP profile TOML';
    panel.canChooseDirectories = false;
    app.activateIgnoringOtherApps(true);
    const accepted = panel.runModal === $.NSModalResponseOK;
    panel.delegate = null;
    return accepted ? ObjC.unwrap(panel.URL.path) : '';
}'''
    result = subprocess.run(['/usr/bin/osascript', '-l', 'JavaScript', '-e', script, str(folder)],
                            capture_output=True, text=True)
    if result.returncode:
        raise AtlasError(result.stderr.strip() or 'Could not open the macOS file chooser')
    path = result.stdout.removesuffix('\n')
    return Path(path) if path else None


def open_in_browser(url: str, name: str) -> None:
    """Open url in a named browser; macOS app names go through `open -a`."""
    if sys.platform == "darwin":
        result = subprocess.run(["open", "-a", name, url], capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError(result.stderr.strip() or f"open -a exited with {result.returncode}")
        return
    webbrowser.get(name).open(url)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--atlas", type=Path, required=True)
    parser.add_argument("--annotations", type=Path,
                        default=Path("remaster/tools/ALttP/alttp-tile-semantics-v1.json"))
    parser.add_argument("--room-index", type=Path,
                        default=Path("build/remaster-geometry/tile-room-occurrences.sqlite"))
    parser.add_argument("--room-renderer", type=Path,
                        default=Path("build/remaster-geometry/room-preview-engine-v21/alttp-room-preview"),
                        help="linked ROM room renderer for the room catalogue and Rooms workspace")
    parser.add_argument('--room-cache', type=Path,
                        default=Path('build/remaster-geometry/map-room-editor'),
                        help='disposable ROM-default room and compiled runtime adapter cache')
    parser.add_argument('--room-solver', type=Path,
                        help='prebuilt alttp_room_editor adapter (otherwise compiled on first use)')
    parser.add_argument("--room-images", type=Path,
                        default=Path("build/remaster-geometry/room-gallery-room-local/images"))
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument('--rom', type=Path, default=Path('~/Downloads/Zelda_ALTTP.zip'),
                        help='ROM used to build the world cache (room renderer has its own matching ROM)')
    parser.add_argument('--world-cache', type=Path,
                        default=Path('build/remaster-geometry/tile-atlas-world'))
    parser.add_argument("--profile-marker", type=Path,
                        default=Path(__file__).resolve().parents[3] / "build/remaster-geometry/semantic-profile.json")
    parser.add_argument("--profile", type=Path,
                        help="profile TOML to edit; overrides the Snes9x-written --profile-marker")
    parser.add_argument('--height-weights', type=Path,
                        help='experimental weights sidecar (default: <profile>.height-weights.json)')
    parser.add_argument("--open", action="store_true", help="open the browser")
    parser.add_argument("--browser", metavar="NAME",
                        help='open the page in this browser once the server is ready, e.g. "Firefox" '
                             'or "Google Chrome" (macOS app name; implies --open)')
    args = parser.parse_args()
    if args.profile and not args.profile.is_file():
        parser.error(f"profile does not exist: {args.profile}")
    catalog = TileCatalog(args.atlas)
    store = AnnotationStore(args.annotations, catalog.rom_sha256, args.profile_marker, args.profile)
    try:
        store.refresh()
    except (OSError, ValueError, KeyError) as error:
        parser.error(str(error))
    room_images = args.room_images.resolve()
    room_index = RoomOccurrenceIndex(args.room_index, catalog.rom_sha256,
                                     args.room_renderer)
    from alttp_tile_semantic_world import WorldCache
    from alttp_tile_semantic_rooms import RoomWorkspace
    from alttp_tile_height_weights import HeightWeightStore
    try:
        world_cache = WorldCache(args.world_cache, catalog, args.rom)
    except (ValueError, OSError) as error:
        parser.error(str(error))
    room_workspace = RoomWorkspace(store, room_index, args.room_renderer, args.room_cache, args.room_solver)
    try:
        server = ThreadingHTTPServer(("127.0.0.1", args.port),
                                      make_handler(catalog, store, room_index, room_images, world_cache,
                                                   HeightWeightStore(store, catalog, args.height_weights),
                                                   room_workspace))
    except OSError as error:
        if error.errno != errno.EADDRINUSE:
            raise
        parser.error(f"port {args.port} is already in use, probably by another copy of this tool "
                     f"(see `lsof -nP -iTCP:{args.port} -sTCP:LISTEN`). Stop it, "
                     f"or use --port with another number.")
    url = f"http://127.0.0.1:{server.server_port}/"
    print(f"Map and Room Tile Editor: {url}", flush=True)
    print(f"Annotations autosave to: {store.path.resolve()}", flush=True)
    print(f"Profile: {store.profile_path or 'none'} ({store.profile_status})", flush=True)
    print(f"Running in this terminal (PID {os.getpid()}). Press Ctrl+C to stop. "
          "Closing the browser does not stop the server.", flush=True)
    if args.browser:
        try:
            open_in_browser(url, args.browser)
        except (OSError, RuntimeError, webbrowser.Error) as error:
            print(f"Could not open {args.browser!r}: {error}. Open {url} manually.", flush=True)
    elif args.open:
        webbrowser.open(url)
    def stop_server(signum, frame):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM, stop_server)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        room_workspace.close()
        server.server_close()
        print("Map and Room Tile Editor stopped.", flush=True)


if __name__ == "__main__":
    main()
