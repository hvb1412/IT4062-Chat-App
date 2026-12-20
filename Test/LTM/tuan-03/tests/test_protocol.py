import unittest
from support import Server


class ProtocolTests(unittest.TestCase):
    def setUp(self):
        self.server = Server()

    def tearDown(self):
        self.server.close()

    def test_join_validation_and_duplicate_names(self):
        first, second = self.server.peer(), self.server.peer()
        first.command("JOIN BadName", 400)
        first.command("JOIN alice")
        second.command("JOIN alice", 409)
        second.command("JOIN bobby")
        first.command("JOIN other", 409)

    def test_join_required_before_private_message(self):
        self.server.peer().command("PMSG alice hello", 401)

    def test_who_lists_joined_connections(self):
        alice, bob = self.server.peer(), self.server.peer()
        alice.command("JOIN alice")
        bob.command("JOIN bobby")
        alice.command("WHO")
        self.assertEqual(set(alice.items), {"ITEM USER alice", "ITEM USER bobby"})

    def test_private_message_and_malformed_commands(self):
        alice, bob = self.server.peer(), self.server.peer()
        alice.command("JOIN alice")
        bob.command("JOIN bobby")
        alice.command("PMSG bobby Xin chào")
        self.assertEqual(bob.event("EVENT PMSG "), "EVENT PMSG alice Xin chào")
        alice.command("PMSG missing hello", 404)
        alice.command("PMSG bobby", 400)
        alice.command("PMSG bobby " + "x" * 1001, 400)

    def test_nickname_released_after_quit(self):
        alice = self.server.peer()
        alice.command("JOIN alice")
        alice.command("QUIT")
        another = self.server.peer()
        another.command("JOIN alice")


if __name__ == "__main__":
    unittest.main(verbosity=2)
