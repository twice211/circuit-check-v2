from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from shutil import which
import argparse
import os
import subprocess
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parent.parent

modes = {"normal": (0, "Final"), "dual": (1, "Dual"), "pa5": (2, "PA5"),
         "pa4": (3, "PA4"), "fixture": (4, "Fixture")}
modes["stock5510-id"] = (11, "Stock5510ID")
modes["gt911-draw"] = (12, "GT911Draw")
parser = argparse.ArgumentParser(description="Build CircuitCheck from the Phase 1 Keil target with Arm GCC")
parser.add_argument("--mode", choices=modes, default="normal",
                    help="diagnostics always emit CSV; fixture is only for the 3.3 V X/A divider")
parser.add_argument("--samples", type=int, choices=(10, 32))
parser.add_argument("--vref-mv", type=int, help="measured ADC reference in mV (1800..3600)")
parser.add_argument("--csv", action="store_true", help="use the original CSV format in normal mode")
parser.add_argument("--out-dir", type=Path, help="output directory relative to the caller or absolute")
parser.add_argument("--touch-profile", choices=("stock-5510-id-only", "stock-5510-id-only-5d", "stock-5510-gt911-5d-draw"))
args = parser.parse_args()
profiles = {
    "stock5510-id": ("stock-5510-id-only", "stock-5510-id-only-5d"),
    "gt911-draw": ("stock-5510-gt911-5d-draw",),
}
if args.touch_profile not in profiles.get(args.mode, (None,)):
    parser.error(f"use the matching --touch-profile for stock5510-id / gt911-draw")
if args.mode in profiles and (args.csv or args.samples is not None or args.vref_mv is not None):
    parser.error(f"{args.mode} has no ADC or CSV mode")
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
if args.samples is not None:
    defines.append(f"-DPROBE_SAMPLES={args.samples}U")
if args.vref_mv is not None:
    defines.append(f"-DPROBE_VREF_MV={args.vref_mv}U")
if args.csv:
    defines.append("-DPROBE_CSV=1")
sources = [project_path(f.text) for f in target.findall(".//FilePath") if f.text.lower().endswith(".c")]
if args.mode == "stock5510-id":
    stem = "CircuitCheck-Stock5510-TouchID-ONLY"
    defines.append("-DCC_STOCK5510_ID_ONLY=1")
    if args.touch_profile == "stock-5510-id-only-5d":
        stem = "CircuitCheck-Stock5510-TouchID-5D-ONLY"
        defines.append("-DCC_STOCK5510_PROBE_5D=1")
    for unused in ("User/main.c", "User/adc_ui.c", "Drivers/BSP/ADC/adc.c"):
        sources.remove(root / unused)
    sources.append(root / "User/stock5510_id_main.c")
if args.mode == "gt911-draw":
    stem = "CircuitCheck-Stock5510-GT911-5D-DRAW"
    defines.append("-DCC_STOCK5510_GT911_DRAW=1")
    for unused in ("User/main.c", "User/adc_ui.c", "Drivers/BSP/ADC/adc.c"):
        sources.remove(root / unused)
    sources.append(root / "User/stock5510_gt911_main.c")
sources.extend([root / "gcc/startup_stm32f407xx.s", root / "gcc/serial_write.c"])

def compile_source(item):
    index, source = item
    obj = build / f"{index:03d}-{source.stem}.o"
    run([gcc, *cpu, *includes, *defines, "-Os", "-g", "-ffunction-sections",
         "-fdata-sections", "-c", source, "-o", obj])
    return obj

with ThreadPoolExecutor(max_workers=min(os.cpu_count() or 1, 8)) as pool:
    objects = list(pool.map(compile_source, enumerate(sources)))
elf = build / (stem + ".elf")
# Link from the output directory: non-ASCII project paths no longer enter
# the ASCII response file, and commas in directory names don't split -Wl.
response = build / "objects.rsp"
response.write_text("\n".join(f'"{p.name}"' for p in objects), encoding="ascii")
run([gcc, *cpu, "--specs=nano.specs", "--specs=nosys.specs",
     "-T", root / "gcc/STM32F407VGTx_FLASH.ld", "-Wl,--gc-sections",
     f"-Wl,--print-memory-usage,-Map,{stem}.map", f"@{response.name}", "-lm", "-o", elf], cwd=build)
run([gcc.with_name("arm-none-eabi-size" + suffix), elf])
run([gcc.with_name("arm-none-eabi-objcopy" + suffix), "-O", "ihex", elf, build / (stem + ".hex")])
