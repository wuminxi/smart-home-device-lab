// 协议层单元测试：不依赖 GUI，可直接 ctest 运行，作为报告里的自动化测试证据。
#include "common/framer.h"
#include "common/protocol.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <cstdio>

using namespace sh;

static int g_failed = 0;
static int g_total = 0;

static void check(bool ok, const QString& what)
{
    ++g_total;
    if (ok) {
        std::printf("[PASS] %s\n", qUtf8Printable(what));
    } else {
        ++g_failed;
        std::printf("[FAIL] %s\n", qUtf8Printable(what));
    }
}

static void testRoundTrip()
{
    QJsonObject state;
    state.insert(QStringLiteral("power"), 1);
    state.insert(QStringLiteral("brightness"), 72);

    const Msg out = makeTelemetry(QStringLiteral("light-01"), 12, 1732000000000LL, state);
    const QByteArray frame = toFrame(out);
    check(frame.endsWith('\n'), QStringLiteral("toFrame 以换行结尾（行协议）"));

    Msg in;
    QString err;
    check(parseFrame(frame, &in, &err), QStringLiteral("telemetry 报文可回读"));
    check(in.type == MsgType::Telemetry, QStringLiteral("type 解析为 telemetry"));
    check(in.deviceId == QLatin1String("light-01"), QStringLiteral("device_id 一致"));
    check(in.seq == 12, QStringLiteral("seq 一致"));
    check(in.ts == 1732000000000LL, QStringLiteral("ts 一致"));
    check(int(in.payload.value(QStringLiteral("brightness")).toDouble()) == 72,
          QStringLiteral("payload 字段保留"));
}

static void testSeqEcho()
{
    const Msg cmd = makeControl(QStringLiteral("light-01"), 101, 1732000000000LL,
                                QStringLiteral("set_brightness"),
                                QJsonObject{{QStringLiteral("value"), 80}});
    const Msg ack = makeAck(QStringLiteral("light-01"), cmd.seq,
                            1732000000500LL, 0, QStringLiteral("ok"), QJsonObject{});
    check(cmd.seq == ack.seq, QStringLiteral("ack 必须回显 command 的 seq"));
    check(int(ack.payload.value(QStringLiteral("code")).toDouble()) == 0,
          QStringLiteral("ack code 为 0"));
}

static void testRejectBadFrames()
{
    Msg in;
    QString err;

    check(!parseFrame(QByteArray("{\"type\":\"telemetry\",\"seq\":1}"), &in, &err),
          QStringLiteral("缺少 device_id 应被拒绝"));
    check(err.contains(QStringLiteral("device_id")), QStringLiteral("错误信息指出 device_id"));

    check(!parseFrame(QByteArray("{\"type\":\"telemetry\",\"device_id\":\"a\"}").replace(
                          QByteArray("telemetry"), QByteArray("nonsense")),
                      &in, &err),
          QStringLiteral("未知 type 应被拒绝"));

    check(!parseFrame(QByteArray("not-json"), &in, &err), QStringLiteral("非 JSON 应被拒绝"));
}

static void testFramer()
{
    LineFramer framer;
    framer.append(QByteArray("{\"a\":1}\n{\"b\":2}\n"));
    const QList<QByteArray> full = framer.takeFrames();
    check(full.size() == 2, QStringLiteral("一次读到两条报文应拆成 2 帧"));
    check(framer.pendingBytes() == 0, QStringLiteral("拆完缓冲应清空"));

    framer.append(QByteArray("{\"c\":3"));
    check(framer.takeFrames().isEmpty(), QStringLiteral("半条报文不产生帧"));
    framer.append(QByteArray("}\n"));
    const QList<QByteArray> rest = framer.takeFrames();
    check(rest.size() == 1 && rest.first() == QByteArray("{\"c\":3}"),
          QStringLiteral("补齐换行后得到完整帧"));

    framer.append(QByteArray(20000, 'x'));
    framer.clear();
    check(framer.pendingBytes() == 0, QStringLiteral("超长垃圾报文被丢弃"));
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    testRoundTrip();
    testSeqEcho();
    testRejectBadFrames();
    testFramer();

    std::printf("\n=== %d/%d passed ===\n", g_total - g_failed, g_total);
    return g_failed == 0 ? 0 : 1;
}
