# dip_switch — MCU-Independent DIP Switch Driver

A portable C99 driver for a bank of up to 16 DIP switches: the caller states
the switch count and injects one board-level read callback, and the driver
returns the bank's raw switch code. The board layer owns the hardware pin
bindings, their active levels and the meaning of the code.

- **Pure C99**: `dip_switch.h` includes only `<stddef.h>` and `<stdint.h>` — no
  MCU, RTOS, vendor SDK or middleware header.
- **All hardware is a port**: `dip_switch_port_t` carries a board context and
  one `read_pin()` callback, in the same style as `i2c_soft`. No pin numbers,
  GPIO registers, pull resistors or port/pin encodings appear in this library.
- **Caller-defined bank**: `dip_switch_ctor()` takes the switch count
  (`1..16`). Position `0` is bit 0 and position `pin_count - 1` the highest
  used bit of the returned `uint16_t`.
- **No cache, no waiting, no allocation**: the object holds the port and the
  switch count only. Every read samples all positions again; no delay loop,
  no `malloc`, no global mutable state.
- **Raw code only**: BCD, hexadecimal, address or mode decoding belongs to the
  board layer.

## Layout

```
dip_switch/                 this module's root
├── README.md               this file
├── inc/
│   └── dip_switch.h        public interface
└── src/
    └── dip_switch.c        driver implementation
```

## Scope

**In**: construction with a caller-supplied switch count, reading the full
bank as a raw `uint16_t` code through an injected per-position callback, and
this README.

**Out**:

| Excluded | Why |
|---|---|
| Hardware pin bindings and active levels | Board-owned, exactly like the pins of `i2c_soft`; the board maps each position to its own pin table inside `read_pin()`. |
| Code decoding (BCD, hex, address, mode) | Meaning depends on the board; handle it after `dip_switch_read()`. |
| Debounce and waiting | The driver never delays; a mechanical DIP switch is static configuration, and runtime conditioning belongs to the board. |
| GPIO direction, pull-up and pull-down setup | Hardware initialization belongs to the board; the driver only reads resolved switch states. |
| Interrupt or change notification | The driver is polled on demand; pin-change interrupts are a board concern. |
| Hardware verification | Only compilation is checked; hardware behavior is not verified. |

## Design

### Port contract

```c
typedef struct {
    void* ctx;
    uint8_t (*read_pin)(void* ctx, uint8_t index);
} dip_switch_port_t;
```

`read_pin()` reads the switch at zero-based position `index` and returns
non-zero when that switch is closed or `0` when it is open. `ctx` belongs to
the board and typically points at the board's own pin binding table, so the
hardware pin information and pull-up/pull-down polarity never enter the device
layer. The board must configure the pins as inputs before the first
`dip_switch_read()`.

### Bit order

`dip_switch_read()` calls `read_pin()` for positions `0 .. pin_count - 1` in
order and sets bit `i` when position `i` returns non-zero. Unused bits above
`pin_count - 1` are always zero.

```text
code = (closed(0) << 0)
     | (closed(1) << 1)
     ...
     | (closed(pin_count - 1) << (pin_count - 1))
```

### Lifecycle

- `dip_switch_ctor()` validates the arguments and copies the port and the
  switch count. It does not access any pin, so construction is a pure RAM
  operation.
- `dip_switch_read()` samples every position once, with no debounce. The
  board resolves each pin's active level inside `read_pin()`, so the returned
  code always reflects the switch positions (`1` = closed).

## Status codes

| Code | Meaning |
|---|---|
| `DIP_SWITCH_OK` | Operation succeeded. |
| `DIP_SWITCH_ERR_ARG` | NULL argument, missing `read_pin` callback, `pin_count` outside `1..16`, or a malformed driver object. |

## Porting and usage

### Board adapter example

```c
#include "dip_switch.h"

typedef struct {
    uint8_t port;         /* Board GPIO port identifier. */
    uint8_t pin;          /* Board GPIO pin identifier. */
    uint8_t active_level; /* Level of a closed switch: 0 or 1. */
} board_pin_t;

/* Four switches wired to GND with pull-ups: closed reads 0. */
static const board_pin_t dip_board_pins[] = {
    {2U, 0U, 0U},
    {2U, 1U, 0U},
    {2U, 2U, 0U},
    {2U, 3U, 0U}
};

/* ctx points at the board pin table; index selects the switch position. */
static uint8_t board_read_pin(void* ctx,
                              uint8_t index)
{
    const board_pin_t* pins = (const board_pin_t*)ctx;
    const board_pin_t* p    = &pins[index];
    uint8_t level           = bsp_gpio_read(p->port, p->pin);

    return (uint8_t)(level == p->active_level);
}

static const dip_switch_port_t dip_port = {
    (void*)dip_board_pins,
    board_read_pin
};
static dip_switch_t dip;

void dip_init(void)
{
    /* Board configures GPIO direction and pull-ups before construction. */
    (void)dip_switch_ctor(&dip, &dip_port,
                          (uint8_t)(sizeof dip_board_pins
                                    / sizeof dip_board_pins[0]));
}

uint16_t dip_read_code(void)
{
    uint16_t code = 0U;

    (void)dip_switch_read(&dip, &code);
    return code;
}

/* Board layer owns decoding: 4-bit binary here, arbitrary mapping elsewhere. */
uint8_t dip_board_value(void)
{
    return (uint8_t)(dip_read_code() & 0x0FU);
}
```

### Minimal example

```c
#include "dip_switch.h"

static const uint8_t switch_states[] = {1U, 0U, 1U, 1U};

static uint8_t read_switches(void* ctx,
                             uint8_t index)
{
    const uint8_t* states = (const uint8_t*)ctx;

    return states[index];
}

static const dip_switch_port_t port = {
    (void*)switch_states,
    read_switches
};
static dip_switch_t sw;

int dip_example_init(void)
{
    return dip_switch_ctor(&sw, &port,
                           (uint8_t)(sizeof switch_states
                                     / sizeof switch_states[0]))
           == DIP_SWITCH_OK;
}

uint16_t dip_example_read(void)
{
    uint16_t code = 0U;

    (void)dip_switch_read(&sw, &code);
    return code;
}
```

## Testing

From the `library` directory, the compile check is:

```sh
gcc -std=c99 -Wall -Wextra -Werror -pedantic -I device/dip_switch/inc \
    -c device/dip_switch/src/dip_switch.c -o dip_switch.o
```

On Windows (the MinGW GCC this repository was developed with):

```powershell
C:\Users\HP\mingw64\bin\gcc.exe -std=c99 -Wall -Wextra -Werror -pedantic `
  -I device/dip_switch/inc `
  -c device/dip_switch/src/dip_switch.c `
  -o dip_switch.o
```

No warnings, and no executable is produced.
