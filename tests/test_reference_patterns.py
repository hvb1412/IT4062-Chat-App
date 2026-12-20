import unittest
from support import Server


class ReferencePatternTests(unittest.TestCase):
    def test_disconnected_slots_are_reused_beyond_capacity(self):
        server = Server()
        try:
            survivor = server.peer()
            for _ in range(96):
                temporary = server.peer()
                temporary.command("PING")
                temporary.command("QUIT")
                temporary.close()
                survivor.command("PING")
            survivor.command("PING")
        finally:
            server.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
