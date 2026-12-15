from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import os
import subprocess
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parent.parent
from shutil import which

compiler = os.environ.get("ARM_GCC") or which("arm-none-eabi-gcc")
if not compiler:
    raise SystemExit("Add Arm GNU Toolchain to PATH or set ARM_GCC to its gcc executable")
gcc = Path(compiler)
suffix = gcc.suffix

project = root / "Projects/MDK-ARM/atk_f407.uvprojx"
target = ET.parse(project).find("./Targets/Target")
controls = target.find("./TargetOption/TargetArmAds/Cads/VariousControls")
build = root / "Output/GCC"
build.mkdir(parents=True, exist_ok=True)

def project_path(path):
    return (project.parent / path.replace("\\", "/")).resolve()

def run(args):
    subprocess.run([str(x) for x in args], cwd=root, check=True)

cpu = ["-mcpu=cortex-m4", "-mthumb", "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard"]
includes = ["-I" + str(project_path(p)) for p in controls.findtext("IncludePath").split(";") if p]
defines = ["-D" + d for d in controls.findtext("Define").split(",") if d]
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
elf = build / "CircuitCheck-Phase1-Final.elf"
response = build / "objects.rsp"
response.write_text("\n".join(f'"{p.as_posix()}"' for p in objects), encoding="ascii")
run([gcc, *cpu, "--specs=nano.specs", "--specs=nosys.specs",
     "-T", root / "gcc/STM32F407VGTx_FLASH.ld", "-Wl,--gc-sections",
     f"-Wl,-Map,{build / 'CircuitCheck-Phase1-Final.map'}", f"@{response}", "-lm", "-o", elf])
run([gcc.with_name("arm-none-eabi-size" + suffix), elf])
run([gcc.with_name("arm-none-eabi-objcopy" + suffix), "-O", "ihex", elf, build / "CircuitCheck-Phase1-Final.hex"])
