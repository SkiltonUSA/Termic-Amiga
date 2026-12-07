"""Portable proxy tests, including on Windows without an Amiga C compiler."""
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'amiga'))
suite = unittest.defaultTestLoader.loadTestsFromNames([
    'test_image_payload.ImagePayload.test_header_and_metadata_limits',
    'test_image_payload.ImagePayload.test_transfer_matches_bytes_and_never_accepts_changed_file',
    'test_image_payload.ImagePayload.test_model_requires_advertised_image_capability',
    'test_agent_advice', 'test_session_fork', 'test_relay_heartbeat', 'test_relay_dispatch',
    'test_gateway_discovery', 'test_pi_adapter', 'test_pi_credentials', 'test_pi_host_setup', 'test_effort',
    'test_proxy_recovery', 'test_bridge_client', 'test_bridge_recovery', 'test_git_service', 'test_cli_relay', 'test_relay_reconnect', 'test_bridge_mailbox', 'test_codex_relay.AsyncRelayTests', 'test_codex_relay.StreamingTests',
    'test_codex_relay.RelayTests.test_job_boundaries',
    'test_codex_relay.RelayTests.test_tool_permissions_and_text',
    'test_codex_relay.RelayTests.test_auth_stays_local'])
result = unittest.TextTestRunner(verbosity=2).run(suite)
sys.exit(not result.wasSuccessful())
