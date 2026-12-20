// Asynchronous sockets on a completion port, as servers built on asio use them: AcceptEx, WSARecv, WSASend,
// cancelling, and closing a socket with an operation outstanding.
#include <winsock2.h>
#include <mswsock.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>

static HANDLE port;
static void next(const char *what, OVERLAPPED *expect) {
    DWORD bytes = 0; ULONG_PTR key = 0; OVERLAPPED *ov = NULL;
    BOOL ok = GetQueuedCompletionStatus(port, &bytes, &key, &ov, 5000);
    printf("%s: ok %d, error %lu, bytes %lu, key %llu, mine %d\n", what, ok, ok ? 0 : GetLastError(), bytes,
           (unsigned long long)key, ov == expect);
}

int main(void) {
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
    port = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 0);
    SOCKET server = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, NULL, 0, WSA_FLAG_OVERLAPPED);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    bind(server, (struct sockaddr *)&a, sizeof a);
    listen(server, 1);
    int len = sizeof a;
    getsockname(server, (struct sockaddr *)&a, &len);
    printf("associated: %d\n", CreateIoCompletionPort((HANDLE)server, port, 1, 0) == port);

    SOCKET peer = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, NULL, 0, WSA_FLAG_OVERLAPPED);
    static char addrs[2 * (sizeof(struct sockaddr_in) + 16)];
    DWORD got = 0;
    OVERLAPPED accept_ov = { 0 }, recv_ov = { 0 }, send_ov = { 0 };
    BOOL now = AcceptEx(server, peer, addrs, 0, sizeof a + 16, sizeof a + 16, &got, &accept_ov);
    printf("accept pending: %d\n", !now && WSAGetLastError() == ERROR_IO_PENDING);

    SOCKET client = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    printf("connected: %d\n", connect(client, (struct sockaddr *)&a, sizeof a) == 0);
    next("accept", &accept_ov);
    setsockopt(peer, SOL_SOCKET, SO_UPDATE_ACCEPT_CONTEXT, (char *)&server, sizeof server);
    struct sockaddr *local, *remote;
    int local_len, remote_len;
    GetAcceptExSockaddrs(addrs, 0, sizeof a + 16, sizeof a + 16, &local, &local_len, &remote, &remote_len);
    printf("local port matches: %d\n", ((struct sockaddr_in *)local)->sin_port == a.sin_port);
    CreateIoCompletionPort((HANDLE)peer, port, 2, 0);

    char in[64] = { 0 };
    WSABUF rb[2] = { { 3, in }, { sizeof in - 4, in + 3 } };
    DWORD flags = 0;
    int r = WSARecv(peer, rb, 2, &got, &flags, &recv_ov, NULL);
    printf("receive pending: %d\n", r == SOCKET_ERROR && WSAGetLastError() == WSA_IO_PENDING);
    send(client, "hello server", 12, 0);
    next("receive", &recv_ov);
    printf("data: %s\n", in);

    WSABUF sb[2] = { { 6, "hello " }, { 6, "client" } };
    WSASend(peer, sb, 2, &got, 0, &send_ov, NULL);
    next("send", &send_ov);
    char back[64] = { 0 };
    int n = 0;
    while (n < 12) { int k = recv(client, back + n, 12 - n, 0); if (k <= 0) break; n += k; }
    printf("client got: %s\n", back);

    WSARecv(peer, rb, 1, &got, &flags, &recv_ov, NULL);
    printf("cancelled: %d\n", CancelIoEx((HANDLE)peer, &recv_ov) != 0);
    next("cancelled receive", &recv_ov);

    WSARecv(peer, rb, 1, &got, &flags, &recv_ov, NULL);
    closesocket(client);
    next("receive at end of stream", &recv_ov);

    OVERLAPPED again = { 0 };
    SOCKET spare = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, NULL, 0, WSA_FLAG_OVERLAPPED);
    AcceptEx(server, spare, addrs, 0, sizeof a + 16, sizeof a + 16, &got, &again);
    closesocket(server);
    next("accept on a closed listener", &again);
    closesocket(spare);
    closesocket(peer);
    WSACleanup();
    return 0;
}
