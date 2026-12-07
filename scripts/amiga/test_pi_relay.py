import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest
from types import SimpleNamespace
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('relay_preflight',
    Path(__file__).resolve().parents[1] / 'pi/relay_preflight.py')
relay = importlib.util.module_from_spec(spec)
spec.loader.exec_module(relay)
spec = importlib.util.spec_from_file_location('relay_backend',
    Path(__file__).resolve().parents[1] / 'pi/relay_backend.py')
backend = importlib.util.module_from_spec(spec)
spec.loader.exec_module(backend)


class RelayPreflightTests(unittest.TestCase):
    def test_uses_service_environment_and_refuses_ambiguous_config(self):
        config = '# comment\nother /usr/bin/python3 /opt/other.py\n' \
                 'ethernet /opt/a314/venv/bin/python3 /opt/a314/ethernet.py\n'
        self.assertEqual(relay.ethernet_python(config), '/opt/a314/venv/bin/python3')
        for invalid in ('', config + config, 'ethernet python3 ethernet.py',
                        'ethernet /usr/bin/env python3 ethernet.py'):
            with self.assertRaises(ValueError):
                relay.ethernet_python(invalid)

    def test_ip_success_does_not_claim_mcp_readiness(self):
        with tempfile.TemporaryDirectory() as directory:
            config = Path(directory) / 'a314d.conf'
            config.write_text('ethernet /opt/a314/venv/bin/python3 /opt/a314/ethernet.py')
            calls = []
            def run(args, **kwargs):
                calls.append(args)
                return {'exit': 0}
            with patch.object(relay, 'command', side_effect=run):
                result = relay.inspect('192.0.2.2', config, Path('/opt/relay/bin/python'))
            self.assertEqual(result['status'], 'ready_for_gateway_test')
            self.assertTrue(result['ip_link_verified'])
            self.assertFalse(result['mcp_verified'])
            self.assertEqual(calls[0][0], '/opt/a314/venv/bin/python3')
            self.assertEqual(calls[-1][0], '/opt/relay/bin/python')
            self.assertIn(['ping', '-n', '-I', 'tap0', '-c', '3', '-W', '2', '192.0.2.2'], calls)
            self.assertTrue(all('2345' not in str(call) for call in calls))
            with patch.object(relay, 'command', return_value={'exit': 1}):
                result = relay.inspect('192.0.2.2', config, Path('/missing'))
            self.assertEqual(result['status'], 'prerequisites_missing')
            self.assertFalse(result['ip_link_verified'])

    def test_timeout_is_failure_and_never_retried(self):
        with patch.object(relay.subprocess, 'run', side_effect=subprocess.TimeoutExpired('ping', 15)) as run:
            result = relay.command(['ping', '192.0.2.2'])
        self.assertEqual(result['error'], 'timeout')
        self.assertIsNone(result['exit'])
        run.assert_called_once()

    def test_invalid_address_cannot_become_a_command_option(self):
        for address in ('--help', '127.0.0.1', '0.0.0.0', '224.0.0.1'):
            with self.assertRaises(ValueError), patch.object(relay, 'command') as run:
                relay.inspect(address, Path('/missing'), Path('/missing'))
            run.assert_not_called()


class RelayBackendTests(unittest.TestCase):
    def test_one_owner_and_release_after_failure(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'owner.lock'
            with self.assertRaisesRegex(ValueError, 'test failure'):
                with backend.ownership(path):
                    with self.assertRaisesRegex(RuntimeError, 'owns this target'):
                        with backend.ownership(path):
                            self.fail('Second owner acquired the target')
                    raise ValueError('test failure')
            with backend.ownership(path):
                self.assertTrue(path.exists())

    def test_hardware_configuration_disables_automatic_actions(self):
        from unittest.mock import Mock
        factory = Mock(return_value='app')
        server = SimpleNamespace(create_app=factory, _deployer=SimpleNamespace(_force_bridge=False))
        modules = {'amiga_devbench': SimpleNamespace(server=server),
                   'amiga_devbench.config': SimpleNamespace(DevBenchConfig=SimpleNamespace)}
        with tempfile.TemporaryDirectory() as directory, patch.dict('sys.modules', modules):
            self.assertEqual(backend.create_backend('192.0.2.2', Path(directory), 55010), 'app')
        cfg = factory.call_args.args[1]
        self.assertFalse(cfg.emulator_auto_start)
        self.assertFalse(cfg.crash_handler_auto_enable)
        self.assertFalse(cfg.llm_enabled)
        self.assertFalse(cfg.simulator)
        self.assertEqual(cfg.fsuae_rpc_enabled, 'off')
        self.assertTrue(server._deployer._force_bridge)

    def test_cli_binds_loopback_and_does_not_use_upstream_run(self):
        from unittest.mock import Mock
        uvicorn = SimpleNamespace(run=Mock())
        with tempfile.TemporaryDirectory() as directory, \
                patch.object(Path, 'home', return_value=Path(directory)), \
                patch.dict('sys.modules', {'uvicorn': uvicorn}), \
                patch.object(backend, 'create_backend', return_value='app'), \
                patch('sys.argv', ['relay_backend.py', '--amiga', '192.0.2.2', '--state', directory]):
            backend.main()
        uvicorn.run.assert_called_once_with('app', host='127.0.0.1', port=55010, log_level='info')


if __name__ == '__main__':
    unittest.main()
