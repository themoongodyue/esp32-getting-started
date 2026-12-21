"""Build selected tutorial projects and save a compact verification report."""
from pathlib import Path
import json
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
mapping_file = ROOT / ".guide-verification/project-root.json"
project_root = Path(json.loads(mapping_file.read_text(encoding="utf-8"))["project_root"]) if mapping_file.exists() else ROOT / "examples"
names = sys.argv[1:] or [path.name for path in sorted((ROOT / "examples").iterdir()) if path.is_dir()]
log_dir = ROOT / ".guide-verification"
log_dir.mkdir(exist_ok=True)
results = []
for name in names:
    project = project_root / name
    assert project.is_dir()
    print(f"Building {name}...", flush=True)
    with (log_dir / f"{name}.log").open("w", encoding="utf-8") as log:
        process = subprocess.Popen([sys.executable, "-m", "platformio",
                                    "run", "-d", str(project), "-e", "esp32dev"],
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                   text=True, encoding="utf-8", errors="replace")
        important = []
        for line in process.stdout:
            log.write(line)
            if "error:" in line.lower() or "FAILED" in line or "SUCCESS" in line:
                print(line.rstrip(), flush=True)
                important.append(line.rstrip())
        code = process.wait()
    build = project / ".pio/build/esp32dev"
    artifacts = {file: (build / file).stat().st_size if (build / file).exists() else None
                 for file in ["bootloader.bin", "partitions.bin", "firmware.bin", "firmware.elf"]}
    succeeded = code == 0 and all(artifacts.values()) and any("SUCCESS" in line for line in important) and not any("FAILED" in line for line in important)
    result = {"project": name, "exit_code": code, "success": succeeded, "artifacts": artifacts, "messages": important}
    results.append(result)
    (log_dir / "build-results.json").write_text(json.dumps(results, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(result, ensure_ascii=False), flush=True)
sys.exit(0 if all(result["success"] for result in results) else 1)
