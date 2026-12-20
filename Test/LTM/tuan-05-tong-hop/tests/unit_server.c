/* Unit test gọi trực tiếp đúng file server cuối cùng được dùng để commit/nộp. */
#define main server_entry
#ifndef SERVER_SOURCE
#define SERVER_SOURCE "../../commit-theo-file/tuan-05-tong-hop/nguoi-a/A05-server.c"
#endif
#include SERVER_SOURCE
#undef main
#include <assert.h>
#include <stdarg.h>

static int socket_failure, signal_failure, fcntl_failure;
static int simulation, simulation_round, simulation_peer;
int __real_socket(int, int, int);
int __real_sigaction(int, const struct sigaction *, struct sigaction *);
int __real_fcntl(int, int, ...);
int __real_select(int,fd_set *,fd_set *,fd_set *,struct timeval *);
int __real_accept(int,struct sockaddr *,socklen_t *);
ssize_t __real_recv(int,void *,size_t,int);
int __wrap_select(int count,fd_set *reads,fd_set *writes,fd_set *errors,struct timeval *timeout)
{
    if (!simulation) return __real_select(count,reads,writes,errors,timeout);
    ++simulation_round;
    if (simulation==9) { errno=EINVAL;return -1; }
    if (simulation==10 && simulation_round==1) { errno=EINTR;return -1; }
    int first=(simulation==10 ? 2 : 1);
    int listener=-1;
    for(int fd=0;fd<count;++fd) if(FD_ISSET(fd,reads)) { listener=fd;break; }
    int can_read=FD_ISSET(simulation_peer,reads),can_write=FD_ISSET(simulation_peer,writes);
    FD_ZERO(reads);FD_ZERO(writes);
    if (simulation_round==first) FD_SET(listener,reads);
    else {
        if (simulation_round>first+5 || simulation==7 || simulation==8) { stopping=1;return 0; }
        if(can_read) FD_SET(simulation_peer,reads);
        if(can_write) FD_SET(simulation_peer,writes);
        if(simulation_round==first+1) {
            if(simulation==11) clients[0].last_activity=0;
            if(simulation==12) {clients[0].output.used=5;clients[0].write_progress=0;}
            if(simulation==13) clients[0].failed=1;
        }
    }
    return 1;
}
int __wrap_accept(int listener,struct sockaddr *address,socklen_t *length)
{
    if(!simulation) return __real_accept(listener,address,length);
    if(simulation==7 || simulation==8) {errno=simulation==7 ? EAGAIN : ECONNABORTED;return -1;}
    if(address) {memset(address,0,*length);((struct sockaddr_in *)address)->sin_family=AF_INET;}
    return simulation_peer;
}
ssize_t __wrap_recv(int fd,void *buffer,size_t size,int flags)
{
    if(simulation==4) {errno=ECONNRESET;return -1;}
    if((simulation==5 || simulation==6) && simulation_round==2) {
        errno=simulation==5 ? EAGAIN : EINTR;return -1;
    }
    return __real_recv(fd,buffer,size,flags);
}
int __wrap_socket(int family, int type, int protocol)
{
    if (socket_failure) { socket_failure=0; errno=EMFILE; return -1; }
    return __real_socket(family,type,protocol);
}
int __wrap_sigaction(int number,const struct sigaction *action,struct sigaction *old)
{
    if (signal_failure) { signal_failure=0; errno=EINVAL; return -1; }
    return __real_sigaction(number,action,old);
}
int __wrap_fcntl(int fd,int operation,...)
{
    if (fcntl_failure) { fcntl_failure=0; errno=EBADF; return -1; }
    if (operation==F_GETFL) return __real_fcntl(fd,operation);
    va_list args; va_start(args,operation);int value=va_arg(args,int);va_end(args);
    return __real_fcntl(fd,operation,value);
}

static int assertions;
#define STREAM_H
#define NET_H
#define UNIT_IN_PRODUCT
#define main stream_checks
#include "test_stream.c"
#undef main
#define main socket_checks
#include "test_net.c"
#undef main
static void command(struct client *c,const char *text,const char *expected)
{
    c->output.used=0;
    int result=app_handle(text,c);
    assert(result>=0 && c->output.used<OUT_CAPACITY);
    c->output.data[c->output.used]=0;
    if (!strstr(c->output.data,expected)) {
        fprintf(stderr,"Expected %s for %s, got %s\n",expected,text,c->output.data);abort();
    }
    ++assertions;
}
static void fixture(void)
{
    app_close();
    assert(app_init(NULL)==0);
    memset(clients,0,sizeof(clients));
    for(int i=0;i<MAX_CLIENTS;++i) clients[i].fd=-1;
    clients[0].fd=10;clients[1].fd=11;clients[2].fd=12;
}
int main(void)
{
    assert(stream_checks()==0 && socket_checks()==0);
    assert(setenv("CHAT_LOG","unit-server.log",1)==0);
    fixture();
    struct client *a=&clients[0],*b=&clients[1],*c=&clients[2];
    unsigned short port;
    assert(parse_port("",&port)<0 && parse_port("-1",&port)<0);
    assert(parse_port("99999999999999999999",&port)<0 && parse_port("65536",&port)<0);
    assert(!valid_name(NULL)&&!valid_name("aa")&&!valid_name("BAD")&&!valid_password(NULL));
    assert(!friends(0,1)&&!friends(101,1)&&user_id(NULL)==0);
    char tokens[]="  a b ";char *cursor=tokens;
    assert(!strcmp(next_token(&cursor),"a"));assert(!strcmp(next_token(&cursor),"b"));
    assert(next_token(&cursor)==NULL && no_more("  "));
    command(a,"LOGOUT","401");command(a,"LOGOUT extra","400");
    command(a,"PASSWD oldpassword newpassword","401");
    command(a,"REGISTER alice short","400");command(a,"REGISTER alice password123 extra","400");
    command(a,"REGISTER alice password123","100");command(a,"REGISTER alice password123","409");
    command(a,"LOGIN alice wrongpassword","403");command(a,"LOGIN alice password123","100");
    command(a,"LOGIN alice password123","409");
    command(a,"PASSWD password123 short","400");command(a,"PASSWD password123 newpassword","100");
    command(b,"LOGIN alice newpassword","409");
    command(b,"REGISTER bobby password123","100");command(b,"LOGIN bobby password123","100");
    command(c,"REGISTER carol password123","100");command(c,"LOGIN carol password123","100");
    command(a,"ADD alice","400");command(a,"ADD missing","404");command(a,"ADD","400");
    command(a,"ADD bobby","100");command(a,"ADD bobby","409");command(b,"ADD alice","409");
    command(c,"ACCEPT alice","404");command(c,"UNFRIEND alice","404");
    command(b,"REQUESTS","ITEM REQUEST alice");command(b,"REQUESTS extra","400");
    command(b,"REJECT alice","100");command(a,"ADD bobby","100");command(b,"ACCEPT alice","100");
    assert(friends(1,2)&&friends(2,1));
    command(a,"ADD bobby","409");command(a,"FRIENDS","ITEM FRIEND bobby ONLINE");
    command(a,"MSG carol text","403");command(a,"MSG missing text","404");
    command(a,"MSG bobby","400");command(a,"ENDCHAT bobby extra","400");
    command(a,"ENDCHAT carol","403");command(a,"MSG bobby Xin chao","100");
    command(a,"ENDCHAT bobby","100");
    b->output.used=OUT_CAPACITY;command(a,"MSG bobby slow peer","503");assert(b->failed);
    b->failed=0;b->output.used=0;
    command(b,"LOGOUT","100");command(a,"MSG bobby offline","409");
    command(b,"LOGIN bobby password123","100");command(a,"UNFRIEND bobby","100");
    command(a,"FRIENDS","100 END");command(a,"unknown","400");command(a,"","400");
    command(a,"PING\t","400");
    command(a,"QUIT","100 BYE");assert(app_handle("PING",a)==1);
    a->closing=0;command(a,"LOGIN alice newpassword","100");
    for(int i=0;i<5;++i) command(a,"PASSWD wrongpassword newpassword","403");
    assert(a->closing);
    fixture();total_users=MAX_USERS;command(a,"REGISTER another password123","507");
    struct client overflow={0};assert(reply(&overflow,"%05000d",1)<0 && overflow.failed);
    assert(setenv("UNIT_TIMEOUT","0",1)==0 && setting_seconds("UNIT_TIMEOUT",10)==10);
    assert(setenv("UNIT_TIMEOUT","abc",1)==0 && setting_seconds("UNIT_TIMEOUT",10)==10);
    assert(setenv("UNIT_TIMEOUT","999999999999999999999",1)==0 && setting_seconds("UNIT_TIMEOUT",10)==10);
    assert(setenv("UNIT_TIMEOUT","86401",1)==0 && setting_seconds("UNIT_TIMEOUT",10)==10);
    assert(setenv("UNIT_TIMEOUT","2",1)==0 && setting_seconds("UNIT_TIMEOUT",10)==2);
    app_close();audit("AFTER_CLOSE",NULL);
    assert(setenv("CHAT_LOG","/missing/unit.log",1)==0 && app_init(NULL)<0);app_close();
    assert(setenv("CHAT_LOG","unit-server.log",1)==0);
    int probe=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);assert(probe>=0);
    struct sockaddr_in bound={0};bound.sin_family=AF_INET;
    bound.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    assert(bind(probe,(struct sockaddr *)&bound,sizeof(bound))==0);
    socklen_t length=sizeof(bound);assert(getsockname(probe,(struct sockaddr *)&bound,&length)==0);
    char port_text[8];snprintf(port_text,sizeof(port_text),"%u",(unsigned)ntohs(bound.sin_port));close(probe);
    char *args[]={"server","127.0.0.1",port_text,NULL};
    assert(server_entry(1,args)==EXIT_FAILURE);
    char *invalid[]={"server","invalid","5000",NULL};assert(server_entry(3,invalid)==EXIT_FAILURE);
    signal_failure=1;assert(server_entry(3,args)==EXIT_FAILURE);
    socket_failure=1;assert(server_entry(3,args)==EXIT_FAILURE);
    fcntl_failure=1;assert(server_entry(3,args)==EXIT_FAILURE);
    accept_client(-1);
    for(simulation=1;simulation<=13;++simulation) {
        int pair[2];assert(socketpair(AF_UNIX,SOCK_STREAM,0,pair)==0);
        simulation_peer=pair[0];simulation_round=0;stopping=0;
        if(simulation==2) assert(write(pair[1],"PING\r",5)==5);
        else if(simulation==3) assert(write(pair[1],"bad\n",4)==4);
        else if(simulation<11) assert(write(pair[1],"PING\r\nQUIT\r\n",12)==12);
        if(simulation==2) assert(shutdown(pair[1],SHUT_WR)==0);
        int code=server_entry(3,args);
        assert(code==(simulation==9 ? EXIT_FAILURE : EXIT_SUCCESS));
        close(pair[0]);close(pair[1]);
    }
    simulation=0;
    stopping=0;stop_server(SIGINT);assert(stopping);
    printf("unit_server: %d command assertions plus boundary/error checks passed\n",assertions);
    return 0;
}
