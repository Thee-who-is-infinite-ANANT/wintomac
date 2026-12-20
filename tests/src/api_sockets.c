// A loopback TCP exchange with select, non-blocking mode and error codes, compared with Wine.
#include <stdio.h>
#include <string.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#define R(x) do { WSASetLastError(0); long long r_ = (long long)(x); printf("%s -> %lld, %d\n", #x, r_, r_ ? WSAGetLastError() : 0); } while (0)

int main(void) {
    WSADATA w; R(WSAStartup(MAKEWORD(2, 2), &w));
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0), c = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = { 0 }; int len = sizeof a;
    a.sin_family = AF_INET; a.sin_addr.s_addr = inet_addr("127.0.0.1");
    R(bind(s, (struct sockaddr *)&a, sizeof a)); R(listen(s, 4)); R(getsockname(s, (struct sockaddr *)&a, &len)); printf("port %d\n", a.sin_port != 0);
    u_long nb = 1; R(ioctlsocket(s, FIONBIO, &nb));
    R((int)accept(s, NULL, NULL));
    R(connect(c, (struct sockaddr *)&a, sizeof a));
    fd_set rd; FD_ZERO(&rd); FD_SET(s, &rd); struct timeval tv = { 2, 0 };
    R(select(0, &rd, NULL, NULL, &tv)); printf("set %d\n", FD_ISSET(s, &rd));
    SOCKET p = accept(s, NULL, NULL); printf("accepted %d\n", p != INVALID_SOCKET);
    R(ioctlsocket(p, FIONBIO, &nb));
    char buf[32] = "";
    R(recv(p, buf, sizeof buf, 0));
    R(send(c, "hello", 5, 0));
    FD_ZERO(&rd); FD_SET(p, &rd); R(select(0, &rd, NULL, NULL, &tv));
    u_long avail = 0; R(ioctlsocket(p, FIONREAD, &avail)); printf("avail %lu\n", avail);
    R(recv(p, buf, 2, MSG_PEEK)); R(recv(p, buf, sizeof buf, 0)); puts(buf);
    int one = 1; R(setsockopt(c, IPPROTO_TCP, TCP_NODELAY, (char *)&one, sizeof one));
    R(shutdown(c, SD_SEND));
    FD_ZERO(&rd); FD_SET(p, &rd); R(select(0, &rd, NULL, NULL, &tv)); R(recv(p, buf, sizeof buf, 0));
    R(closesocket(c)); R(closesocket(p)); R(closesocket(s)); R(closesocket(s));
    struct addrinfo hints = { 0 }, *res = NULL; hints.ai_family = AF_INET;
    R(getaddrinfo("localhost", "80", &hints, &res)); if (res) { puts(inet_ntoa(((struct sockaddr_in *)res->ai_addr)->sin_addr)); freeaddrinfo(res); }
    R(WSACleanup());
    return 0;
}
