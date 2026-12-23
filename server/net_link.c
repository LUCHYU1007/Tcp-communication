/*
 * net_link.c —— 服务端 TCP 通信模块实现
 * 整理自团队项目最终版 main.c 中本人负责的通信代码；摄像头采集、舵机动作逻辑不在本文件。
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>

#include "net_link.h"

/* 实训提供的串口库 libserial.a 中的发送函数（发送 count 字节，返回实际发送字节数，<0 失败） */
extern int serial_send_exact_nbytes(int fd, unsigned char *buf, int count);

#define MAX_CMD_LEN 1000u

int net_accept_client(uint16_t port)
{
    int sockfd, connfd;
    int opt = 1;
    struct sockaddr_in srvaddr;

    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("socket");
        return -1;
    }

    /* 允许地址复用，避免调试反复重启时 bind 失败 */
    setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    memset(&srvaddr, 0, sizeof(srvaddr));
    srvaddr.sin_family = AF_INET;
    srvaddr.sin_port = htons(port);
    srvaddr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(sockfd, (struct sockaddr *)&srvaddr, sizeof(srvaddr)) < 0) {
        perror("bind");
        close(sockfd);
        return -1;
    }
    if (listen(sockfd, 5) < 0) {
        perror("listen");
        close(sockfd);
        return -1;
    }

    printf("[net] listening on 0.0.0.0:%u ...\n", (unsigned)port);
    connfd = accept(sockfd, NULL, NULL);
    close(sockfd);
    if (connfd < 0) {
        perror("accept");
        return -1;
    }
    printf("[net] client connected, connfd=%d\n", connfd);
    return connfd;
}

ssize_t net_read_exact(int fd, void *buf, size_t size)
{
    size_t count = 0;
    char *p = (char *)buf;

    while (count < size) {
        ssize_t ret = read(fd, p + count, size - count);
        if (ret < 0 && errno == EINTR)
            continue;
        if (ret <= 0)
            return -1;
        count += (size_t)ret;
    }
    return (ssize_t)count;
}

ssize_t net_write_exact(int fd, const void *buf, size_t size)
{
    size_t count = 0;
    const char *p = (const char *)buf;

    while (count < size) {
        ssize_t ret = write(fd, p + count, size - count);
        if (ret < 0 && errno == EINTR)
            continue;
        if (ret <= 0)
            return -1;
        count += (size_t)ret;
    }
    return (ssize_t)count;
}

/* 4 字节小端长度 + 数据，Qt 端按同样格式解析 */
int net_send_frame(int connfd, const void *data, uint32_t len)
{
    unsigned char header[4];

    header[0] = (unsigned char)(len & 0xFF);
    header[1] = (unsigned char)((len >> 8) & 0xFF);
    header[2] = (unsigned char)((len >> 16) & 0xFF);
    header[3] = (unsigned char)((len >> 24) & 0xFF);

    if (net_write_exact(connfd, header, sizeof(header)) < 0)
        return -1;
    if (net_write_exact(connfd, data, len) < 0)
        return -1;
    return 0;
}

int net_recv_command(int connfd, char *cmd, size_t cap)
{
    unsigned char header[4];
    uint32_t len;
    ssize_t ret;

    ret = net_read_exact(connfd, header, sizeof(header));
    if (ret < 0) {
        printf("[net] read cmd_len failed (peer closed?)\n");
        return -1;
    }

    len = (uint32_t)header[0]
        | ((uint32_t)header[1] << 8)
        | ((uint32_t)header[2] << 16)
        | ((uint32_t)header[3] << 24);

    /* 长度安全检查：异常长度直接丢弃，避免越界或死等 */
    if (len == 0 || len > MAX_CMD_LEN || len >= cap) {
        printf("[net] bad cmd_len=%u, drop\n", (unsigned)len);
        return -1;
    }

    if (net_read_exact(connfd, cmd, len) < 0) {
        printf("[net] read cmd body failed\n");
        return -1;
    }
    cmd[len] = '\0';
    return (int)len;
}

void *net_cmd_forward_loop(void *arg)
{
    struct net_cmd_ctx *ctx = (struct net_cmd_ctx *)arg;
    char cmd[MAX_CMD_LEN + 1];

    for (;;) {
        int len = net_recv_command(ctx->connfd, cmd, sizeof(cmd));
        if (len < 0)
            break;

        printf("[net] recv cmd (%d bytes): %s\n", len, cmd);

        /* 关键：按实际长度一次写入串口，而不是固定 4 字节分段发送 */
        if (ctx->arm_fd >= 0) {
            int ret = serial_send_exact_nbytes(ctx->arm_fd, (unsigned char *)cmd, len);
            if (ret < 0)
                printf("[net] serial send failed\n");
            else
                printf("[net] serial sent %d bytes -> arm\n", ret);
        } else {
            printf("[net] arm_fd invalid (%d), skip\n", ctx->arm_fd);
        }
    }
    printf("[net] command loop exit\n");
    return NULL;
}