#!/usr/bin/env python3
"""Check an LHA/entry using upstream AmiPkg code and a fresh local install tree.

Supply separately cloned amiga-pkg and amipkg repositories. This does not fetch
or trust a remote catalog, publish an entry, or modify Amiga system drawers.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

from install_layout import check_native_layout

ROOT = Path(__file__).resolve().parents[2]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('archive', 'entry', 'catalog', 'client'):
        p.add_argument('--' + name, type=Path, required=True)
    p.add_argument('--lha', default='lha')
    args = p.parse_args()
    entry = json.loads(args.entry.read_text())
    raw = args.archive.read_bytes()
    assert entry['archive']['sha256'] == hashlib.sha256(raw).hexdigest()
    assert entry['archive']['sizeBytes'] == len(raw)
    subprocess.run(['python3', str(args.catalog/'amigapkg.py'), 'validate', str(args.entry)], check=True)
    deps = [json.loads((args.catalog/'packages'/ (d['id']+'.json')).read_text()) for d in entry['deps']]
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        index = work/'index.json'
        index.write_text(json.dumps({'schema': 1, 'indexVersion': 1, 'packages': [entry, *deps]}))
        core = args.client.resolve()/'src/core'
        binary = work/'check'
        subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                        '-I', str(core), str(ROOT/'scripts/amiga/validate_amipkg.c'),
                        *[str(core/(name+'.c')) for name in ('aindex','ajson','arecipe','arun','aver','resolve')],
                        '-o', str(binary)], check=True)
        extract=work/'extract';extract.mkdir()
        subprocess.run([str(Path(shutil.which(args.lha)).resolve()), 'xq', str(args.archive.resolve())], cwd=extract, check=True, capture_output=True)
        files=work/'files.txt'
        files.write_text(''.join(str(path.relative_to(extract))+'\n' for path in sorted(extract.rglob('*')) if path.is_file()))
        install_dir = entry['recipe']['ops'][1]['dest']
        output=subprocess.check_output([str(binary), str(index), str(files), install_dir], text=True)
        installed = work/'fresh/Termic-Amiga'
        copied = []
        for line in output.splitlines():
            if not line.startswith('COPY\t'):continue
            _, src, dest=line.split('\t')
            relative = dest.removeprefix(install_dir + '/')
            assert relative != dest
            target=installed/relative;target.parent.mkdir(parents=True,exist_ok=True)
            shutil.copy2(extract/src,target)
            assert target.read_bytes()==(extract/src).read_bytes()
            copied.append((src, relative))
        program = installed/'Program'
        assert not (program/'Config').exists() and not (program/'Prompts').exists()
        assert not (installed/'Projects').exists()
        # Model the initial defaults for host layout checks; executing the
        # AmigaDOS InstallDefaults script is a separate native acceptance.
        for name in ('Config', 'Prompts'):
            shutil.copytree(program/'Defaults'/name, program/name)
        shutil.copytree(program/'Defaults/Starter', installed/'Projects/Starter')
        check_native_layout(installed)
        assert (program/'Config/api-key').read_bytes()==b''
        for name in ('TermicNative','TermicCLI','TermicAgent','TermicMCP','TermicCheck','TermicStorage'):
            assert (program/name).read_bytes()[:4]==b'\0\0\x03\xf3'
        assert (installed/'Termic Amiga').read_bytes()[:4] == b'\0\0\x03\xf3'
        assert (installed/'Termic Amiga.info').read_bytes()[:2] == b'\xe3\x10'
        assert not (installed/'TermicNative.info').exists()
        assert (extract/'Termic-Amiga.info').read_bytes()[:2] == b'\xe3\x10'
        tiny = program/'Tools/Tiny'
        assert (tiny/'tiny68k').read_bytes()[:4] == b'\0\0\3\xf3'
        lock = json.loads((ROOT/'amiga/native/tiny-lock.json').read_text())
        assert hashlib.sha256((tiny/'tiny.t68').read_bytes()).hexdigest() == lock['converted_sha256']
        assert (tiny/'LICENSE').is_file() and (tiny/'DATA_LICENSES.md').is_file()
        assert (program/'Termic.guide').read_text().startswith('@DATABASE')
        assert not list(installed.rglob('queue.json')) and not list(installed.rglob('job.log'))
        # Follow the upstream upgrade order: remove ALL receipted paths, then
        # copy the replacement package. Modified user files must survive.
        user_paths = ['Program/Config/api-key', 'Program/Prompts/defaults.json',
                      'Projects/Starter/main.c', 'Projects/UserTask/notes.txt',
                      'Program/Relay/session.json']
        for relative in user_paths:
            path = installed/relative; path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b'Synthetic edited user content\n')
        for _, relative in copied:
            (installed/relative).unlink()
        for src, relative in copied:
            shutil.copy2(extract/src, installed/relative)
        for relative in user_paths:
            assert (installed/relative).read_bytes() == b'Synthetic edited user content\n'
        print(output.splitlines()[-1])
        print('Fresh layout, binary headers, archive hash and upgrade ownership: PASS')
    print('AmigaDOS pre/post scripts and external dependencies still require target acceptance.')


if __name__ == '__main__':
    main()
