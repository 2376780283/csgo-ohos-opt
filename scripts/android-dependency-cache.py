#!/usr/bin/env python3
"""Publish and restore the repository's Android dependency cache."""
import argparse
import hashlib
import json
from pathlib import Path
import tarfile
import tempfile
import shutil

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'CSGO-Source-Linux-20260928'
CACHE = ROOT / 'dependencies/android'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['export', 'restore', 'verify'])
    parser.add_argument('--destination', type=Path, default=ROOT,
                        help='Restore root (default: repository root)')
    args = parser.parse_args()
    restore_root = args.destination.resolve()
    manifest = CACHE / 'manifest.json'
    if args.action == 'export':
        CACHE.mkdir(parents=True, exist_ok=True)
        items = []
        work = SOURCE / 'runtime/android'
        # Only finished archives; never publish partial downloads or game outputs.
        paths = list((work / 'text-deps/downloads').glob('*.tar.gz'))
        # Source archives must match the pinned fetch manifest.
        import importlib.util
        spec = importlib.util.spec_from_file_location('sources', ROOT / 'scripts/fetch-ohos-dependency-sources.py')
        sources = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(sources)
        pinned = {r['name'] + '.tar.gz': r['sha256'] for r in sources.SOURCES}
        for path in paths:
            if pinned.get(path.name) != digest(path):
                raise SystemExit(f'Unverified source archive: {path}')
        paths += [work / 'deps' / n for n in ('sdl3', 'dxvk', 'sse2neon')]
        paths += [work / 'install', ROOT / 'libV8']
        paths += list((SOURCE / 'src/lib/common/androidarm64').glob('libv8*.so'))
        paths += [SOURCE / 'src/lib/public/androidarm64/release' / n
                  for n in ('libprotobuf.a', 'libcryptopp.a')]
        for path in paths:
            if not path.exists():
                continue
            relative = path.relative_to(ROOT).as_posix()
            name = relative.replace('/', '--') + '.tar.gz'
            target = CACHE / name
            pending = target.with_suffix('.pending')
            with tarfile.open(pending, 'w:gz', compresslevel=6, dereference=False) as archive:
                archive.add(path, arcname=relative)
            pending.replace(target)
            # Keep each Git object below GitHub's 100 MiB file limit.
            parts = []
            with target.open('rb') as stream:
                while chunk := stream.read(40 * 1024 * 1024):
                    part = CACHE / f'{name}.part{len(parts):03d}'
                    part.write_bytes(chunk)
                    parts.append({'file': part.name, 'sha256': digest(part),
                                  'bytes': len(chunk)})
            items.append({'target': relative, 'sha256': digest(target),
                          'bytes': target.stat().st_size, 'parts': parts})
            target.unlink()
        manifest.write_text(json.dumps({'schema': 1, 'target': 'Android arm64-v8a API 30',
                                       'ndk': 'r28c', 'complete': False,
                                       'items': items}, indent=2) + '\n')
    else:
        data = json.loads(manifest.read_text())
        # Verify the entire cache before restoring anything.
        for item in data['items']:
            combined = hashlib.sha256()
            for part in item['parts']:
                path = CACHE / part['file']
                if path.stat().st_size != part['bytes'] or digest(path) != part['sha256']:
                    raise SystemExit(f'Cache checksum mismatch: {path}')
                with path.open('rb') as stream:
                    while chunk := stream.read(1024 * 1024):
                        combined.update(chunk)
            if combined.hexdigest() != item['sha256']:
                raise SystemExit(f'Combined cache checksum mismatch: {item["target"]}')
        if args.action == 'restore':
            for item in data['items']:
                target = restore_root / item['target']
                if target.exists():
                    print(f'Preserving existing input: {item["target"]}')
                    continue
                with tempfile.TemporaryFile() as stream:
                    for part in item['parts']:
                        with (CACHE / part['file']).open('rb') as source:
                            shutil.copyfileobj(source, stream)
                    stream.seek(0)
                    with tarfile.open(fileobj=stream) as archive:
                        if any(not (member.name == item['target'] or
                                    member.name.startswith(item['target'] + '/'))
                               for member in archive.getmembers()):
                            raise SystemExit(f'Unexpected cache member: {item["target"]}')
                        archive.extractall(restore_root, filter='data')
                print(f'Restored: {item["target"]}')
    print(f'Android dependency cache: {args.action} OK')


if __name__ == '__main__':
    main()
