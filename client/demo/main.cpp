/*
 * demo/main.cpp —— 控制台版通信演示：连接服务端，保存第一帧到 frame.jpg，再发一条舵机指令
 * 用法：./arm_client_demo <host> <port> [command]
 */
#include <QCoreApplication>
#include <QTimer>
#include <QFile>
#include <QTextStream>
#include "armtcpclient.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);

    if (argc < 3) {
        out << "usage: " << argv[0] << " <host> <port> [command]" << endl;
        return 1;
    }

    QString host = QString::fromLocal8Bit(argv[1]);
    quint16 port = (quint16)QString::fromLocal8Bit(argv[2]).toUShort();
    QByteArray cmd = (argc >= 4) ? QByteArray(argv[3]) : QByteArray("{#005P1800T3000!}");

    ArmTcpClient client;
    bool cmdSent = false;
    int frames = 0;

    QObject::connect(&client, &ArmTcpClient::connected, [&]() {
        out << "[demo] connected to " << host << ":" << port << ", waiting frames..." << endl;
    });
    QObject::connect(&client, &ArmTcpClient::errorOccurred, [&](const QString &msg) {
        out << "[demo] error: " << msg << endl;
    });
    QObject::connect(&client, &ArmTcpClient::disconnected, [&]() {
        out << "[demo] disconnected" << endl;
        app.quit();
    });
    QObject::connect(&client, &ArmTcpClient::frameReceived, [&](const QByteArray &frame) {
        frames++;
        if (frames == 1) {
            QFile f("frame.jpg");
            if (f.open(QIODevice::WriteOnly)) {
                f.write(frame);
                f.close();
                out << "[demo] frame #1 received: " << frame.size() << " bytes -> saved frame.jpg" << endl;
            }
        } else if (frames <= 3) {
            out << "[demo] frame #" << frames << " received: " << frame.size() << " bytes" << endl;
        }
        if (!cmdSent) {
            cmdSent = true;
            if (client.sendCommand(cmd))
                out << "[demo] command sent: " << QString::fromLatin1(cmd) << " (" << cmd.size() << " bytes)" << endl;
            QTimer::singleShot(1500, &app, &QCoreApplication::quit);
        }
    });

    client.connectToServer(host, port);
    QTimer::singleShot(8000, &app, &QCoreApplication::quit);
    return app.exec();
}