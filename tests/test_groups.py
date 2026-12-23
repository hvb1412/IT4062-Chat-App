"""Nhóm chat C qua TCP thật: lời mời, quyền chủ nhóm, thành viên và không lưu tin offline."""
import os
from pathlib import Path
import select
import subprocess
import time
import unittest
from support import Server, befriend


class GroupTests(unittest.TestCase):
    def setUp(self):
        self.server = Server()
        self.alice = self.server.peer("alice")
        self.bob = self.server.peer("bobby")
        self.carol = self.server.peer("carol")
        befriend(self.alice, self.bob, "alice", "bobby")
        befriend(self.alice, self.carol, "alice", "carol")
        befriend(self.bob, self.carol, "bobby", "carol")

    def tearDown(self):
        self.server.close()

    def add_bob(self):
        self.alice.command("GCREATE room")
        self.alice.command("GINVITE room bobby")
        self.assertEqual(self.bob.event("EVENT GROUP_INVITED"), "EVENT GROUP_INVITED room alice")
        self.bob.command("GJOIN room")
        self.alice.event("EVENT GROUP_JOINED room bobby")

    def test_create_invite_accept_reject_permissions(self):
        guest = self.server.peer()
        guest.command("GCREATE room", 401)
        self.alice.command("GCREATE invalid!", 400)
        self.alice.command("GCREATE room")
        self.alice.command("GCREATE room", 409)
        self.bob.command("GJOIN room", 403)
        self.bob.command("GMEMBERS room", 403)
        self.bob.command("GINVITE room carol", 403)
        self.alice.command("GINVITE room alice", 409)
        stranger = self.server.peer("dave")
        self.assertEqual(self.alice.command("GINVITE room dave", 403), "403 FRIEND REQUIRED")
        stranger.command("GROUPS")
        self.assertEqual(stranger.items, [])
        self.alice.command("GINVITE room bobby")
        self.alice.command("GINVITE room bobby", 409)
        self.bob.command("GROUPS")
        self.assertEqual(self.bob.items, ["ITEM GROUP_INVITE room alice"])
        self.carol.command("GROUPS")
        self.assertEqual(self.carol.items, [])
        self.bob.command("GREJECT room")
        self.bob.command("GJOIN room", 403)
        self.alice.command("GINVITE room bobby")
        self.bob.command("GJOIN room")
        self.bob.command("GROUPS")
        self.assertEqual(self.bob.items, ["ITEM GROUP room MEMBER 2"])
        self.alice.command("GMEMBERS room")
        self.assertEqual(set(self.alice.items), {"ITEM MEMBER alice OWNER ONLINE", "ITEM MEMBER bobby MEMBER ONLINE"})

    def test_group_messages_unicode_boundaries_and_isolation(self):
        self.add_bob()
        self.alice.command("GCREATE other")
        self.carol.command("GMSG room attack", 403)
        text = "Chào nhóm, đây là tin nhắn có dấu!"
        self.alice.command("GMSG room " + text)
        self.assertEqual(self.bob.event("EVENT GROUP_MSG"), "EVENT GROUP_MSG room alice " + text)
        self.alice.command("GMSG room " + "x" * 1000)
        self.assertEqual(self.bob.event("EVENT GROUP_MSG"), "EVENT GROUP_MSG room alice " + "x" * 1000)
        self.alice.command("GMSG room " + "x" * 1001, 400)
        self.alice.command("GMSG room", 400)
        self.alice.command("GMSG room    ", 400)
        self.alice.command("GMSG other isolated")
        self.bob.command("PING")
        self.assertFalse(any("isolated" in value for value in self.bob.events))
        self.carol.socket.settimeout(.15)
        with self.assertRaises(TimeoutError):
            self.carol.socket.recv(1)
        log = (Path(self.server.temp.name) / "server.log").read_text()
        self.assertIn("event=GROUP_MESSAGE", log)
        self.assertNotIn(text, log)

    def test_kick_leave_owner_transfer_and_slot_reuse(self):
        self.add_bob()
        self.alice.command("GINVITE room carol")
        self.carol.command("GJOIN room")
        self.bob.command("GKICK room carol", 403)
        self.alice.command("GKICK room alice", 403)
        self.alice.command("GKICK room carol")
        self.assertEqual(self.carol.event("EVENT GROUP_KICKED"), "EVENT GROUP_KICKED room carol")
        self.carol.command("GMSG room denied", 403)
        self.alice.command("GLEAVE room")
        self.assertEqual(self.bob.event("EVENT GROUP_OWNER"), "EVENT GROUP_OWNER room bobby")
        self.bob.command("GINVITE room carol")
        self.carol.command("GJOIN room")
        self.carol.command("GLEAVE room")
        self.bob.command("GLEAVE room")
        self.alice.command("GJOIN room", 404)
        self.alice.command("GCREATE room")
        self.carol.command("GJOIN room", 403)

    def test_disconnect_persists_membership_without_offline_messages(self):
        self.add_bob()
        self.bob.command("LOGOUT")
        self.alice.command("GMEMBERS room")
        self.assertIn("ITEM MEMBER bobby MEMBER OFFLINE", self.alice.items)
        self.assertEqual(self.alice.command("GMSG room OFFLINE_BODY"), "200 GROUP SENT 0")
        self.bob.command("LOGIN bobby password123")
        self.bob.command("GROUPS")
        self.assertEqual(self.bob.items, ["ITEM GROUP room MEMBER 2"])
        self.assertFalse(any("OFFLINE_BODY" in value for value in self.bob.events))
        self.bob.command("PING")
        self.alice.command("GMSG room live")
        self.assertEqual(self.bob.event("EVENT GROUP_MSG"), "EVENT GROUP_MSG room alice live")
        self.alice.command("GINVITE room carol")
        self.carol.command("LOGOUT")
        self.carol.command("LOGIN carol password123")
        self.carol.command("GROUPS")
        self.assertIn("ITEM GROUP_INVITE room alice", self.carol.items)
        self.server.restart()
        self.alice = self.server.peer("alice")
        self.alice.command("GROUPS")
        self.assertEqual(self.alice.items, [])
        self.alice.command("GMEMBERS room", 404)

    def test_member_limit_and_bad_syntax(self):
        self.add_bob()
        for index in range(14):
            peer = self.server.peer(f"user{index:02}")
            befriend(self.alice, peer, "alice", f"user{index:02}")
            self.alice.command(f"GINVITE room user{index:02}")
            peer.command("GJOIN room")
        self.alice.command("GINVITE room carol", 507)
        self.alice.command("GMEMBERS room")
        self.assertEqual(len(self.alice.items), 16)
        for command in ["GCREATE", "GINVITE room", "GKICK room bobby extra", "GROUPS extra", "GMEMBERS room extra"]:
            self.alice.command(command, 400)
        self.alice.command("GINVITE room unknown", 404)
        self.alice.command("GMEMBERS missing", 404)
        self.alice.command("PING")

    def test_fragmented_group_frame(self):
        self.add_bob()
        self.alice.socket.sendall(b"GMS")
        self.alice.socket.sendall(b"G room fragmented\r")
        self.alice.socket.sendall(b"\n")
        self.assertEqual(self.alice.line(), "200 GROUP SENT 1")
        self.assertEqual(self.bob.event("EVENT GROUP_MSG"), "EVENT GROUP_MSG room alice fragmented")

    def test_real_client_group_help_validation_and_events(self):
        self.alice.command("GCREATE room")
        self.bob.command("LOGOUT")
        process = subprocess.Popen(["./client", "127.0.0.1", str(self.server.port)],
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        collected = bytearray()
        def wait_for(token):
            deadline = time.monotonic() + 4
            while token not in collected:
                remaining = deadline - time.monotonic()
                self.assertGreater(remaining, 0, collected)
                ready, _, _ = select.select([process.stdout], [], [], remaining)
                self.assertTrue(ready, collected)
                collected.extend(os.read(process.stdout.fileno(), 8192))
        try:
            process.stdin.write(b"/help\n/login bobby password123\n")
            process.stdin.flush()
            wait_for(b"200 LOGGED IN bobby")
            self.alice.command("GINVITE room bobby")
            wait_for(b"[Nhom] GROUP_INVITED room alice")
            process.stdin.write(b"/gjoin room\n")
            process.stdin.flush()
            wait_for(b"200 GROUP JOINED room")
            self.alice.command("GMSG room hello client")
            wait_for(b"[Tin nhan nhom] room alice hello client")
            stdout, stderr = process.communicate(b"/gmsg room\n/gmsg room reply\n/gleave room\n/quit\n", timeout=4)
            self.assertEqual(process.returncode, 0, stderr)
            self.assertIn(b"Sai cu phap nhom", stderr)
            self.assertIn(b"200 GROUP SENT", stdout)
            self.assertIn(b"/gcreate", collected)
            self.assertEqual(self.alice.event("EVENT GROUP_MSG room bobby"), "EVENT GROUP_MSG room bobby reply")
        finally:
            if process.poll() is None:
                process.kill()
                process.communicate()


if __name__ == "__main__":
    unittest.main(verbosity=2)
