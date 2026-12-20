import unittest
from support import Server, befriend


class AccountFriendTests(unittest.TestCase):
    def setUp(self):
        self.server = Server()

    def tearDown(self):
        self.server.close()

    def test_registration_login_and_password_change(self):
        peer = self.server.peer()
        peer.command("FRIENDS", 401)
        peer.command("REGISTER BadName password123", 400)
        peer.command("REGISTER alice short", 400)
        peer.command("REGISTER alice password123")
        peer.command("REGISTER alice password123", 409)
        peer.command("LOGIN alice wrongpassword", 403)
        peer.command("LOGIN alice password123")
        duplicate = self.server.peer()
        duplicate.command("LOGIN alice password123", 409)
        peer.command("PASSWD wrongpassword newpassword", 403)
        peer.command("PASSWD password123 newpassword")
        peer.command("LOGOUT")
        peer.command("FRIENDS", 401)
        peer.command("LOGIN alice password123", 403)
        peer.command("LOGIN alice newpassword")
    def test_restart_clears_demo_accounts(self):
        self.server.peer("alice")
        self.server.restart()
        peer = self.server.peer()
        peer.command("LOGIN alice password123", 403)

    def test_friendship_permissions_and_unfriend(self):
        alice, bob, eve = [self.server.peer(name) for name in ["alice", "bobby", "eve"]]
        alice.command("ADD alice", 400)
        alice.command("ADD unknown", 404)
        alice.command("ADD bobby")
        bob.event("EVENT FRIEND_REQUEST alice")
        bob.command("ADD alice", 409)
        eve.command("ACCEPT alice", 404)
        bob.command("REQUESTS")
        self.assertEqual(bob.items, ["ITEM REQUEST alice"])
        bob.command("ACCEPT alice")
        alice.command("FRIENDS")
        self.assertEqual(alice.items, ["ITEM FRIEND bobby ONLINE"])
        alice.command("UNFRIEND bobby")
        bob.event("EVENT UNFRIENDED alice")
        bob.command("FRIENDS")
        self.assertEqual(bob.items, [])

    def test_reject_invitation(self):
        alice, bob = self.server.peer("alice"), self.server.peer("bobby")
        alice.command("ADD bobby")
        bob.command("REQUESTS")
        self.assertEqual(bob.items, ["ITEM REQUEST alice"])
        bob.command("REJECT alice")
        bob.command("ACCEPT alice", 404)

    def test_presence_on_logout_and_disconnect(self):
        alice, bob = self.server.peer("alice"), self.server.peer("bobby")
        befriend(alice, bob, "alice", "bobby")
        bob.command("LOGOUT")
        alice.event("EVENT OFFLINE bobby")
        alice.command("FRIENDS")
        self.assertEqual(alice.items, ["ITEM FRIEND bobby OFFLINE"])
        bob.command("LOGIN bobby password123")
        alice.event("EVENT ONLINE bobby")
        bob.close()
        alice.event("EVENT OFFLINE bobby")

    def test_injection_and_bad_syntax(self):
        peer = self.server.peer()
        peer.command("REGISTER bad'name password123", 400)
        peer.command("REGISTER alice password123 extra", 400)
        peer.command("LOGIN", 400)
        peer.command("REGISTER alice password123")
        peer.command("LOGIN alice password123")
        peer.command("ADD", 400)
        peer.command("FRIENDS extra", 400)


if __name__ == "__main__":
    unittest.main(verbosity=2)
