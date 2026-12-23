#include "armtcpclient.h"

ArmTcpClient::ArmTcpClient(QObject *parent) :
    QObject(parent),
    m_socket(new QTcpSocket(this)),
    m_frameLength(0),
    m_readingLength(true)
{
    connect(m_socket, SIGNAL(connected()),    this, SLOT(onSocketConnected()));
    connect(m_socket, SIGNAL(readyRead()),    this, SLOT(onSocketReadyRead()));
    connect(m_socket, SIGNAL(disconnected()), this, SLOT(onSocketDisconnected()));
    connect(m_socket, SIGNAL(error(QAbstractSocket::SocketError)),
            this, SLOT(onSocketError(QAbstractSocket::SocketError)));
}

ArmTcpClient::~ArmTcpClient()
{
    if (m_socket->state() == QAbstractSocket::ConnectedState)
        m_socket->disconnectFromHost();
}

void ArmTcpClient::connectToServer(const QString &host, quint16 port)
{
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        emit connected();
        return;
    }
    if (m_socket->state() != QAbstractSocket::UnconnectedState)
        m_socket->abort();

    m_readingLength = true;
    m_frameLength = 0;
    m_frameBuffer.clear();
    m_socket->connectToHost(host, port);
}

void ArmTcpClient::disconnectFromServer()
{
    if (m_socket->state() == QAbstractSocket::ConnectedState)
        m_socket->disconnectFromHost();
}

bool ArmTcpClient::isConnected() const
{
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

void ArmTcpClient::onSocketConnected()
{
    m_readingLength = true;
    m_frameLength = 0;
    m_frameBuffer.clear();
    emit connected();
}

/*
 * 图像帧接收状态机：
 *   等待长度头（读满 4 字节） -> 读帧体（读满 m_frameLength 字节） -> 发射一帧 -> 回到等待长度头
 * TCP 是字节流，一次 readyRead 可能只有半个长度头、半个帧，也可能同时到达多帧，
 * 因此必须按“已收字节数”循环消费，不能假设一次 readyRead 正好是一帧。
 */
void ArmTcpClient::onSocketReadyRead()
{
    while (m_socket->bytesAvailable() > 0) {
        if (m_readingLength) {
            if (m_socket->bytesAvailable() < 4)
                break; /* 长度头还没收全，等下一次 readyRead */

            QByteArray lenData = m_socket->read(4);
            const quint8 *p = reinterpret_cast<const quint8 *>(lenData.constData());
            m_frameLength = (quint32)p[0]
                          | ((quint32)p[1] << 8)
                          | ((quint32)p[2] << 16)
                          | ((quint32)p[3] << 24);

            if (m_frameLength == 0 || m_frameLength > MAX_FRAME_SIZE) {
                emit errorOccurred(QString("invalid frame length: %1").arg(m_frameLength));
                m_socket->abort();
                return;
            }
            m_frameBuffer.clear();
            m_readingLength = false;
        } else {
            qint64 need = (qint64)m_frameLength - m_frameBuffer.size();
            QByteArray chunk = m_socket->read(need);
            m_frameBuffer.append(chunk);

            if ((quint32)m_frameBuffer.size() >= m_frameLength) {
                QByteArray frame = m_frameBuffer;
                m_readingLength = true;
                m_frameLength = 0;
                m_frameBuffer.clear();
                emit frameReceived(frame);
            }
        }
    }
}

void ArmTcpClient::onSocketDisconnected()
{
    m_readingLength = true;
    m_frameLength = 0;
    m_frameBuffer.clear();
    emit disconnected();
}

void ArmTcpClient::onSocketError(QAbstractSocket::SocketError)
{
    emit errorOccurred(m_socket->errorString());
}

/*
 * 指令发送：4 字节小端长度 + 指令内容
 * 例："{#005P1800T3000!}" 共 17 字节
 *   -> 11 00 00 00 7B 23 30 30 35 50 31 38 30 30 54 33 30 30 30 21 7D
 * 服务端先读 4 字节得到 17，再精确读 17 字节后一次性写串口。
 */
bool ArmTcpClient::sendCommand(const QByteArray &cmd)
{
    if (m_socket->state() != QAbstractSocket::ConnectedState) {
        emit errorOccurred("not connected");
        return false;
    }
    if (cmd.isEmpty() || cmd.size() > MAX_CMD_SIZE) {
        emit errorOccurred(QString("invalid command length: %1").arg(cmd.size()));
        return false;
    }

    quint32 len = (quint32)cmd.size();
    char header[4];
    header[0] = (char)(len & 0xFF);
    header[1] = (char)((len >> 8) & 0xFF);
    header[2] = (char)((len >> 16) & 0xFF);
    header[3] = (char)((len >> 24) & 0xFF);

    qint64 n = m_socket->write(header, 4);
    n += m_socket->write(cmd);
    m_socket->flush();

    if (n != 4 + cmd.size()) {
        emit errorOccurred("socket write incomplete");
        return false;
    }
    emit commandSent(cmd, len);
    return true;
}