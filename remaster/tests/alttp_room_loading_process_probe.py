"""Targeted process/HTTP probe, not a suite. Run against a disposable editor.

Usage: python3 -B alttp_room_loading_process_probe.py PORT PROBE_DIRECTORY
The server must use that folder's copied slow-solver/native-solver, profile.toml
and annotations. No browser or other requests should use this server.
"""
from concurrent.futures import ThreadPoolExecutor
import json
import fcntl
import os
from pathlib import Path
import sys
import time
import urllib.error
import urllib.request


def exercise(port, directory, cold_build=False):
    origin = f'http://127.0.0.1:{port}'
    jobs = '/api/room-height-jobs'

    def request(path, method='GET', body=None, revision=None, caller=origin):
        headers = {'Origin': caller, 'Content-Type': 'application/json'}
        if revision:
            headers['If-Match'] = revision
        req = urllib.request.Request(origin + path, None if body is None else json.dumps(body).encode(),
                                     headers=headers, method=method)
        try:
            res = urllib.request.urlopen(req, timeout=15)
        except urllib.error.HTTPError as err:
            res = err
        with res:
            return res.status, json.load(res)

    def until(predicate, why, timeout=5):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if result := predicate():
                return result
            time.sleep(.025)
        raise AssertionError(why)

    def alive(pid):
        try:
            os.kill(pid, 0)
            return True
        except ProcessLookupError:
            return False

    def next_pid(name, old=None):
        def read():
            try:
                pid = int((directory / name).read_text())
            except (OSError, ValueError):
                return None
            return pid if pid != old and alive(pid) else None
        return until(read, f'{name} did not start')

    def reserve(room, revision, preview):
        status, body = request(jobs, 'POST', dict(room=room, revision=revision, snapshot_key=preview['snapshot_key']))
        assert status == 201, body
        return body['token']

    def action(token, op, **kwargs):
        return request(f'{jobs}/{token}/{op}', 'POST', **kwargs)

    profile = (directory / 'profile.toml').resolve()
    assert Path(request('/api/catalog')[1]['profile_path']).resolve() == profile, 'use the probe disposable profile'
    revision = request('/api/revision')[1]['revision']
    preview = {room: request(f'/api/rooms/{room}/preview')[1] for room in (97, 98)}
    for view in preview.values():
        assert len(view['cells']) == 8192 and view['assets'] and len(view['palette']) == 256
        assert all(set(c) == {'background','x','y','word','tile_hash'} for c in view['cells'])
    pre = reserve(97, revision, preview[97]); assert action(pre, 'cancel')[0] == 200
    assert action(pre, 'cancel')[0] == 200 and action(pre, 'run')[0] == 409

    with ThreadPoolExecutor(4) as workers:
        if cold_build:
            solver = directory / 'cache' / 'solver'
            solver.mkdir(parents=True, exist_ok=True)
            with (solver / 'build.lock').open('a') as lock:
                fcntl.flock(lock, fcntl.LOCK_EX)
                token = reserve(97, revision, preview[97]); waiting = workers.submit(action, token, 'run')
                time.sleep(.25)
                assert not waiting.done() and not (directory / 'compiler.pid').exists()
                assert action(token, 'cancel')[0] == 200 and waiting.result(timeout=2)[0] == 409
            token = reserve(97, revision, preview[97]); building = workers.submit(action, token, 'run')
            compiler = next_pid('compiler.pid')
            assert request('/api/rooms/98/preview')[0] == 200 and alive(compiler)
            assert action(token, 'cancel')[0] == 200 and building.result(timeout=2)[0] == 409
            assert not alive(compiler)
            assert not any((solver / p).exists() for p in ('room-editor', 'room-editor.pending', 'source.sha256'))
            print('PASS: cancel while queued on cross-process build lock; cancel compiler, reap and discard partial output; preview bypasses build')
            return
        a = reserve(97, revision, preview[97]); running = workers.submit(action, a, 'run')
        pid = next_pid('slow.pid')
        b = reserve(98, revision, preview[98]); queued = workers.submit(action, b, 'run')
        time.sleep(.15)  # Let the B request enter the workspace-lock wait.
        assert not queued.done()
        assert action(a, 'cancel', caller='http://example.invalid')[0] == 403
        assert action(b, 'cancel')[0] == 200 and queued.result(timeout=2)[0] == 409 and alive(pid)
        b2 = reserve(98, revision, preview[98]); successor = workers.submit(action, b2, 'run')
        assert action(a, 'cancel')[0] == 200 and running.result(timeout=2)[0] == 409
        assert not alive(pid)
        status, result = successor.result(timeout=10)
        assert status == 200 and result['room_id'] == 98
        assert request('/api/rooms/98') == (200, result)
        assert all({k:c[k] for k in p} == p for p,c in zip(preview[98]['cells'],result['cells']))
        assert preview[98]['assets'] == result['assets'] and preview[98]['palette'] == result['palette']
        print('PASS: pre-start cancel; queued job cancelled without killing other token; cross-origin rejected; PID reaped; full API and preview artwork agree', flush=True)

        a = reserve(97, revision, preview[97]); stale = workers.submit(action, a, 'run')
        next_pid('slow.pid', pid)
        profile.write_bytes(profile.read_bytes() + b'\n# external edit during calculation\n')
        (directory / 'release').touch()
        status, body = stale.result(timeout=10)
        assert status == 409 and body.get('code') == 'stale_room_inputs', (status,body.get('error'))
        print('PASS: stale profile result rejected', flush=True)

        revision = request('/api/revision')[1]['revision']
        cell = next(c for c in result['cells'] if c.get('base') == 0 and c.get('authored_offset') is None)
        values = [{k:cell[k] for k in ('background','x','y','tile_hash','hflip','vflip')} | {'offset':0}]
        lock = directory / 'hold-save'
        lock.touch()
        try:
            save = workers.submit(request, '/api/room-offsets', 'PUT', dict(room=98, values=values), revision)
            save_pid = next_pid('save.pid')
            pending = reserve(97, revision, preview[97]); waiting = workers.submit(action, pending, 'run')
            time.sleep(.15)
            assert action(pending, 'cancel')[0] == 200 and waiting.result(timeout=2)[0] == 409
            assert request('/api/rooms/97/preview')[0] == 200 and alive(save_pid) and not save.done()
        finally:
            lock.unlink(missing_ok=True)
        status, body = save.result(timeout=10)
        assert status == 200 and body['saved'] == 1, (status,body.get('error'))
        print('PASS: cancellation and preview bypass save-held locks, and leave validation PID/save untouched', flush=True)


if __name__ == '__main__':
    exercise(sys.argv[1], Path(sys.argv[2]).resolve(), '--cold-build' in sys.argv[3:])
