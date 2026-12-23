import os
import socket
import subprocess
import tempfile
import time
from pathlib import Path


class Peer:
    def __init__(self, port):
        self.socket = socket.create_connection(("127.0.0.1", port), timeout=3)
        self.buffer = b""
        self.events = []
        self.items = []

    def line(self):
        while b"\r\n" not in self.buffer:
            part = self.socket.recv(8192)
            if not part:
                raise AssertionError("unexpected EOF")
            self.buffer += part
        result, self.buffer = self.buffer.split(b"\r\n", 1)
        return result.decode("utf-8")

    def command(self, text, expected=200):
        self.socket.sendall(text.encode() + b"\r\n")
        self.items = []
        while True:
            line = self.line()
            if line.startswith("EVENT "):
                self.events.append(line)
            elif line.startswith("ITEM "):
                self.items.append(line)
            else:
                assert line.startswith(str(expected) + " "), (text.split(" ")[0], line, expected)
                return line

    def event(self, prefix):
        for i, item in enumerate(self.events):
            if item.startswith(prefix):
                return self.events.pop(i)
        while True:
            line = self.line()
            if line.startswith(prefix):
                return line
            self.events.append(line)

    def close(self):
        self.socket.close()


class Server:
    def __init__(self, env=None):
        self.extra_env = env or {}
        self.temp = tempfile.TemporaryDirectory()
        self.peers = []
        self.start()

    def start(self):
        self.port = 8080
        environment = dict(os.environ, CHAT_LOG=str(Path(self.temp.name) / "server.log"))
        environment.update(self.extra_env)
        self.process = subprocess.Popen(
            ["./server"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=environment,
        )
        for _ in range(150):
            if self.process.poll() is not None:
                self.process.wait()
                raise AssertionError("server exited during startup; check whether port 8080 is free")
            try:
                with socket.create_connection(("127.0.0.1", self.port), timeout=0.1):
                    return
            except OSError:
                time.sleep(0.02)
        self.stop()
        raise AssertionError("server did not become ready")

    def peer(self, name=None):
        peer = Peer(self.port)
        self.peers.append(peer)
        if name:
            peer.command(f"REGISTER {name} password123")
            peer.command(f"LOGIN {name} password123")
        return peer

    def stop(self):
        for peer in self.peers:
            peer.close()
        self.peers.clear()
        self.process.terminate()
        code = self.process.wait(timeout=5)
        assert code == 0, code

    def restart(self):
        self.stop()
        self.start()

    def close(self):
        self.stop()
        self.temp.cleanup()


def befriend(first, second, first_name, second_name):
    first.command(f"ADD {second_name}")
    second.command(f"ACCEPT {first_name}")
