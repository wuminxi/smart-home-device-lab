#!/usr/bin/env python3
"""协议冒烟测试：模拟监控端连上 sim.exe，验证注册/遥测/命令/应答/错误码全链路。
用法：先启动 sim.exe，再执行 python tools/smoke_client.py
"""
import json
import socket
import sys
import time

HOST = "127.0.0.1"
PORT = 9527


class Client:
    def __init__(self, host=HOST, port=PORT):
        self.sock = socket.create_connection((host, port), timeout=5)
        self.sock.settimeout(0.2)
        self.buf = b""

    def read(self, seconds=1.5):
        msgs = []
        end = time.time() + seconds
        while time.time() < end:
            try:
                data = self.sock.recv(4096)
                if not data:
                    break
                self.buf += data
            except socket.timeout:
                continue
            while b"\n" in self.buf:
                line, self.buf = self.buf.split(b"\n", 1)
                if line.strip():
                    msgs.append(json.loads(line))
        return msgs

    def send_cmd(self, device_id, command, params, seq):
        msg = {
            "v": 1,
            "type": "control",
            "device_id": device_id,
            "seq": seq,
            "ts": int(time.time() * 1000),
            "payload": {"command": command, "params": params},
        }
        self.sock.sendall((json.dumps(msg) + "\n").encode())

    def close(self):
        self.sock.close()


def main():
    ok = True
    c = Client()
    first = c.read(1.5)
    types = sorted({m["type"] for m in first})
    print(f"[1] 连接后收到 {len(first)} 条报文，类型：{types}")
    if "register" not in types:
        print("    FAIL: 未收到 register")
        ok = False
    if "telemetry" not in types:
        print("    FAIL: 未收到 telemetry")
        ok = False

    c.send_cmd("light-01", "set_brightness", {"value": 88}, 101)
    resp = c.read(1.5)
    ack = [m for m in resp if m["type"] == "ack" and m["seq"] == 101]
    print(f"[2] 下发 set_brightness(88)，收到应答 {len(ack)} 条")
    if ack:
        print(f"    code={ack[0]['payload'].get('code')} state={ack[0]['payload'].get('state')}")
        if int(ack[0]["payload"].get("code")) != 0:
            print("    FAIL: code 非 0")
            ok = False
        if int(ack[0]["payload"].get("state", {}).get("brightness", -1)) != 88:
            print("    FAIL: 状态未更新为 88")
            ok = False
    else:
        print("    FAIL: 没有 ack，seq 未回显")
        ok = False

    c.send_cmd("light-01", "fly_to_moon", {}, 102)
    resp = c.read(1.0)
    err = [m for m in resp if m["type"] == "ack" and m["seq"] == 102]
    code = int(err[0]["payload"]["code"]) if err else None
    print(f"[3] 下发非法命令，返回 code={code}（期望 3 不支持）")
    if code != 3:
        ok = False

    c.send_cmd("ghost-99", "switch", {"on": 1}, 103)
    resp = c.read(1.0)
    err = [m for m in resp if m["type"] == "error" and m["seq"] == 103]
    code = int(err[0]["payload"]["code"]) if err else None
    print(f"[4] 向不存在的设备下发命令，返回 code={code}（期望 6 设备不存在）")
    if code != 6:
        ok = False

    c.close()
    print("\n=== 冒烟测试", "通过" if ok else "失败", "===")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
