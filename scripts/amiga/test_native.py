#!/usr/bin/env python3
"""Portable protocol tests. Hardware acceptance is a separate explicit command."""

from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "amiga/native"


class NativeProtocolTests(unittest.TestCase):
    def test_workspace_fixtures_close_monitor_before_disposal(self):
        # These standalone MUI fixtures create the embedded timer even when
        # the Processors page stays hidden. A dead task must not own its reply port.
        for name in ('test_profile_options_window.c', 'test_effort_window.c',
                     'test_guide_window.c', 'test_gateway_pair_window.c', 'test_navigation_window.c', 'test_visibility_window.c', 'test_workspace_form_window.c', 'test_schedule_window.c', 'test_git_review_window.c'):
            source=(SOURCE/'tests'/name).read_text()
            self.assertLess(source.index('termic_monitor_close();'), source.index('MUI_DisposeObject(app)'))

    def test_repository_group(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'repository-group'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                            '-Wno-deprecated-declarations', '-fsanitize=address,undefined',
                            str(SOURCE/'tests/test_repository_group.c'),
                            str(SOURCE/'vendor/cJSON.c'), '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

    def test_application_profiles(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory)/'application'
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Wno-deprecated-declarations',
                            '-fsanitize=address,undefined','-DTERMIC_CONFIG="default/"','-DTERMIC_ENV="env/"',
                            *[str(SOURCE/f) for f in ('tests/test_app_profile.c','profiles.c','files.c',
                                                      'workspace.c','vendor/cJSON.c')],'-o',str(binary)],check=True)
            subprocess.run([str(binary)],cwd=directory,check=True)

    def test_scratchpad_preview(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'preview'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', str(SOURCE/'tests/test_note_preview.c'),
                            '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

    def test_source_preview(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'preview'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', str(SOURCE/'tests/test_source_preview.c'),
                            '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

    def test_workspace_form_validation(self):
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'workspace-form'
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror',
                '-fsanitize=address,undefined', str(SOURCE/'tests/test_workspace_form.c'),
                '-o',str(binary)],check=True)
            subprocess.run([str(binary)],check=True)

    def test_a314_network(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / "a314-network"
            subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror",
                            "-fsanitize=address,undefined", str(SOURCE/"tests/test_a314_network.c"),
                            "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

    def test_navigation_filters(self):
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'navigation-state'
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror',
                '-fsanitize=address,undefined', str(SOURCE/'tests/test_navigation_state.c'),
                '-o',str(binary)],check=True)
            subprocess.run([str(binary)],check=True)

    def test_messages(self):
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'messages'
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Wno-deprecated-declarations',
                '-fsanitize=address,undefined','-I',str(SOURCE),
                '-DTERMIC_CONFIG="Config/"','-DTERMIC_ENV="Env/"',
                *[str(SOURCE/f) for f in ['messages.c','profiles.c','files.c','workspace.c','vendor/cJSON.c','tests/test_messages.c']],
                '-o',str(binary)],check=True)
            subprocess.run([str(binary)],cwd=directory,check=True)

    def test_project_search(self):
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'search'
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror',
                '-fsanitize=address,undefined','-I',str(SOURCE),
                *[str(SOURCE/f) for f in ['project_search.c','workspace.c','tests/test_project_search.c']],
                '-o',str(binary)],check=True)
            subprocess.run([str(binary)],cwd=directory,check=True)

    def test_workbench_artwork(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'workbench-art'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                '-fsanitize=address,undefined', str(SOURCE/'tests/test_workbench_art.c'),
                '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

    def test_editor_shared_colors(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'editor-colors'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                '-fsanitize=address,undefined', str(SOURCE/'tests/test_editor_colors.c'),
                '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

    def test_access_protocol(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'access-protocol'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                '-fsanitize=address,undefined', str(SOURCE/'tests/test_access_protocol.c'),
                '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

    def test_cli_terminal(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'cli-terminal'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                '-fsanitize=address,undefined', str(SOURCE/'cli_terminal.c'),
                str(SOURCE/'tests/test_cli_terminal.c'), '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

    def test_schedule(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'schedule'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-Wno-deprecated-declarations',
                '-fsanitize=address,undefined',
                *[str(SOURCE/f) for f in ('tests/test_schedule.c','files.c','workspace.c','vendor/cJSON.c')],
                '-o', str(binary)], check=True)
            subprocess.run([str(binary)], cwd=directory, check=True)

    def test_view_cache(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'view-cache'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                '-fsanitize=address,undefined', str(SOURCE/'tests/test_view_cache.c'),
                '-o', str(binary)], check=True)
            subprocess.run([str(binary)], cwd=directory, check=True)

    def test_cli_console(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'cli-console'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                '-fsanitize=address,undefined', str(SOURCE/'tests/test_cli_console.c'),
                '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

    def test_mui_guide_document(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'guide'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                '-fsanitize=address,undefined', str(SOURCE/'tests/test_guide.c'),
                '-o', str(binary)], check=True)
            subprocess.run([str(binary), str(SOURCE/'Termic.guide')], check=True)

    def test_streaming_archive_checksum(self):
        import zlib
        with tempfile.TemporaryDirectory() as directory:
            work=Path(directory);binary=work/'checksum';data=work/'fixture.bin'
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror',
                '-fsanitize=address,undefined',str(SOURCE/'tests/check_archive.c'),
                '-o',str(binary)],check=True)
            for raw in (b'',b'123456789',bytes(range(256))*1024):
                data.write_bytes(raw)
                result=subprocess.check_output([str(binary),str(data)],text=True)
                self.assertEqual(result.strip(),f'{zlib.crc32(raw):08x} {len(raw)} {data}')
            self.assertEqual(subprocess.run([str(binary),str(work/'absent')]).returncode,20)

    def test_editor_tabs(self):
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'editor_tabs'
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror',
                '-fsanitize=address,undefined','-I',str(SOURCE),
                *[str(SOURCE/f) for f in ['workspace.c','tests/test_editor_tabs.c']],
                '-o',str(binary)],check=True)
            subprocess.run([str(binary)],cwd=directory,check=True)

    def test_diagnostics(self):
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'diagnostics'
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror',
                '-fsanitize=address,undefined','-I',str(SOURCE),
                *[str(SOURCE/f) for f in ['diagnostics.c','workspace.c','tests/test_diagnostics.c']],
                '-o',str(binary)],check=True)
            subprocess.run([str(binary)],cwd=directory,check=True)

    def test_review_diff(self):
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'review-diff'
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror',
                '-fsanitize=address,undefined','-I',str(SOURCE),
                str(SOURCE/'tests/test_review_diff.c'),'-o',str(binary)],check=True)
            subprocess.run([str(binary)],check=True)

    def test_change_review(self):
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'review'
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Wno-deprecated-declarations',
                '-fsanitize=address,undefined','-I',str(SOURCE),
                *[str(SOURCE/f) for f in ['change_review.c','workspace.c','files.c','vendor/cJSON.c','tests/test_change_review.c']],
                '-o',str(binary)],check=True)
            subprocess.run([str(binary)],cwd=directory,check=True)

    def test_taskflow(self):
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'taskflow'
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Wno-deprecated-declarations',
                '-fsanitize=address,undefined','-I',str(SOURCE),
                *[str(SOURCE/f) for f in ['taskflow.c','workspace.c','files.c','vendor/cJSON.c','tests/test_taskflow.c']],
                '-o',str(binary)],check=True)
            subprocess.run([str(binary)],cwd=directory,check=True)

    def test_prompts(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = str(Path(directory) / "prompts")
            subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror",
                "-Wno-deprecated-declarations", "-fsanitize=address,undefined", "-I", str(SOURCE)]
                + [str(SOURCE / f) for f in ["prompts.c", "files.c", "vendor/cJSON.c", "tests/test_prompts.c"]]
                + ["-o", binary], check=True)
            subprocess.run([binary, str(SOURCE / "Prompts/defaults.json")], check=True)

    def test_shortcuts(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = str(Path(directory) / "shortcuts")
            subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-Wno-deprecated-declarations",
                "-fsanitize=address,undefined", "-I", str(SOURCE),
                str(SOURCE / "tests/test_shortcuts.c"), str(SOURCE / "vendor/cJSON.c"), "-lm", "-o", binary], check=True)
            subprocess.run([binary], check=True)

    def test_agent_lifecycle(self):
        with tempfile.TemporaryDirectory() as directory:
            binary=Path(directory)/'hooks'
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Wno-deprecated-declarations',
                '-fsanitize=address,undefined','-I'+str(SOURCE),
                *[str(SOURCE/f) for f in ['profiles.c','files.c','workspace.c','vendor/cJSON.c','tests/test_agent_lifecycle.c']],
                '-o',str(binary)],check=True)
            subprocess.run([str(binary)],cwd=directory,check=True)

    def test_profiles(self):
        with tempfile.TemporaryDirectory() as directory:
            work=Path(directory)
            (work/"Config").mkdir(); (work/"Env").mkdir()
            binary=work/"profiles"
            subprocess.run(["cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-Wno-deprecated-declarations", "-fsanitize=address,undefined", "-I", str(SOURCE), '-DTERMIC_CONFIG="Config/"', '-DTERMIC_ENV="Env/"'] + [str(SOURCE/f) for f in ["profiles.c", "files.c", "workspace.c", "vendor/cJSON.c", "tests/test_profiles.c"]] + ["-o",str(binary)],check=True)
            subprocess.run([str(binary)],cwd=work,check=True)

    def test_chrome_geometry(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = str(Path(directory) / "chrome")
            subprocess.run(
                [
                    "cc",
                    "-std=c99",
                    "-Wall",
                    "-Wextra",
                    "-Werror",
                    "-fsanitize=address,undefined",
                    "-I",
                    str(SOURCE),
                    str(SOURCE / "tests/test_chrome.c"),
                    "-o",
                    binary,
                ],
                check=True,
            )
            subprocess.run([binary], check=True)

    def test_preferences(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            (work / "Config").mkdir()
            (work / "Env").mkdir()
            binary = work / "prefs"
            subprocess.run(
                [
                    "cc",
                    "-std=c99",
                    "-Wall",
                    "-Wextra",
                    "-Werror",
                    "-fsanitize=address,undefined",
                    "-I",
                    str(SOURCE),
                    '-DTERMIC_CONFIG="Config/"',
                    '-DTERMIC_ENV="Env/"',
                    str(SOURCE / "files.c"),
                    str(SOURCE / "tests/test_preferences.c"),
                    "-o",
                    str(binary),
                ],
                check=True,
            )
            subprocess.run([str(binary)], cwd=work, check=True)

    def test_syntax_colours(self):
        with tempfile.TemporaryDirectory() as directory:
            binary = str(Path(directory) / "syntax")
            subprocess.run(
                [
                    "cc",
                    "-std=c99",
                    "-Wall",
                    "-Wextra",
                    "-Werror",
                    "-fsanitize=address,undefined",
                    "-I",
                    str(SOURCE),
                    str(SOURCE / "syntax.c"),
                    str(SOURCE / "tests/test_syntax.c"),
                    "-o",
                    binary,
                ],
                check=True,
            )
            subprocess.run([binary], check=True)

    def test_http_and_agent_loop(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            flags = [
                "cc",
                "-std=c99",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-Wno-deprecated-declarations",
                "-fsanitize=address,undefined",
                "-g",
                "-I",
                str(SOURCE),
            ]
            subprocess.run(
                flags
                + [
                    str(SOURCE / "http.c"),
                    str(SOURCE / "tests/test_http.c"),
                    "-o",
                    str(work / "http"),
                ],
                check=True,
            )
            subprocess.run([str(work / "http")], check=True)
            subprocess.run(
                flags
                + ['-DTERMIC_PROJECT="Project/"', '-DTERMIC_CONFIG="Config/"']
                + [
                    str(SOURCE / f)
                    for f in [
                        "agent.c",
                        "change_review.c",
                        "profiles.c",
                        "files.c",
                        "workspace.c",
                        "vendor/cJSON.c",
                        "tests/agent_harness.c",
                    ]
                ]
                + ["-o", str(work / "agent")],
                check=True,
            )
            (work / "Project").mkdir()
            (work / "Project/.agents/skills/termic").mkdir(parents=True)
            (work / "Config").mkdir()
            (work / "Config/model").write_text("fixture-model\n")
            (work / "Project/task.txt").write_text("Compile a synthetic fixture.\n")
            (work / "Project/build.log").write_text("Fixture compiler succeeded.\n")
            for mode in range(15):
                with self.subTest(mode=mode):
                    for journal in (work / "Project").glob(".review*"): journal.unlink()
                    (work / "Config/api-key").write_text(
                        "" if mode == 6 else "test-key\n"
                    )
                    (work / "Config/agents.json").unlink(missing_ok=True)
                    (work / "Project/agent-profile").write_text("openai")
                    original = "/* fixture source */\n"
                    (work / "Project/main.c").write_text(original)
                    (work / "Project/session.txt").unlink(missing_ok=True)
                    (work / "Project/util.h").unlink(missing_ok=True)
                    if mode == 10:
                        (work / "Project/session.txt").write_text("fixture_resume")
                    subprocess.run(
                        [str(work / "agent"), str(mode)], cwd=work, check=True
                    )
                    if mode == 7:
                        self.assertEqual(
                            (work / "Project/util.h").read_text(), "#define VALUE 2\n"
                        )
                    if mode == 0:
                        self.assertEqual(
                            (work / "Project/main.c.bak").read_text(), original
                        )
                        self.assertIn("return 0", (work / "Project/main.c").read_text())
                    else:
                        self.assertEqual(
                            (work / "Project/main.c").read_text(), original
                        )
                    self.assertFalse((work / "escape.c").exists())
                    self.assertNotIn(
                        "test-key", (work / "Project/transcript.txt").read_text()
                    )

            subprocess.run([str(work / "agent"), "15"], cwd=work, check=True)

    def test_workspace_files(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            subprocess.run(
                [
                    "cc",
                    "-std=c99",
                    "-Wall",
                    "-Wextra",
                    "-Werror",
                    "-fsanitize=address,undefined",
                    "-g",
                    "-I",
                    str(SOURCE),
                ]
                + [
                    str(SOURCE / f)
                    for f in ["workspace.c", "files.c", "tests/test_workspace.c"]
                ]
                + ["-o", str(work / "workspace")],
                check=True,
            )
            subprocess.run([str(work / "workspace")], cwd=work, check=True)


if __name__ == "__main__":
    unittest.main()
