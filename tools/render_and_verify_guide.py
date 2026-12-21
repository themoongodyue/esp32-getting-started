"""Expand code blocks from actual examples and check tutorial consistency."""
from pathlib import Path
import configparser
import json
import re

ROOT = Path(__file__).resolve().parents[1]
GUIDE = ROOT / "PlatformIO_ESP-IDF_Wokwi_中文入门指南.md"
text = GUIDE.read_text(encoding="utf-8")
languages = {".c": "c", ".h": "c", ".ini": "ini", ".toml": "toml", ".json": "json"}

def expand(match):
    relative = match.group(1)
    path = ROOT / relative
    language = "cmake" if path.name == "CMakeLists.txt" else languages.get(path.suffix, "text")
    code = path.read_text(encoding="utf-8").rstrip()
    return f"<!-- CODE: {relative} -->\n\n```{language}\n{code}\n```"

pattern = r"<!-- CODE: ([^>]+) -->(?:\n\n```[^\n]*\n.*?\n```)?"
text = re.sub(pattern, expand, text, flags=re.DOTALL)
GUIDE.write_text(text, encoding="utf-8")

projects = sorted(path for path in (ROOT / "examples").iterdir() if path.is_dir())
assert len(projects) == 6
valid_pins = {
    "board-esp32-devkit-c-v4": {"18", "19", "21", "22", "34", "3V3", "GND.1", "TX", "RX"},
    "wokwi-led": {"A", "C"}, "wokwi-resistor": {"1", "2"},
    "wokwi-pushbutton": {"1.l", "1.r", "2.l", "2.r"},
    "wokwi-potentiometer": {"SIG", "VCC", "GND"},
    "board-ssd1306": {"SDA", "SCL", "VCC", "GND"},
}
for project in projects:
    ini = configparser.ConfigParser()
    ini.read(project / "platformio.ini", encoding="utf-8")
    assert ini["env:esp32dev"]["platform"] == "platformio/espressif32@6.13.0"
    assert ini["env:esp32dev"]["framework"] == "espidf"
    diagram = json.loads((project / "diagram.json").read_text(encoding="utf-8"))
    parts = {part["id"]: part["type"] for part in diagram["parts"]}
    assert len(parts) == len(diagram["parts"])
    for connection in diagram["connections"]:
        for endpoint in connection[:2]:
            name, pin = endpoint.split(":", 1)
            if name == "$serialMonitor":
                assert pin in {"TX", "RX"}
            else:
                assert pin in valid_pins[parts[name]], (project, endpoint)
    descriptor = json.loads((project / "wokwi/flasher_args.json").read_text(encoding="utf-8"))
    assert set(descriptor["flash_files"]) == {"0x1000", "0x8000", "0x10000"}
    component = (project / "src/CMakeLists.txt").read_text(encoding="utf-8")
    for source in re.findall(r'"([^"\n]+\.c)"', component):
        assert (project / "src" / source).is_file()

for item in ["wifi.c", "wifi.h"]:
    assert (ROOT / "examples/05_wifi_http/src" / item).read_bytes() == (ROOT / "examples/06_oled_dashboard/src" / item).read_bytes()

fences = [line for line in text.splitlines() if line.startswith("```")]
assert len(fences) % 2 == 0
for target in re.findall(r"\]\(([^)]+)\)", text):
    if target.startswith("#"):
        assert f'id="{target[1:]}"' in text, target
    elif not target.startswith(("https://", "http://")):
        assert (ROOT / target).exists(), target
assert "\ufffd" not in text
mapping_file = ROOT / ".guide-verification/project-root.json"
if mapping_file.exists():
    mapping = json.loads(mapping_file.read_text(encoding="utf-8"))
    project_root = Path(mapping["project_root"])
    for entry in mapping["sources"]:
        assert (project_root / entry["path"]).read_bytes() == (ROOT / "examples" / entry["path"]).read_bytes()
    results_file = ROOT / ".guide-verification/build-results.json"
    if results_file.exists():
        results = json.loads(results_file.read_text(encoding="utf-8"))
        assert len(results) == 6 and all(result["success"] for result in results)
        for result in results:
            project = project_root / result["project"]
            generated = json.loads((project / ".pio/build/esp32dev/flasher_args.json").read_text(encoding="utf-8"))
            handwritten = json.loads((project / "wokwi/flasher_args.json").read_text(encoding="utf-8"))
            assert generated["flash_settings"]["flash_size"] == handwritten["flash_settings"]["flash_size"]
            assert set(generated["flash_files"]) == set(handwritten["flash_files"])
            for relative in handwritten["flash_files"].values():
                assert (project / "wokwi" / relative).is_file()
            config = (project / "sdkconfig.esp32dev").read_text(encoding="utf-8")
            assert "CONFIG_FREERTOS_HZ=1000\n" in config
            assert 'CONFIG_ESPTOOLPY_FLASHSIZE="4MB"\n' in config
        assert "<!-- END VALIDATION -->" in text and "进行中：" not in text
        print("Confirmed six successful builds, identical source copies and flash descriptors.")
print(f"Verified {len(projects)} projects, {len(fences) // 2} code blocks, links and JSON connections.")
print(f"Guide: {len(text.splitlines())} lines, {len(text)} characters.")
