/*
 * armtcpclient.h —— FS4412 机械臂 Logo 识别与分类项目 · Qt 客户端 TCP 通信模块
 *
 * 整理自团队项目 cam4EX/cam111 客户端中本人负责的通信代码：
 *   - 与 A9 开发板建立 TCP 连接
 *   - 接收图像流：4 字节小端长度 + JPEG 数据，处理拆包/粘包并重组为完整一帧
 *   - 发送机械臂指令：先发 4 字节小端长度，再发指令字符串（解决原来固定 4 字节读导致
 *     92 字节舵机指令被切成碎片、机械臂不动作的问题）
 *
 * 界面、百度 AI Logo 识别、舵机动作序列编排为团队其他成员模块，不包含在本仓库。
 */
#ifndef ARMTCPCLIENT_H
#define ARMTCPCLIENT_H

#include <QObject>
#include <QString>
#include <QByteArray>
#include <QTcpSocket>

class ArmTcpClient : public QObject
{
    Q_OBJECT
public:
    explicit ArmTcpClient(QObject *parent = 0);
    ~ArmTcpClient();

    void connectToServer(const QString &host, quint16 port);
    void disconnectFromServer();
    bool isConnected() const;

    /* 发送一条机械臂指令（自动加 4 字节长度头）；成功返回 true */
    bool sendCommand(const QByteArray &cmd);

    static const quint32 MAX_FRAME_SIZE = 2u * 1024u * 1024u;
    static const int MAX_CMD_SIZE = 1000;

signals:
    void connected();
    void disconnected();
    void frameReceived(const QByteArray &jpeg);      /* 收到并重组出完整一帧图像 */
    void commandSent(const QByteArray &cmd, quint32 len);
    void errorOccurred(const QString &message);

private slots:
    void onSocketConnected();
    void onSocketReadyRead();
    void onSocketDisconnected();
    void onSocketError(QAbstractSocket::SocketError err);

private:
    QTcpSocket *m_socket;
    quint32 m_frameLength;       /* 当前帧长度 */
    QByteArray m_frameBuffer;    /* 当前帧已收数据 */
    bool m_readingLength;        /* true=等待 4 字节长度头；false=等待帧体 */
};

#endif /* ARMTCPCLIENT_H */