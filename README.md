# KillAffSet

**SMBus-resident RGB controller driver for DDR5 DIMMs — register-level, deterministic, reversible.**

KillAffSet issues a direct SMBus word write to the ENE_8355 RGB microcontroller
soldered onto each DIMM's PCB, overwriting the lighting mode register with a
value that de-energizes the LED string. The entire operation consists of a
handful of I2C transactions on the PCH/FCH SMBus segment — no SPI flash
procedure, no EC firmware update, no ACPI intervention, no reboot, no vendor
daemon.

## Motivation

RGB-enabled DDR5 modules draw measurable quiescent current through their LED
arrays and emit light continuously, independent of OS power state. In
headless, rack-mounted, or ambient-sensitive deployments this is pure waste:
thermal budget, power budget, and optical noise spent on a feature the
operator never enabled.

Vendor ecosystems (iCUE, RGB Fusion, ARMOURY CRATE, Mystic Light) address
this with a heavyweight stack — kernel drivers, background services, telemetry
endpoints, sometimes authentication — all to modify a single register on an
I2C bus that the OS already exposes.

KillAffSet performs that write directly:

| | Vendor stack | KillAffSet |
|---|---|---|
| Runtime footprint | Services, daemons, runtimes, accounts | Single executable + I/O driver |
| Trust boundary | Large, network-capable | One port-access driver, one register write |
| Execution latency | Seconds (service wake-up, IPC) | Sub-millisecond SMBus transaction |
| Determinism | State-machine dependent | Fixed write → read-back verify |
| Air-gapped operation | Typically unsupported | Fully offline |

## Supported hardware

**SMBus host controllers** (enumerated by PCI vendor/device ID match):

| Vendor | Device IDs |
|---|---|
| Intel | `8086:7a23` (Raptor Lake), `8086:a323` (Alder Lake), `8086:43a3` (Rocket Lake), `8086:06a3` (Comet Lake), `8086:7d23` (Meteor Lake), `8086:5123` (Arrow Lake) |
| AMD | `1022:790b` (Zen 4 FCH), `1022:1480` (Zen 5 FCH) |

**Target DIMMs** — modules presenting an ENE_8355 RGB controller on SMBus
slave addresses `0x70`–`0x77`:

- G.Skill Trident Z5 RGB / Trident Z5 Neo RGB
- Corsair Dominator Platinum RGB DDR5
- Kingston Fury Beast RGB DDR5
- Crucial Pro DDR5

Device identification is performed through the SPD hub at addresses
`0x50`–`0x57` using read-only transactions; the manufacturer ID and part
number are resolved without issuing any write to the SPD EEPROM.

## Usage

```
rgboff mode <0|5>
```

| Value | Register effect |
|---|---|
| `0` | Mode register cleared — LED string de-energized (primary function) |
| `5` | Vendor-defined alternate lighting pattern engaged |

Invocation without arguments performs no hardware access and terminates
immediately.

## Build

### Windows (MSVC)

```bat
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Artifacts: `build\Release\rgboff.exe`. At runtime, `WinRing0x64.dll`
(ring-0 port I/O) and `WinRing0x64.sys` (kernel driver) must reside next to
the executable, and administrator privileges are required for `DeviceIoControl`
dispatch to the driver.

### Linux (kernel i2c-dev)

```sh
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Requires an `/dev/i2c-*` node bound to a supported SMBus controller and
appropriate `i2c-dev` permissions.

## Architecture

```
rgboff.cpp              CLI dispatch, fail-closed argument validation
├── smbus_backend.*     SMBus transaction layer (byte/word read & write)
├── device_descriptor.* PCI ID registry + ENE register map (mode, apply)
├── windows_backend.*   WinRing0 ring-0 I/O, PCI config space, mutex guard
└── linux_backend.*     sysfs enumeration of i2c adapters, ioctl transfer
```

### Safety invariants

- **Fail-closed argument handling** — unrecognized or missing arguments abort
  execution before any I/O port or bus access occurs; there is no fallback
  path.
- **Mutex-guarded device access** — the Windows backend refuses initialization
  when the WinRing0 device mutex cannot be created or acquired, precluding
  concurrent ring-0 port reads/writes from competing processes.
- **Validated PCI configuration reads** — every `ReadPciConfigDwordEx` status
  is checked; a failed configuration cycle yields a clean "controller not
  found" result rather than dereferencing an indeterminate SMBus I/O base.
- **Read-only device enumeration** — SPD hubs are never written; the mode
  register at `0x8021` and apply trigger at `0x80A0` are the only write
  targets in the entire transaction path.

## License

This project is licensed under the MIT License — see the [LICENSE](LICENSE) file for details.
