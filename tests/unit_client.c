/* Kiểm tra trực tiếp hàm client với socket thật và syscall giả lập lỗi có kiểm soát. */
#define main client_entry
#ifndef CLIENT_SOURCE
#define CLIENT_SOURCE "../../commit-theo-file/tuan-06-tong-hop/nguoi-b/B05-client.c"
#endif
#include CLIENT_SOURCE
#undef main
#include <assert.h>
#include <stdarg.h>

static int simulated_connect, select_result, connect_error, option_error, fcntl_error, socket_error, signal_error;
static int loop_case, loop_round;
int __real_connect(int, const struct sockaddr *, socklen_t);
int __real_select(int, fd_set *, fd_set *, fd_set *, struct timeval *);
int __real_getsockopt(int, int, int, void *, socklen_t *);
int __real_fcntl(int, int, ...);
int __real_socket(int, int, int);
int __real_sigaction(int, const struct sigaction *, struct sigaction *);
ssize_t __real_read(int, void *, size_t);
ssize_t __real_recv(int, void *, size_t, int);
ssize_t __real_send(int, const void *, size_t, int);
int __real_shutdown(int,int);

int __wrap_connect(int fd, const struct sockaddr *address, socklen_t length)
{
    if (!simulated_connect) return __real_connect(fd, address, length);
    if (connect_error) { errno = connect_error; return -1; }
    return 0;
}
int __wrap_select(int n, fd_set *r, fd_set *w, fd_set *e, struct timeval *timeout)
{
    if (loop_case) {
        ++loop_round;
        if (loop_case==1) { errno=loop_round==1 ? EINTR : EINVAL; return -1; }
        if (r) FD_ZERO(r);
        if (w) FD_ZERO(w);
        if (loop_case>=9) {
            if ((loop_case==9 && (loop_round==1 || loop_round==4)) ||
                (loop_case==10 && loop_round<=2)) FD_SET(STDIN_FILENO,r);
            else if ((loop_case==9 && loop_round==2) || (loop_case==10 && loop_round==3)) FD_SET(n-1,w);
            else FD_SET(n-1,r);
        }
        else if (loop_case==2 || loop_case==3) FD_SET(n-1,r);
        else if (loop_case==7 && loop_round>=3) FD_SET(n-1,w);
        else FD_SET(STDIN_FILENO,r);
        return 1;
    }
    if (!simulated_connect) return __real_select(n, r, w, e, timeout);
    if (select_result < 0) errno = EINTR;
    return select_result;
}
ssize_t __wrap_read(int fd,void *buffer,size_t size)
{
    if (!loop_case) return __real_read(fd,buffer,size);
    if (loop_case>=9 && loop_round==1) {
        size_t length=loop_case==9 ? 5 : 4;
        memcpy(buffer,"PING\n",length);return (ssize_t)length;
    }
    if (loop_case==4) { errno=EIO; return -1; }
    if (loop_case==5) { ((char *)buffer)[0]=0;return 1; }
    if (loop_case==6) { memset(buffer,'x',size);return (ssize_t)size; }
    if (loop_case==7 && loop_round==1) { memcpy(buffer,"PING",4);return 4; }
    return 0;
}
ssize_t __wrap_recv(int fd,void *buffer,size_t size,int flags)
{
    if (!loop_case) return __real_recv(fd,buffer,size,flags);
    if (loop_case>=9) {
        if ((loop_case==9 && loop_round==3) || (loop_case==10 && loop_round==4)) {
            memcpy(buffer,"200 PONG\r\n",10);return 10;
        }
        return 0;
    }
    if (loop_case==2) { errno=ECONNRESET;return -1; }
    const char bad[]="bad\n";
    assert(size>=sizeof(bad)-1);memcpy(buffer,bad,sizeof(bad)-1);return sizeof(bad)-1;
}
ssize_t __wrap_send(int fd,const void *buffer,size_t size,int flags)
{
    if (!loop_case) return __real_send(fd,buffer,size,flags);
    if (loop_case>=9) return (ssize_t)size;
    errno=EPIPE;return -1;
}
int __wrap_shutdown(int fd,int how)
{
    return loop_case>=9 ? 0 : __real_shutdown(fd,how);
}
int __wrap_getsockopt(int fd, int level, int option, void *value, socklen_t *length)
{
    if (!simulated_connect) return __real_getsockopt(fd, level, option, value, length);
    if (option_error < 0) { errno = EBADF; return -1; }
    *(int *)value = option_error;
    return 0;
}
int __wrap_fcntl(int fd, int operation, ...)
{
    if (fcntl_error) { fcntl_error = 0; errno = EBADF; return -1; }
    if (operation == F_GETFL) return __real_fcntl(fd, operation);
    va_list args; va_start(args, operation); int value = va_arg(args, int); va_end(args);
    return __real_fcntl(fd, operation, value);
}
int __wrap_socket(int domain, int type, int protocol)
{
    if (socket_error) { socket_error = 0; errno = EMFILE; return -1; }
    return __real_socket(domain, type, protocol);
}
int __wrap_sigaction(int signal, const struct sigaction *action, struct sigaction *old)
{
    if (signal_error) { signal_error = 0; errno = EINVAL; return -1; }
    return __real_sigaction(signal, action, old);
}




static void offline_client_checks(void)
{
    const char *valid[] = {"", "PING", "INBOX", "FETCH", "ACK 1", "ACK 002"};
    const char *invalid[] = {"INBOX extra", "FETCH x", "ACK", "ACK 0", "ACK -1", "ACK abc", "ACK 1 extra",
                             "ACK 999999999999999999999999999999"};
    for (size_t i = 0; i < sizeof(valid)/sizeof(valid[0]); ++i)
        assert(validate_offline_input(valid[i]));
    for (size_t i = 0; i < sizeof(invalid)/sizeof(invalid[0]); ++i)
        assert(!validate_offline_input(invalid[i]));
    struct client_state state = {0};
    assert(print_line("EVENT OFFLINE_MSG 7 alice old body", &state) == 0);
    assert(state.output.used == 7 && !memcmp(state.output.data, "ACK 7\r\n", 7));
    state.output.used = OUT_CAPACITY;
    assert(handle_offline_event("EVENT OFFLINE_MSG 8 alice no room", &state) < 0);
    state.input_done = 1;
    state.output.used = 0;
    assert(handle_offline_event("EVENT OFFLINE_MSG 8 alice after EOF", &state) == 1 && !state.output.used);
    assert(handle_offline_event("EVENT OFFLINE alice", &state) == 0); /* Sự kiện trạng thái cũ. */
    assert(handle_offline_event("EVENT OFFLINE_MSG broken", &state) < 0);
    assert(handle_offline_event("EVENT OFFLINE_MSG a alice bad", &state) < 0);
    assert(handle_offline_event("EVENT OFFLINE_MSG 0 alice bad", &state) < 0);
    assert(handle_offline_event("EVENT OFFLINE_MSG 999999999999999999999999999999 alice bad", &state) < 0);
    assert(print_line("EVENT OFFLINE_MSG 0 alice bad", &state) < 0);
    char command[] = "/ack abc";
    assert(submit_input(command, &state) == 0 && !state.output.used);
}

/* Cú pháp nhóm hợp lệ/không hợp lệ và giữ nguyên nội dung có dấu cách. */
static void group_client_checks(void)
{
    const char *good[] = {"", "PING", "GROUPS", "GCREATE room", "GJOIN room", "GREJECT room",
        "GLEAVE room", "GMEMBERS room", "GINVITE room bobby", "GKICK room bobby", "GMSG room hello there"};
    const char *bad[] = {"GROUPS extra", "GCREATE", "GCREATE Bad!", "GJOIN room extra",
        "GINVITE room", "GINVITE room Bad!", "GKICK room bobby extra", "GMSG room", "GMSG room   "};
    for (size_t i = 0; i < sizeof(good)/sizeof(good[0]); ++i)
        assert(validate_group_input(good[i]));
    for (size_t i = 0; i < sizeof(bad)/sizeof(bad[0]); ++i)
        assert(!validate_group_input(bad[i]));
    char maximum[LINE_MAX_BYTES + 1];
    strcpy(maximum, "GMSG room ");
    memset(maximum + 10, 'x', 1000);
    maximum[1010] = 0;
    assert(validate_group_input(maximum));
    maximum[1010] = 'x'; maximum[1011] = 0;
    assert(!validate_group_input(maximum));
    struct client_state state = {0};
    char line[] = "/gmsg room hello there";
    assert(submit_input(line, &state) == 0);
    assert(state.output.used == strlen("GMSG room hello there\r\n"));
    assert(!memcmp(state.output.data, "GMSG room hello there\r\n", state.output.used));
    state.output.used = 0;
    char invalid[] = "/ginvite room";
    assert(submit_input(invalid, &state) == 0 && !state.output.used);
    assert(print_line("EVENT GROUP_MSG room alice hello there", &state) == 0);
    assert(print_line("EVENT GROUP_INVITED room alice", &state) == 0);
}

#define UNIT_IN_PRODUCT
#define main client_stream_checks
#include "test_stream.c"
#undef main

/* Kiểm tra các hàm kế thừa và các sự kiện đồng bộ, không thay thuật toán bằng bản sao. */
static void inherited_client_checks(void)
{
    assert(client_stream_checks() == 0);
    struct client_state state = {0};
    char line[LINE_MAX_BYTES + 2];
    const char *inputs[] = {"/echo hello", "/echo", "/pmsg", "/pmsg bobby", "/register Bad! password123",
                           "/login alice short", "/add", "/friends extra", "/logout extra"};
    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i) {
        strcpy(line, inputs[i]);
        state.output.used = 0;
        assert(submit_input(line, &state) == 0);
        assert(i == 0 ? state.output.used == 12 : state.output.used == 0);
    }
    assert(!validate_message_input("MSG Bad! hello"));
    assert(validate_message_input("MSG bobby   hello world"));
    assert(!validate_account_input("PASSWD short password123"));
    assert(!validate_account_input("REGISTER alice password123 extra"));
    assert(!validate_account_input("LOGIN alice"));
    assert(!validate_friend_input("ADD Bad!"));
    assert(!validate_friend_input("ACCEPT bobby extra"));
    const char *events[] = {"EVENT FRIEND_REQUEST bobby", "EVENT FRIEND_ACCEPTED bobby",
        "EVENT FRIEND_REJECTED bobby", "EVENT UNFRIENDED bobby", "EVENT CHAT_ENDED bobby",
        "EVENT PMSG bobby hi", "EVENT LEFT bobby", "EVENT OTHER example"};
    for (size_t i = 0; i < sizeof(events) / sizeof(events[0]); ++i)
        assert(print_line(events[i], &state) == 0);
    assert(refresh_users_after_join("200 JOINED", &state) == 0);
    state.output.used = OUT_CAPACITY;
    assert(refresh_users_after_join("200 JOINED", &state) < 0);
    assert(request_disconnect(&state) < 0);
    state.output.used = 0;
    /* Sự kiện bạn bè chỉ hiển thị, client không tự gửi FRIENDS hay REQUESTS. */
    assert(print_line("EVENT FRIEND_REQUEST alice", &state) == 0 && !state.output.used);
    assert(print_line("200 LOGGED IN bobby", &state) == 0);
    assert(state.output.used == 10 && !memcmp(state.output.data, "REQUESTS\r\n", 10));
    stopping = 1;
    state.input_done = 0;
    assert(process_stop_request(&state) == 0 && state.input_done);
    stopping = 0;
    time_t deadline;
    assert(start_shutdown_deadline(&deadline) == 0);
    assert(!shutdown_has_expired(deadline));
    assert(shutdown_has_expired(0));
    int seconds = 0;
    assert(parse_connect_timeout("30", &seconds) == 0 && seconds == 30);
    assert(parse_connect_timeout("bad", &seconds) < 0);
    show_client_usage("client");
}

/* Dấu nhắc chỉ in khi bật, không in trùng, và bị xóa trước dòng từ server. */
static void prompt_checks(void)
{
    struct client_state state = {0};
    prompt_enabled = 0; show_prompt(); assert(!prompt_visible);
    prompt_enabled = 1; show_prompt(); assert(prompt_visible);
    show_prompt(); assert(prompt_visible);
    clear_prompt(); assert(!prompt_visible);
    clear_prompt(); assert(!prompt_visible);
    show_prompt(); assert(print_line("200 PONG", &state) == 0 && !prompt_visible);
    prompt_enabled = 0;
}

/* Dòng "200 END" được ghép với lệnh danh sách theo đúng thứ tự gửi, kể cả khi có lệnh lỗi xen giữa. */
static void reply_label_checks(void)
{
    struct client_state state = {0};
    size_t items = 99;
    assert(finish_reply("200 END", &state, &items) == NULL && items == 0);
    assert(send_command(&state, "LOGIN alice password123") == 0);
    assert(send_command(&state, "FRIENDS") == 0 && send_command(&state, "REQUESTS") == 0);
    assert(send_command(&state, "GROUPS") == 0 && send_command(&state, "GMEMBERS room") == 0);
    assert(send_command(&state, "WHO") == 0);
    assert(finish_reply("200 LOGGED IN alice", &state, &items) == NULL);
    assert(finish_reply("ITEM FRIEND bobby ONLINE", &state, &items) == NULL);
    assert(!strcmp(finish_reply("200 END", &state, &items), "Danh sach ban be") && items == 1);
    assert(!strcmp(finish_reply("200 END", &state, &items), "Loi moi ket ban") && items == 0);
    assert(print_line("200 END", &state) == 0);
    assert(finish_reply("403 GROUP MEMBER REQUIRED", &state, &items) == NULL);
    assert(!strcmp(finish_reply("200 END", &state, &items), "Nickname dang online"));
    assert(state.sent_count == 0);
    for (int i = 0; i < SENT_MAX; ++i)
        assert(send_command(&state, "PING") == 0);
    assert(send_command(&state, "FRIENDS") == 0 && state.sent_overflow);
    for (int i = 0; i < SENT_MAX; ++i)
        assert(finish_reply("200 END", &state, &items) == NULL);
    state.output.used = OUT_CAPACITY;
    assert(send_command(&state, "PING") < 0);

    /* Sau đăng nhập chỉ hỏi lời mời: từng lời mời in như thông báo, dòng 200 END bị ẩn. */
    memset(&state, 0, sizeof(state));
    assert(send_command(&state, "LOGIN bobby password123") == 0);
    assert(print_line("200 LOGGED IN bobby", &state) == 0 && state.sent_count == 1);
    assert(state.sent[state.sent_head] == REPLY_LOGIN_REQUESTS);
    assert(print_line("ITEM REQUEST alice", &state) == 0 && state.sent_count == 1);
    assert(print_line("200 END", &state) == 0 && state.sent_count == 0);
    assert(send_command(&state, "LOGIN bobby password123") == 0);
    assert(print_line("200 LOGGED IN bobby", &state) == 0);
    assert(print_line("401 LOGIN REQUIRED", &state) == 0 && state.sent_count == 0);
    state.input_done = 1;
    state.output.used = 0;
    assert(print_line("200 LOGGED IN bobby", &state) == 0 && !state.output.used);
}

int main(void)
{
    prompt_checks();
    reply_label_checks();
    offline_client_checks();
    group_client_checks();
    inherited_client_checks();
    struct client_state state = {0};
    char line[LINE_MAX_BYTES + 2];
    strcpy(line, "/help"); assert(submit_input(line, &state) == 0 && !state.output.used);
    strcpy(line, "/status"); assert(submit_input(line, &state) == 0);
    strcpy(line, ""); assert(submit_input(line, &state) == 0);
    strcpy(line, "/login alice password123"); assert(submit_input(line, &state) == 0);
    assert(!memcmp(state.output.data, "LOGIN alice password123\r\n", state.output.used));
    state.output.used = 0;
    assert(print_line("200 LOGGED IN alice", &state) == 0 && !strcmp(state.username, "alice"));
    assert(print_line("EVENT DM bobby hello", &state) == 0);
    assert(print_line("200 LOGGED OUT", &state) == 0 && !state.username[0]);
    state.output.used = OUT_CAPACITY;
    assert(print_line("200 LOGGED IN alice", &state) < 0); /* Không còn chỗ gửi REQUESTS sau đăng nhập. */
    strcpy(line, "/ping"); assert(submit_input(line, &state) < 0);
    memset(&state, 0, sizeof(state));
    memset(line, 'x', LINE_MAX_BYTES + 1); line[LINE_MAX_BYTES + 1] = 0;
    assert(submit_input(line, &state) < 0);
    strcpy(line, "/quit"); assert(submit_input(line, &state) == 0 && state.input_done);
    assert(print_line("EVENT DM bobby late message", &state) == 0);
    assert(!validate_account_input("REGISTER alice"));
    assert(!validate_friend_input("ADD")); assert(!validate_message_input("MSG bobby"));
    strcpy(line, "/msg bobby"); state.input_done=0;state.output.used=0;
    assert(submit_input(line,&state)==0 && !state.output.used);
    assert(validate_message_input("MSG bobby hello") && validate_friend_input("FRIENDS"));

    int pair[2]; assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    struct sockaddr_in address = {0};
    simulated_connect = 1;
    fcntl_error = 1; assert(connect_with_timeout(pair[0], &address) < 0);
    connect_error = 0; assert(connect_with_timeout(pair[0], &address) == 0);
    connect_error = ECONNREFUSED; assert(connect_with_timeout(pair[0], &address) < 0);
    connect_error = EINPROGRESS;
    select_result = 0; assert(connect_with_timeout(pair[0], &address) < 0 && errno == ETIMEDOUT);
    select_result = -1; assert(connect_with_timeout(pair[0], &address) < 0);
    select_result = 1; option_error = -1; assert(connect_with_timeout(pair[0], &address) < 0);
    option_error = ECONNREFUSED; assert(connect_with_timeout(pair[0], &address) < 0);
    option_error = 0; assert(connect_with_timeout(pair[0], &address) == 0);
    close(pair[0]); close(pair[1]);
    char *args[] = {"client", "127.0.0.1", "5000", NULL};
    socket_error = 1; assert(client_entry(3, args) == EXIT_FAILURE);
    signal_error = 1; connect_error = 0; assert(client_entry(3, args) == EXIT_FAILURE);
    char *bad_timeout[]={"client","127.0.0.1","5000","31",NULL};
    assert(client_entry(4,bad_timeout)==EXIT_FAILURE);
    char *custom_timeout[]={"client","127.0.0.1","5000","2",NULL};
    signal_error=1;assert(client_entry(4,custom_timeout)==EXIT_FAILURE);
    for (loop_case=1;loop_case<=8;++loop_case) {
        loop_round=0;stopping=0;
        assert(client_entry(3,args)==EXIT_FAILURE);
    }
    for(loop_case=9;loop_case<=10;++loop_case) {
        loop_round=0;stopping=0;assert(client_entry(3,args)==EXIT_SUCCESS);
    }
    loop_case=0;
    stopping=0;stop_client(SIGINT);assert(stopping==1);
    simulated_connect = 0;
    puts("unit_client: CLI, events, input validation, buffers and connect failure checks passed");
    return 0;
}
