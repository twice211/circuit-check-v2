"""Opt-in read-only INA226 image, independent of the phase 1 ADC targets."""


def add_options(parser):
    group = parser.add_argument_group("INA226 only: selected I2C1 pins after manual arming")
    group.add_argument("--ina-pins", choices=("pb89", "pb67"),
                       help="explicit I2C1 AF4 pair: PB8/PB9 (default) or PB6/PB7")
    group.add_argument("--ina-address", type=lambda s: int(s, 0), help="7-bit 0x40..0x4f (default 0x40)")
    group.add_argument("--ina-id-only", action="store_true", help="four wires only, no measurement")
    group.add_argument("--ina-r100", action="store_true", help="nominal R100 (not calibrated)")
    group.add_argument("--shunt-uohm", type=int, help="verified 1000..1000000 micro-ohm shunt")
    group.add_argument("--limit-ma", type=int, help="1..100 mA software alert, not protection")
    group.add_argument("--direction-tested", action="store_true", help="bench-verified IN+/IN- orientation")


def validate(parser, args):
    if args.mode != "ina226":
        if (args.ina_address is not None or args.ina_pins is not None or args.shunt_uohm is not None or
                args.limit_ma is not None or args.direction_tested or args.ina_id_only or args.ina_r100):
            parser.error("INA226 options require --mode ina226")
        return []
    if args.vref_mv is not None or args.samples is not None or args.csv:
        parser.error("INA226 does not accept ADC flags")
    address = 0x40 if args.ina_address is None else args.ina_address
    if not 0x40 <= address <= 0x4f:
        parser.error("expected a 7-bit INA226 address in 0x40..0x4f")
    if sum((args.ina_id_only, args.ina_r100, args.shunt_uohm is not None)) > 1:
        parser.error("choose only one of --ina-id-only, --ina-r100, --shunt-uohm")
    if args.ina_r100:
        args.shunt_uohm = 100000
    if args.shunt_uohm is not None and not 1000 <= args.shunt_uohm <= 1_000_000:
        parser.error("expected a verified shunt in 1000..1000000 micro-ohms")
    if (args.limit_ma is not None or args.direction_tested) and args.shunt_uohm is None:
        parser.error("current limit and direction require --shunt-uohm")
    if args.limit_ma is not None and (not 1 <= args.limit_ma <= 100 or
                                     args.limit_ma * args.shunt_uohm > 70_000_000):
        parser.error("expected 1..100 mA and <=70 mV at the configured limit")
    return [f"-DINA_ADDRESS={address}U", f"-DINA_SHUNT_UOHM={args.shunt_uohm or 0}U",
            f"-DINA_LIMIT_MA={args.limit_ma or 0}U",
            f"-DINA_POLARITY_CHECKED={int(args.direction_tested)}U",
            f"-DINA_ID_ONLY_BUILD={int(args.ina_id_only)}U",
            f"-DINA_NOMINAL_R100={int(args.ina_r100)}U",
            f"-DINA_USE_PB67={int(args.ina_pins == 'pb67')}U"]


def image_name(args):
    mode = ("ID-Only" if args.ina_id_only else "R100-Nominal" if args.ina_r100 else
            f"{args.shunt_uohm}uOhm-Est" if args.shunt_uohm else "Raw")
    if args.limit_ma:
        mode += f"-{args.limit_ma}mA"
    if args.direction_tested:
        mode += "-Dir"
    pins = "-PB67" if args.ina_pins == "pb67" else ""
    return f"CircuitCheck-INA226-{mode}-0x{(args.ina_address or 0x40):02X}{pins}"
