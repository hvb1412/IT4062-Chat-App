/* Kiểm tra trực tiếp hàm client với socket thật và syscall giả lập lỗi có kiểm soát. */
#define main client_entry
#ifndef CLIENT_SOURCE
#define CLIENT_SOURCE "../../commit-theo-file/tuan-05-tong-hop/nguoi-b/B05-client.c"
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
            memcpy(buffer,"100 PONG\r\n",10);return 10;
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

int main(void)
{
    struct client_state state = {0};
    char line[LINE_MAX_BYTES + 2];
    strcpy(line, "/help"); assert(submit_input(line, &state) == 0 && !state.output.used);
    strcpy(line, "/status"); assert(submit_input(line, &state) == 0);
    strcpy(line, ""); assert(submit_input(line, &state) == 0);
    strcpy(line, "/login alice password123"); assert(submit_input(line, &state) == 0);
    assert(!memcmp(state.output.data, "LOGIN alice password123\r\n", state.output.used));
    state.output.used = 0;
    assert(print_line("100 LOGGED IN alice", &state) == 0 && !strcmp(state.username, "alice"));
    assert(print_line("EVENT DM bobby hello", &state) == 0);
    assert(print_line("100 LOGGED OUT", &state) == 0 && !state.username[0]);
    state.output.used = OUT_CAPACITY;
    assert(print_line("100 LOGGED IN alice", &state) < 0);
    strcpy(line, "/ping"); assert(submit_input(line, &state) < 0);
    memset(&state, 0, sizeof(state));
    memset(line, 'x', LINE_MAX_BYTES + 1); line[LINE_MAX_BYTES + 1] = 0;
    assert(submit_input(line, &state) < 0);
    strcpy(line, "/quit"); assert(submit_input(line, &state) == 0 && state.input_done);
    assert(print_line("EVENT DM bobby late message", &state) == 0);
    assert(!valid_local_command("REGISTER alice"));
    assert(!valid_local_command("ADD")); assert(!valid_local_command("MSG bobby"));
    strcpy(line, "/msg bobby"); state.input_done=0;state.output.used=0;
    assert(submit_input(line,&state)==0 && !state.output.used);
    assert(valid_local_command("MSG bobby hello") && valid_local_command("FRIENDS"));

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
