"""Profile-bound review notes, separate from runtime and authored tile data."""

from datetime import datetime, timezone
from contextlib import contextmanager
import argparse
import fcntl
import json
import os
from pathlib import Path
import tempfile
import tomllib
import uuid


FORMAT = 'alttp-tile-review-flags-v1'
MAX_MESSAGE = 4000


class ReviewProfileConflict(ValueError):
    pass


def append_review_flag(store, catalog, world_cache, request, room_workspace=None):
    """Append one selection snapshot. The handler serializes profile switches."""
    if not isinstance(request, dict):
        raise ValueError('Expected a review flag object')
    message = request.get('message')
    if not isinstance(message, str) or not message.strip() or len(message) > MAX_MESSAGE:
        raise ValueError(f'Enter a review message of 1–{MAX_MESSAGE} characters')

    source = request.get('source')
    group = {'id': str(uuid.uuid4()), 'created_at': datetime.now(timezone.utc).isoformat(),
             'message': message.strip(), 'source': source}
    if source == 'tile_grid':
        ids = request.get('content_ids')
        if not isinstance(ids, list) or not ids or any(not isinstance(key, str) or not catalog.contains(key) for key in ids):
            raise ValueError('Select one or more known tile IDs')
        group['content_ids'] = sorted(set(ids))
    elif source == 'world_map':
        world, locations = request.get('world'), request.get('locations')
        if world_cache is None or world not in ('light', 'dark'):
            raise ValueError('Select locations in the Light or Dark World map')
        if not isinstance(locations, list) or not 0 < len(locations) <= 512 * 512:
            raise ValueError('Select one or more World Map locations')
        coordinates = set()
        for at in locations:
            if (not isinstance(at, dict) or
                    any(type(at.get(k)) is not int or not 0 <= at[k] < 512 for k in ('x', 'y'))):
                raise ValueError('World Map coordinates must be integers in 0..511')
            coordinates.add((at['y'], at['x']))
        placements = [dict(x=x, y=y, content_id=world_cache.cell(world, x, y)['content_id'])
                      for y, x in sorted(coordinates)]
        group.update(world=world, locations=placements,
                     content_ids=sorted({at['content_id'] for at in placements if at['content_id']}))
    elif source == 'room':
        if room_workspace is None:
            raise ValueError('Room workspace unavailable')
        room = room_workspace.room_id(request.get('room'))
        locations = request.get('locations')
        if not isinstance(locations, list) or not 0 < len(locations) <= 8192:
            raise ValueError('Select one or more room placements')
        coordinates = set()
        for at in locations:
            if (not isinstance(at, dict) or type(at.get('background')) is not int or at['background'] not in (0, 1) or
                    any(type(at.get(k)) is not int or not 0 <= at[k] < 64 for k in ('x', 'y'))):
                raise ValueError('Room placements require background 0/1 and coordinates 0..63')
            coordinates.add((at['background'], at['y'], at['x']))
        with room_workspace.lock:
            _, snapshot = room_workspace._snapshot(room)
        placements = [dict(background=bg, x=x, y=y, content_id=snapshot.cell(bg, x, y).tile_hash)
                      for bg, y, x in sorted(coordinates)]
        group.update(room=room, state='rom-default', locations=placements,
                     content_ids=sorted({at['content_id'] for at in placements}))
    else:
        raise ValueError('Unknown review selection source')

    result = edit_active_review_groups(store, request, lambda groups: [*groups, group])
    return dict(result, id=group['id'])


def clear_review_flags(store, request):
    if not isinstance(request, dict) or request.get('confirm') is not True:
        raise ValueError('Confirm before clearing all review flags')
    return edit_active_review_groups(store, request, lambda groups: [])


def review_path(profile):
    return Path(str(profile.resolve()) + '.review-flags.json')


def edit_active_review_groups(store, request, edit):
    def target():
        store.refresh()
        profile = store.profile_path
        if profile is None or request.get('profile_path') != str(profile):
            raise ReviewProfileConflict('The selected profile changed or is missing. Reload before editing review flags.')
        return review_path(profile)

    path = target()
    with review_lock(path):
        if target() != path:
            raise ReviewProfileConflict('The selected profile changed before saving')
        return edit_review_groups(path, store.rom_sha256, edit)


@contextmanager
def review_lock(path):
    # Shared by all editor processes and command-line reviewers.
    with path.with_name(path.name + '.lock').open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        yield


def edit_review_groups(path, rom_sha256, edit):
    """Read, edit, and atomically replace the document while holding review_lock."""
    try:
        document = json.loads(path.read_text(encoding='utf-8'))
    except FileNotFoundError:
        document = {'format': FORMAT, 'rom_sha256': rom_sha256, 'groups': []}
    if (not isinstance(document, dict) or document.get('format') != FORMAT or
            document.get('rom_sha256') != rom_sha256 or not isinstance(document.get('groups'), list)):
        raise ValueError(f'Invalid or ROM-mismatched review file: {path}')
    previous = document['groups']
    document['groups'] = groups = edit(previous)
    if groups != previous:
        temporary = None
        try:
            with tempfile.NamedTemporaryFile(mode='w', encoding='utf-8', dir=path.parent,
                                             prefix=path.name + '.', delete=False) as out:
                temporary = Path(out.name)
                json.dump(document, out, indent=2)
                out.write('\n')
                out.flush()
                os.fsync(out.fileno())
            os.replace(temporary, path)
        finally:
            if temporary:
                temporary.unlink(missing_ok=True)
    return {'path': str(path), 'group_count': len(groups), 'removed_count': max(0, len(previous) - len(groups))}


def main():
    parser = argparse.ArgumentParser(description='Remove resolved tile review groups by exact ID.')
    parser.add_argument('--profile', required=True, type=Path, help='Matching profile TOML')
    parser.add_argument('--remove', required=True, nargs='+', metavar='GROUP_ID')
    args = parser.parse_args()

    ids = set(args.remove)

    def keep_unresolved(groups):
        return [group for group in groups if group['id'] not in ids]

    try:
        path = review_path(args.profile)
        rom_sha256 = tomllib.loads(args.profile.read_text(encoding='utf-8'))['game']['rom_sha256']
        with review_lock(path):
            result = edit_review_groups(path, rom_sha256, keep_unresolved)
        print(json.dumps(result))
    except (OSError, ValueError, KeyError, TypeError) as exc:
        parser.error(str(exc))


if __name__ == '__main__':
    main()
