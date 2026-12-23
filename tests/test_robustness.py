import os
from pathlib import Path
import signal
import select
import socket
import subprocess
import time
import unittest
from support import Server, befriend


class RobustnessTests(unittest.TestCase):
    def setUp(self):
        self.server = Server()

    def tearDown(self):
        self.server.close()

    def test_log_contains_events_without_secrets_or_message_content(self):
        alice, bob = self.server.peer("alice"), self.server.peer("bobby")
        befriend(alice, bob, "alice", "bobby")
        alice.command("MSG bobby PRIVATE_MESSAGE_BODY")
        bob.event("EVENT DM ")
        alice.command("LOGOUT")
        log = (Path(self.server.temp.name) / "server.log").read_text()
        for event in ["SERVER_START", "CONNECT", "REGISTER", "LOGIN", "DIRECT_MESSAGE", "LOGOUT"]:
            self.assertIn("event=" + event, log)
        self.assertIn("user=alice", log)
        self.assertNotIn("password123", log)
        self.assertNotIn("PRIVATE_MESSAGE_BODY", log)

    def test_five_bad_logins_close_session(self):
        peer = self.server.peer("alice")
        peer.command("LOGOUT")
        for _ in range(5):
            peer.command("LOGIN alice wrongpassword", 403)
        self.assertEqual(peer.socket.recv(1), b"")
        good = self.server.peer()
        good.command("LOGIN alice password123")

    def test_guest_idle_timeout_does_not_stop_active_peer(self):
        self.server.close()
        self.server = Server({"CHAT_GUEST_SECONDS": "2"})
        idle, active = self.server.peer(), self.server.peer()
        deadline = time.monotonic() + 3.2
        while time.monotonic() < deadline:
            active.command("PING")
            time.sleep(0.25)
        self.assertEqual(idle.socket.recv(1), b"")
        active.command("PING")
        self.assertIn("event=IDLE_TIMEOUT", (Path(self.server.temp.name) / "server.log").read_text())

    def test_invalid_frame_is_logged_and_other_sessions_survive(self):
        bad = self.server.peer()
        bad.socket.sendall(b"bad\n")
        self.assertEqual(bad.socket.recv(1), b"")
        self.server.peer().command("PING")
        log = (Path(self.server.temp.name) / "server.log").read_text()
        self.assertIn("event=INVALID_FRAME", log)

    def test_control_characters_rejected_without_command_execution(self):
        peer = self.server.peer("alice")
        peer.command("ADD \x1b[31mbobby", 400)
        peer.command("PING")

    def test_real_client_receives_messages_and_tracks_status(self):
        alice, bob = self.server.peer("alice"), self.server.peer("bobby")
        befriend(alice, bob, "alice", "bobby")
        bob.command("LOGOUT")
        process = subprocess.Popen(
            ["./client", "127.0.0.1", str(self.server.port)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        )
        collected = bytearray()
        def wait_for(token):
            deadline = time.monotonic() + 4
            while token not in collected:
                remaining = deadline - time.monotonic()
                self.assertGreater(remaining, 0, collected)
                ready, _, _ = select.select([process.stdout], [], [], remaining)
                self.assertTrue(ready, collected)
                data = os.read(process.stdout.fileno(), 8192)
                self.assertTrue(data, collected)
                collected.extend(data)
        try:
            process.stdin.write("/login bobby password123\n")
            process.stdin.flush()
            wait_for(b"200 LOGGED IN bobby")
            alice.command("MSG bobby actual client message")
            wait_for(b"[Tin nhan tai khoan] alice actual client message")
            stdout, stderr = process.communicate("/status\n/quit\n", timeout=4)
            self.assertEqual(process.returncode, 0, stderr)
            self.assertIn("Session: bobby", stdout)
        finally:
            if process.poll() is None:
                process.kill()
                process.communicate(timeout=3)

    def test_client_ctrl_c_exits_cleanly(self):
        process = subprocess.Popen(
            ["./client", "127.0.0.1", str(self.server.port)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        )
        try:
            time.sleep(0.2)
            process.send_signal(signal.SIGINT)
            process.wait(timeout=4)  # Keep stdin open, as with a terminal Ctrl+C.
            stdout, stderr = process.communicate(timeout=4)
            self.assertEqual(process.returncode, 0, stderr)
            self.assertIn(b"200 BYE", stdout)
        finally:
            if process.poll() is None:
                process.kill()
                process.communicate(timeout=3)

    def test_client_connection_refused_is_reported(self):
        with socket.socket() as unused:
            unused.bind(("127.0.0.1", 0))
            port = unused.getsockname()[1]
            # Socket đã bind nhưng chưa listen: kết nối phải báo lỗi thay vì treo.
            result = subprocess.run(
                ["./client", "127.0.0.1", str(port)],
                input="", text=True, capture_output=True, timeout=7,
            )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("connect/setup", result.stderr)


if __name__ == "__main__":
    unittest.main(verbosity=2)
