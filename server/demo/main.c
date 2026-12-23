/*
 * demo/main.c —— PC 端联调用示例（不需要 FS4412 开发板 / 摄像头 / 机械臂）
 *
 * 用法：./arm_server_demo [port] [image_file]
 *   port        监听端口，默认 7777
 *   image_file  可选；给定时循环发送该文件作为“图像帧”，
 *               未给定时发送一条文本帧，用于验证分帧与通信。
 *
 * 编译：gcc -Wall -O2 -o arm_server_demo main.c ../net_link.c -lpthread
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>

#include "../net_link.h"

#define DEFAULT_PORT 7777

/* PC 上没有实训串口库 libserial.a，这里用打印代替，验证“收到多少字节就转发多少字节” */
int serial_send_exact_nbytes(int fd, unsigned char *buf, int count)
{
    printf("[mock serial fd=%d] send %d bytes: %.*s\n", fd, count, count, (const char *)buf);
    return count;
}

int main(int argc, char **argv)
{
    uint16_t port = DEFAULT_PORT;
    const char *image_path = NULL;
    unsigned char *payload = NULL;
    size_t payload_len = 0;
    int connfd;
    struct net_cmd_ctx ctx;
    pthread_t tid;

    if (argc >= 2)
        port = (uint16_t)atoi(argv[1]);
    if (argc >= 3)
        image_path = argv[2];

    if (image_path) {
        FILE *fp = fopen(image_path, "rb");
        if (!fp) {
            perror("fopen image");
            return 1;
        }
        fseek(fp, 0, SEEK_END);
        long sz = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        payload = (unsigned char *)malloc((size_t)sz);
        if (!payload || fread(payload, 1, (size_t)sz, fp) != (size_t)sz) {
            printf("read image failed\n");
            fclose(fp);
            return 1;
        }
        fclose(fp);
        payload_len = (size_t)sz;
    } else {
        const char *text = "FS4412 arm tcp link demo frame";
        payload_len = strlen(text);
        payload = (unsigned char *)strdup(text);
    }

    connfd = net_accept_client(port);
    if (connfd < 0)
        return 1;

    /* arm_fd 用 1 仅作演示，真实环境替换为 serial_init("/dev/ttyUSB0", 115200) 并保证 fd>=3 */
    ctx.connfd = connfd;
    ctx.arm_fd = 1;
    if (pthread_create(&tid, NULL, net_cmd_forward_loop, &ctx) != 0) {
        perror("pthread_create");
        return 1;
    }

    printf("[demo] start sending frames (%u bytes each), Ctrl+C to quit\n", (unsigned)payload_len);
    for (;;) {
        if (net_send_frame(connfd, payload, (uint32_t)payload_len) < 0) {
            printf("[demo] client disconnected\n");
            break;
        }
        usleep(100 * 1000); /* 约 10 帧/秒 */
    }

    close(connfd);
    free(payload);
    return 0;
}