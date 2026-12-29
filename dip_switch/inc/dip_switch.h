#ifndef DIP_SWITCH_H
#define DIP_SWITCH_H

/**
 * @file dip_switch.h
 * @brief MCU-independent driver interface for a DIP switch bank.
 *
 * The driver reads a caller-defined number of switch inputs through one
 * injected port callback and returns their raw code. The board layer owns the
 * hardware pin bindings, their active levels and the meaning of the code: the
 * driver knows nothing about GPIOs, pull-up/pull-down wiring or BCD/hex
 * decoding. It caches nothing, never waits and never allocates.
 */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*----------------------------------------------------------------------------*/
/* External capability interface                                              */
/*----------------------------------------------------------------------------*/

/** @brief Result of a driver operation. */
typedef enum {
    DIP_SWITCH_OK      = 0,
    DIP_SWITCH_ERR_ARG = -1 /**< NULL argument, missing callback or bad count. */
} dip_switch_status_t;

/** @brief Maximum number of switches one bank can hold. */
#define DIP_SWITCH_MAX_PINS 16U

/**
 * @brief Platform switch read operation required by the driver.
 *
 * read_pin reads the switch at the zero-based position index and returns
 * non-zero when that switch is closed (bit 1) or 0 when it is open. The
 * board layer maps index to its own hardware pin binding table and resolves
 * the pin's active level, so the driver never sees pin identifiers or
 * pull-up/pull-down details. The board must have configured the pins as
 * inputs before dip_switch_read() is called.
 */
typedef struct {
    void* ctx; /**< Board context passed back to read_pin, e.g. a pin table. */
    uint8_t (*read_pin)(void* ctx, uint8_t index);
} dip_switch_port_t;

/**
 * @brief Driver instance. The caller owns and provides the storage.
 *
 * The object holds the platform read operation and the switch count only, so
 * it cannot drift out of step with the hardware. The members are managed by
 * the driver and must not be modified by the caller.
 */
typedef struct {
    dip_switch_port_t port; /**< Platform switch read operation. */
    uint8_t pin_count;      /**< Switch positions, 1..DIP_SWITCH_MAX_PINS. */
} dip_switch_t;

/**
 * @brief Construct a driver object.
 *
 * Copies the port and stores the switch count. No pin is accessed, so
 * construction is a pure RAM operation; the board layer must have initialized
 * the pins as inputs before dip_switch_read() is called.
 *
 * @param dev Caller-owned storage for the object.
 * @param port Platform read operation to copy; read_pin must not be NULL.
 * @param pin_count Number of switch positions, 1..DIP_SWITCH_MAX_PINS.
 * @return DIP_SWITCH_OK, or DIP_SWITCH_ERR_ARG for a NULL argument, a missing
 *         callback or a pin_count outside 1..DIP_SWITCH_MAX_PINS.
 */
dip_switch_status_t dip_switch_ctor(dip_switch_t* dev,
                                    const dip_switch_port_t* port,
                                    uint8_t pin_count);

/**
 * @brief Read every switch and return the current raw code.
 *
 * Position 0 becomes bit 0 of the code and position pin_count - 1 the highest
 * used bit; unused upper bits are 0. A position whose read_pin() result is
 * non-zero contributes 1 to its bit, so the board resolves each pin's active
 * level and the code always reflects the switch positions. Each position is
 * read once, without debounce, and nothing is cached between calls.
 *
 * @param dev Constructed driver object.
 * @param code Destination for the raw switch code.
 * @return DIP_SWITCH_OK, or DIP_SWITCH_ERR_ARG for a NULL argument or a
 *         malformed driver object.
 */
dip_switch_status_t dip_switch_read(const dip_switch_t* dev,
                                    uint16_t* code);

#ifdef __cplusplus
}
#endif

#endif
