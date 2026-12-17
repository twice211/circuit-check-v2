from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from shutil import which
import argparse
import os
import subprocess
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parent.parent

modes = {"normal": (0, "Final"), "dual": (1, "Dual"), "pa5": (2, "PA5"),
         "pa4": (3, "PA4"), "fixture": (4, "Fixture"),
         "telemetry": (6, "Telemetry-Serial"),
         "keymenu": (8, "KeyMenu"), "local": (9, "Local"),
         "local-touch": (13, "Local-GT911-5D"),
         "competition": (13,"Competition-Tuya-EC200U")}
parser = argparse.ArgumentParser(description="Build CircuitCheck from the Phase 1 Keil target with Arm GCC")
parser.add_argument("--mode", choices=modes, default="normal",
                    help="fixture (CSV), telemetry and local (NDJSON) target the 3.3 V X/A divider")
parser.add_argument("--samples", type=int, choices=(10, 32))
parser.add_argument("--vref-mv", type=int, help="measured ADC reference in mV (1800..3600)")
parser.add_argument("--csv", action="store_true", help="use the original CSV format in normal mode")
parser.add_argument("--out-dir", type=Path, help="output directory relative to the caller or absolute")
parser.add_argument("--touch-profile", choices=("stock-5510-gt911-5d-local",),
                    help="required only for the stock 5510 GT911 local touch target")
args = parser.parse_args()
local_touch = args.mode in ("local-touch","competition")
if local_touch != bool(args.touch_profile):
    parser.error("local-touch requires --touch-profile stock-5510-gt911-5d-local; omit for other modes")
if args.mode in ("telemetry", "local", "local-touch","competition") and args.csv:
    parser.error(f"{args.mode} uses NDJSON; omit --csv")
if args.mode == "keymenu" and (args.csv or args.samples is not None or args.vref_mv is not None):
    parser.error("keymenu never samples ADC; do not supply --csv, --samples or --vref-mv")
if args.vref_mv is not None and not 1800 <= args.vref_mv <= 3600:
    parser.error("--vref-mv must be in 1800..3600")

compiler = which(os.environ.get("ARM_GCC") or "arm-none-eabi-gcc")
if not compiler:
    raise SystemExit("Add Arm GNU Toolchain to PATH or set ARM_GCC to its gcc executable")
gcc = Path(compiler).absolute()
suffix = gcc.suffix

project = root / "Projects/MDK-ARM/atk_f407.uvprojx"
target = ET.parse(project).find("./Targets/Target")
controls = target.find("./TargetOption/TargetArmAds/Cads/VariousControls")
mode, label = modes[args.mode]
stem = ("CircuitCheck-Phase2-" if args.mode == "fixture" else "CircuitCheck-Phase1-") + label
if args.mode in ("telemetry", "local", "local-touch","competition"):
    stem = "CircuitCheck-Sprint-" + label
default = root / "Output/GCC"
build = args.out_dir.resolve() if args.out_dir else (default / args.mode if mode else default)
build.mkdir(parents=True, exist_ok=True)

def project_path(path):
    return (project.parent / path.replace("\\", "/")).resolve()

def run(command, cwd=root):
    subprocess.run([str(x) for x in command], cwd=cwd, check=True)

cpu = ["-mcpu=cortex-m4", "-mthumb", "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard"]
includes = ["-I" + str(project_path(p)) for p in controls.findtext("IncludePath").split(";") if p]
defines = ["-D" + d for d in controls.findtext("Define").split(",") if d]
defines.append(f"-DPROBE_DIAG_MODE={mode}")
if local_touch:
    defines.append("-DCC_LOCAL_STOCK5510_GT911_5D=1")
if args.mode=="competition":
    defines.append("-DCC_TUYA_CELL=1")
if args.samples is not None:
    defines.append(f"-DPROBE_SAMPLES={args.samples}U")
if args.vref_mv is not None:
    defines.append(f"-DPROBE_VREF_MV={args.vref_mv}U")
if args.csv:
    defines.append("-DPROBE_CSV=1")
sources = [project_path(f.text) for f in target.findall(".//FilePath") if f.text.lower().endswith(".c")]
if args.mode == "keymenu":
    stem = "CircuitCheck-KeyMenu"
    # Keep the Keil target untouched. Do not link the measurement application.
    sources.remove(root / "User/main.c")
    sources.remove(root / "User/adc_ui.c")
    sources.remove(root / "Drivers/BSP/ADC/adc.c")
    sources.append(root / "User/keymenu_main.c")
sources.extend([root / "gcc/startup_stm32f407xx.s", root / "gcc/serial_write.c"])

# Touch is a distinct size-checked image. Old build flags stay untouched.
touch_size_flags = ["-flto"] if local_touch else []

def compile_source(item):
    index, source = item
    obj = build / f"{index:03d}-{source.stem}.o"
    run([gcc, *cpu, *includes, *defines, "-Oz" if local_touch else "-Os", *touch_size_flags, "-g", "-ffunction-sections",
         "-fdata-sections", "-c", source, "-o", obj])
    return obj

with ThreadPoolExecutor(max_workers=min(os.cpu_count() or 1, 8)) as pool:
    objects = list(pool.map(compile_source, enumerate(sources)))
elf = build / (stem + ".elf")
# Link from the output directory: non-ASCII project paths no longer enter
# the ASCII response file, and commas in directory names don't split -Wl.
response = build / "objects.rsp"
response.write_text("\n".join(f'"{p.name}"' for p in objects), encoding="ascii")
run([gcc, *cpu, *touch_size_flags, "--specs=nano.specs", "--specs=nosys.specs",
     "-T", root / "gcc/STM32F407VGTx_FLASH.ld", "-Wl,--gc-sections",
     f"-Wl,--print-memory-usage,-Map,{stem}.map", f"@{response.name}", "-lm", "-o", elf], cwd=build)
run([gcc.with_name("arm-none-eabi-size" + suffix), elf])
hex_path = build / (stem + ".hex")
candidate = hex_path.with_suffix(".candidate.hex") if local_touch else hex_path
run([gcc.with_name("arm-none-eabi-objcopy" + suffix), "-O", "ihex", elf, candidate])
if local_touch:
    from check_flash_hex import verify_local_touch_hex
    try:
        span = verify_local_touch_hex(candidate, 0x08020000 if args.mode=="competition" else 0x08010000)
        candidate.replace(hex_path)
    except (OSError, ValueError) as error:
        raise SystemExit(f"Touch image not accepted: {error}") from error
    finally:
        candidate.unlink(missing_ok=True)
    print(f"Validated Flash sectors 0–{4 if span>65536 else 3}: span={span} bytes; last byte=0x{0x08000000+span-1:08X}")
