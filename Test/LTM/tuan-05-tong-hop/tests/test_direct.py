import unittest
from support import Server, befriend


class DirectMessageTests(unittest.TestCase):
    def setUp(self):
        self.server = Server()
        self.alice, self.bob = self.server.peer("alice"), self.server.peer("bobby")
        befriend(self.alice, self.bob, "alice", "bobby")

    def tearDown(self):
        self.server.close()

    def test_bidirectional_unicode_messages(self):
        self.alice.command("MSG bobby Xin chào Bob")
        self.assertEqual(self.bob.event("EVENT DM "), "EVENT DM alice Xin chào Bob")
        self.bob.command("MSG alice Trả lời có dấu")
        self.assertEqual(self.alice.event("EVENT DM "), "EVENT DM bobby Trả lời có dấu")

    def test_nonfriend_cannot_send_or_impersonate(self):
        eve = self.server.peer("eve")
        eve.command("MSG bobby alice forged sender", 403)
        self.alice.command("MSG bobby eve this is body")
        self.assertEqual(self.bob.event("EVENT DM "), "EVENT DM alice eve this is body")

    def test_offline_recipient_is_reported_without_queueing(self):
        self.bob.command("LOGOUT")
        self.alice.command("MSG bobby not saved", 409)
        self.bob.command("LOGIN bobby password123")
        self.bob.command("PING")
        self.assertFalse(any(e.startswith("EVENT DM ") for e in self.bob.events))

    def test_conversation_end_and_disconnect(self):
        self.alice.command("ENDCHAT bobby")
        self.bob.event("EVENT CHAT_ENDED alice")
        self.alice.close()
        self.bob.event("EVENT OFFLINE alice")

    def test_invalid_body_and_unknown_recipient(self):
        self.alice.command("MSG bobby", 400)
        self.alice.command("MSG bobby " + "x" * 1001, 400)
        self.alice.command("MSG missing hello", 404)
        self.alice.command("ENDCHAT bobby extra", 400)

    def test_unfriend_revokes_private_chat(self):
        self.alice.command("UNFRIEND bobby")
        self.alice.command("MSG bobby no longer allowed", 403)
        self.bob.command("MSG alice no longer allowed", 403)


if __name__ == "__main__":
    unittest.main(verbosity=2)
