#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <fcntl.h>

#define PORT 8080
#define MAX_CLIENTS 64
#define BUFFER_SIZE 1024
#define LINE_MAX_BYTES 4096
#define OUT_CAPACITY 16384
#define NAME_MAX_BYTES 24
#define MESSAGE_MAX 1000
#define MAX_ACCOUNTS 100
#define PASSWORD_MAX 128
#define MAX_AUTH_FAILURES 5
#define MAX_GROUPS 32
#define MAX_GROUP_MEMBERS 16
#define MAX_OFFLINE_MESSAGES 256
#define OFFLINE_PER_USER 32

struct line_reader {
  char data[LINE_MAX_BYTES + 1];
  size_t used;
  int saw_cr;
};

struct out_queue {
  char data[OUT_CAPACITY];
  size_t used;
  long long write_progress_ms; /* Mốc bắt đầu chờ hoặc lần gửi được byte gần nhất. */
};

struct client {
  int fd;
  int read_closed; /* Dừng đọc khi chờ gửi nốt phản hồi rồi đóng. */
  int account_id; /* 0 nếu chưa LOGIN, ngược lại là vị trí trong mảng + 1. */
  int auth_failures; /* Bộ đếm thử sai chung cho LOGIN và PASSWD. */
  long long last_activity_ms;
  unsigned long offline_cursor; /* Mã tin cuối đã xếp gửi trong phiên này. */
  char nickname[NAME_MAX_BYTES + 1];
  struct line_reader input;
  struct out_queue output;
};

struct account {
  char name[NAME_MAX_BYTES + 1];
  char password[PASSWORD_MAX + 1];
};

struct chat_group {
  char name[NAME_MAX_BYTES + 1]; /* Tên rỗng đánh dấu ô chưa dùng. */
  int owner_id;
  unsigned char members[MAX_ACCOUNTS + 1]; /* members[id] bằng 1 nếu id thuộc nhóm. */
  unsigned char invitations[MAX_ACCOUNTS + 1]; /* invitations[id] bằng 1 nếu id có lời mời. */
};

struct offline_message {
  unsigned long id; /* 0 nghĩa là ô trống. */
  int sender_id;
  int recipient_id;
  char body[MESSAGE_MAX + 1];
};

static struct client clients[MAX_CLIENTS];
/* Tài khoản dùng thử tồn tại trong RAM cho tới khi server tắt. */
static struct account accounts[MAX_ACCOUNTS];
static int account_count;
static struct chat_group groups[MAX_GROUPS];
static struct offline_message mailbox[MAX_OFFLINE_MESSAGES];
static unsigned long next_offline_id = 1;
/* friend_requests[a][b] bằng 1 khi tài khoản a đã gửi lời mời cho b. */
static unsigned char friend_requests[MAX_ACCOUNTS + 1][MAX_ACCOUNTS + 1];
/* Khi a và b là bạn, cả friends[a][b] và friends[b][a] đều bằng 1. */
static unsigned char friends[MAX_ACCOUNTS + 1][MAX_ACCOUNTS + 1];
static FILE *log_file;
static volatile sig_atomic_t stop_requested = 0;

static void leave_chat(struct client *client);

static void handle_stop(int signal_number) {
  (void)signal_number;
  stop_requested = 1;
}

/* Đếm thời gian bằng đồng hồ đơn điệu và đổi sang mili giây. */
static long long monotonic_milliseconds(void) {
  struct timespec now;
  if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) {
    perror("clock_gettime");
    return -1;
  }
  return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static int read_timeout_seconds(const char *name, int fallback) {
  const char *text = getenv(name);
  if (text == NULL || text[0] == '\0') {
    return fallback;
  }
  for (const char *p = text; *p != '\0'; p++) {
    if (*p < '0' || *p > '9') {
      return fallback;
    }
  }

  errno = 0;
  long seconds = strtol(text, NULL, 10);
  if (errno != 0 || seconds < 1 || seconds > 86400) {
    return fallback;
  }
  return (int)seconds;
}

/* Ghi một dòng UTC từ tên sự kiện cố định và thông tin tài khoản. */
static int audit(const char *event, int fd, int account_id) {
  if (log_file == NULL) {
    return 0;
  }

  time_t now = time(NULL);
  const struct tm *utc = now == (time_t)-1 ? NULL : gmtime(&now);
  char timestamp[32];
  if (utc == NULL || strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%SZ", utc) == 0) {
    strcpy(timestamp, "unknown");
  }

  const char *name = account_id == 0 ? "-" : accounts[account_id - 1].name;
  if (fprintf(log_file, "%s event=%s fd=%d user=%s\n", timestamp, event, fd, name) < 0 ||
      fflush(log_file) == EOF) {
    perror("write audit log");
    return -1;
  }
  return 0;
}

int read_line_byte(struct line_reader *reader, char byte) {
  if (reader->saw_cr) {
    if (byte != '\n') {
      return -1;
    }

    reader->data[reader->used] = '\0';
    reader->used = 0;
    reader->saw_cr = 0;
    return 1;
  }

  if (byte == '\r') {
    reader->saw_cr = 1;
    return 0;
  }

  if (byte == '\n' || byte == '\0' || reader->used >= LINE_MAX_BYTES) {
    return -1;
  }

  reader->data[reader->used] = byte;
  reader->used++;
  return 0;
}

int queue_line(struct out_queue *queue, const char *line) {
  size_t length = strlen(line);

  if (length > LINE_MAX_BYTES ||
      strchr(line, '\r') != NULL ||
      strchr(line, '\n') != NULL) {
    return -1;
  }

  size_t frame_size = length + 2;
  if (frame_size > OUT_CAPACITY - queue->used) {
    return -1;
  }

  if (queue->used == 0) {
    long long now_ms = monotonic_milliseconds();
    if (now_ms < 0) {
      return -1;
    }
    queue->write_progress_ms = now_ms;
  }

  memcpy(queue->data + queue->used, line, length);
  queue->data[queue->used + length] = '\r';
  queue->data[queue->used + length + 1] = '\n';
  queue->used += frame_size;
  return 0;
}

static int pending_message_count(int recipient_id) {
  int count = 0;
  for (int i = 0; i < MAX_OFFLINE_MESSAGES; i++) {
    if (mailbox[i].id != 0 && mailbox[i].recipient_id == recipient_id) {
      count++;
    }
  }
  return count;
}

static int enqueue_offline_message(struct client *sender, int recipient_id, const char *body) {
  if (pending_message_count(recipient_id) >= OFFLINE_PER_USER || next_offline_id == 0) {
    return queue_line(&sender->output, "507 OFFLINE MAILBOX FULL");
  }

  for (int i = 0; i < MAX_OFFLINE_MESSAGES; i++) {
    struct offline_message *message = &mailbox[i];
    if (message->id != 0) {
      continue;
    }
    char response[64];
    snprintf(response, sizeof(response), "200 QUEUED %lu", next_offline_id);
    if (queue_line(&sender->output, response) < 0) {
      return -1;
    }

    message->id = next_offline_id++;
    message->sender_id = sender->account_id;
    message->recipient_id = recipient_id;
    strcpy(message->body, body);
    audit("OFFLINE_QUEUED", sender->fd, sender->account_id);
    return 0;
  }
  return queue_line(&sender->output, "507 OFFLINE STORAGE FULL");
}

/* Gửi theo thứ tự mã tin vì các ô đã ACK có thể được dùng lại. */
static const struct offline_message *next_pending_message(int recipient_id, unsigned long after) {
  const struct offline_message *next = NULL;
  for (int i = 0; i < MAX_OFFLINE_MESSAGES; i++) {
    const struct offline_message *message = &mailbox[i];
    if (message->recipient_id == recipient_id && message->id > after &&
        (next == NULL || message->id < next->id)) {
      next = message;
    }
  }
  return next;
}

static void pump_offline_messages(struct client *client) {
  if (client->account_id == 0 || client->read_closed) {
    return;
  }

  /* Thêm tối đa 8 tin mỗi vòng. Nếu hàng đợi đầy, vòng sau sẽ thử tiếp. */
  for (int batch = 0; batch < 8; batch++) {
    const struct offline_message *message = next_pending_message(client->account_id, client->offline_cursor);
    if (message == NULL) {
      return;
    }
    char event[MESSAGE_MAX + NAME_MAX_BYTES + 64];
    snprintf(event, sizeof(event), "EVENT OFFLINE_MSG %lu %s %s",
             message->id, accounts[message->sender_id - 1].name, message->body);
    if (queue_line(&client->output, event) < 0) {
      return;
    }
    client->offline_cursor = message->id;
    audit("OFFLINE_DELIVERY", client->fd, client->account_id);
  }
}

static int acknowledge_offline_message(struct client *client, unsigned long id) {
  char response[64];
  snprintf(response, sizeof(response), "200 ACK %lu", id);
  for (int i = 0; i < MAX_OFFLINE_MESSAGES; i++) {
    struct offline_message *message = &mailbox[i];
    if (message->id != id) {
      continue;
    }
    if (message->recipient_id != client->account_id) {
      return queue_line(&client->output, "403 MESSAGE OWNER REQUIRED");
    }
    if (queue_line(&client->output, response) < 0) {
      return -1;
    }
    memset(message, 0, sizeof(*message));
    audit("OFFLINE_ACK", client->fd, client->account_id);
    return 0;
  }
  /* Trả lời lại khi client gửi ACK cho tin đã được xóa. */
  return queue_line(&client->output, response);
}

static void purge_offline_pair(int first_id, int second_id) {
  for (int i = 0; i < MAX_OFFLINE_MESSAGES; i++) {
    struct offline_message *message = &mailbox[i];
    if ((message->sender_id == first_id && message->recipient_id == second_id) ||
        (message->sender_id == second_id && message->recipient_id == first_id)) {
      memset(message, 0, sizeof(*message));
    }
  }
}

int set_nonblocking(int fd) {
  int flags = fcntl(fd, F_GETFL, 0);
  if (flags < 0) {
    return -1;
  }

  return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int flush_queue(int fd, struct out_queue *queue) {
  while (queue->used > 0) {
    ssize_t sent = send(fd, queue->data, queue->used, MSG_NOSIGNAL);

    if (sent > 0) {
      queue->used -= (size_t)sent;
      memmove(queue->data, queue->data + sent, queue->used);
      if (queue->used > 0) {
        queue->write_progress_ms = monotonic_milliseconds();
        if (queue->write_progress_ms < 0) {
          return -1;
        }
      }
      continue;
    }

    if (sent < 0 && errno == EINTR) {
      continue;
    }

    if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      return 0;
    }

    return -1;
  }

  return 0;
}

static struct client *find_client_by_name(const char *name) {
  for (int i = 0; i < MAX_CLIENTS; i++) {
    if (clients[i].fd < 0 || clients[i].read_closed) {
      continue;
    }
    if (strcmp(clients[i].nickname, name) == 0) {
      return &clients[i];
    }
  }

  return NULL;
}

static int valid_name(const char *name) {
  size_t length = strlen(name);
  if (length < 3 || length > NAME_MAX_BYTES) {
    return 0;
  }

  for (size_t i = 0; i < length; i++) {
    char ch = name[i];
    if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_')) {
      return 0;
    }
  }
  return 1;
}

static int valid_password(const char *password) {
  size_t length = strlen(password);
  return length >= 8 && length <= PASSWORD_MAX;
}

static int find_account_id(const char *name) {
  for (int i = 0; i < account_count; i++) {
    if (strcmp(accounts[i].name, name) == 0) {
      return i + 1;
    }
  }
  return 0;
}

static struct client *find_client_by_account_id(int account_id) {
  for (int i = 0; i < MAX_CLIENTS; i++) {
    if (clients[i].fd >= 0 && !clients[i].read_closed && clients[i].account_id == account_id) {
      return &clients[i];
    }
  }
  return NULL;
}

static void queue_account_event(int recipient_id, const char *event, int sender_id) {
  struct client *recipient = find_client_by_account_id(recipient_id);
  if (recipient == NULL) {
    return;
  }

  char line[sizeof("EVENT FRIEND_ACCEPTED ") + NAME_MAX_BYTES];
  snprintf(line, sizeof(line), "EVENT %s %s", event, accounts[sender_id - 1].name);
  /* Nếu hàng đợi đầy, FRIENDS và REQUESTS vẫn trả về trạng thái hiện tại. */
  (void)queue_line(&recipient->output, line);
}

static void notify_friends(int account_id, const char *event) {
  for (int friend_id = 1; friend_id <= account_count; friend_id++) {
    if (friends[account_id][friend_id]) {
      queue_account_event(friend_id, event, account_id);
    }
  }
}

static void logout_account(struct client *client) {
  int account_id = client->account_id;
  if (account_id == 0) {
    return;
  }
  audit("LOGOUT", client->fd, account_id);
  client->account_id = 0;
  notify_friends(account_id, "OFFLINE");
}

static int register_account(struct client *client, const char *name, const char *password) {
  if (find_account_id(name) != 0) {
    return queue_line(&client->output, "409 USER EXISTS");
  }
  if (account_count == MAX_ACCOUNTS) {
    return queue_line(&client->output, "507 ACCOUNT LIMIT");
  }
  if (queue_line(&client->output, "200 REGISTERED") < 0) {
    return -1;
  }

  strcpy(accounts[account_count].name, name);
  strcpy(accounts[account_count].password, password);
  account_count++;
  audit("REGISTER", client->fd, account_count);
  return 0;
}

static int reject_bad_credentials(struct client *client, const char *event) {
  client->auth_failures++;
  audit(event, client->fd, client->account_id);
  if (queue_line(&client->output, "403 BAD CREDENTIALS") < 0) {
    return -1;
  }
  if (client->auth_failures >= MAX_AUTH_FAILURES) {
    /* Dừng đọc để vòng select() gửi nốt phản hồi trước khi đóng. */
    leave_chat(client);
  }
  return 0;
}

static int login_account(struct client *client, const char *name, const char *password) {
  int id = find_account_id(name);
  if (id == 0 || strcmp(accounts[id - 1].password, password) != 0) {
    return reject_bad_credentials(client, "LOGIN_FAILED");
  }
  client->auth_failures = 0;

  if (find_client_by_account_id(id) != NULL) {
    return queue_line(&client->output, "409 ACCOUNT ONLINE");
  }

  char response[sizeof("200 LOGGED IN ") + NAME_MAX_BYTES];
  snprintf(response, sizeof(response), "200 LOGGED IN %s", name);
  if (queue_line(&client->output, response) < 0) {
    return -1;
  }
  client->account_id = id;
  client->offline_cursor = 0;
  audit("LOGIN", client->fd, id);
  notify_friends(id, "ONLINE");
  return 0;
}

static int change_password(struct client *client, const char *old_password, const char *new_password) {
  if (client->account_id == 0) {
    return queue_line(&client->output, "401 LOGIN REQUIRED");
  }
  if (!valid_password(new_password)) {
    return queue_line(&client->output, "400 PASSWORD LENGTH 8..128");
  }

  struct account *account = &accounts[client->account_id - 1];
  if (strcmp(account->password, old_password) != 0) {
    return reject_bad_credentials(client, "PASSWORD_CHANGE_FAILED");
  }
  if (queue_line(&client->output, "200 PASSWORD CHANGED") < 0) {
    return -1;
  }
  strcpy(account->password, new_password);
  client->auth_failures = 0;
  audit("PASSWORD_CHANGED", client->fd, client->account_id);
  return 0;
}

static int is_command(const char *line, const char *command) {
  size_t length = strlen(command);
  return strncmp(line, command, length) == 0 && (line[length] == ' ' || line[length] == '\0');
}

static int has_control_character(const char *line) {
  for (size_t i = 0; line[i] != '\0'; i++) {
    unsigned char ch = (unsigned char)line[i];
    if (ch < 32 || ch == 127) {
      return 1;
    }
  }
  return 0;
}

static unsigned long parse_message_id(const char *text) {
  if (text == NULL) {
    return 0;
  }
  for (const char *p = text; *p != '\0'; p++) {
    if (*p < '0' || *p > '9') {
      return 0;
    }
  }
  errno = 0;
  unsigned long id = strtoul(text, NULL, 10);
  return errno == 0 ? id : 0;
}

static int handle_offline_command(struct client *client, char *line) {
  if (has_control_character(line)) {
    return queue_line(&client->output, "400 CONTROL CHARACTER");
  }
  if (client->account_id == 0) {
    return queue_line(&client->output, "401 LOGIN REQUIRED");
  }

  char *command = strtok(line, " ");
  char *argument = strtok(NULL, " ");
  if (strcmp(command, "ACK") == 0) {
    unsigned long id = parse_message_id(argument);
    if (id == 0 || strtok(NULL, " ") != NULL) {
      return queue_line(&client->output, "400 INVALID MESSAGE ID");
    }
    return acknowledge_offline_message(client, id);
  }
  if (argument != NULL) {
    return queue_line(&client->output, "400 SYNTAX");
  }

  char response[64];
  int count = pending_message_count(client->account_id);
  if (strcmp(command, "FETCH") == 0) {
    snprintf(response, sizeof(response), "200 FETCH PENDING %d", count);
    client->offline_cursor = 0;
  } else {
    snprintf(response, sizeof(response), "200 INBOX %d", count);
  }
  return queue_line(&client->output, response);
}

static int handle_account_command(struct client *client, char *line) {
  if (has_control_character(line)) {
    return queue_line(&client->output, "400 CONTROL CHARACTER");
  }

  char *command = strtok(line, " ");
  char *first = strtok(NULL, " ");
  if (strcmp(command, "LOGOUT") == 0) {
    if (first != NULL) {
      return queue_line(&client->output, "400 SYNTAX");
    }
    if (client->account_id == 0) {
      return queue_line(&client->output, "401 LOGIN REQUIRED");
    }
    if (queue_line(&client->output, "200 LOGGED OUT") < 0) {
      return -1;
    }
    logout_account(client);
    return 0;
  }

  char *second = strtok(NULL, " ");
  int registering = strcmp(command, "REGISTER") == 0;
  if (first == NULL || second == NULL || strtok(NULL, " ") != NULL) {
    return queue_line(&client->output, registering ? "400 INVALID ACCOUNT INPUT" : "400 SYNTAX");
  }
  if (strcmp(command, "PASSWD") == 0) {
    return change_password(client, first, second);
  }
  if (client->account_id != 0) {
    return queue_line(&client->output, "409 ALREADY LOGGED IN");
  }
  if (!valid_name(first) || !valid_password(second)) {
    return queue_line(&client->output, "400 INVALID ACCOUNT INPUT");
  }
  if (registering) {
    return register_account(client, first, second);
  }
  return login_account(client, first, second);
}

static int add_friend_request(struct client *sender, int recipient_id) {
  int sender_id = sender->account_id;
  if (friend_requests[sender_id][recipient_id] || friend_requests[recipient_id][sender_id]) {
    return queue_line(&sender->output, "409 INVITATION EXISTS");
  }
  if (queue_line(&sender->output, "200 INVITED") < 0) {
    return -1;
  }
  friend_requests[sender_id][recipient_id] = 1;
  audit("FRIEND_REQUEST", sender->fd, sender_id);
  queue_account_event(recipient_id, "FRIEND_REQUEST", sender_id);
  return 0;
}

static int answer_friend_request(struct client *client, int sender_id, int accepted) {
  int account_id = client->account_id;
  if (!friend_requests[sender_id][account_id]) {
    return queue_line(&client->output, "404 NO INVITATION");
  }
  if (queue_line(&client->output, accepted ? "200 ACCEPTED" : "200 REJECTED") < 0) {
    return -1;
  }

  friend_requests[sender_id][account_id] = 0;
  if (accepted) {
    friends[account_id][sender_id] = 1;
    friends[sender_id][account_id] = 1;
  }
  const char *event = accepted ? "FRIEND_ACCEPTED" : "FRIEND_REJECTED";
  audit(event, client->fd, account_id);
  queue_account_event(sender_id, event, account_id);
  return 0;
}

static int unfriend_account(struct client *client, int friend_id) {
  int account_id = client->account_id;
  if (!friends[account_id][friend_id]) {
    return queue_line(&client->output, "404 NOT FRIENDS");
  }
  if (queue_line(&client->output, "200 UNFRIENDED") < 0) {
    return -1;
  }

  friends[account_id][friend_id] = 0;
  friends[friend_id][account_id] = 0;
  purge_offline_pair(account_id, friend_id);
  audit("UNFRIENDED", client->fd, account_id);
  queue_account_event(friend_id, "UNFRIENDED", account_id);
  return 0;
}

static int list_friend_requests(struct client *client) {
  char response[sizeof("ITEM REQUEST ") + NAME_MAX_BYTES];
  for (int sender_id = 1; sender_id <= account_count; sender_id++) {
    if (!friend_requests[sender_id][client->account_id]) {
      continue;
    }
    snprintf(response, sizeof(response), "ITEM REQUEST %s", accounts[sender_id - 1].name);
    if (queue_line(&client->output, response) < 0) {
      return -1;
    }
  }
  return queue_line(&client->output, "200 END");
}

static int list_friends(struct client *client) {
  char response[sizeof("ITEM FRIEND ") + NAME_MAX_BYTES + sizeof(" OFFLINE")];
  for (int friend_id = 1; friend_id <= account_count; friend_id++) {
    if (!friends[client->account_id][friend_id]) {
      continue;
    }
    const char *status = find_client_by_account_id(friend_id) != NULL ? "ONLINE" : "OFFLINE";
    snprintf(response, sizeof(response), "ITEM FRIEND %s %s", accounts[friend_id - 1].name, status);
    if (queue_line(&client->output, response) < 0) {
      return -1;
    }
  }
  return queue_line(&client->output, "200 END");
}

static int handle_friend_command(struct client *client, char *line) {
  if (has_control_character(line)) {
    return queue_line(&client->output, "400 CONTROL CHARACTER");
  }
  if (client->account_id == 0) {
    return queue_line(&client->output, "401 LOGIN REQUIRED");
  }

  char *command = strtok(line, " ");
  char *name = strtok(NULL, " ");
  int listing_requests = strcmp(command, "REQUESTS") == 0;
  if (listing_requests || strcmp(command, "FRIENDS") == 0) {
    if (name != NULL) {
      return queue_line(&client->output, "400 SYNTAX");
    }
    return listing_requests ? list_friend_requests(client) : list_friends(client);
  }
  if (name == NULL || strtok(NULL, " ") != NULL) {
    return queue_line(&client->output, "400 SYNTAX");
  }

  int target_id = find_account_id(name);
  if (target_id == 0) {
    return queue_line(&client->output, "404 NO USER");
  }
  if (target_id == client->account_id) {
    return queue_line(&client->output, "400 SELF REQUEST");
  }
  if (strcmp(command, "UNFRIEND") == 0) {
    return unfriend_account(client, target_id);
  }
  if (friends[client->account_id][target_id]) {
    return queue_line(&client->output, "409 ALREADY FRIENDS");
  }
  if (strcmp(command, "ADD") == 0) {
    return add_friend_request(client, target_id);
  }
  return answer_friend_request(client, target_id, strcmp(command, "ACCEPT") == 0);
}

static struct chat_group *find_group(const char *name) {
  for (int i = 0; i < MAX_GROUPS; i++) {
    if (groups[i].name[0] != '\0' && strcmp(groups[i].name, name) == 0) {
      return &groups[i];
    }
  }
  return NULL;
}

static int create_group(struct client *client, const char *name) {
  if (!valid_name(name)) {
    return queue_line(&client->output, "400 INVALID GROUP NAME");
  }
  if (find_group(name) != NULL) {
    return queue_line(&client->output, "409 GROUP EXISTS");
  }

  for (int i = 0; i < MAX_GROUPS; i++) {
    struct chat_group *group = &groups[i];
    if (group->name[0] != '\0') {
      continue;
    }

    char response[sizeof("200 GROUP CREATED ") + NAME_MAX_BYTES];
    snprintf(response, sizeof(response), "200 GROUP CREATED %s", name);
    if (queue_line(&client->output, response) < 0) {
      return -1;
    }

    memset(group, 0, sizeof(*group));
    strcpy(group->name, name);
    group->owner_id = client->account_id;
    group->members[client->account_id] = 1;
    audit("GROUP_CREATED", client->fd, client->account_id);
    return 0;
  }
  return queue_line(&client->output, "507 GROUP LIMIT");
}

static int group_size(const struct chat_group *group) {
  int count = 0;
  for (int id = 1; id <= account_count; id++) {
    if (group->members[id]) {
      count++;
    }
  }
  return count;
}

static int notify_group_members(const struct chat_group *group, int sender_id, const char *event) {
  int delivered = 0;
  for (int id = 1; id <= account_count; id++) {
    if (!group->members[id] || id == sender_id) {
      continue;
    }
    struct client *peer = find_client_by_account_id(id);
    if (peer != NULL && queue_line(&peer->output, event) == 0) {
      delivered++;
    }
  }
  return delivered;
}

static int invite_group_member(struct client *client, struct chat_group *group, int target_id) {
  if (group->owner_id != client->account_id) {
    return queue_line(&client->output, "403 OWNER REQUIRED");
  }
  if (group->members[target_id]) {
    return queue_line(&client->output, "409 ALREADY MEMBER");
  }
  if (group->invitations[target_id]) {
    return queue_line(&client->output, "409 GROUP INVITATION EXISTS");
  }
  /* Giống MSG: chỉ mời được người đã là bạn bè, người lạ không gửi lời mời vào nhóm được. */
  if (!friends[client->account_id][target_id]) {
    return queue_line(&client->output, "403 FRIEND REQUIRED");
  }
  if (group_size(group) >= MAX_GROUP_MEMBERS) {
    return queue_line(&client->output, "507 GROUP FULL");
  }
  if (queue_line(&client->output, "200 GROUP INVITED") < 0) {
    return -1;
  }

  group->invitations[target_id] = 1;
  struct client *peer = find_client_by_account_id(target_id);
  if (peer != NULL) {
    char event[sizeof("EVENT GROUP_INVITED ") + 2 * NAME_MAX_BYTES + 1];
    snprintf(event, sizeof(event), "EVENT GROUP_INVITED %s %s",
             group->name, accounts[client->account_id - 1].name);
    (void)queue_line(&peer->output, event);
  }
  audit("GROUP_INVITED", client->fd, client->account_id);
  return 0;
}

static int answer_group_invitation(struct client *client, struct chat_group *group, int reject) {
  int id = client->account_id;
  if (!group->invitations[id]) {
    return queue_line(&client->output, "403 GROUP INVITATION REQUIRED");
  }

  if (reject) {
    if (queue_line(&client->output, "200 GROUP REJECTED") < 0) {
      return -1;
    }
    group->invitations[id] = 0;
    audit("GROUP_REJECTED", client->fd, id);
    return 0;
  }

  if (group_size(group) >= MAX_GROUP_MEMBERS) {
    return queue_line(&client->output, "507 GROUP FULL");
  }
  char response[sizeof("200 GROUP JOINED ") + NAME_MAX_BYTES];
  snprintf(response, sizeof(response), "200 GROUP JOINED %s", group->name);
  if (queue_line(&client->output, response) < 0) {
    return -1;
  }

  group->invitations[id] = 0;
  group->members[id] = 1;
  char event[sizeof("EVENT GROUP_JOINED ") + 2 * NAME_MAX_BYTES + 1];
  snprintf(event, sizeof(event), "EVENT GROUP_JOINED %s %s", group->name, accounts[id - 1].name);
  notify_group_members(group, id, event);
  audit("GROUP_JOINED", client->fd, id);
  return 0;
}

static int kick_group_member(struct client *client, struct chat_group *group, int target_id) {
  if (group->owner_id != client->account_id) {
    return queue_line(&client->output, "403 OWNER REQUIRED");
  }
  if (!group->members[target_id]) {
    return queue_line(&client->output, "404 NOT GROUP MEMBER");
  }
  if (target_id == group->owner_id) {
    return queue_line(&client->output, "403 OWNER MUST LEAVE");
  }
  if (queue_line(&client->output, "200 GROUP KICKED") < 0) {
    return -1;
  }

  group->members[target_id] = 0;
  group->invitations[target_id] = 0;
  char event[sizeof("EVENT GROUP_KICKED ") + 2 * NAME_MAX_BYTES + 1];
  snprintf(event, sizeof(event), "EVENT GROUP_KICKED %s %s", group->name, accounts[target_id - 1].name);

  struct client *peer = find_client_by_account_id(target_id);
  if (peer != NULL) {
    (void)queue_line(&peer->output, event);
  }
  notify_group_members(group, client->account_id, event);
  audit("GROUP_KICKED", client->fd, client->account_id);
  return 0;
}

static int leave_group(struct client *client, struct chat_group *group) {
  int id = client->account_id;
  if (!group->members[id]) {
    return queue_line(&client->output, "403 GROUP MEMBER REQUIRED");
  }
  if (queue_line(&client->output, "200 GROUP LEFT") < 0) {
    return -1;
  }

  group->members[id] = 0;
  group->invitations[id] = 0;
  char event[sizeof("EVENT GROUP_OWNER ") + 2 * NAME_MAX_BYTES + 1];
  snprintf(event, sizeof(event), "EVENT GROUP_LEFT %s %s", group->name, accounts[id - 1].name);
  notify_group_members(group, id, event);

  if (group_size(group) == 0) {
    memset(group, 0, sizeof(*group));
  } else if (group->owner_id == id) {
    /* Duyệt từ mã nhỏ nhất để chọn chủ mới trong số thành viên còn lại. */
    for (int member_id = 1; member_id <= account_count; member_id++) {
      if (group->members[member_id]) {
        group->owner_id = member_id;
        snprintf(event, sizeof(event), "EVENT GROUP_OWNER %s %s",
                 group->name, accounts[member_id - 1].name);
        notify_group_members(group, 0, event);
        break;
      }
    }
  }
  audit("GROUP_LEFT", client->fd, id);
  return 0;
}

static int list_my_groups(struct client *client) {
  int id = client->account_id;
  char response[sizeof("ITEM GROUP_INVITE ") + 2 * NAME_MAX_BYTES + 1];
  for (int i = 0; i < MAX_GROUPS; i++) {
    const struct chat_group *group = &groups[i];
    if (group->members[id]) {
      const char *role = group->owner_id == id ? "OWNER" : "MEMBER";
      snprintf(response, sizeof(response), "ITEM GROUP %s %s %d", group->name, role, group_size(group));
    } else if (group->invitations[id]) {
      snprintf(response, sizeof(response), "ITEM GROUP_INVITE %s %s",
               group->name, accounts[group->owner_id - 1].name);
    } else {
      continue;
    }
    if (queue_line(&client->output, response) < 0) {
      return -1;
    }
  }
  return queue_line(&client->output, "200 END");
}

static int list_group_members(struct client *client, const struct chat_group *group) {
  if (!group->members[client->account_id]) {
    return queue_line(&client->output, "403 GROUP MEMBER REQUIRED");
  }

  char response[64];
  for (int id = 1; id <= account_count; id++) {
    if (!group->members[id]) {
      continue;
    }
    const char *role = group->owner_id == id ? "OWNER" : "MEMBER";
    const char *status = find_client_by_account_id(id) != NULL ? "ONLINE" : "OFFLINE";
    snprintf(response, sizeof(response), "ITEM MEMBER %s %s %s", accounts[id - 1].name, role, status);
    if (queue_line(&client->output, response) < 0) {
      return -1;
    }
  }
  return queue_line(&client->output, "200 END");
}

/* Tách tên đích, giữ nguyên các dấu cách bên trong nội dung. */
static char *split_message_body(char *name) {
  char *body = strchr(name, ' ');
  if (body == NULL) {
    return name + strlen(name);
  }
  *body = '\0';
  body++;
  while (*body == ' ') {
    body++;
  }
  return body;
}

static int send_group_message(struct client *client, const struct chat_group *group, const char *body) {
  int id = client->account_id;
  if (!group->members[id]) {
    return queue_line(&client->output, "403 GROUP MEMBER REQUIRED");
  }
  if (*body == '\0' || strlen(body) > MESSAGE_MAX) {
    return queue_line(&client->output, "400 MESSAGE LENGTH");
  }

  char event[sizeof("EVENT GROUP_MSG ") + 2 * NAME_MAX_BYTES + 2 + MESSAGE_MAX];
  snprintf(event, sizeof(event), "EVENT GROUP_MSG %s %s %s", group->name, accounts[id - 1].name, body);
  int delivered = notify_group_members(group, id, event);
  audit("GROUP_MESSAGE", client->fd, id);

  char response[64];
  snprintf(response, sizeof(response), "200 GROUP SENT %d", delivered);
  return queue_line(&client->output, response);
}

static int handle_group_command(struct client *client, char *line) {
  if (has_control_character(line)) {
    return queue_line(&client->output, "400 CONTROL CHARACTER");
  }
  if (client->account_id == 0) {
    return queue_line(&client->output, "401 LOGIN REQUIRED");
  }

  if (is_command(line, "GMSG")) {
    char *name = line + sizeof("GMSG") - 1;
    while (*name == ' ') {
      name++;
    }
    if (*name == '\0') {
      return queue_line(&client->output, "400 SYNTAX");
    }
    char *body = split_message_body(name);
    const struct chat_group *group = find_group(name);
    if (group == NULL) {
      return queue_line(&client->output, "404 NO GROUP");
    }
    return send_group_message(client, group, body);
  }

  char *command = strtok(line, " ");
  char *name = strtok(NULL, " ");
  if (strcmp(command, "GROUPS") == 0) {
    if (name != NULL) {
      return queue_line(&client->output, "400 SYNTAX");
    }
    return list_my_groups(client);
  }
  int needs_target = strcmp(command, "GINVITE") == 0 || strcmp(command, "GKICK") == 0;
  char *target_name = needs_target ? strtok(NULL, " ") : NULL;
  if (name == NULL || (needs_target && target_name == NULL) || strtok(NULL, " ") != NULL) {
    return queue_line(&client->output, "400 SYNTAX");
  }
  if (strcmp(command, "GCREATE") == 0) {
    return create_group(client, name);
  }

  struct chat_group *group = find_group(name);
  if (group == NULL) {
    return queue_line(&client->output, "404 NO GROUP");
  }
  if (strcmp(command, "GMEMBERS") == 0) {
    return list_group_members(client, group);
  }
  if (strcmp(command, "GLEAVE") == 0) {
    return leave_group(client, group);
  }
  if (needs_target) {
    int target_id = find_account_id(target_name);
    if (target_id == 0) {
      return queue_line(&client->output, "404 NO USER");
    }
    if (strcmp(command, "GKICK") == 0) {
      return kick_group_member(client, group, target_id);
    }
    return invite_group_member(client, group, target_id);
  }
  return answer_group_invitation(client, group, strcmp(command, "GREJECT") == 0);
}

static int queue_chat_event(struct client *sender, struct client *recipient,
                            const char *event, const char *response, const char *activity) {
  size_t previous_size = recipient->output.used;
  if (queue_line(&recipient->output, event) < 0) {
    return queue_line(&sender->output, "503 RECIPIENT TOO SLOW");
  }
  if (queue_line(&sender->output, response) < 0) {
    /* Bỏ sự kiện vừa xếp nếu hàng đợi người gửi đã hết chỗ cho phản hồi. */
    recipient->output.used = previous_size;
    return -1;
  }
  audit(activity, sender->fd, sender->account_id);
  return 0;
}

static int handle_direct_command(struct client *sender, char *line) {
  if (has_control_character(line)) {
    return queue_line(&sender->output, "400 CONTROL CHARACTER");
  }
  int sender_id = sender->account_id;
  if (sender_id == 0) {
    return queue_line(&sender->output, "401 LOGIN REQUIRED");
  }

  int ending = is_command(line, "ENDCHAT");
  char *name = strchr(line, ' ');
  if (name == NULL) {
    return queue_line(&sender->output, "400 SYNTAX OR MESSAGE LENGTH");
  }
  while (*name == ' ') {
    name++;
  }

  char *message = split_message_body(name);
  size_t length = strlen(message);
  if (*name == '\0' || (ending && length != 0) ||
      (!ending && (length == 0 || length > MESSAGE_MAX))) {
    return queue_line(&sender->output, "400 SYNTAX OR MESSAGE LENGTH");
  }

  int recipient_id = find_account_id(name);
  if (recipient_id == 0) {
    return queue_line(&sender->output, "404 NO USER");
  }
  if (!friends[sender_id][recipient_id]) {
    return queue_line(&sender->output, "403 FRIEND REQUIRED");
  }

  struct client *recipient = find_client_by_account_id(recipient_id);
  if (recipient == NULL) {
    if (ending) {
      return queue_line(&sender->output, "409 USER OFFLINE");
    }
    return enqueue_offline_message(sender, recipient_id, message);
  }

  const char *sender_name = accounts[sender_id - 1].name;
  char event[sizeof("EVENT DM ") + NAME_MAX_BYTES + 1 + MESSAGE_MAX];
  if (ending) {
    snprintf(event, sizeof(event), "EVENT CHAT_ENDED %s", sender_name);
    return queue_chat_event(sender, recipient, event, "200 CHAT ENDED", "CHAT_ENDED");
  }
  snprintf(event, sizeof(event), "EVENT DM %s %s", sender_name, message);
  return queue_chat_event(sender, recipient, event, "200 SENT", "DIRECT_MESSAGE");
}

static int join_client(struct client *client, const char *name) {
  if (!valid_name(name)) {
    return queue_line(&client->output, "400 INVALID NICKNAME");
  }

  if (client->nickname[0] != '\0' || find_client_by_name(name) != NULL) {
    return queue_line(&client->output, "409 NAME IN USE");
  }

  if (queue_line(&client->output, "200 JOINED") < 0) {
    return -1;
  }

  strcpy(client->nickname, name);
  return 0;
}

static int list_joined_clients(struct client *requester) {
  char response[sizeof("ITEM USER ") + NAME_MAX_BYTES];

  for (int i = 0; i < MAX_CLIENTS; i++) {
    struct client *peer = &clients[i];
    if (peer->fd < 0 || peer->read_closed || peer->nickname[0] == '\0') {
      continue;
    }

    snprintf(response, sizeof(response), "ITEM USER %s", peer->nickname);
    if (queue_line(&requester->output, response) < 0) {
      return -1;
    }
  }

  return queue_line(&requester->output, "200 END");
}

static int send_private_message(struct client *sender, char *args) {
  /* Dấu cách đầu tiên tách nickname đích khỏi phần nội dung. */
  char *message = strchr(args, ' ');
  if (message == NULL || message == args) {
    return queue_line(&sender->output, "400 SYNTAX");
  }
  *message = '\0';
  message++;

  size_t length = strlen(message);
  if (length == 0 || length > MESSAGE_MAX) {
    return queue_line(&sender->output, "400 MESSAGE LENGTH");
  }

  struct client *recipient = find_client_by_name(args);
  if (recipient == NULL) {
    return queue_line(&sender->output, "404 NO USER");
  }

  char event[LINE_MAX_BYTES + 1];
  snprintf(event, sizeof(event), "EVENT PMSG %s %s", sender->nickname, message);
  return queue_chat_event(sender, recipient, event, "200 SENT", "PRIVATE_MESSAGE");
}

static void leave_chat(struct client *client) {
  client->read_closed = 1;
  logout_account(client);
  if (client->nickname[0] == '\0') {
    return;
  }

  char event[sizeof("EVENT LEFT ") + NAME_MAX_BYTES];
  snprintf(event, sizeof(event), "EVENT LEFT %s", client->nickname);
  /* Giải phóng nickname khi rời chat để chỉ phát thông báo một lần. */
  client->nickname[0] = '\0';

  for (int i = 0; i < MAX_CLIENTS; i++) {
    struct client *peer = &clients[i];
    if (peer->fd < 0 || peer->read_closed || peer->nickname[0] == '\0') {
      continue;
    }
    (void)queue_line(&peer->output, event);
  }
}

static int read_client(struct client *client) {
  char buffer[BUFFER_SIZE];
  ssize_t received = recv(client->fd, buffer, sizeof(buffer), 0);

  if (received < 0) {
    if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
      return 0;
    }
    perror("recv");
    return -1;
  }

  if (received == 0) {
    if (client->input.used > 0 || client->input.saw_cr) {
      audit("INVALID_FRAME", client->fd, client->account_id);
      return -1;
    }
    /* Client đóng chiều gửi, server vẫn gửi nốt phản hồi đang chờ. */
    leave_chat(client);
    return 0;
  }

  client->last_activity_ms = monotonic_milliseconds();
  if (client->last_activity_ms < 0) {
    return -1;
  }

  /* Mỗi socket giữ riêng phần dòng còn dang dở giữa các lần recv(). */
  for (ssize_t i = 0; i < received; i++) {
    int result = read_line_byte(&client->input, buffer[i]);
    if (result < 0) {
      audit("INVALID_FRAME", client->fd, client->account_id);
      return -1;
    }
    if (result == 1) {
      const char *line = client->input.data;
      if (strcmp(line, "QUIT") == 0) {
        if (queue_line(&client->output, "200 BYE") < 0) {
          return -1;
        }
        leave_chat(client);
        return 0; /* Dừng xử lý các lệnh sau QUIT trong lần đọc này. */
      }

      if (strncmp(line, "JOIN ", 5) == 0) {
        if (join_client(client, line + 5) < 0) {
          return -1;
        }
        continue;
      }

      const char *response = "400 UNKNOWN COMMAND";
      if (strcmp(line, "PING") == 0) {
        response = "200 PONG";
      } else if (strncmp(line, "ECHO ", 5) == 0) {
        response = line + 5;
      } else if (strcmp(line, "JOIN") == 0) {
        response = "400 INVALID NICKNAME";
      } else if (is_command(line, "REGISTER") || is_command(line, "LOGIN") ||
                 is_command(line, "LOGOUT") || is_command(line, "PASSWD")) {
        if (handle_account_command(client, client->input.data) < 0) {
          return -1;
        }
        if (client->read_closed) {
          return 0;
        }
        continue;
      } else if (is_command(line, "ADD") || is_command(line, "REQUESTS") ||
                 is_command(line, "ACCEPT") || is_command(line, "REJECT") ||
                 is_command(line, "UNFRIEND") || is_command(line, "FRIENDS")) {
        if (handle_friend_command(client, client->input.data) < 0) {
          return -1;
        }
        continue;
      } else if (is_command(line, "MSG") || is_command(line, "ENDCHAT")) {
        if (handle_direct_command(client, client->input.data) < 0) {
          return -1;
        }
        continue;
      } else if (is_command(line, "INBOX") || is_command(line, "FETCH") || is_command(line, "ACK")) {
        if (handle_offline_command(client, client->input.data) < 0) {
          return -1;
        }
        continue;
      } else if (is_command(line, "GCREATE") || is_command(line, "GROUPS") ||
                 is_command(line, "GMEMBERS") || is_command(line, "GINVITE") ||
                 is_command(line, "GJOIN") || is_command(line, "GREJECT") ||
                 is_command(line, "GKICK") || is_command(line, "GLEAVE") ||
                 is_command(line, "GMSG")) {
        if (handle_group_command(client, client->input.data) < 0) {
          return -1;
        }
        continue;
      } else if (*line != '\0' && client->nickname[0] == '\0') {
        response = "401 JOIN REQUIRED";
      } else if (strcmp(line, "WHO") == 0) {
        if (list_joined_clients(client) < 0) {
          return -1;
        }
        continue;
      } else if (strncmp(line, "PMSG ", 5) == 0) {
        if (send_private_message(client, client->input.data + 5) < 0) {
          return -1;
        }
        continue;
      } else if (strcmp(line, "PMSG") == 0) {
        response = "400 SYNTAX";
      }
      if (queue_line(&client->output, response) < 0) {
        return -1;
      }
    }
  }

  return 0;
}

static void close_client(struct client *client) {
  leave_chat(client);
  audit("DISCONNECT", client->fd, 0);
  printf("Client %d disconnected!\n", client->fd);
  close(client->fd);
  client->fd = -1;
}

int main(void) {
  if(signal(SIGINT, handle_stop) == SIG_ERR || signal(SIGTERM, handle_stop) == SIG_ERR) {
    perror("signal");
    return EXIT_FAILURE;
  }

  /* 1. Tạo socket lắng nghe */
  int listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

  if(listener < 0) {
    perror("socket");
    return EXIT_FAILURE;
  }

  if (listener >= FD_SETSIZE) {
    fprintf(stderr, "Listener fd exceeds select() limit\n");
    close(listener);
    return EXIT_FAILURE;
  }
  if (set_nonblocking(listener) < 0) {
    perror("set_nonblocking listener");
    close(listener);
    return EXIT_FAILURE;
  }

  /* Cho phép bind lại cổng ngay khi vừa tắt server */
  int reuse = 1;
  setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

  /* 2. Gắn socket vào địa chỉ và cổng */
  struct sockaddr_in server_addr;
  memset(&server_addr, 0, sizeof(server_addr));

  server_addr.sin_family = AF_INET;
  server_addr.sin_port = htons(PORT);
  server_addr.sin_addr.s_addr = INADDR_ANY;

  if(bind(listener, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
    perror("bind");
    close(listener);
    return EXIT_FAILURE;
  }

  /* 3. Bắt đầu lắng nghe */
  if(listen(listener, 5) < 0) {
    perror("listen");
    close(listener);
    return EXIT_FAILURE;
  }

  const char *log_path = getenv("CHAT_LOG");
  if (log_path == NULL || log_path[0] == '\0') {
    log_path = "server.log";
  }
  log_file = fopen(log_path, "a");
  if (log_file == NULL) {
    perror("open audit log");
    close(listener);
    return EXIT_FAILURE;
  }
  if (audit("SERVER_START", -1, 0) < 0) {
    fclose(log_file);
    close(listener);
    return EXIT_FAILURE;
  }

  printf("Server is listening on port %d...\n", PORT);

  /* 4. Đánh dấu các ô client đang trống. */
  for(int i = 0; i < MAX_CLIENTS; i++) {
    clients[i].fd = -1;
  }

  int guest_seconds = read_timeout_seconds("CHAT_GUEST_SECONDS", 120);
  int idle_seconds = read_timeout_seconds("CHAT_IDLE_SECONDS", 900);
  int write_seconds = read_timeout_seconds("CHAT_WRITE_SECONDS", 30);
  int exit_status = EXIT_SUCCESS;

  while(!stop_requested) {
    /* 5. Theo dõi đọc và chỉ theo dõi ghi khi còn dữ liệu chờ. */
    fd_set read_fds, write_fds;
    FD_ZERO(&read_fds);
    FD_ZERO(&write_fds);
    FD_SET(listener, &read_fds);
    int max_fd = listener;

    for (int i = 0; i < MAX_CLIENTS; i++) {
      struct client *client = &clients[i];
      if (client->fd < 0) {
        continue;
      }
      pump_offline_messages(client);
      if (!client->read_closed) {
        FD_SET(client->fd, &read_fds);
      }
      if (client->output.used > 0) {
        FD_SET(client->fd, &write_fds);
      }
      if (client->fd > max_fd) {
        max_fd = client->fd;
      }
    }

    struct timeval timeout = {1, 0};
    int activity = select(max_fd + 1, &read_fds, &write_fds, NULL, &timeout);

    if(activity < 0) {
      if(errno == EINTR) {
        continue;
      }

      perror("select");
      exit_status = EXIT_FAILURE;
      break;
    }

    if(stop_requested) {
      break;
    }

    /* Kiểm tra timeout cả khi select() hết một giây mà không có dữ liệu. */
    long long now_ms = monotonic_milliseconds();
    if (now_ms < 0) {
      exit_status = EXIT_FAILURE;
      break;
    }

    /* 7. Gửi phản hồi đang chờ rồi đọc dữ liệu mới nếu socket sẵn sàng. */
    for (int i = 0; i < MAX_CLIENTS && !stop_requested; i++) {
      struct client *client = &clients[i];
      if (client->fd < 0) {
        continue;
      }

      if (FD_ISSET(client->fd, &write_fds) &&
          flush_queue(client->fd, &client->output) < 0) {
        close_client(client);
        continue;
      }

      if (client->output.used > 0 &&
          now_ms - client->output.write_progress_ms >= write_seconds * 1000LL) {
        audit("WRITE_TIMEOUT", client->fd, client->account_id);
        close_client(client);
        continue;
      }

      if (FD_ISSET(client->fd, &read_fds) && read_client(client) < 0) {
        close_client(client);
        continue;
      }

      if (client->read_closed) {
        if (client->output.used == 0) {
          close_client(client);
        }
        continue;
      }

      int limit_seconds = client->account_id == 0 ? guest_seconds : idle_seconds;
      if (now_ms - client->last_activity_ms >= limit_seconds * 1000LL) {
        audit("IDLE_TIMEOUT", client->fd, client->account_id);
        close_client(client);
      }
    }

    /* 8. Đưa kết nối mới vào vòng select() kế tiếp. */
    if (!stop_requested && FD_ISSET(listener, &read_fds)) {
      int client_socket = accept(listener, NULL, NULL);
      if (client_socket < 0) {
        if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
          perror("accept");
        }
        continue;
      }
      if (client_socket >= FD_SETSIZE) {
        fprintf(stderr, "Client fd exceeds select() limit\n");
        close(client_socket);
        continue;
      }

      int slot = -1;
      for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd == -1) {
          slot = i;
          break;
        }
      }

      if (slot == -1) {
        printf("Server is full, reject client %d\n", client_socket);
        close(client_socket);
      } else if (set_nonblocking(client_socket) < 0) {
        perror("set_nonblocking client");
        close(client_socket);
      } else {
        long long connected_ms = monotonic_milliseconds();
        if (connected_ms < 0) {
          close(client_socket);
          exit_status = EXIT_FAILURE;
          break;
        }
        memset(&clients[slot], 0, sizeof(clients[slot]));
        clients[slot].fd = client_socket;
        clients[slot].last_activity_ms = connected_ms;
        audit("CONNECT", client_socket, 0);
        printf("Client %d connected!\n", client_socket);
      }
    }
  }

  for(int i = 0; i < MAX_CLIENTS; i++) {
    if(clients[i].fd != -1) {
      close_client(&clients[i]);
    }
  }

  close(listener);
  if (audit("SERVER_STOP", -1, 0) < 0) {
    exit_status = EXIT_FAILURE;
  }
  if (fclose(log_file) == EOF) {
    perror("close audit log");
    exit_status = EXIT_FAILURE;
  }

  return exit_status;
}
