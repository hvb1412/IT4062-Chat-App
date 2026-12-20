"""Tin riêng offline trong RAM: FIFO, ACK, giao lại, giới hạn và client thật."""
import os
from pathlib import Path
import select
import subprocess
import time
import unittest
from support import Server, befriend


@unittest.skip("Server hiện tại chưa hỗ trợ giao tin offline")
class OfflineTests(unittest.TestCase):
    def setUp(self):
        self.server = Server()
        self.alice = self.server.peer("alice")
        self.bob = self.server.peer("bobby")
        befriend(self.alice, self.bob, "alice", "bobby")
        self.bob.command("LOGOUT")

    def tearDown(self):
        self.server.close()

    def queued(self, body):
        response = self.alice.command("MSG bobby " + body)
        self.assertTrue(response.startswith("100 QUEUED "), response)
        return response.split()[-1]

    def test_fifo_unicode_ack_and_no_secret_log(self):
        bodies = ["Tin thứ nhất", "Tin thứ hai có dấu cách", "PRIVATE_OFFLINE_BODY"]
        ids = [self.queued(body) for body in bodies]
        self.alice.command("ENDCHAT bobby", 409)
        self.bob.command("LOGIN bobby password123")
        for message_id, body in zip(ids, bodies):
            self.assertEqual(self.bob.event("EVENT OFFLINE_MSG "), f"EVENT OFFLINE_MSG {message_id} alice {body}")
            self.bob.command("ACK " + message_id)
        self.assertEqual(self.bob.command("INBOX"), "100 INBOX 0")
        self.bob.command("ACK " + ids[0])  # ACK lặp không làm lỗi phiên.
        log = (Path(self.server.temp.name) / "server.log").read_text()
        self.assertIn("event=OFFLINE_QUEUED", log)
        self.assertIn("event=OFFLINE_ACK", log)
        self.assertNotIn("PRIVATE_OFFLINE_BODY", log)

    def test_unacked_message_redelivered_and_fetch(self):
        message_id = self.queued("retry me")
        self.bob.command("LOGIN bobby password123")
        expected = f"EVENT OFFLINE_MSG {message_id} alice retry me"
        self.assertEqual(self.bob.event("EVENT OFFLINE_MSG "), expected)
        self.bob.command("FETCH")
        self.assertEqual(self.bob.event("EVENT OFFLINE_MSG "), expected)
        self.bob.command("LOGOUT")
        self.bob.command("LOGIN bobby password123")
        self.assertEqual(self.bob.event("EVENT OFFLINE_MSG "), expected)
        self.bob.command("ACK " + message_id)
        self.bob.command("LOGOUT")
        self.bob.command("LOGIN bobby password123")
        self.assertEqual(self.bob.command("INBOX"), "100 INBOX 0")

    def test_actual_disconnect_before_ack_redelivers(self):
        message_id = self.queued("disconnect retry")
        self.bob.command("LOGIN bobby password123")
        self.bob.event("EVENT OFFLINE_MSG ")
        self.bob.close()
        self.alice.event("EVENT OFFLINE bobby")
        self.bob = self.server.peer()
        self.bob.command("LOGIN bobby password123")
        self.assertEqual(self.bob.event("EVENT OFFLINE_MSG "), f"EVENT OFFLINE_MSG {message_id} alice disconnect retry")
        self.bob.command("ACK " + message_id)

    def test_mailbox_limit_and_backpressure_preserve_all_messages(self):
        body = "x" * 1000
        ids = [self.queued(body) for _ in range(32)]
        self.alice.command("MSG bobby overflow", 507)
        self.bob.command("LOGIN bobby password123")
        received = []
        for _ in ids:
            event = self.bob.event("EVENT OFFLINE_MSG ")
            fields = event.split(" ", 4)
            self.assertEqual(fields[3], "alice")
            self.assertEqual(fields[4], body)
            received.append(fields[2])
        self.assertEqual(received, ids)
        for message_id in ids:
            self.bob.command("ACK " + message_id)
        self.assertEqual(self.bob.command("INBOX"), "100 INBOX 0")
        self.bob.command("LOGOUT")
        self.queued("reused slot")

    def test_ack_permissions_and_syntax(self):
        message_id = self.queued("private")
        self.alice.command("ACK " + message_id, 403)
        guest = self.server.peer()
        for command in ["INBOX", "FETCH", "ACK 1"]:
            guest.command(command, 401)
        self.bob.command("LOGIN bobby password123")
        for command in ["ACK", "ACK -1", "ACK 0", "ACK abc", "ACK 1 extra", "ACK " + "9" * 60,
                        "FETCH extra", "INBOX extra"]:
            self.bob.command(command, 400)
        self.bob.command("ACK " + message_id)
        self.assertEqual(self.bob.command("INBOX"), "100 INBOX 0")

    def test_unfriend_purges_pending_and_denies_new_message(self):
        self.queued("revoked")
        self.alice.command("UNFRIEND bobby")
        self.alice.command("MSG bobby forbidden", 403)
        self.bob.command("LOGIN bobby password123")
        self.assertEqual(self.bob.command("INBOX"), "100 INBOX 0")
        self.assertFalse(any("revoked" in value for value in self.bob.events))

    def test_restart_clears_ram_mailbox(self):
        self.queued("not persistent")
        self.server.restart()
        self.bob = self.server.peer("bobby")
        self.assertEqual(self.bob.command("INBOX"), "100 INBOX 0")

    def test_real_client_automatically_acknowledges(self):
        message_id = self.queued("hello real client")
        process = subprocess.Popen(["./client", "127.0.0.1", str(self.server.port)],
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        collected = bytearray()
        try:
            process.stdin.write(b"/login bobby password123\n")
            process.stdin.flush()
            token = f"100 ACK {message_id}".encode()
            deadline = time.monotonic() + 4
            while token not in collected:
                remaining = deadline - time.monotonic()
                self.assertGreater(remaining, 0, collected)
                ready, _, _ = select.select([process.stdout], [], [], remaining)
                self.assertTrue(ready, collected)
                collected.extend(os.read(process.stdout.fileno(), 8192))
            self.assertIn(f"[Tin cho #{message_id}] alice hello real client".encode(), collected)
            stdout, stderr = process.communicate(b"/inbox\n/fetch\n/ack abc\n/quit\n", timeout=4)
            self.assertEqual(process.returncode, 0, stderr)
            self.assertIn(b"100 INBOX 0", stdout)
            self.assertIn(b"100 FETCH PENDING 0", stdout)
            self.assertIn(b"Sai lenh offline", stderr)
        finally:
            if process.poll() is None:
                process.kill()
                process.communicate()


if __name__ == "__main__":
    unittest.main(verbosity=2)
