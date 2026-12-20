import socket
import subprocess
import unittest


class ShutdownTests(unittest.TestCase):
    def test_server_that_never_closes_does_not_hang_client(self):
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            listener.listen()
            listener.settimeout(3)
            process = subprocess.Popen(
                ["./client", "127.0.0.1", str(listener.getsockname()[1])],
                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            )
            try:
                peer, _ = listener.accept()
                with peer:
                    stdout, stderr = process.communicate(b"/quit\n", timeout=8)
                self.assertEqual(process.returncode, 1, stdout)
                self.assertIn(b"Shutdown timed out", stderr)
            finally:
                if process.poll() is None:
                    process.kill()
                    process.communicate(timeout=3)


if __name__ == "__main__":
    unittest.main(verbosity=2)
