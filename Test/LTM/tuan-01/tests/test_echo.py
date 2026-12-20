import subprocess
import unittest
from support import Server


class EchoTests(unittest.TestCase):
    def setUp(self):
        self.server = Server()

    def tearDown(self):
        self.server.close()

    def echo(self, peer, data):
        peer.socket.sendall(data)
        actual = b""
        while len(actual) < len(data):
            chunk = peer.socket.recv(len(data) - len(actual))
            self.assertTrue(chunk)
            actual += chunk
        self.assertEqual(actual, data)

    def test_echo_bytes_without_application_protocol(self):
        self.echo(self.server.peer(), b"raw\x00bytes\nPING\r\n")

    def test_two_clients_with_one_idle(self):
        idle = self.server.peer()
        active = self.server.peer()
        self.echo(active, "Xin chào".encode())
        self.echo(idle, b"still connected")

    def test_reuse_disconnected_slots(self):
        for _ in range(96):
            peer = self.server.peer()
            self.echo(peer, b"test")
            peer.close()

    def test_client_pipe_and_half_close(self):
        result = subprocess.run(
            ["./build/client", "127.0.0.1", str(self.server.port)],
            input=b"hello\nworld\n", capture_output=True, timeout=4,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, b"hello\nworld\n")

    def test_invalid_arguments(self):
        for program in ["server", "client"]:
            for args in [[], ["invalid", "5000"], ["127.0.0.1", "65536"]]:
                result = subprocess.run([f"./build/{program}", *args], capture_output=True, timeout=3)
                self.assertNotEqual(result.returncode, 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
