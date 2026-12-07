#!/usr/bin/env python3
# Termic Amiga - desktop proxy
# Amiga adaptation: Studio313, Dominic Skilton
# Documentation date: 2026-12-07
# - Present proxy configuration and connection controls on Mac and Windows.
# - Start and stop bundled relay, adapter and recovery workers.
# Licence: GNU AGPL v3 or later (AGPL-3.0-or-later); see LICENSE.
# Original Termic and dependency credits remain in README.md and their notices.
"""Termic AI Proxy desktop entry point and bundled worker modes."""
import asyncio
import json
import os
from pathlib import Path
import shutil
import sys

if not getattr(sys, 'frozen', False):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'amiga'))
import codex_relay
from bridge_client import DEFAULT_BRIDGE
from host_process import executable_command

VERSION = '0.2.5 Beta'
PROVIDERS = ('codex', 'claude', 'cursor')


def find_agent(name):
    names = ('cursor-agent', 'agent') if name == 'cursor' else (name,)
    for item in names:
        found = shutil.which(item)
        if found: return found
        for parent in (Path.home() / '.local/bin', Path('/opt/homebrew/bin'), Path('/usr/local/bin')):
            for suffix in ('.exe', '') if os.name == 'nt' else ('',):
                path = parent / (item + suffix)
                if path.is_file(): return str(path)
    return names[0]


def read_config(state):
    defaults = {'bridge': DEFAULT_BRIDGE, 'autostart': True, 'parallel': 4,
                **{name: find_agent(name) for name in PROVIDERS}}
    path = state / 'proxy.json'
    if path.exists():
        saved = json.loads(path.read_text())
        for key in defaults:
            if key in saved and type(saved[key]) is type(defaults[key]): defaults[key] = saved[key]
    if defaults['bridge'].rstrip('/') in ('http://127.0.0.1:55010/mcp', 'http://localhost:55010/mcp'):
        defaults['bridge'] = DEFAULT_BRIDGE
    if not 1 <= defaults['parallel'] <= 4:
        raise ValueError('Host worker limit must be 1–4')
    return defaults


def arguments(state, config):
    args = codex_relay.parser().parse_args([])
    args.state_dir = state
    for key in ('bridge', *PROVIDERS): setattr(args, key, config[key])
    args.parallel = config.get('parallel', 4)
    return args


async def relay_worker(state):
    task = asyncio.create_task(codex_relay.main(arguments(state, read_config(state))))
    async def stopping():
        while not (state / 'proxy.stop').exists(): await asyncio.sleep(.25)
    stop = asyncio.create_task(stopping())
    try:
        done, _ = await asyncio.wait([task, stop], return_when=asyncio.FIRST_COMPLETED)
        if task in done: await task
        else:
            print('Stopping AI proxy...', flush=True)
            task.cancel()
            try: await task
            except asyncio.CancelledError: pass
    finally:
        stop.cancel()
        await asyncio.gather(stop, return_exceptions=True)


# Bundled worker modes share an executable, but each gets its own process.
# One download, several hats; please do not let the GUI wear the MCP pipe.
def worker_entry():
    if len(sys.argv) < 2: return False
    if sys.argv[1] == '--pi-adapter':
        import pi_adapter
        sys.argv = [sys.argv[0], *sys.argv[2:]]
        pi_adapter.main()
        return True
    if sys.argv[1] == '--mcp-worker':
        # Windowed builds still need real pipes for the CLI's stdio MCP client.
        if os.name == 'nt' and (sys.stdin is None or sys.stdout is None):
            import ctypes, msvcrt
            get = ctypes.windll.kernel32.GetStdHandle
            get.restype = ctypes.c_void_p
            if sys.stdin is None: sys.stdin = os.fdopen(msvcrt.open_osfhandle(get(-10), os.O_RDONLY), 'r', encoding='utf-8')
            if sys.stdout is None: sys.stdout = os.fdopen(msvcrt.open_osfhandle(get(-11), os.O_WRONLY), 'w', encoding='utf-8')
        else:
            if sys.stdin is None: sys.stdin = os.fdopen(0, 'r', encoding='utf-8')
            if sys.stdout is None: sys.stdout = os.fdopen(1, 'w', encoding='utf-8')
        import relay_mcp
        asyncio.run(relay_mcp.main(sys.argv[2])); return True
    if sys.argv[1] == '--relay-worker':
        state = Path(sys.argv[2])
        with (state / 'proxy.log').open('w', buffering=1, encoding='utf-8') as output:
            sys.stdout = sys.stderr = output
            try: asyncio.run(relay_worker(state))
            except Exception as error:
                print('Proxy stopped: ' + (codex_relay.connection_reason(error) if isinstance(error, BaseExceptionGroup) else str(error)), flush=True)
                return 1
        return True
    if sys.argv[1] == '--recovery-worker':
        import proxy_recovery
        state = Path(sys.argv[2]); action = sys.argv[3]
        try:
            result = asyncio.run(proxy_recovery.run(read_config(state)['bridge'],
                state / 'bridge-reservation.json', action, '--confirmed-idle' in sys.argv))
            payload = {'ok': True, 'status': result}
        except Exception as error:
            # Transport exceptions can contain protocol payloads. Keep those
            # out of desktop evidence; our own operator errors contain no token.
            message = proxy_recovery.explain(error)
            payload = {'ok': False, 'error': message}
        target = state / 'recovery-result.json'; temporary = target.with_suffix('.tmp')
        temporary.write_text(json.dumps(payload)); temporary.replace(target)
        return True if payload['ok'] else 1
    if sys.argv[1] == '--self-test':
        import cli_relay, relay_mcp, git_service, gateway_dialog, gateway_discovery
        async def check_thread_runtime():
            import threading
            parent = threading.get_ident()
            assert await asyncio.to_thread(threading.get_ident) != parent
        asyncio.run(check_thread_runtime())
        from PySide6.QtWidgets import QApplication
        app = QApplication([])
        from PySide6.QtCore import QTimer
        QTimer.singleShot(50, app.quit)
        app.exec()
        return True
    return False


# Desktop controls own presentation; relay work runs in child processes.
# The Stop button should remain clickable while the agent has a think.
def gui():
    from PySide6.QtCore import QLockFile, QProcess, QProcessEnvironment, QTimer, Qt
    from PySide6.QtGui import QDesktopServices
    from PySide6.QtCore import QUrl
    from PySide6.QtWidgets import (QApplication, QCheckBox, QFileDialog, QFormLayout,
        QDialog, QGridLayout, QGroupBox, QHBoxLayout, QLabel, QLineEdit, QMainWindow,
        QMessageBox, QPlainTextEdit, QPushButton, QSpinBox, QVBoxLayout, QWidget)
    from cli_relay import clean_env

    class Window(QMainWindow):
        def __init__(self, state, fixture=False):
            super().__init__()
            self.state, self.fixture = state, fixture
            self.config = read_config(state) if not fixture else {'bridge': DEFAULT_BRIDGE,
                'autostart': False, 'parallel': 4, **{p: p for p in PROVIDERS}}
            self.setWindowTitle('Termic AI Proxy'); self.resize(860, 680)
            self.relay = QProcess(self); self.relay.finished.connect(self.finished)
            self.relay.errorOccurred.connect(self.worker_error)
            self.recovery_process = None; self.recovery_dialog = None; self.gateway_dialog = None
            self.jobs = []; self.closing = False; self.offset = 0
            page = QWidget(); self.setCentralWidget(page); layout = QVBoxLayout(page)
            layout.setContentsMargins(24, 22, 24, 20); layout.setSpacing(14)
            title = QLabel('Termic AI Proxy'); title.setStyleSheet('font-size: 26px; font-weight: 600;')
            layout.addWidget(title)
            layout.addWidget(QLabel('Connect your Amiga to Codex, Claude and Cursor on this computer.'))
            connection = QGroupBox('Amiga connection'); form = QFormLayout(connection); form.setFieldGrowthPolicy(QFormLayout.AllNonFixedFieldsGrow)
            self.bridge = QLineEdit(self.config['bridge']); form.addRow('Amiga bridge MCP URL', self.bridge)
            self.gateway_button = QPushButton('Find and pair an Amiga'); self.gateway_button.clicked.connect(self.open_gateway)
            form.addRow(self.gateway_button)
            self.parallel = QSpinBox(); self.parallel.setRange(1, 4); self.parallel.setValue(self.config['parallel'])
            form.addRow('Simultaneous host tasks', self.parallel)
            self.auto = QCheckBox('Start the proxy when this app opens'); self.auto.setChecked(self.config['autostart'])
            form.addRow(self.auto); layout.addWidget(connection)
            group = QGroupBox('AI agents'); grid = QGridLayout(group)
            self.fields = {}; self.labels = {}; self.controls = [self.bridge, self.auto, self.parallel]
            for row, provider in enumerate(PROVIDERS):
                label = QLabel(provider.title()); grid.addWidget(label, row, 0)
                field = QLineEdit(self.config[provider]); field.setPlaceholderText('Path to agent executable')
                self.fields[provider] = field; grid.addWidget(field, row, 1)
                browse = QPushButton('Browse'); browse.clicked.connect(lambda _, p=provider: self.browse(p)); grid.addWidget(browse, row, 2)
                check = QPushButton('Check'); check.clicked.connect(lambda _, p=provider: self.account(p, False)); grid.addWidget(check, row, 3)
                login = QPushButton('Sign in'); login.clicked.connect(lambda _, p=provider: self.account(p, True)); grid.addWidget(login, row, 4)
                status = QLabel('Not checked'); self.labels[provider] = status; grid.addWidget(status, row, 5)
                self.controls.extend([field, browse, login])
            layout.addWidget(group)
            hint = QLabel('On the Amiga: select Codex or Claude for coding, set its Model, then Save.\nTiny handles offline guide answers and small edits. Credentials stay on this computer.')
            hint.setWordWrap(True); layout.addWidget(hint)
            actions = QHBoxLayout(); self.start_button = QPushButton('Start proxy'); self.stop_button = QPushButton('Stop')
            self.start_button.clicked.connect(self.start); self.stop_button.clicked.connect(self.stop); self.stop_button.setEnabled(False)
            actions.addWidget(self.start_button); actions.addWidget(self.stop_button)
            self.status = QLabel('Stopped'); actions.addWidget(self.status); actions.addStretch()
            help_button = QPushButton('Setup help'); help_button.clicked.connect(lambda: QDesktopServices.openUrl(QUrl('https://github.com/SkiltonUSA/Termic-Amiga/blob/main/docs/ai-proxy.md')))
            self.recovery_button = QPushButton('Recovery'); self.recovery_button.clicked.connect(self.open_recovery)
            actions.addWidget(self.recovery_button); actions.addWidget(help_button); layout.addLayout(actions)
            self.log = QPlainTextEdit(); self.log.setReadOnly(True); self.log.setMaximumBlockCount(500)
            self.log.setPlaceholderText('Connection status and task progress appear here.'); layout.addWidget(self.log, 1)
            footer = QLabel('Termic-Amiga  |  ' + VERSION); footer.setStyleSheet('color: #7b8492;'); layout.addWidget(footer)
            self.timer = QTimer(self); self.timer.timeout.connect(self.poll); self.timer.start(300)
            if fixture:
                self.labels['codex'].setText('Login saved'); self.labels['claude'].setText('Login saved'); self.labels['cursor'].setText('Sign in needed')
                self.status.setText('Connected, waiting for Amiga'); self.start_button.setEnabled(False); self.stop_button.setEnabled(True)
                self.log.setPlainText('AI proxy ready for Codex, Claude and Cursor.\nChoose a profile and send a task from your Amiga.')
            elif self.auto.isChecked(): QTimer.singleShot(250, self.start)

        def save(self):
            from urllib.parse import urlparse
            url = self.bridge.text().strip(); parsed = urlparse(url)
            if parsed.scheme not in ('http', 'https') or not parsed.hostname or parsed.username or parsed.password:
                raise ValueError('Enter an HTTP(S) MCP URL without embedded credentials.')
            self.config = {'bridge': url, 'autostart': self.auto.isChecked(), 'parallel': self.parallel.value(),
                **{p: self.fields[p].text().strip() for p in PROVIDERS}}
            if not all(self.config[p] for p in PROVIDERS): raise ValueError('Enter each agent command or executable path.')
            self.state.mkdir(parents=True, exist_ok=True, mode=0o700)
            path = self.state / 'proxy.json'; temporary = path.with_suffix('.tmp')
            temporary.write_text(json.dumps(self.config, indent=2)); temporary.replace(path)

        def open_gateway(self):
            if self.gateway_dialog is not None:
                self.gateway_dialog.show(); self.gateway_dialog.raise_(); return
            from gateway_dialog import GatewayDialog
            dialog = GatewayDialog(self); self.gateway_dialog = dialog
            def closed(_):
                self.gateway_dialog = None
                if self.closing: self.close()
            dialog.finished.connect(closed)
            dialog.show(); dialog.scan()

        def open_recovery(self):
            if self.recovery_dialog is not None:
                self.recovery_dialog.raise_(); return
            if self.relay.state() != QProcess.NotRunning:
                QMessageBox.information(self, 'Recovery', 'Stop the proxy before opening Recovery.'); return
            try: self.save()
            except Exception as error: QMessageBox.warning(self, 'Proxy settings', str(error)); return
            dialog = QDialog(self); self.recovery_dialog = dialog
            dialog.setWindowTitle('Termic: Bridge recovery'); dialog.resize(680, 440)
            layout = QVBoxLayout(dialog)
            output = QPlainTextEdit(); output.setObjectName('recovery-output'); output.setReadOnly(True); layout.addWidget(output)
            confirm = QCheckBox('I inspected Workbench: no requester or command is pending.'); confirm.setObjectName('recovery-confirm'); layout.addWidget(confirm)
            row = QHBoxLayout(); layout.addLayout(row)
            buttons = []
            for title, action in [('Inspect', 'inspect'), ('Enable after inspection', 'enable'), ('Release my idle reservation', 'release')]:
                button = QPushButton(title); button.setObjectName(action); buttons.append(button); row.addWidget(button)
                button.clicked.connect(lambda _, a=action: launch(a))
            close = QPushButton('Close'); row.addWidget(close); close.clicked.connect(dialog.close)
            self.start_button.setEnabled(False)
            def launch(action):
                if self.recovery_process is not None: return
                if action == 'enable' and not confirm.isChecked():
                    output.setPlainText('Inspect Workbench and tick the confirmation before enabling.'); return
                process = QProcess(dialog); self.recovery_process = process
                for item in buttons + [close, confirm]: item.setEnabled(False)
                (self.state / 'recovery-result.json').unlink(missing_ok=True)
                output.setPlainText('Checking gateway...')
                def finished(*args):
                    if self.recovery_process is not process: return
                    try:
                        result = json.loads((self.state / 'recovery-result.json').read_text())
                        if result['ok']:
                            data = result['status']
                            output.setPlainText('Gateway: ' + ('Enabled' if data['enabled'] else 'Paused') +
                                '\nActive operation: ' + str(data['active'] or 'None') +
                                '\nQueued operations: ' + str(data['queued']) +
                                '\nReservation: ' + str(data['reservation'] or 'None') +
                                '\nSaved proxy reservation: ' + ('Yes' if data['saved_reservation'] else 'No') +
                                '\n' + data['reason'] + '\n\n' + data['note'])
                        else: output.setPlainText(result['error'])
                    except (OSError, ValueError, KeyError):
                        output.setPlainText('Recovery did not complete. The reservation file has been preserved.')
                    self.recovery_process = None
                    for item in buttons + [close, confirm]: item.setEnabled(True)
                    confirm.setChecked(False); process.deleteLater()
                process.finished.connect(finished)
                process.errorOccurred.connect(lambda error: finished() if error == QProcess.FailedToStart else None)
                command = [sys.executable]
                if not getattr(sys, 'frozen', False): command += [str(Path(__file__).resolve())]
                process.start(command[0], command[1:] + ['--recovery-worker', str(self.state), action] +
                    (['--confirmed-idle'] if confirm.isChecked() else []))
            # Escape and the native close gadget must not destroy a live worker.
            dialog.reject = lambda: None if self.recovery_process is not None else QDialog.reject(dialog)
            def close_event(event):
                if self.recovery_process is not None: event.ignore()
                else: QDialog.closeEvent(dialog, event)
            dialog.closeEvent = close_event
            def closed(*args):
                self.recovery_dialog = None; self.start_button.setEnabled(True); dialog.deleteLater()
            dialog.finished.connect(closed)
            dialog.setModal(True); dialog.show(); launch('inspect')

        def browse(self, provider):
            path, _ = QFileDialog.getOpenFileName(self, 'Choose ' + provider.title() + ' executable')
            if path: self.fields[provider].setText(path)

        def start(self):
            if self.relay.state() != QProcess.NotRunning or self.recovery_dialog is not None: return
            try: self.save()
            except Exception as error: QMessageBox.warning(self, 'Proxy settings', str(error)); return
            (self.state / 'proxy.stop').unlink(missing_ok=True)
            (self.state / 'proxy.log').write_text(''); self.offset = 0
            self.log.clear(); self.status.setText('Connecting...')
            self.start_button.setEnabled(False); self.stop_button.setEnabled(True)
            for control in self.controls: control.setEnabled(False)
            command = [sys.executable]
            if not getattr(sys, 'frozen', False): command += [str(Path(__file__).resolve())]
            self.relay.start(command[0], command[1:] + ['--relay-worker', str(self.state)])

        def stop(self):
            if self.relay.state() != QProcess.NotRunning:
                (self.state / 'proxy.stop').touch(); self.status.setText('Stopping...'); self.stop_button.setEnabled(False)

        def worker_error(self, error):
            self.log.appendPlainText('Could not launch proxy worker.')
            if error == QProcess.FailedToStart: self.finished()

        def finished(self, *args):
            self.poll(); self.status.setText('Stopped'); self.start_button.setEnabled(True); self.stop_button.setEnabled(False)
            for control in self.controls: control.setEnabled(True)
            if self.closing: self.close()

        def poll(self):
            path = self.state / 'proxy.log'
            if self.fixture or not path.exists(): return
            with path.open(encoding='utf-8', errors='replace') as stream:
                stream.seek(self.offset); text = stream.read(); self.offset = stream.tell()
            if text:
                self.log.appendPlainText(text.rstrip())
                if self.status.text() != 'Stopping...':
                    for line in text.splitlines():
                        if line.startswith('AI proxy ready'): self.status.setText('Connected, waiting for Amiga')
                        elif line.startswith('Bridge unavailable:'): self.status.setText('Reconnecting to Amiga bridge...')
                        elif line.startswith('Processing '): self.status.setText('Running task')
                        elif line in ('Task completed.', 'Task failed or stopped.'): self.status.setText('Connected, waiting for Amiga')


        def account(self, provider, login):
            if self.fixture: return
            try: self.save()
            except Exception as error: QMessageBox.warning(self, 'Proxy settings', str(error)); return
            process = QProcess(self); self.jobs.append(process)
            environment = QProcessEnvironment()
            env = clean_env(provider, self.state)
            # Codex uses the normal host sign-in; the worker links its auth locally.
            for key, value in env.items(): environment.insert(key, value)
            process.setProcessEnvironment(environment)
            command = self.config[provider]
            args = (['auth', 'login'] if provider == 'claude' else ['login']) if login else (
                ['auth', 'status'] if provider == 'claude' else ['status', '--format', 'json'] if provider == 'cursor' else ['login', 'status'])
            output = bytearray(); process.setProcessChannelMode(QProcess.MergedChannels)
            def ready():
                raw = bytes(process.readAllStandardOutput()); output.extend(raw)
                if login: self.log.appendPlainText(raw.decode(errors='replace').rstrip())
            def finished(code, *_):
                ready()
                ok = code == 0
                if not login and provider in ('claude', 'cursor'):
                    try:
                        data = json.loads(output)
                        ok = bool(data.get('loggedIn') and data.get('authMethod') == 'claude.ai') if provider == 'claude' else bool(data.get('isAuthenticated'))
                    except ValueError: ok = False
                self.labels[provider].setText('Login saved' if ok else 'Sign in needed')
                self.jobs.remove(process); process.deleteLater()
            process.readyReadStandardOutput.connect(ready); process.finished.connect(finished)
            process.errorOccurred.connect(lambda _: self.labels[provider].setText('CLI not found'))
            self.labels[provider].setText('Signing in...' if login else 'Checking...')
            try:
                prefix = executable_command(command)
                process.start(prefix[0], prefix[1:] + args)
            except ValueError as error:
                self.labels[provider].setText('Choose native CLI'); self.log.appendPlainText(str(error))
                self.jobs.remove(process); process.deleteLater()

        def closeEvent(self, event):
            if self.gateway_dialog is not None:
                dialog = self.gateway_dialog
                dialog.close()
                if dialog.work is not None: self.closing = True; event.ignore(); return
            if self.recovery_dialog is not None:
                if self.recovery_process is not None: event.ignore(); return
                self.recovery_dialog.close()
            if self.relay.state() != QProcess.NotRunning:
                self.closing = True; self.stop(); event.ignore(); return
            for job in self.jobs: job.kill(); job.waitForFinished(3000)
            if not self.fixture:
                try: self.save()
                except Exception: pass
            event.accept()

    app = QApplication(sys.argv); app.setApplicationName('Termic AI Proxy')
    state = Path(sys.argv[sys.argv.index('--ui-test')+1]) if '--ui-test' in sys.argv else codex_relay.default_state(); state.mkdir(parents=True, exist_ok=True, mode=0o700)
    fixture = '--screenshot-fixture' in sys.argv
    lock = QLockFile(str(state / 'proxy-ui.lock'))
    if not fixture and not lock.tryLock(0):
        QMessageBox.information(None, 'Termic AI Proxy', 'Termic AI Proxy is already open.'); return 0
    window = Window(state, fixture); window.show()
    if fixture:
        path = Path(sys.argv[sys.argv.index('--screenshot-fixture') + 1])
        def capture():
            window.grab().save(str(path)); app.quit()
        QTimer.singleShot(500, capture)
    if '--ui-test' in sys.argv:
        import time
        phase = [0]; deadline = [time.monotonic() + 40]; failed = []
        timer = QTimer(window)
        def exercise():
            if time.monotonic() > deadline[0]:
                failed.append('Desktop lifecycle timeout at phase ' + str(phase[0]))
                window.stop(); timer.stop(); app.exit(1); return
            connected = window.status.text().startswith('Connected')
            reconnecting = window.status.text().startswith('Reconnecting')
            if phase[0] == 0:
                window.start_button.click(); phase[0] = 1
            elif phase[0] == 1 and reconnecting:
                (state / 'test-bridge-down').unlink(); phase[0] = 2
            elif phase[0] == 2 and connected:
                (state / 'test-bridge-down').touch(); phase[0] = 3
            elif phase[0] == 3 and reconnecting:
                (state / 'test-bridge-down').unlink(); phase[0] = 4
            elif phase[0] in (4, 6) and connected:
                assert not window.start_button.isEnabled() and window.stop_button.isEnabled()
                if phase[0] == 4: window.stop_button.click(); phase[0] = 5
                else: phase[0] = 7; window.close()
            elif phase[0] == 5 and window.relay.state() == QProcess.NotRunning:
                assert window.start_button.isEnabled() and not window.stop_button.isEnabled()
                window.recovery_button.click(); phase[0] = 8
            elif phase[0] == 8 and window.recovery_process is None:
                dialog=window.recovery_dialog
                assert dialog is not None and not window.start_button.isEnabled()
                output=dialog.findChild(QPlainTextEdit,'recovery-output')
                assert 'Gateway: Paused' in output.toPlainText(), output.toPlainText()
                dialog.findChild(QPushButton,'enable').click()
                assert 'tick the confirmation' in output.toPlainText()
                dialog.findChild(QCheckBox,'recovery-confirm').setChecked(True)
                dialog.findChild(QPushButton,'enable').click(); phase[0]=9
            elif phase[0] == 9 and window.recovery_process is None:
                dialog=window.recovery_dialog
                assert 'Gateway: Enabled' in dialog.findChild(QPlainTextEdit,'recovery-output').toPlainText()
                dialog.findChild(QPushButton,'release').click(); phase[0]=10
            elif phase[0] == 10 and window.recovery_process is None:
                dialog=window.recovery_dialog
                assert 'No task has been restarted.' in dialog.findChild(QPlainTextEdit,'recovery-output').toPlainText()
                dialog.grab().save(str(state/'recovery.png'))
                dialog.close(); assert window.start_button.isEnabled()
                window.start_button.click(); phase[0]=6
        timer.timeout.connect(exercise); timer.start(200)
        result = app.exec()
        if result or failed or phase[0] != 7: return 1
        (state / 'ui-passed.json').write_text(json.dumps({'start':True,'stop':True,'restart':True,'close':True,'startup_retry':True,'disconnect_retry':True,'recovery':True}))
        return 0
    return app.exec()


if __name__ == '__main__':
    worker = worker_entry()
    if worker is False: sys.exit(gui())
    sys.exit(0 if worker is True else worker)
