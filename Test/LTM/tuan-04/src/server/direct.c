#include "app.h"

#include <string.h>

/* Chat riêng chỉ dành cho người đang trực tuyến; danh tính người gửi lấy từ phiên đăng nhập. */
int direct_command(struct client *client, const char *command, char *args)
{
    int ending = strcmp(command, "ENDCHAT") == 0;
    if (strcmp(command, "MSG") != 0 && !ending)
        return 2;
    char *name = next_token(&args);
    while (*args == ' ')
        ++args;
    if (!name || (ending ? !no_more(args) : (!*args || strlen(args) > MESSAGE_MAX)))
        return reply(client, "400 SYNTAX OR MESSAGE LENGTH");
    int target = user_id(name);
    if (!target)
        return reply(client, "404 NO USER");
    if (!friends(client->user_id, target))
        return reply(client, "403 FRIEND REQUIRED");
    struct client *peer = online(target);
    if (!peer)
        return reply(client, "409 USER OFFLINE");
    int result = ending ? reply(peer, "EVENT CHAT_ENDED %s", client->username) :
                          reply(peer, "EVENT DM %s %s", client->username, args);
    if (result < 0)
        return reply(client, "503 RECIPIENT TOO SLOW");
    audit(ending ? "CHAT_ENDED" : "DIRECT_MESSAGE", client);
    /* SENT chỉ xác nhận server đã xếp tin vào hàng đợi, chưa chứng minh người nhận đã nhận hoặc đọc. */
    return reply(client, ending ? "100 CHAT ENDED" : "100 SENT");
}
