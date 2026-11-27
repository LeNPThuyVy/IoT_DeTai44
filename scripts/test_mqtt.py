"""CLI test MQTT 2 chieu (Uplink/Downlink) cho De Tai 44 - Phan Loai Buu Kien.

Ho tro:
- Chay ngay bang thu vien chuan Python 3.12 (pure-stdlib MQTT 3.1.1 TCP client)
- Tu dong dung `paho-mqtt` neu may da cai dat (hoac chon qua `--backend`)
- Theo doi 3 topic Uplink (`telemetry`, `state`, `alert`) va gui du 8 lenh Downlink (`cmd`)
"""

from __future__ import annotations

import argparse
import json
import random
import socket
import struct
import sys
import threading
import time
from typing import Callable, Optional

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
if hasattr(sys.stderr, "reconfigure"):
    sys.stderr.reconfigure(encoding="utf-8", errors="replace")

DEFAULT_BROKER = "broker.hivemq.com"
DEFAULT_PORT = 1883
DEFAULT_PREFIX = "iot44/pkgsort"

VALID_PRESENCE_G = 20.0
VALID_MAX_LIMIT_G = 10000.0


def make_topics(prefix: str) -> dict[str, str]:
    clean = prefix.strip().strip("/")
    return {
        "telemetry": f"{clean}/telemetry",
        "state": f"{clean}/state",
        "alert": f"{clean}/alert",
        "cmd": f"{clean}/cmd",
    }


def build_command_payload(
    cmd_name: str,
    threshold_g: Optional[float] = None,
    max_weight_g: Optional[float] = None,
    angle: Optional[int] = None,
    enable: Optional[bool] = None,
) -> dict:
    """Tao payload JSON khop 100% voi mqttCallback() trong src/main.cpp."""
    key = cmd_name.strip().upper()
    if key in ("STOP", "START", "RESET_COUNTS", "TARE", "CLEAR_ALERT"):
        return {"cmd": key}
    if key == "RESET":
        return {"cmd": "RESET_COUNTS"}
    if key == "ECO_ON":
        return {"cmd": "ECO", "enable": True}
    if key == "ECO_OFF":
        return {"cmd": "ECO", "enable": False}
    if key == "ECO":
        return {"cmd": "ECO", "enable": True if enable is None else bool(enable)}
    if key in ("SET_THRESHOLD", "THRESHOLD"):
        th = 500.0 if threshold_g is None else float(threshold_g)
        mx = 5000.0 if max_weight_g is None else float(max_weight_g)
        if not (VALID_PRESENCE_G < th < mx <= VALID_MAX_LIMIT_G):
            raise ValueError(
                f"Nguong khong hop le: yeu cau {VALID_PRESENCE_G:.0f}g < threshold ({th}) "
                f"< max ({mx}) <= {VALID_MAX_LIMIT_G:.0f}g"
            )
        return {"cmd": "SET_THRESHOLD", "threshold_g": th, "max_weight_g": mx}
    if key in ("TEST_SERVO", "SERVO"):
        ang = 90 if angle is None else int(angle)
        if not (0 <= ang <= 180):
            raise ValueError(f"Goc Servo phai nam trong [0, 180], nhan duoc {ang}")
        return {"cmd": "TEST_SERVO", "angle": ang}
    raise ValueError(f"Lenh khong duoc ho tro: {cmd_name}")


# ---------------------------------------------------------------------------
# Pure-stdlib MQTT 3.1.1 Codec & Minimal Client (zero external dependencies)
# ---------------------------------------------------------------------------
def encode_remaining_length(length: int) -> bytes:
    if length < 0 or length > 268_435_455:
        raise ValueError(f"MQTT remaining length out of range: {length}")
    out = bytearray()
    while True:
        byte = length % 128
        length //= 128
        if length > 0:
            byte |= 0x80
        out.append(byte)
        if length == 0:
            break
    return bytes(out)


def encode_utf8(text: str) -> bytes:
    raw = text.encode("utf-8")
    return struct.pack("!H", len(raw)) + raw


def build_connect_packet(client_id: str, keepalive: int = 30, clean_session: bool = True) -> bytes:
    var_header = encode_utf8("MQTT") + bytes([0x04, 0x02 if clean_session else 0x00]) + struct.pack("!H", keepalive)
    payload = encode_utf8(client_id)
    remaining = var_header + payload
    return bytes([0x10]) + encode_remaining_length(len(remaining)) + remaining


def build_publish_packet(topic: str, payload: bytes, qos: int = 0, retain: bool = False, packet_id: int = 1) -> bytes:
    if qos not in (0, 1):
        raise ValueError("Only QoS 0 or 1 supported")
    header_byte = 0x30 | ((qos & 0x03) << 1) | (0x01 if retain else 0x00)
    var_header = encode_utf8(topic)
    if qos > 0:
        var_header += struct.pack("!H", packet_id)
    remaining = var_header + payload
    return bytes([header_byte]) + encode_remaining_length(len(remaining)) + remaining


def build_subscribe_packet(packet_id: int, subscriptions: list[tuple[str, int]]) -> bytes:
    var_header = struct.pack("!H", packet_id)
    payload = bytearray()
    for topic, qos in subscriptions:
        payload += encode_utf8(topic) + bytes([qos & 0x03])
    remaining = var_header + bytes(payload)
    return bytes([0x82]) + encode_remaining_length(len(remaining)) + remaining


def build_pingreq_packet() -> bytes:
    return b"\xC0\x00"


def build_disconnect_packet() -> bytes:
    return b"\xE0\x00"


def parse_packet(buf: bytearray) -> Optional[tuple[int, int, bytes]]:
    """Doc 1 goi MQTT hoan chinh tu buffer; tra ve None neu chua du byte."""
    if len(buf) < 2:
        return None
    first = buf[0]
    pkt_type = (first >> 4) & 0x0F
    flags = first & 0x0F

    multiplier = 1
    remaining_len = 0
    idx = 1
    while True:
        if idx >= len(buf):
            return None
        encoded = buf[idx]
        idx += 1
        remaining_len += (encoded & 0x7F) * multiplier
        if (encoded & 0x80) == 0:
            break
        multiplier *= 128
        if multiplier > 128 * 128 * 128:
            raise ValueError("Malformed MQTT Remaining Length")

    total_len = idx + remaining_len
    if len(buf) < total_len:
        return None

    body = bytes(buf[idx:total_len])
    del buf[:total_len]
    return pkt_type, flags, body


def decode_publish_body(flags: int, body: bytes) -> tuple[str, bytes]:
    if len(body) < 2:
        raise ValueError("Truncated PUBLISH packet")
    topic_len = struct.unpack("!H", body[:2])[0]
    pos = 2 + topic_len
    if pos > len(body):
        raise ValueError("Invalid topic length in PUBLISH packet")
    topic = body[2:pos].decode("utf-8", errors="replace")
    qos = (flags >> 1) & 0x03
    if qos > 0:
        if pos + 2 > len(body):
            raise ValueError("Missing packet ID in QoS PUBLISH")
        pos += 2
    return topic, body[pos:]


class StdlibMqttClient:
    """MQTT 3.1.1 client thuan Python stdlib."""

    def __init__(self, broker: str, port: int, client_id: str, keepalive: int = 30) -> None:
        self.broker = broker
        self.port = port
        self.client_id = client_id
        self.keepalive = keepalive
        self.sock: Optional[socket.socket] = None
        self.on_message: Optional[Callable[[str, bytes], None]] = None
        self._send_lock = threading.Lock()
        self._stop_event = threading.Event()
        self._connack_event = threading.Event()
        self._connack_rc: Optional[int] = None
        self._packet_id = 1
        self._reader_thread: Optional[threading.Thread] = None
        self._ping_thread: Optional[threading.Thread] = None

    def connect(self, timeout: float = 8.0) -> None:
        self.sock = socket.create_connection((self.broker, self.port), timeout=timeout)
        self.sock.settimeout(0.5)
        self._stop_event.clear()
        self._connack_event.clear()
        self._connack_rc = None

        self._reader_thread = threading.Thread(target=self._reader_loop, daemon=True)
        self._reader_thread.start()

        pkt = build_connect_packet(self.client_id, keepalive=self.keepalive)
        self._send_raw(pkt)

        if not self._connack_event.wait(timeout=timeout):
            self.disconnect()
            raise TimeoutError(f"Het thoi gian cho CONNACK tu {self.broker}:{self.port}")
        if self._connack_rc != 0:
            rc = self._connack_rc
            self.disconnect()
            raise ConnectionError(f"Broker tu choi ket noi, CONNACK rc={rc}")

        self._ping_thread = threading.Thread(target=self._keepalive_loop, daemon=True)
        self._ping_thread.start()

    def subscribe(self, topics: list[str], qos: int = 0) -> None:
        with self._send_lock:
            pid = self._packet_id
            self._packet_id = (self._packet_id % 65535) + 1
            pkt = build_subscribe_packet(pid, [(t, qos) for t in topics])
            self._send_raw_unlocked(pkt)

    def publish(self, topic: str, payload: str | bytes, qos: int = 0, retain: bool = False) -> None:
        raw = payload.encode("utf-8") if isinstance(payload, str) else payload
        with self._send_lock:
            pid = self._packet_id
            if qos > 0:
                self._packet_id = (self._packet_id % 65535) + 1
            pkt = build_publish_packet(topic, raw, qos=qos, retain=retain, packet_id=pid)
            self._send_raw_unlocked(pkt)

    def disconnect(self) -> None:
        self._stop_event.set()
        if self.sock is not None:
            try:
                self._send_raw(build_disconnect_packet())
            except OSError:
                pass
            try:
                self.sock.close()
            except OSError:
                pass
            self.sock = None

    def _send_raw(self, data: bytes) -> None:
        with self._send_lock:
            self._send_raw_unlocked(data)

    def _send_raw_unlocked(self, data: bytes) -> None:
        if self.sock is None:
            raise ConnectionError("MQTT socket chua ket noi")
        self.sock.sendall(data)

    def _keepalive_loop(self) -> None:
        interval = max(5.0, self.keepalive * 0.6)
        while not self._stop_event.wait(interval):
            try:
                self._send_raw(build_pingreq_packet())
            except OSError:
                break

    def _reader_loop(self) -> None:
        buf = bytearray()
        while not self._stop_event.is_set() and self.sock is not None:
            try:
                chunk = self.sock.recv(4096)
                if not chunk:
                    break
                buf.extend(chunk)
                while True:
                    parsed = parse_packet(buf)
                    if parsed is None:
                        break
                    pkt_type, flags, body = parsed
                    if pkt_type == 2 and len(body) >= 2:  # CONNACK
                        self._connack_rc = body[1]
                        self._connack_event.set()
                    elif pkt_type == 3:  # PUBLISH
                        topic, msg = decode_publish_body(flags, body)
                        if self.on_message is not None:
                            self.on_message(topic, msg)
                    elif pkt_type == 4 and len(body) >= 2:  # PUBACK
                        pass
            except socket.timeout:
                continue
            except OSError:
                break
            except Exception as exc:  # pragma: no cover - defensive log
                print(f"[STDLIB MQTT] Loi doc goi tin: {exc}", file=sys.stderr)
                break


# ---------------------------------------------------------------------------
# Optional paho-mqtt Backend Wrapper
# ---------------------------------------------------------------------------
class PahoMqttClient:
    def __init__(self, broker: str, port: int, client_id: str, keepalive: int = 30) -> None:
        import paho.mqtt.client as paho_mqtt  # type: ignore

        self.broker = broker
        self.port = port
        self.keepalive = keepalive
        self.on_message: Optional[Callable[[str, bytes], None]] = None
        self._conn_event = threading.Event()
        self._conn_rc: Optional[int] = None

        if hasattr(paho_mqtt, "CallbackAPIVersion"):
            self._client = paho_mqtt.Client(
                callback_api_version=paho_mqtt.CallbackAPIVersion.VERSION2,
                client_id=client_id,
            )
            self._client.on_connect = self._on_connect_v2
        else:
            self._client = paho_mqtt.Client(client_id=client_id)
            self._client.on_connect = self._on_connect_v1

        self._client.on_message = self._on_paho_message

    def _on_connect_v1(self, client, userdata, flags, rc) -> None:
        self._conn_rc = int(rc)
        self._conn_event.set()

    def _on_connect_v2(self, client, userdata, flags, reason_code, properties) -> None:
        val = getattr(reason_code, "value", reason_code)
        try:
            self._conn_rc = int(val)
        except (TypeError, ValueError):
            self._conn_rc = 0 if str(reason_code).lower() == "success" else 1
        self._conn_event.set()

    def _on_paho_message(self, client, userdata, msg) -> None:
        if self.on_message is not None:
            self.on_message(msg.topic, msg.payload)

    def connect(self, timeout: float = 8.0) -> None:
        self._conn_event.clear()
        self._client.connect(self.broker, self.port, self.keepalive)
        self._client.loop_start()
        if not self._conn_event.wait(timeout=timeout):
            self.disconnect()
            raise TimeoutError(f"Het thoi gian cho CONNACK tu {self.broker}:{self.port}")
        if self._conn_rc != 0:
            rc = self._conn_rc
            self.disconnect()
            raise ConnectionError(f"Broker tu choi ket noi, rc={rc}")

    def subscribe(self, topics: list[str], qos: int = 0) -> None:
        for t in topics:
            self._client.subscribe(t, qos=qos)

    def publish(self, topic: str, payload: str | bytes, qos: int = 0, retain: bool = False) -> None:
        info = self._client.publish(topic, payload=payload, qos=qos, retain=retain)
        info.wait_for_publish(timeout=5.0)

    def disconnect(self) -> None:
        try:
            self._client.loop_stop()
        finally:
            self._client.disconnect()


def create_client(backend: str, broker: str, port: int, client_id: str) -> StdlibMqttClient | PahoMqttClient:
    selected = backend
    if selected == "auto":
        try:
            import paho.mqtt.client  # type: ignore  # noqa: F401

            selected = "paho"
        except ImportError:
            selected = "stdlib"
    if selected == "paho":
        return PahoMqttClient(broker, port, client_id)
    return StdlibMqttClient(broker, port, client_id)


def format_uplink_message(topic: str, payload: bytes) -> str:
    ts = time.strftime("%H:%M:%S")
    text = payload.decode("utf-8", errors="replace")
    try:
        parsed = json.loads(text)
        pretty = json.dumps(parsed, ensure_ascii=False)
    except json.JSONDecodeError:
        pretty = text
    return f"[{ts}] {topic} -> {pretty}"


def run_monitor(client, topics: dict[str, str], duration: Optional[float] = None) -> None:
    def on_msg(topic: str, payload: bytes) -> None:
        print(format_uplink_message(topic, payload), flush=True)

    client.on_message = on_msg
    sub_list = [topics["telemetry"], topics["state"], topics["alert"]]
    client.subscribe(sub_list)
    print(f"Dang lang nghe 3 topic Uplink: {', '.join(sub_list)}")
    print("Nhan Ctrl+C de dung theo doi...\n")
    start = time.monotonic()
    try:
        while True:
            if duration is not None and (time.monotonic() - start) >= duration:
                break
            time.sleep(0.2)
    except KeyboardInterrupt:
        print("\nDa dung theo doi Uplink.")


def run_interactive_menu(client, topics: dict[str, str]) -> None:
    show_live = {"enabled": True}

    def on_msg(topic: str, payload: bytes) -> None:
        if show_live["enabled"]:
            print(f"\n  <UPLINK> {format_uplink_message(topic, payload)}", flush=True)

    client.on_message = on_msg
    client.subscribe([topics["telemetry"], topics["state"], topics["alert"]])

    menu = """
================ DE TAI 44 - MQTT CLI TEST TOOL ================
  Broker : {broker} | Topic CMD: {cmd_topic}
----------------------------------------------------------------
   1. STOP          - Dung bang tai tu xa (PAUSE)
   2. START         - Cho bang tai chay lai (RESUME)
   3. SET_THRESHOLD - Doi nguong Nhe/Nang & Qua tai
   4. RESET_COUNTS  - Reset 4 bo dem san luong ve 0
   5. TARE          - Hieu chuan diem 0g (khi dang IDLE)
   6. CLEAR_ALERT   - Tat coi canh bao Buzzer
   7. TEST_SERVO    - Xoay thu Servo (0 - 180 do)
   8. ECO ON        - Bat che do tiet kiem nang luong (80MHz)
   9. ECO OFF       - Tat che do ECO (ve 240MHz NORMAL)
  10. Theo doi Uplink chi tiet (chi xem telemetry/state/alert)
  11. Gui chuoi JSON tuy chinh
  12. Bat/Tat in Uplink tu dong (hien tai: {live})
   0. Thoat
================================================================"""

    while True:
        print(
            menu.format(
                broker=f"{client.broker}:{client.port}",
                cmd_topic=topics["cmd"],
                live="BAT" if show_live["enabled"] else "TAT",
            )
        )
        try:
            choice = input("Chon chuc nang [0-12]: ").strip()
        except (EOFError, KeyboardInterrupt):
            print("\nThoat.")
            break

        if choice == "0":
            break
        elif choice == "1":
            payload = build_command_payload("STOP")
        elif choice == "2":
            payload = build_command_payload("START")
        elif choice == "3":
            try:
                th = float(input("  Nhap threshold_g (mac dinh 500): ").strip() or "500")
                mx = float(input("  Nhap max_weight_g (mac dinh 5000): ").strip() or "5000")
                payload = build_command_payload("SET_THRESHOLD", threshold_g=th, max_weight_g=mx)
            except ValueError as exc:
                print(f"[LOI] {exc}")
                continue
        elif choice == "4":
            payload = build_command_payload("RESET_COUNTS")
        elif choice == "5":
            payload = build_command_payload("TARE")
        elif choice == "6":
            payload = build_command_payload("CLEAR_ALERT")
        elif choice == "7":
            try:
                ang = int(input("  Nhap goc Servo (45=Nhe, 90=Giua, 135=Nang): ").strip() or "90")
                payload = build_command_payload("TEST_SERVO", angle=ang)
            except ValueError as exc:
                print(f"[LOI] {exc}")
                continue
        elif choice == "8":
            payload = build_command_payload("ECO", enable=True)
        elif choice == "9":
            payload = build_command_payload("ECO", enable=False)
        elif choice == "10":
            prev = show_live["enabled"]
            show_live["enabled"] = False
            run_monitor(client, topics)
            client.on_message = on_msg
            show_live["enabled"] = prev
            continue
        elif choice == "11":
            raw = input("  Nhap JSON payload: ").strip()
            try:
                payload = json.loads(raw)
            except json.JSONDecodeError as exc:
                print(f"[LOI JSON] {exc}")
                continue
        elif choice == "12":
            show_live["enabled"] = not show_live["enabled"]
            print(f"Da chuyen trang thai in Uplink -> {'BAT' if show_live['enabled'] else 'TAT'}")
            continue
        else:
            print("Lua chon khong hop le.")
            continue

        msg = json.dumps(payload, ensure_ascii=False)
        client.publish(topics["cmd"], msg)
        print(f">> Da gui lenh len {topics['cmd']}: {msg}")
        time.sleep(0.3)


# ---------------------------------------------------------------------------
# Offline Self-Test (verifies MQTT codec & all 8 commands without network)
# ---------------------------------------------------------------------------
def run_self_test() -> int:
    passed = 0
    failed = 0

    def assert_ok(cond: bool, label: str) -> None:
        nonlocal passed, failed
        if cond:
            passed += 1
            print(f"[PASS] {label}")
        else:
            failed += 1
            print(f"[FAIL] {label}")

    # 1. Varint remaining length encode/decode
    for val in (0, 1, 127, 128, 16383, 16384, 2_097_151):
        enc = encode_remaining_length(val)
        expected_len = 1 if val < 128 else (2 if val < 16384 else 3)
        if val <= 16384:
            fake_pkt = bytearray([0x30]) + enc + bytearray(b"\x00" * val)
            parsed = parse_packet(fake_pkt)
            assert_ok(
                len(enc) == expected_len and parsed is not None and len(parsed[2]) == val and len(fake_pkt) == 0,
                f"Varint round-trip {val}",
            )
        else:
            assert_ok(len(enc) == expected_len and (enc[-1] & 0x80) == 0, f"Varint encoding shape {val}")

    # 2. Fixed packet formats
    conn_pkt = build_connect_packet("iot44-test", keepalive=30)
    assert_ok(conn_pkt[0] == 0x10 and b"MQTT\x04\x02\x00\x1e" in conn_pkt, "CONNECT packet MQTT 3.1.1 valid")
    sub_pkt = build_subscribe_packet(1, [("iot44/pkgsort/state", 0)])
    assert_ok(sub_pkt[0] == 0x82 and b"iot44/pkgsort/state" in sub_pkt, "SUBSCRIBE packet valid")
    assert_ok(build_pingreq_packet() == b"\xC0\x00", "PINGREQ packet valid")
    assert_ok(build_disconnect_packet() == b"\xE0\x00", "DISCONNECT packet valid")

    # 3. PUBLISH stream framing + fragmented buffer round-trip
    sample_payload = json.dumps({"online": True, "state": "IDLE", "power_mode": "ECO"}).encode("utf-8")
    pub1 = build_publish_packet("iot44/pkgsort/state", sample_payload, qos=0)
    pub2 = build_publish_packet("iot44/pkgsort/alert", b'{"type":"OVERLOAD"}', qos=1, packet_id=42)
    stream = bytearray(pub1[:5])
    assert_ok(parse_packet(stream) is None, "Fragmented PUBLISH returns None until complete")
    stream.extend(pub1[5:] + pub2)
    p1 = parse_packet(stream)
    p2 = parse_packet(stream)
    assert_ok(p1 is not None and p2 is not None and len(stream) == 0, "Back-to-back PUBLISH stream parsed cleanly")
    if p1 and p2:
        t1, b1 = decode_publish_body(p1[1], p1[2])
        t2, b2 = decode_publish_body(p2[1], p2[2])
        assert_ok(t1 == "iot44/pkgsort/state" and b1 == sample_payload, "QoS 0 PUBLISH decode round-trip")
        assert_ok(t2 == "iot44/pkgsort/alert" and b2 == b'{"type":"OVERLOAD"}', "QoS 1 PUBLISH decode round-trip")

    # 4. All 8 Downlink commands & validation
    expected_cmds = {
        "STOP": {"cmd": "STOP"},
        "START": {"cmd": "START"},
        "SET_THRESHOLD": {"cmd": "SET_THRESHOLD", "threshold_g": 1000.0, "max_weight_g": 5000.0},
        "RESET_COUNTS": {"cmd": "RESET_COUNTS"},
        "TARE": {"cmd": "TARE"},
        "CLEAR_ALERT": {"cmd": "CLEAR_ALERT"},
        "TEST_SERVO": {"cmd": "TEST_SERVO", "angle": 135},
        "ECO": {"cmd": "ECO", "enable": True},
    }
    built_cmds = {
        "STOP": build_command_payload("STOP"),
        "START": build_command_payload("START"),
        "SET_THRESHOLD": build_command_payload("SET_THRESHOLD", threshold_g=1000, max_weight_g=5000),
        "RESET_COUNTS": build_command_payload("RESET_COUNTS"),
        "TARE": build_command_payload("TARE"),
        "CLEAR_ALERT": build_command_payload("CLEAR_ALERT"),
        "TEST_SERVO": build_command_payload("TEST_SERVO", angle=135),
        "ECO": build_command_payload("ECO", enable=True),
    }
    assert_ok(built_cmds == expected_cmds, "All 8 Downlink command payloads match ESP32 contract")

    for bad_label, fn in [
        ("Threshold <= 20g rejected", lambda: build_command_payload("SET_THRESHOLD", threshold_g=15, max_weight_g=5000)),
        ("Threshold >= max rejected", lambda: build_command_payload("SET_THRESHOLD", threshold_g=5000, max_weight_g=5000)),
        ("Servo angle > 180 rejected", lambda: build_command_payload("TEST_SERVO", angle=200)),
    ]:
        raised = False
        try:
            fn()
        except ValueError:
            raised = True
        assert_ok(raised, bad_label)

    print(f"\nSELF-TEST SUMMARY: {passed} PASSED, {failed} FAILED")
    return 1 if failed else 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="CLI test MQTT 2 chieu cho De Tai 44 (Phan loai buu kien theo khoi luong)"
    )
    parser.add_argument("--broker", default=DEFAULT_BROKER, help=f"MQTT broker (mac dinh: {DEFAULT_BROKER})")
    parser.add_argument("--port", type=int, default=DEFAULT_PORT, help=f"MQTT port (mac dinh: {DEFAULT_PORT})")
    parser.add_argument("--prefix", default=DEFAULT_PREFIX, help=f"Topic prefix (mac dinh: {DEFAULT_PREFIX})")
    parser.add_argument(
        "--backend",
        choices=("auto", "paho", "stdlib"),
        default="auto",
        help="Backend MQTT (mac dinh: auto - tu chon paho hoac stdlib)",
    )
    parser.add_argument("--monitor", action="store_true", help="Chi lang nghe 3 topic Uplink (telemetry, state, alert)")
    parser.add_argument("--duration", type=float, default=None, help="Thoi gian monitor (giay) truoc khi dung")
    parser.add_argument(
        "--cmd",
        help="Gui 1 lenh Downlink nhanh: STOP, START, TARE, RESET, CLEAR_ALERT, ECO_ON, ECO_OFF, THRESHOLD, SERVO",
    )
    parser.add_argument("--threshold", type=float, default=500.0, help="Nguong threshold_g cho --cmd THRESHOLD")
    parser.add_argument("--max-weight", type=float, default=5000.0, help="Nguong max_weight_g cho --cmd THRESHOLD")
    parser.add_argument("--angle", type=int, default=90, help="Goc Servo (0..180) cho --cmd SERVO")
    parser.add_argument("--json", dest="raw_json", help="Gui chuoi JSON tuy chinh len topic cmd")
    parser.add_argument("--self-test", action="store_true", help="Chay kiem thu offline bo ma hoa MQTT va 8 lenh")
    args = parser.parse_args()

    if args.self_test:
        return run_self_test()

    topics = make_topics(args.prefix)
    client_id = f"iot44-cli-{random.randint(1000, 9999)}"
    client = create_client(args.backend, args.broker, args.port, client_id)

    try:
        client.connect()
        print(f"Da ket noi {args.broker}:{args.port} (client_id={client_id}, backend={type(client).__name__})")
    except Exception as exc:
        print(f"[LOI KET NOI] Khong ket noi duoc toi {args.broker}:{args.port}: {exc}", file=sys.stderr)
        return 1

    try:
        if args.raw_json:
            parsed = json.loads(args.raw_json)
            msg = json.dumps(parsed, ensure_ascii=False)
            client.publish(topics["cmd"], msg)
            print(f">> Da gui JSON tuy chinh len {topics['cmd']}: {msg}")
            time.sleep(0.3)
        elif args.cmd:
            payload = build_command_payload(
                args.cmd,
                threshold_g=args.threshold,
                max_weight_g=args.max_weight,
                angle=args.angle,
            )
            msg = json.dumps(payload, ensure_ascii=False)
            client.publish(topics["cmd"], msg)
            print(f">> Da gui lenh len {topics['cmd']}: {msg}")
            time.sleep(0.3)
        elif args.monitor:
            run_monitor(client, topics, duration=args.duration)
        else:
            run_interactive_menu(client, topics)
    finally:
        client.disconnect()
    return 0


if __name__ == "__main__":
    sys.exit(main())
