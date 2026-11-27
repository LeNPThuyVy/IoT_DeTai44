"""Script kiem chung tu dong tinh nhat quan cua du an IoT De Tai 44.

Su dung duong dan tuong doi (portable) dua tren thu muc goc cua repo IoT_DeTai44.
Chay bang: py -3.12 scripts/verify_project.py
"""

from __future__ import annotations

import json
import re
import subprocess
import sys
from pathlib import Path

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

PROJECT = Path(__file__).resolve().parent.parent

errors: list[str] = []
checks: list[str] = []


def check(cond: bool, msg: str) -> None:
    if cond:
        checks.append(f"[PASS] {msg}")
    else:
        errors.append(f"[FAIL] {msg}")


# 1. Kiem tra ton tai cac tep bat buoc & sach se cua src/
required_files = [
    ("README.md", 500),
    (".gitignore", 50),
    ("platformio.ini", 100),
    ("wokwi.toml", 50),
    ("libraries.txt", 30),
    ("diagram.json", 500),
    ("include/config.h", 500),
    ("src/main.cpp", 2000),
    ("middleware/nodered_flows.json", 2000),
    ("scripts/test_mqtt.py", 1000),
    ("docs/Bao_Cao_Ky_Thuat_DeTai44_Full_10Tuan.md", 2000),
    ("docs/Huong_Dan_Chay_Demo_Va_QA_Nghiem_Thu.md", 2000),
    ("docs/slides_detai44.html", 2000),
    ("docs/images/README.md", 200),
]
for rel_path, min_size in required_files:
    p = PROJECT / rel_path
    size = p.stat().st_size if p.exists() else 0
    check(p.exists() and size >= min_size, f"Required file {rel_path} exists ({size} bytes)")

check(not (PROJECT / "src" / "sketch.ino").exists(), "Legacy src/sketch.ino removed (replaced by src/main.cpp)")

# 2. Kiem tra .gitignore
gitignore = (PROJECT / ".gitignore").read_text(encoding="utf-8")
for pat in [".pio/", ".history/", ".env", "*.bin", "middleware/*.csv", ".vscode/c_cpp_properties.json"]:
    check(pat in gitignore, f".gitignore contains '{pat}'")
check("docs/*" not in gitignore.splitlines(), ".gitignore does not block all docs/*")

# 3. Doi chieu 10 chan GPIO giua include/config.h va diagram.json
diagram = json.loads((PROJECT / "diagram.json").read_text(encoding="utf-8"))
config_h = (PROJECT / "include" / "config.h").read_text(encoding="utf-8")
main_cpp = (PROJECT / "src" / "main.cpp").read_text(encoding="utf-8")

connected_esp_pins: set[int] = set()
for conn in diagram.get("connections", []):
    for end in conn[:2]:
        if isinstance(end, str) and end.startswith("esp:"):
            pin = end.split(":", 1)[1]
            if pin.isdigit():
                connected_esp_pins.add(int(pin))

expected_pins = {
    "HX711_DOUT": 16,
    "HX711_SCK": 4,
    "IR_ENTRY_PIN": 17,
    "IR_EXIT_LIGHT_PIN": 19,
    "IR_EXIT_HEAVY_PIN": 26,
    "SERVO_PIN": 13,
    "LED_CONVEYOR": 27,
    "LED_LIGHT": 32,
    "LED_HEAVY": 33,
    "BUZZER_PIN": 14,
}
for macro, pin in expected_pins.items():
    m = re.search(rf"#define\s+{macro}\s+(\d+)", config_h)
    check(m is not None and int(m.group(1)) == pin, f"include/config.h defines {macro} = {pin}")
    check(pin in connected_esp_pins, f"diagram.json connects esp:{pin} ({macro})")

# 4. Kiem tra static include/config.h & src/main.cpp
ir_defs = re.findall(r"^\s*#define\s+IR_ACTIVE_LEVEL\b.*$", config_h, flags=re.MULTILINE)
check(len(ir_defs) == 1, f"include/config.h has exactly 1 IR_ACTIVE_LEVEL definition (found {len(ir_defs)})")
check(bool(ir_defs) and "IR_ACTIVE_LEVEL HIGH" in ir_defs[0], "IR_ACTIVE_LEVEL set to HIGH for Wokwi slide-switch")

check('#include "config.h"' in main_cpp, 'src/main.cpp includes "config.h"')
check(
    "MQTT_BUFFER_SIZE" in config_h and "= 512" in config_h and "setBufferSize(MQTT_BUFFER_SIZE)" in main_cpp,
    "MQTT buffer size configured to 512 via config.h",
)
check(
    "MQTT_KEEPALIVE_S" in config_h and "= 30" in config_h and "setKeepAlive(MQTT_KEEPALIVE_S)" in main_cpp,
    "MQTT keepAlive configured to 30s via config.h",
)

# Kiem tra can bang dau ngoac tren main.cpp
clean_code = re.sub(r"//.*", "", main_cpp)
clean_code = re.sub(r"/\*.*?\*/", "", clean_code, flags=re.DOTALL)
clean_code = re.sub(r'"(?:\\.|[^"\\])*"', '""', clean_code)
check(
    clean_code.count("{") == clean_code.count("}"),
    f"src/main.cpp curly braces balanced ({clean_code.count('{')}/{clean_code.count('}')})",
)
check(
    clean_code.count("(") == clean_code.count(")"),
    f"src/main.cpp parentheses balanced ({clean_code.count('(')}/{clean_code.count(')')})",
)

# Trich xuat 4 MQTT topics tu include/config.h
sketch_topics = dict(re.findall(r'const char\*\s*(?:const\s+)?(TOPIC_\w+)\s*=\s*"([^"]+)"', config_h))
check(len(sketch_topics) == 4, f"include/config.h defines 4 MQTT topics: {sketch_topics}")

# Trich xuat 8 lenh Downlink tu src/main.cpp
sketch_cmds = set(re.findall(r'strcmp\(cmd,\s*"([A-Z_]+)"\)\s*==\s*0', main_cpp))
expected_cmds = {"STOP", "START", "SET_THRESHOLD", "RESET_COUNTS", "TARE", "CLEAR_ALERT", "TEST_SERVO", "ECO"}
check(expected_cmds.issubset(sketch_cmds), f"src/main.cpp supports all 8 Downlink commands: {sorted(sketch_cmds)}")

# Kiem tra che do ECO / Light Sleep
check("esp_light_sleep_start" in main_cpp, "src/main.cpp includes esp_light_sleep_start() support")
check("esp_wifi_set_ps" in main_cpp, "src/main.cpp configures Wi-Fi modem sleep (esp_wifi_set_ps)")
check("setCpuFrequencyMhz" in main_cpp, "src/main.cpp uses CPU frequency scaling (setCpuFrequencyMhz)")
check('"power_mode"' in main_cpp and '"cpu_mhz"' in main_cpp, "src/main.cpp publishes power_mode and cpu_mhz")

# 5. Kiem tra platformio.ini & libraries.txt
pio_ini = (PROJECT / "platformio.ini").read_text(encoding="utf-8")
libs_txt = (PROJECT / "libraries.txt").read_text(encoding="utf-8")
for lib in ["HX711", "ESP32Servo", "PubSubClient", "ArduinoJson"]:
    check(lib in pio_ini, f"platformio.ini includes {lib}")
    check(lib in libs_txt, f"libraries.txt includes {lib}")

# 6. Kiem tra tinh toan ven Node-RED Flow JSON
flows = json.loads((PROJECT / "middleware" / "nodered_flows.json").read_text(encoding="utf-8"))
check(isinstance(flows, list) and len(flows) > 20, f"nodered_flows.json parsed as list of {len(flows)} nodes")

node_ids = [n["id"] for n in flows]
check(len(node_ids) == len(set(node_ids)), "All Node-RED node IDs are unique")
id_map = {n["id"]: n for n in flows}

wire_errors: list[str] = []
ref_errors: list[str] = []
nr_mqtt_topics: set[str] = set()
nr_cmds: set[str] = set()

for n in flows:
    nid = n["id"]
    ntype = n["type"]
    if "wires" in n:
        if ntype == "function" and "outputs" in n:
            if len(n["wires"]) != int(n["outputs"]):
                wire_errors.append(f"{nid}: outputs={n['outputs']} != len(wires)={len(n['wires'])}")
        for out_list in n["wires"]:
            for target in out_list:
                if target not in id_map:
                    wire_errors.append(f"{nid} -> missing target {target}")
    for ref_key in ("z", "broker", "group", "tab"):
        if ref_key == "broker" and ntype == "mqtt-broker":
            continue
        if ref_key in n and n[ref_key]:
            if n[ref_key] not in id_map:
                ref_errors.append(f"{nid}.{ref_key} -> missing {n[ref_key]}")
    if ntype in ("mqtt in", "mqtt out"):
        nr_mqtt_topics.add(n.get("topic", ""))
    if n.get("payloadType") == "json" and n.get("payload"):
        parsed = json.loads(n["payload"])
        if "cmd" in parsed:
            nr_cmds.add(parsed["cmd"])
    if ntype == "function":
        for c in re.findall(r"cmd:\s*'([A-Z_]+)'", n.get("func", "")):
            nr_cmds.add(c)

check(len(wire_errors) == 0, f"All Node-RED wires and output counts valid (errors={wire_errors})")
check(len(ref_errors) == 0, f"All Node-RED tab/broker/group references valid (errors={ref_errors})")
check(set(sketch_topics.values()) == nr_mqtt_topics, f"Node-RED MQTT topics match config.h 100%: {sorted(nr_mqtt_topics)}")
check(nr_cmds.issubset(sketch_cmds), f"All Node-RED downlink cmds supported by ESP32: {sorted(nr_cmds)}")

# 7. Kiem tra Slide HTML tu chua (12 slides, khong CDN ngoai)
slides_path = PROJECT / "docs" / "slides_detai44.html"
if slides_path.exists():
    slides_html = slides_path.read_text(encoding="utf-8")
    slide_matches = re.findall(r'<section\b[^>]*\bclass="[^"]*\bslide\b', slides_html)
    check(len(slide_matches) == 12, f"docs/slides_detai44.html contains exactly 12 slides (found {len(slide_matches)})")
    check("</html>" in slides_html.lower(), "docs/slides_detai44.html has closing </html>")
    has_cdn = any(bad in slides_html.lower() for bad in ("https://cdn", "http://cdn", "fonts.googleapis", "unpkg.com", "jsdelivr.net"))
    check(not has_cdn, "docs/slides_detai44.html has zero external CDN dependencies")

# 8. Kiem tra sach se Git (.history khong con duoc track)
if (PROJECT / ".git").exists():
    res = subprocess.run(
        ["git", "-C", str(PROJECT), "ls-files", ".history"],
        capture_output=True,
        text=True,
        encoding="utf-8",
        check=False,
    )
    tracked_hist = [line for line in res.stdout.splitlines() if line.strip()]
    check(res.returncode == 0 and len(tracked_hist) == 0, f"Git does not track .history/ (count={len(tracked_hist)})")

for line in checks:
    print(line)
for line in errors:
    print(line)

print(f"\nSUMMARY: {len(checks)} PASSED, {len(errors)} FAILED")
sys.exit(1 if errors else 0)
