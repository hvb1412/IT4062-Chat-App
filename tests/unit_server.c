/* Kiểm tra trực tiếp bộ đọc và các lệnh của server trên socketpair. */
#define main server_entry
#include SERVER_SOURCE
#undef main
#include <assert.h>

static int peer_fds[3];
static int send_mode;

ssize_t __real_send(int fd, const void *buffer, size_t size, int flags);

ssize_t __wrap_send(int fd, const void *buffer, size_t size, int flags) {
  if (send_mode == 1) {
    send_mode = 2;
    errno = EINTR;
    return -1;
  }
  if (send_mode == 2) {
    send_mode = 3;
    return __real_send(fd, buffer, 1, flags);
  }
  if (send_mode == 3) {
    errno = EAGAIN;
    return -1;
  }
  return __real_send(fd, buffer, size, flags);
}


/* Điều khiển select/accept để kiểm tra vòng socket mà không chiếm cổng 8080. */
enum scenario { normal, idle, stalled, interrupt, select_error, accept_error,
                bad_log, bad_bind, bad_clock, full, open_connection, write_error };
static enum scenario scenario;
static int tick, accepted_fd, clock_error;
int __real_bind(int, const struct sockaddr *, socklen_t);
int __real_clock_gettime(clockid_t, struct timespec *);

int __wrap_bind(int fd, const struct sockaddr *address, socklen_t length) {
  (void)address;
  (void)length;
  if (scenario == bad_bind) { errno = EADDRINUSE; return -1; }
  struct sockaddr_in local = {0};
  local.sin_family = AF_INET;
  local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  return __real_bind(fd, (struct sockaddr *)&local, sizeof(local));
}

int __wrap_clock_gettime(clockid_t clock, struct timespec *time) {
  if (clock_error) { errno = EINVAL; return -1; }
  return __real_clock_gettime(clock, time);
}

int __wrap_accept(int fd, struct sockaddr *address, socklen_t *length) {
  (void)fd;
  (void)address;
  (void)length;
  if (scenario == accept_error) { errno = ECONNABORTED; return -1; }
  int result = accepted_fd;
  accepted_fd = -1;
  return result;
}

int __wrap_select(int nfds, fd_set *reads, fd_set *writes, fd_set *errors,
                  struct timeval *timeout) {
  (void)errors;
  (void)timeout;
  int listener = -1;
  for (int fd = 0; fd < nfds; ++fd)
    if (FD_ISSET(fd, reads)) { listener = fd; break; }
  FD_ZERO(reads);
  FD_ZERO(writes);
  ++tick;
  if (scenario == select_error) { errno = EIO; return -1; }
  if (scenario == interrupt && tick == 1) { errno = EINTR; return -1; }
  if (scenario == bad_clock) { clock_error = 1; return 0; }
  if (scenario == full && tick == 1) {
    /* Đánh dấu hết ô, dùng socket riêng để cleanup vẫn đóng fd thật. */
    for (int i = 0; i < MAX_CLIENTS; ++i) {
      memset(&clients[i], 0, sizeof(clients[i]));
      clients[i].fd = dup(listener);
      assert(clients[i].fd >= 0);
      clients[i].last_activity_ms = monotonic_milliseconds();
    }
  }
  if (tick == 1) { FD_SET(listener, reads); return 1; }
  if (clients[0].fd >= 0 && scenario != full) {
    struct client *client = &clients[0];
    if (scenario == idle) { client->last_activity_ms = -1000000; return 0; }
    if (scenario == stalled) {
      client->output.used = 1;
      client->output.write_progress_ms = -1000000;
      return 0;
    }
    if (tick == 2) { FD_SET(client->fd, reads); return 1; }
    if (tick == 3 && scenario != open_connection) {
      FD_SET(client->fd, writes);
      return 1;
    }
  }
  handle_stop(SIGTERM);
  return 0;
}

static void check_server_loop(void) {
  char path[] = "/tmp/chat-unit-log-XXXXXX";
  int log_fd = mkstemp(path);
  assert(log_fd >= 0);
  close(log_fd);
  for (int test = normal; test <= write_error; ++test) {
    scenario = test;
    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    accepted_fd = pair[0];
    stop_requested = tick = clock_error = 0;
    const char *wire = scenario == open_connection ? "PING\r\n" : "PING\r\nQUIT\r\n";
    assert(write(pair[1], wire, strlen(wire)) == (ssize_t)strlen(wire));
    if (scenario == write_error) { close(pair[1]); pair[1] = -1; }
    assert(setenv("CHAT_LOG", scenario == bad_log ? "/dev/null/server.log" : path, 1) == 0);
    int expected = scenario == select_error || scenario == bad_log ||
                   scenario == bad_bind || scenario == bad_clock ? EXIT_FAILURE : EXIT_SUCCESS;
    assert(server_entry() == expected);
    clock_error = 0;
    if (scenario == normal) {
      char reply[sizeof("200 PONG\r\n200 BYE\r\n") - 1];
      assert(recv(pair[1], reply, sizeof(reply), MSG_WAITALL) == sizeof(reply));
      assert(memcmp(reply, "200 PONG\r\n200 BYE\r\n", sizeof(reply)) == 0);
    }
    if (accepted_fd >= 0) close(accepted_fd);
    if (pair[1] >= 0) close(pair[1]);
  }
  unlink(path);
  unsetenv("CHAT_LOG");
  assert(read_timeout_seconds("CHAT_TEST_TIMEOUT", 30) == 30);
  assert(setenv("CHAT_TEST_TIMEOUT", "abc", 1) == 0);
  assert(read_timeout_seconds("CHAT_TEST_TIMEOUT", 30) == 30);
  assert(setenv("CHAT_TEST_TIMEOUT", "0", 1) == 0);
  assert(read_timeout_seconds("CHAT_TEST_TIMEOUT", 30) == 30);
  assert(setenv("CHAT_TEST_TIMEOUT", "2", 1) == 0);
  assert(read_timeout_seconds("CHAT_TEST_TIMEOUT", 30) == 2);
  unsetenv("CHAT_TEST_TIMEOUT");
  log_file = NULL;
}

static void command(int index, const char *input, const char *expected) {
  struct client *client = &clients[index];
  char wire[LINE_MAX_BYTES + 3];
  int length = snprintf(wire, sizeof(wire), "%s\r\n", input);
  assert(length > 0 && (size_t)length < sizeof(wire));
  client->output.used = 0;
  assert(write(peer_fds[index], wire, (size_t)length) == length);
  while (client->output.used == 0) {
    assert(read_client(client) == 0);
  }
  client->output.data[client->output.used] = '\0';
  if (strstr(client->output.data, expected) == NULL) {
    fprintf(stderr, "%s: expected %s, got %s", input, expected, client->output.data);
    abort();
  }
}

static void check_offline_commands(void) {
  command(1, "LOGOUT", "200 LOGGED OUT");
  command(1, "INBOX", "401 LOGIN REQUIRED");
  command(0, "ENDCHAT bobby", "409 USER OFFLINE");
  command(0, "MSG bobby hello", "200 QUEUED 1");
  command(0, "ACK 1", "403 MESSAGE OWNER REQUIRED");
  command(1, "LOGIN bobby password123", "200 LOGGED IN bobby");
  command(1, "ACK", "400 INVALID MESSAGE ID");
  command(1, "ACK -1", "400 INVALID MESSAGE ID");
  command(1, "ACK 999999999999999999999999999999", "400 INVALID MESSAGE ID");
  command(1, "ACK 1 extra", "400 INVALID MESSAGE ID");
  command(1, "FETCH extra", "400 SYNTAX");
  command(1, "INBOX \t", "400 CONTROL CHARACTER");
  command(1, "INBOX", "200 INBOX 1");

  struct client *recipient = &clients[1];
  recipient->output.used = OUT_CAPACITY;
  pump_offline_messages(recipient);
  assert(recipient->offline_cursor == 0);
  recipient->output.used = 0;
  pump_offline_messages(recipient);
  const char event[] = "EVENT OFFLINE_MSG 1 alice hello\r\n";
  assert(recipient->output.used == sizeof(event) - 1);
  assert(memcmp(recipient->output.data, event, sizeof(event) - 1) == 0);
  command(1, "FETCH", "200 FETCH PENDING 1");
  assert(recipient->offline_cursor == 0);
  pump_offline_messages(recipient);
  assert(recipient->offline_cursor == 1);
  command(1, "ACK 1", "200 ACK 1");
  command(1, "ACK 1", "200 ACK 1");
  command(1, "INBOX", "200 INBOX 0");

  command(1, "LOGOUT", "200 LOGGED OUT");
  for (int i = 0; i < OFFLINE_PER_USER; i++) {
    command(0, "MSG bobby queued before unfriend", "200 QUEUED");
  }
  command(0, "MSG bobby overflow", "507 OFFLINE MAILBOX FULL");
  command(0, "UNFRIEND bobby", "200 UNFRIENDED");
  assert(pending_message_count(2) == 0);
}

int main(void) {
  struct line_reader reader = {0};
  assert(read_line_byte(&reader, 'x') == 0);
  assert(read_line_byte(&reader, '\r') == 0);
  assert(read_line_byte(&reader, 'x') == -1);
  assert(read_line_byte(&reader, '\n') == 1);
  assert(strcmp(reader.data, "x") == 0);
  assert(read_line_byte(&reader, '\0') == -1);
  reader.used = LINE_MAX_BYTES;
  assert(read_line_byte(&reader, 'x') == -1);

  struct out_queue queue = {0};
  assert(queue_line(&queue, "PING") == 0);
  assert(queue.used == 6 && memcmp(queue.data, "PING\r\n", 6) == 0);
  assert(queue_line(&queue, "bad\r\n") == -1);
  int pair[2];
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
  send_mode = 1;
  assert(flush_queue(pair[0], &queue) == 0 && queue.used == 5);
  send_mode = 0;
  assert(flush_queue(pair[0], &queue) == 0 && queue.used == 0);
  char frame[6];
  assert(recv(pair[1], frame, sizeof(frame), MSG_WAITALL) == sizeof(frame));
  assert(memcmp(frame, "PING\r\n", sizeof(frame)) == 0);
  close(pair[1]);
  assert(queue_line(&queue, "PING") == 0 && flush_queue(pair[0], &queue) < 0);
  close(pair[0]);

  for (int i = 0; i < MAX_CLIENTS; ++i) clients[i].fd = -1;
  for (int i = 0; i < 3; ++i) {
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    assert(set_nonblocking(pair[0]) == 0);
    clients[i].fd = pair[0];
    peer_fds[i] = pair[1];
  }
  log_file = tmpfile();
  assert(log_file);
  command(0, "PING", "200 PONG");
  command(0, "ECHO hello", "hello");
  command(0, "WHO", "401 JOIN REQUIRED");
  command(0, "JOIN", "400");
  command(0, "JOIN BAD!", "400");
  command(0, "JOIN alice", "200 JOINED");
  command(1, "JOIN alice", "409");
  command(1, "JOIN bobby", "200 JOINED");
  command(0, "WHO", "ITEM USER bobby");
  command(0, "PMSG", "400");
  command(0, "PMSG bobby", "400");
  command(0, "PMSG unknown hello", "404");
  command(0, "PMSG bobby hello", "200 SENT");
  command(0, "FRIENDS", "401");
  command(0, "MSG bobby hello", "401");
  command(0, "GCREATE room", "401");
  command(0, "PASSWD password123 newpassword", "401");
  command(0, "LOGOUT extra", "400");
  command(0, "LOGOUT", "401");
  command(0, "REGISTER bad! password123", "400");
  command(0, "REGISTER alice short", "400");
  command(0, "REGISTER alice password123", "200 REGISTERED");
  command(0, "REGISTER alice password123", "409");
  command(0, "LOGIN alice wrongpass", "403");
  command(0, "LOGIN alice password123", "200 LOGGED IN alice");
  command(0, "LOGIN alice password123", "409");
  command(1, "LOGIN alice password123", "409");
  command(0, "PASSWD password123 short", "400");
  command(0, "PASSWD password123 password456", "200 PASSWORD CHANGED");
  command(1, "REGISTER bobby password123", "200");
  command(1, "LOGIN bobby password123", "200");
  command(2, "REGISTER carol password123", "200");
  command(2, "LOGIN carol password123", "200");
  command(0, "ADD", "400");
  command(0, "ADD alice", "400");
  command(0, "ADD nobody", "404");
  command(0, "ADD bobby", "200 INVITED");
  command(0, "ADD bobby", "409");
  command(1, "REQUESTS", "ITEM REQUEST alice");
  command(1, "REQUESTS extra", "400");
  command(2, "ACCEPT alice", "404");
  command(1, "REJECT alice", "200");
  command(0, "ADD bobby", "200");
  command(1, "ACCEPT alice", "200");
  command(0, "ADD bobby", "409");
  command(0, "FRIENDS", "ITEM FRIEND bobby ONLINE");
  command(0, "MSG bobby", "400");
  command(0, "MSG nobody hello", "404");
  command(0, "MSG carol hello", "403");
  command(0, "MSG bobby hello", "200 SENT");
  command(0, "ENDCHAT bobby extra", "400");
  command(0, "ENDCHAT bobby", "200 CHAT ENDED");
  command(0, "GCREATE Bad!", "400");
  command(0, "GCREATE room", "200 GROUP CREATED");
  command(0, "GCREATE room", "409");
  command(0, "GROUPS", "ITEM GROUP room OWNER");
  command(0, "GROUPS extra", "400");
  command(1, "GMEMBERS room", "403");
  command(1, "GJOIN room", "403");
  command(1, "GINVITE room carol", "403");
  command(0, "GINVITE room", "400");
  command(0, "GINVITE room nobody", "404");
  command(0, "GINVITE room alice", "409");
  command(0, "GINVITE room carol", "403 FRIEND REQUIRED");
  command(0, "GINVITE room bobby", "200");
  command(0, "GINVITE room bobby", "409");
  command(1, "GROUPS", "ITEM GROUP_INVITE room alice");
  command(1, "GREJECT room", "200");
  command(0, "GINVITE room bobby", "200");
  command(1, "GJOIN room", "200");
  command(0, "GMEMBERS room", "ITEM MEMBER bobby MEMBER ONLINE");
  command(0, "GMSG", "400 SYNTAX");
  command(0, "GMSG missing hello", "404 NO GROUP");
  command(0, "GMSG room", "400 MESSAGE LENGTH");
  command(2, "GMSG room hello", "403 GROUP MEMBER REQUIRED");
  command(0, "GMSG room hello", "200 GROUP SENT 1");
  command(1, "GKICK room alice", "403");
  command(0, "GKICK room alice", "403");
  command(0, "GKICK room carol", "404");
  command(0, "GKICK room bobby", "200 GROUP KICKED");
  command(1, "GMEMBERS room", "403");
  command(1, "GLEAVE room", "403 GROUP MEMBER REQUIRED");
  command(0, "GINVITE room bobby", "200 GROUP INVITED");
  command(1, "GJOIN room", "200 GROUP JOINED");
  command(0, "GLEAVE room", "200 GROUP LEFT");
  command(1, "GROUPS", "ITEM GROUP room OWNER 1");
  command(1, "GLEAVE room", "200 GROUP LEFT");
  command(0, "GMEMBERS room", "404 NO GROUP");
  check_offline_commands();
  command(0, "UNFRIEND bobby", "404");
  command(0, "ADD \t", "400 CONTROL CHARACTER");
  command(0, "MSG bobby \t", "400 CONTROL CHARACTER");
  command(0, "GCREATE \t", "400 CONTROL CHARACTER");
  command(0, "REGISTER test \t", "400 CONTROL CHARACTER");
  for (int i = 0; i < 5; ++i) command(1, "LOGIN bobby wrongpass", "403");
  assert(clients[1].read_closed);
  command(0, "QUIT", "200 BYE");
  assert(clients[0].read_closed);
  for (int i = 0; i < 3; ++i) {
    close_client(&clients[i]);
    close(peer_fds[i]);
  }
  assert(fclose(log_file) == 0);
  check_server_loop();
  return 0;
}
