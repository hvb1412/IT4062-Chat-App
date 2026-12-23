"""Kiểm thử tích hợp trên WSL; Python chỉ điều khiển kiểm thử ứng dụng C."""

import concurrent.futures
import socket
import subprocess
from support import Server
import unittest


class ChatTransportTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server = Server()
        cls.port = cls.server.port
        cls.addClassCleanup(cls.server.close)

    @classmethod
    def connect(cls):
        return socket.create_connection(("127.0.0.1", cls.port), timeout=2)

    def read_bytes(self, peer, size):
        result = b""
        while len(result) < size:
            chunk = peer.recv(size - len(result))
            self.assertTrue(chunk, "unexpected EOF")
            result += chunk
        return result

    def assert_closed(self, peer):
        try:
            self.assertEqual(peer.recv(1), b"")
        except ConnectionResetError:
            pass

    def test_fragmented_and_coalesced_commands(self):
        with self.connect() as peer:
            for fragment in [b"P", b"IN", b"G\r", b"\n"]:
                peer.sendall(fragment)
            self.assertEqual(self.read_bytes(peer, 10), b"200 PONG\r\n")
            peer.sendall(b"PING\r\nPING\r\nQUIT\r\nPING\r\n")
            expected = b"200 PONG\r\n200 PONG\r\n200 BYE\r\n"
            self.assertEqual(self.read_bytes(peer, len(expected)), expected)
            self.assert_closed(peer)

    def test_partial_client_does_not_block_others(self):
        with self.connect() as slow:
            slow.sendall(b"PI")
            def ping(_):
                with self.connect() as peer:
                    peer.sendall(b"PING\r\n")
                    return self.read_bytes(peer, 10)
            with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
                self.assertEqual(list(pool.map(ping, range(16))), [b"200 PONG\r\n"] * 16)

    def test_invalid_frames_disconnect_only_sender(self):
        for wire in [b"PING\n", b"PI\x00NG\r\n", b"x" * 4097, b"PI\rX"]:
            with self.subTest(wire=wire[:20]), self.connect() as peer:
                peer.sendall(wire)
                self.assert_closed(peer)
        with self.connect() as good:
            good.sendall(b"PING\r\n")
            self.assertEqual(self.read_bytes(good, 10), b"200 PONG\r\n")

    def test_unknown_empty_and_maximum_line(self):
        with self.connect() as peer:
            peer.sendall(b"\r\n" + b"x" * 4096 + b"\r\n")
            expected = b"400 UNKNOWN COMMAND\r\n401 JOIN REQUIRED\r\n"
            self.assertEqual(self.read_bytes(peer, len(expected)), expected)

    def test_half_close_drains_pending_response(self):
        with self.connect() as peer:
            peer.sendall(b"PING\r\n")
            peer.shutdown(socket.SHUT_WR)
            self.assertEqual(self.read_bytes(peer, 10), b"200 PONG\r\n")
            self.assert_closed(peer)

    def test_eof_mid_frame(self):
        with self.connect() as peer:
            peer.sendall(b"PING\r")
            peer.shutdown(socket.SHUT_WR)
            self.assert_closed(peer)

    def test_client_commands_and_piped_input(self):
        for text in ["/ping\n/ping\n/quit\n", "PING\nPING"]:
            with self.subTest(text=text):
                result = subprocess.run(
                    ["./client", "127.0.0.1", str(self.port)],
                    input=text, text=True, capture_output=True, timeout=3,
                )
                self.assertEqual(result.returncode, 0, result.stderr)
                expected = "200 PONG\n200 PONG\n"
                if "/quit" in text:
                    expected += "200 BYE\n"
                self.assertEqual(result.stdout, expected)

    def test_client_receives_server_close_while_stdin_idle(self):
        with socket.socket() as fake:
            fake.bind(("127.0.0.1", 0))
            fake.listen()
            process = subprocess.Popen(
                ["./client", "127.0.0.1", str(fake.getsockname()[1])],
                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            )
            try:
                fake.settimeout(2)
                peer, _ = fake.accept()
                peer.close()
                self.assertEqual(process.wait(timeout=3), 1)
            finally:
                if process.poll() is None:
                    process.kill()
                process.communicate(timeout=3)

    def test_invalid_arguments(self):
        for executable in ["client"]:
            for arguments in [[], ["invalid", "5000"], ["127.0.0.1", "0"],
                              ["127.0.0.1", "65536"], ["127.0.0.1", "-1"]]:
                with self.subTest(executable=executable, arguments=arguments):
                    result = subprocess.run(
                        [f"./{executable}", *arguments],
                        capture_output=True, timeout=3,
                    )
                    self.assertNotEqual(result.returncode, 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
