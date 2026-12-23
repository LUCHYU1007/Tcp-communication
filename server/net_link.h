/*
 * net_link.h —— FS4412 机械臂 Logo 识别与分类项目 · 服务端 TCP 通信模块
 *
 * 校外实训（7 天，团队项目）个人负责部分：
 *   1. TCP 服务端搭建：socket / setsockopt(SO_REUSEADDR) / bind / listen / accept
 *   2. 处理 TCP 粘包与半包的循环读写 myread / mywrite
 *   3. 图像下行帧：4 字节小端长度 + JPEG 数据
 *   4. 指令上行帧：4 字节小端长度 + 舵机指令字符串，按原始长度一次转发到机械臂串口
 *
 * 说明：摄像头 V4L2 采集与串口驱动库为团队其他成员 / 实训提供，不包含在本仓库。
 */
#ifndef NET_LINK_H
#define NET_LINK_H

#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>

/* TCP 服务端：监听 port，阻塞等待一个客户端接入，返回连接套接字；失败返回 -1 */
int net_accept_client(uint16_t port);

/* 循环读 / 写，直到凑满 size 字节或出错；返回实际字节数，失败返回 -1 */
ssize_t net_read_exact(int fd, void *buf, size_t size);
ssize_t net_write_exact(int fd, const void *buf, size_t size);

/* 发送一帧：4 字节小端长度 + len 字节数据（JPEG 帧）；成功返回 0，失败返回 -1 */
int net_send_frame(int connfd, const void *data, uint32_t len);

/* 接收一条指令：先读 4 字节小端长度，再读 len 字节到 cmd（自动补 '\0'）。
 * cap 为 cmd 缓冲区总大小（含结束符）。返回指令长度，断连/异常返回 -1 */
int net_recv_command(int connfd, char *cmd, size_t cap);

/* 指令转发线程参数 */
struct net_cmd_ctx {
    int connfd;   /* 与上位机通信的 TCP 连接套接字 */
    int arm_fd;   /* 机械臂串口描述符（已确保 >=3） */
};

/* 线程函数：循环收指令 -> 原样转发给机械臂串口 */
void *net_cmd_forward_loop(void *arg);

#endif /* NET_LINK_H */