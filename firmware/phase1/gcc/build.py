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
         "resistance": (5, "Resistance")}
parser = argparse.ArgumentParser(description="Build CircuitCheck from the Phase 1 Keil target with Arm GCC")
parser.add_argument("--mode", choices=modes, default="normal",
                    help="diagnostics always emit CSV; fixture and resistance require different wiring")
parser.add_argument("--rref-ohm", type=int,
                    help="resistance mode only: actual 10k reference in ohms (9900..10100)")
parser.add_argument("--samples", type=int, choices=(10, 32))
parser.add_argument("--vref-mv", type=int, help="measured ADC reference in mV (1800..3600)")
parser.add_argument("--csv", action="store_true", help="use the original CSV format in normal mode")
parser.add_argument("--out-dir", type=Path, help="output directory relative to the caller or absolute")
parser.add_argument("--simple-ohm", action="store_true", help="resistance only: divider ratio with rolling median")
args = parser.parse_args()
if args.simple_ohm and args.mode != "resistance":
    parser.error("--simple-ohm requires resistance mode")
if args.vref_mv is not None and not 1800 <= args.vref_mv <= 3600:
    parser.error("--vref-mv must be in 1800..3600")

if args.rref_ohm is not None and (args.mode != "resistance" or not 9900 <= args.rref_ohm <= 10100):
    parser.error("--rref-ohm requires resistance mode and a 10k reference within 1%")
if args.mode == "resistance" and args.vref_mv is not None and not 3150 <= args.vref_mv <= 3450:
    parser.error("resistance requires VREF+ close to the board 3V3 rail (3150..3450 mV)")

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
if args.mode == "resistance":
    stem = "CircuitCheck-P0-Ohm-Simple" if args.simple_ohm else "CircuitCheck-P0-" + label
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
if args.rref_ohm is not None:
    defines.append(f"-DPROBE_RREF_OHM={args.rref_ohm}U")
if args.simple_ohm:
    defines.append("-DPROBE_OHM_SIMPLE=1")
if args.csv:
    defines.append("-DPROBE_CSV=1")
sources = [project_path(f.text) for f in target.findall(".//FilePath") if f.text.lower().endswith(".c")]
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
