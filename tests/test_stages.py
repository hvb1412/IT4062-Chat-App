"""Kiểm tra kế thừa và giao thức của 10 phiên bản tuần 4; chạy bằng Python trong WSL."""
from pathlib import Path
import difflib
import re
import socket
import subprocess
import threading
import time
import unittest

WEEK = Path(__file__).resolve().parents[1]
ROOT = WEEK.parent
BUILD = ROOT.parent / "build" / "week4-check"


def function(source, name):
    match = re.search(r"^(?:static )?(?:int|void|struct client \*)\s*" + name + r"\([^;]*?\)\n\{", source, re.M)
    if not match:
        raise AssertionError(name)
    position, depth = match.end(), 1
    while depth:
        depth += (source[position] == "{") - (source[position] == "}")
        position += 1
    return source[match.start():position]


class Peer:
    def __init__(self, port):
        self.socket = socket.create_connection(("127.0.0.1", port), 2)
        self.socket.settimeout(2)
        self.file = self.socket.makefile("rb")

    def send(self, text):
        self.socket.sendall(text.encode() + b"\r\n")

    def line(self):
        data = self.file.readline()
        if not data:
            raise AssertionError("Socket closed before expected response")
        return data.rstrip(b"\r\n").decode()

    def expect(self, text):
        actual = self.line()
        if actual != text:
            raise AssertionError((actual, text))

    def command(self, text, expected):
        self.send(text)
        self.expect(expected)

    def listing(self, text):
        self.send(text)
        result = []
        while True:
            value = self.line()
            if value == "100 END":
                return result
            result.append(value)

    def close(self):
        self.file.close()
        self.socket.close()


class Week4Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        BUILD.mkdir(parents=True, exist_ok=True)
        for source in sorted(WEEK.glob("nguoi-*/*.c")):
            subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
                            str(source), "-o", str(BUILD / source.stem)], check=True)

    def test_inherited_functions_and_substantial_changes(self):
        for person, role, names in [
            ("a", "server", ["line_feed", "queue_line", "flush_queue", "handle_ping", "handle_echo", "handle_quit",
                              "find_name", "handle_join", "handle_who", "handle_private_message", "notify_user_left"]),
            ("b", "client", ["line_feed", "queue_line", "flush_queue", "submit_ping", "submit_echo", "request_disconnect",
                              "normalize_command", "valid_private_input", "refresh_users_after_join", "display_event"]),
        ]:
            previous = (ROOT / f"tuan-03/nguoi-{person}/{person.upper()}05-{role}.c").read_text()
            inherited = previous
            for source in sorted((WEEK / f"nguoi-{person}").glob("*.c")):
                current = source.read_text()
                for name in names:
                    self.assertEqual(function(current, name), function(inherited, name), (source.name, name))
                def code(text):
                    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
                    return [line.strip() for line in text.splitlines() if line.strip()]
                delta = list(difflib.ndiff(code(previous), code(current)))
                added = sum(line.startswith("+ ") for line in delta)
                removed = sum(line.startswith("- ") for line in delta)
                # Chỉ số hỗ trợ review, không thay thế kiểm tra hành vi bên dưới.
                print(f"{source.name}: +{added}/-{removed} lines, excluding comments/blanks")
                self.assertGreater(added, 10)
                previous = current

    def test_server_stages_and_live_clients(self):
        for step in range(1, 6):
            with self.subTest(step=step):
                reservation = socket.socket()
                reservation.bind(("127.0.0.1", 0))
                port = reservation.getsockname()[1]
                reservation.close()
                server = subprocess.Popen([str(BUILD / f"A{step:02}-server"), "127.0.0.1", str(port)],
                                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                peers = []
                def peer():
                    value = Peer(port)
                    peers.append(value)
                    return value
                try:
                    for _ in range(100):
                        try:
                            a = peer()
                            break
                        except OSError:
                            time.sleep(.02)
                    else:
                        self.fail("Server did not start")
                    b = peer()
                    # Các lệnh tuần 2/3 vẫn chạy với dữ liệu chia nhỏ/gộp.
                    a.socket.sendall(b"PI")
                    a.socket.sendall(b"NG\r\nECHO inherited\r\n")
                    a.expect("100 PONG")
                    a.expect("inherited")
                    a.command("ECHO ", "400 EMPTY ECHO")
                    a.command("JOIN temp_alice", "100 JOINED")
                    b.command("JOIN temp_alice", "409 NAME IN USE")
                    b.command("JOIN temp_bob", "100 JOINED")
                    self.assertEqual(set(a.listing("WHO")), {"ITEM USER temp_alice", "ITEM USER temp_bob"})
                    a.command("PMSG temp_bob old chat", "100 SENT")
                    b.expect("EVENT PMSG temp_alice old chat")
                    a.command("REGISTER alice password1", "100 REGISTERED")
                    a.command("REGISTER alice password1", "409 USER EXISTS")
                    b.command("REGISTER bob password2", "100 REGISTERED")
                    a.command("REGISTER invalid! short", "400 INVALID ACCOUNT INPUT")
                    if step >= 2:
                        a.command("LOGIN alice wrongpass", "403 BAD CREDENTIALS")
                        a.command("LOGIN alice password1", "100 LOGGED IN alice")
                        b.expect("EVENT LEFT temp_alice")
                        b.command("LOGIN alice password1", "409 ACCOUNT ONLINE")
                        b.command("LOGIN bob password2", "100 LOGGED IN bob")
                        a.command("JOIN alias", "409 USE ACCOUNT COMMANDS")
                        a.command("PASSWD wrongpass password3", "403 BAD CREDENTIALS")
                        a.command("PASSWD password1 password3", "100 PASSWORD CHANGED")
                        a.command("LOGOUT", "100 LOGGED OUT")
                        a.command("LOGIN alice password1", "403 BAD CREDENTIALS")
                        a.command("LOGIN alice password3", "100 LOGGED IN alice")
                        a.command("ECHO after_login", "after_login")
                    if step >= 3:
                        outsider = peer()
                        outsider.command("ADD bob", "401 LOGIN REQUIRED")
                        a.command("ADD alice", "400 SELF REQUEST")
                        a.command("ADD nobody", "404 NO USER")
                        a.command("ADD bob", "100 INVITED")
                        b.expect("EVENT FRIEND_REQUEST alice")
                        a.command("ADD bob", "409 INVITATION EXISTS")
                        self.assertEqual(b.listing("REQUESTS"), ["ITEM REQUEST alice"])
                    if step >= 4:
                        b.command("REJECT alice", "100 REJECTED")
                        a.expect("EVENT FRIEND_REJECTED bob")
                        self.assertEqual(b.listing("REQUESTS"), [])
                        if step >= 5:
                            a.command("MSG bob denied", "403 FRIEND REQUIRED")
                            a.command("PMSG bob denied", "403 FRIEND REQUIRED")
                        a.command("ADD bob", "100 INVITED")
                        b.expect("EVENT FRIEND_REQUEST alice")
                        b.command("ACCEPT alice", "100 ACCEPTED")
                        a.expect("EVENT FRIEND_ACCEPTED bob")
                        self.assertEqual(a.listing("FRIENDS"), ["ITEM FRIEND bob ONLINE"])
                        b.command("LOGOUT", "100 LOGGED OUT")
                        a.expect("EVENT OFFLINE bob")
                        self.assertEqual(a.listing("FRIENDS"), ["ITEM FRIEND bob OFFLINE"])
                        if step >= 5:
                            a.command("MSG bob offline", "409 USER OFFLINE")
                        b.command("LOGIN bob password2", "100 LOGGED IN bob")
                        a.expect("EVENT ONLINE bob")
                    if step >= 5:
                        a.command("MSG bob hello there", "100 SENT")
                        b.expect("EVENT DM alice hello there")
                        a.command("PMSG bob account alias", "100 SENT")
                        b.expect("EVENT DM alice account alias")
                        a.command("MSG bob " + "x" * 1000, "100 SENT")
                        b.expect("EVENT DM alice " + "x" * 1000)
                        a.command("MSG bob " + "x" * 1001, "400 SYNTAX OR MESSAGE LENGTH")
                        a.command("ENDCHAT bob", "100 CHAT ENDED")
                        b.expect("EVENT CHAT_ENDED alice")
                    if step >= 4:
                        a.command("UNFRIEND bob", "100 UNFRIENDED")
                        b.expect("EVENT UNFRIENDED alice")
                        self.assertEqual(a.listing("FRIENDS"), [])
                        if step >= 5:
                            a.command("MSG bob denied", "403 FRIEND REQUIRED")
                    # QUIT phải bỏ lệnh tiếp theo và gửi hết BYE rồi đóng.
                    a.socket.sendall(b"QUIT\r\nPING\r\n")
                    a.expect("100 BYE")
                    self.assertEqual(a.file.read(), b"")
                    if step == 1:
                        b.expect("EVENT LEFT temp_alice")
                    # Chạy cặp client/server thật của từng mốc.
                    commands = b"/ping\n/echo client_old\n/register carol password4\n"
                    if step >= 2:
                        commands += b"/login carol password4\n"
                    commands += b"/quit\n/ping\n"
                    result = subprocess.run([str(BUILD / f"B{step:02}-client"), "127.0.0.1", str(port)],
                                            input=commands, capture_output=True, timeout=4)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertEqual(result.stdout.count(b"100 PONG"), 1)
                    for expected in [b"client_old", b"100 REGISTERED", b"100 BYE"]:
                        self.assertIn(expected, result.stdout)
                    print(f"Stage {step}: legacy protocol, accounts, available friendship/chat features and real client passed")
                finally:
                    for item in peers:
                        item.close()
                    server.terminate()
                    server.wait(timeout=3)

    def test_client_validation_and_events(self):
        for step in range(1, 6):
            with self.subTest(step=step):
                listener = socket.socket()
                listener.bind(("127.0.0.1", 0))
                listener.listen()
                listener.settimeout(3)
                lines = []
                errors = []
                def serve():
                    try:
                        s, _ = listener.accept()
                        s.settimeout(3)
                        with s, s.makefile("rb") as f:
                            s.sendall(b"EVENT FRIEND_REQUEST alice\r\nEVENT PMSG old hi\r\nEVENT DM alice hi\r\n")
                            while True:
                                raw = f.readline()
                                if not raw:
                                    break
                                text = raw.rstrip(b"\r\n").decode()
                                lines.append(text)
                                if text == "QUIT":
                                    s.sendall(b"100 BYE\r\n")
                                    break
                                s.sendall(b"100 OK\r\n")
                    except BaseException as error:
                        errors.append(error)
                thread = threading.Thread(target=serve)
                thread.start()
                commands = "/help\n/register good password1\n/login good password1\n/passwd password1 password2\n"
                if step >= 2:
                    commands += "/register Bad! password1\n/login good short\n/passwd short password2\n/logout extra\n"
                if step >= 3:
                    commands += "/add bob\n/add Bad!\n/accept bob extra\n/friends extra\n/requests\n"
                if step >= 4:
                    commands += "/msg bob valid text\n/msg bob\n/msg bob " + "x" * 1001 + "\n"
                commands += "/ping\n/echo inherited\n/quit\n"
                try:
                    result = subprocess.run([str(BUILD / f"B{step:02}-client"), "127.0.0.1", str(listener.getsockname()[1])],
                                            input=commands.encode(), capture_output=True, timeout=5)
                    thread.join(timeout=4)
                    self.assertFalse(thread.is_alive())
                    self.assertEqual(errors, [])
                    self.assertEqual(result.returncode, 0, result.stderr)
                    expected = ["REGISTER good password1", "LOGIN good password1", "PASSWD password1 password2"]
                    if step >= 3:
                        expected += ["ADD bob", "REQUESTS"]
                    if step >= 4:
                        expected += ["MSG bob valid text"]
                    expected += ["PING", "ECHO inherited", "QUIT"]
                    self.assertEqual(lines, expected)
                    self.assertIn(b"[Loi moi ket ban] alice", result.stdout)
                    self.assertIn(b"[Tin nhan rieng] old hi", result.stdout)
                    self.assertIn(b"[Tin nhan tai khoan] alice hi", result.stdout)
                finally:
                    listener.close()

    def test_client_automatic_account_refresh(self):
        listener = socket.socket()
        listener.bind(("127.0.0.1", 0))
        listener.listen()
        listener.settimeout(3)
        process = subprocess.Popen([str(BUILD / "B05-client"), "127.0.0.1", str(listener.getsockname()[1])],
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        s, _ = listener.accept()
        s.settimeout(3)
        f = s.makefile("rb")
        def expect(text):
            self.assertEqual(f.readline().rstrip(b"\r\n").decode(), text)
        try:
            process.stdin.write(b"/login alice password1\n")
            process.stdin.flush()
            expect("LOGIN alice password1")
            s.sendall(b"100 LOGGED IN alice\r\n")
            expect("FRIENDS")
            expect("REQUESTS")
            s.sendall(b"100 END\r\n100 END\r\nEVENT ONLINE bob\r\n")
            expect("FRIENDS")
            expect("REQUESTS")
            s.sendall(b"100 END\r\n100 END\r\nEVENT FRIEND_ACCEPTED bob\r\n")
            expect("FRIENDS")
            expect("REQUESTS")
            s.sendall(b"100 END\r\n100 END\r\n100 LOGGED OUT\r\nEVENT ONLINE bob\r\n")
            process.stdin.write(b"/ping\n")
            process.stdin.flush()
            expect("PING")
            s.sendall(b"100 PONG\r\n")
            process.stdin.write(b"/quit\n")
            process.stdin.flush()
            expect("QUIT")
            s.sendall(b"100 BYE\r\n")
            s.shutdown(socket.SHUT_WR)
            stdout, stderr = process.communicate(timeout=4)
            self.assertEqual(process.returncode, 0, stderr)
            self.assertIn(b"[Da chap nhan ket ban] bob", stdout)
        finally:
            f.close()
            s.close()
            listener.close()
            if process.poll() is None:
                process.kill()
            process.communicate()


if __name__ == "__main__":
    unittest.main(verbosity=2)
