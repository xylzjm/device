# gp8600 — MCU-Independent GP8600 Analog-Output Driver

A portable C99 driver for the GP8600 analog-output device. GP8600A is treated
as a single-interface PWM part and GP8600B as a single-interface I2C part. The
board supplies PWM duty and MSEL/RSEL operations for A, or one complete I2C
write for B; both variants share the same output-mode and per-mille output API.

- **Pure C99**: `gp8600.h` includes only `<stddef.h>` and `<stdint.h>` — no MCU,
  RTOS, vendor SDK or middleware header.
- **Injected hardware**: `gp8600_port_t` isolates the PWM/GPIO or I2C hardware
  behind callbacks. The driver knows nothing about timers, GPIO registers or
  the I2C peripheral.
- **Lightweight dispatch**: the constructor selects one of two private const
  operations tables, `ops_pwm` for A or `ops_i2c` for B. There is no inheritance,
  `container_of`, allocation or mutable global state.
- **No cache**: the object stores the operations, port and address only. Mode
  selection clears the output, and the driver never assumes a remembered mode
  or output value.
- **No waiting or read-back**: the driver adds no delay loop and treats the
  device as write-only. The board owns hardware initialization and timing.
- **Engineering ranges**: only 0-20 mA, 0-6 V and 0-12 V are exposed. The board
  obtains 4-20 mA by scaling the 0-20 mA range.

## Layout

```text
GP8600/                         this module's root
├── README.md                   this file
├── inc/
│   └── gp8600.h                public interface
├── src/
│   └── gp8600.c                driver implementation
└── GP8600 数据手册.pdf           GP8600 datasheet
```

## Scope

**In**: `gp8600_ctor()` and argument validation; lightweight ops-table dispatch
selected by variant; the unified `gp8600_set_mode()` and
`gp8600_set_output_permille()` interface using thousandths of full scale;
GP8600A PWM/MSEL/RSEL sequencing; GP8600B I2C command sequences; this README.

**Out**:

| Excluded | Why |
|---|---|
| PWM frequency, timer/GPIO setup and MSEL/RSEL hardware initialization | The board configures the timer/channel and mode GPIOs; the driver only calls the injected operations. |
| I2C peripheral and pull-ups | The board initializes its peripheral or `i2c_soft`, including open-drain pins and pull-ups; the driver only supplies complete write frames. |
| Physical voltage/current conversion and 4-20 mA clamping | The public value is a fraction of full scale. The board converts physical units and derives 4-20 mA from the 0-20 mA mode. |
| 0-5 V and 0-10 V ranges | These ranges are not used by this engineering project and are deliberately absent from the public enum. |
| Read-back | The device is treated as write-only. There is no mode/output query or read-back verification. |
| Host tests | No host test or `test/` directory is supplied for this module. Verification here is C99 compilation only. |

## Protocol and output modes

The following table is the complete set of accepted modes. The I2C code is also
the value of the single mode byte after command `0x01`; MSEL/RSEL are the pin
levels used by GP8600A.

| `gp8600_output_t` | I2C mode byte | GP8600A MSEL | GP8600A RSEL | Output range |
|---|---|---|---|---|
| `GP8600_OUTPUT_0_20MA` | `0x04` | 1 | 0 | 0-20 mA |
| `GP8600_OUTPUT_0_6V` | `0x10` | 0 | 0 | 0-6 V |
| `GP8600_OUTPUT_0_12V` | `0x18` | 0 | 1 | 0-12 V |

Any other output value returns `GP8600_ERR_ARG` without calling a platform
callback. A successful `gp8600_set_mode()` leaves the output at zero; call
`gp8600_set_output_permille()` afterwards to select the required output.

### GP8600B I2C frames

Every frame is sent as one complete write transaction:

```text
START -> 7-bit address+W -> data bytes -> STOP
```

The platform callback receives the 7-bit address `0x58..0x5F` and generates the
address+W bit. The following byte sequences are the `data` payload; their length
does not include the address.

| Purpose | Payload bytes | Length |
|---|---|---|
| Clear output data | `0x02 0x00 0x00` | 3 |
| Select output range | `0x01 mode` | 2 |
| Set output data | `0x02 low high` | 3 |

Command `0x01` is followed by one mode byte: `0x04` for 0-20 mA, `0x10` for 0-6 V
or `0x18` for 0-12 V. Command `0x02` is followed by DATA Low and then DATA High,
so the 16-bit output code is little-endian on the wire.

Changing the range always uses two separate writes, in this order:

```text
START -> address+W -> 0x02 0x00 0x00 -> STOP
START -> address+W -> 0x01 mode       -> STOP
```

The mode frames are therefore `0x01 0x04`, `0x01 0x10` and `0x01 0x18`. If the
zero-data write fails, its status is returned unchanged and the mode frame is
not sent. The result of the second write is also returned unchanged.

### GP8600A PWM and mode pins

The PWM must be below 50% before the output type changes. The driver therefore
calls `set_duty(ctx, 0U)` to pull PWM fully low first. If that call fails, its
status is returned immediately. Only after success does it call
`set_mode_pins(ctx, msel, rsel)` using the table above, and that callback's
status is returned unchanged.

The board configures the PWM timer/channel and both MSEL/RSEL GPIOs as outputs
before the driver is used. PWM frequency, GPIO direction, electrical levels and
any required settling remain board responsibilities.

### Output fraction and 4-20 mA board mapping

`permille` ranges from 0 to 1000, where 1000 is 100.0% of the selected range's
full scale. GP8600A passes this value directly to the PWM duty callback.
GP8600B converts it to the nearest 16-bit integer code:

```c
uint32_t code = ((uint32_t)permille * 0xFFFFU + 500U) / 1000U;
```

The result is sent as `{0x02, low, high}`, with `low = code & 0xFF` and
`high = code >> 8`. Thus 0 maps to `0x0000`, 500 maps to `0x8000` and 1000 maps
to `0xFFFF`. The conversion uses integer arithmetic only.

The driver caches neither the mode nor the output. After `gp8600_set_mode()`
succeeds, its sequence has forced the output to zero; the caller then sets the
target fraction with `gp8600_set_output_permille()`.

For 4-20 mA, select `GP8600_OUTPUT_0_20MA` and scale in the board layer. After
the board clamps a physical current request to 4..20 mA, an integer milliamp
request can use `permille = 200U + (current_ma - 4U) * 50U`. For example, 4 mA,
12 mA and 20 mA respectively become 200, 600 and 1000 thousandths. This is a
board mapping, not a fourth device mode.

## Datasheet notes and discrepancies

- Page 4 gives the example `0xB0 0x01 0x08 0x00 0x00`, which does not agree with
  the frame diagrams on pages 7–9. The driver follows those diagrams and the
  specified sequence: clear data with `0x02 0x00 0x00`, then write
  `0x01 mode`. The public I2C interface uses a 7-bit address; the platform
  generates address+W.
- Page 1 states `50Hz-50KHz` for PWM frequency, while page 10 states
  `50Hz-5KHz`. The board must configure a safe frequency for its hardware and
  operating conditions. The driver neither selects a frequency nor initializes
  a timer.
- Page 1 says PWM supports `0-6V/0-12V/0-20mA/4-20mA`. This engineering driver
  exposes the first three ranges. The board implements 4-20 mA by selecting
  0-20 mA and applying the per-mille mapping described above.

## Porting and usage

### Operations and port contract

`gp8600_ctor()` selects the private static const table `ops_pwm` for
`GP8600_VARIANT_A` or `ops_i2c` for `GP8600_VARIANT_B`. The public setters
validate the object and arguments, then dispatch through the selected entry.
The `ops`, `port` and `address` members of `gp8600_t` are driver-managed and
must not be modified directly by the caller. The caller owns the object storage
and must keep the callback context alive while the object is in use.

| Port member | GP8600A (PWM) | GP8600B (I2C) |
|---|---|---|
| `ctx` | Shared board context, passed to the PWM/GPIO callbacks. | Bus context, for example an `i2c_soft_t*`. |
| `set_duty(ctx, permille)` | Required; PWM duty in the range 0..1000. | May be `NULL`. |
| `set_mode_pins(ctx, msel, rsel)` | Required; MSEL/RSEL levels, each 0 or 1. | May be `NULL`. |
| `write(ctx, address, data, len)` | May be `NULL`. | Required; one complete write: START, address+W, `data[0..len-1]`, STOP. |

`ctx` may itself be `NULL` if the callbacks do not need a context. Construction
does not call any callback. It rejects a NULL object or port, an unknown variant,
a missing required callback, or a GP8600B address outside `0x58..0x5F` without
writing to the object. GP8600A does not validate an address, and its operations
do not use the stored value. Callback statuses are passed through unchanged;
`GP8600_ERR_IO` is the conventional platform failure value.

### GP8600A PWM adapter and minimal usage

The target BSP supplies `board_pwm_set_duty()` and `board_mode_pins_write()`.
Before `output_a_init()`, the board configures the PWM timer/channel at a safe
frequency with an initially low duty, and configures both MSEL and RSEL GPIOs
as outputs. `board_mode_pins_write()` writes those two already configured GPIOs;
register access, pin numbers and hardware timing stay in the BSP.

```c
#include "gp8600.h"

static gp8600_t output_device;

static gp8600_status_t board_set_duty(void* ctx, uint16_t permille)
{
    return board_pwm_set_duty(ctx, permille);
}

static gp8600_status_t board_set_mode_pins(void* ctx,
                                            uint8_t msel,
                                            uint8_t rsel)
{
    board_mode_pins_write(ctx, msel, rsel);
    return GP8600_OK;
}

gp8600_status_t output_a_init(void* board_ctx)
{
    const gp8600_port_t port = {
        board_ctx,
        board_set_duty,
        board_set_mode_pins,
        NULL
    };
    gp8600_status_t status;

    /* PWM and both mode GPIOs have already been configured by the board. */
    status = gp8600_ctor(&output_device, GP8600_VARIANT_A,
                         &port, GP8600_ADDRESS_0);
    if ( status != GP8600_OK ) {
        return status;
    }

    status = gp8600_set_mode(&output_device, GP8600_OUTPUT_0_20MA);
    if ( status != GP8600_OK ) {
        return status;
    }
    return gp8600_set_output_permille(&output_device, 600U); /* 12 mA */
}
```

The constructor copies the local port into `output_device`, so the local port
does not need to outlive the function. The caller must still retain `board_ctx`
and must check the returned status when using this sequence in an application.

### GP8600B `i2c_soft` adapter and minimal usage

Put `protocol/i2c_soft/inc` on the include path and build the `i2c_soft` source
with the board configuration. `i2c_soft_write()` already implements the required
write shape, and its address argument is the same 7-bit address passed by this
driver. In this example, the adapter maps `I2C_SOFT_OK` to `GP8600_OK` and other
bus results to `GP8600_ERR_IO`; the GP8600 driver itself does not remap callback
statuses.

The supplied `bus_config` binds the board's already configured open-drain SDA
and SCL GPIOs, pull-ups, delay and critical callbacks. Construct the bus with
`i2c_soft_ctor()`, then call `i2c_soft_init()`. The required GP8600B usage order
is `i2c_soft_init()` → `gp8600_ctor()` → `gp8600_set_mode()` →
`gp8600_set_output_permille()`.

```c
#include "gp8600.h"
#include "i2c_soft.h"

static i2c_soft_t i2c_bus;
static gp8600_t output_device;

static gp8600_status_t bus_write(void* ctx, uint8_t address,
                                 const uint8_t* data, size_t len)
{
    i2c_soft_t* bus = (i2c_soft_t*)ctx;
    i2c_soft_status_t status;

    status = i2c_soft_write(bus, address, data, len);
    return (status == I2C_SOFT_OK) ? GP8600_OK : GP8600_ERR_IO;
}

static const gp8600_port_t output_port = {
    &i2c_bus,
    NULL,
    NULL,
    bus_write
};

gp8600_status_t output_b_init(const i2c_soft_config_t* bus_config)
{
    gp8600_status_t status;

    if ( i2c_soft_ctor(&i2c_bus, bus_config) != I2C_SOFT_OK ) {
        return GP8600_ERR_IO;
    }
    if ( i2c_soft_init(&i2c_bus) != I2C_SOFT_OK ) {
        return GP8600_ERR_IO;
    }

    status = gp8600_ctor(&output_device, GP8600_VARIANT_B,
                         &output_port, GP8600_ADDRESS_0);
    if ( status != GP8600_OK ) {
        return status;
    }

    status = gp8600_set_mode(&output_device, GP8600_OUTPUT_0_20MA);
    if ( status != GP8600_OK ) {
        return status;
    }
    return gp8600_set_output_permille(&output_device, 600U); /* 12 mA */
}
```

Use `GP8600_ADDRESS_0` through `GP8600_ADDRESS_7` for 7-bit addresses `0x58`
through `0x5F`. The driver passes the selected address to `bus_write()`, which
passes it unchanged to `i2c_soft_write()`. The board is responsible for matching
the device's address selection pins to this value.

## Status codes

| Code | Meaning |
|---|---|
| `GP8600_OK` (0) | Operation succeeded. |
| `GP8600_ERR_ARG` (-1) | NULL or invalid object, unknown variant/output, missing required callback, invalid GP8600B address, or `permille > 1000`. Public argument-validation failures do not invoke platform callbacks. |
| `GP8600_ERR_IO` (-2) | Conventional platform I/O error. The actual status returned by a platform callback is passed through unchanged, not replaced or reclassified by the driver. |

## Testing

This module has no host test and no `test/` directory. Only the following
strict C99 compilation checks are provided. Run them from the `library/`
directory.

```sh
gcc -std=c99 -Wall -Wextra -Werror -pedantic -I device/GP8600/inc \
    -c device/GP8600/src/gp8600.c -o gp8600.o
```

On Windows, using the MinGW GCC this repository was developed with:

```powershell
C:\Users\HP\mingw64\bin\gcc.exe -std=c99 -Wall -Wextra -Werror -pedantic `
  -I device/GP8600/inc `
  -c device/GP8600/src/gp8600.c `
  -o gp8600.o
```

Successful compilation exits with code 0 and produces no warnings. The `-c`
option creates only `gp8600.o`, not an executable. Delete the object after the
check; it is not part of the module.
