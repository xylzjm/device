#ifndef GP8600_H
#define GP8600_H

/**
 * @file gp8600.h
 * @brief MCU-independent interface for the GP8600 analog-output device.
 *
 * GP8600A is treated as a single-interface PWM part and GP8600B as a
 * single-interface I2C part. The caller injects the platform operations
 * through gp8600_port_t; the driver neither allocates nor waits. Mode and
 * output values are not cached. See README.md for protocol and porting details.
 */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*----------------------------------------------------------------------------*/
/* Status and selection                                                       */
/*----------------------------------------------------------------------------*/

/** @brief Result of a driver operation. */
typedef enum {
    GP8600_OK      = 0,
    GP8600_ERR_ARG = -1, /**< Invalid argument or missing required callback. */
    GP8600_ERR_IO  = -2, /**< Conventional platform error, returned unchanged. */
} gp8600_status_t;

/** @brief Engineering interface: A is PWM-only and B is I2C-only. */
typedef enum {
    GP8600_VARIANT_A = 0U, /**< GP8600A: PWM duty and MSEL/RSEL mode pins. */
    GP8600_VARIANT_B = 1U, /**< GP8600B: 7-bit-addressed I2C writes. */
} gp8600_variant_t;

/**
 * @brief Supported output ranges and their GP8600B mode codes.
 *
 * Only these three ranges are used by this engineering project. The board
 * derives 4-20 mA from the 0-20 mA range by scaling the output fraction.
 */
typedef enum {
    GP8600_OUTPUT_0_20MA = 0x04U, /**< 0-20 mA; MSEL=1, RSEL=0 on GP8600A. */
    GP8600_OUTPUT_0_6V   = 0x10U, /**< 0-6 V; MSEL=0, RSEL=0 on GP8600A. */
    GP8600_OUTPUT_0_12V  = 0x18U, /**< 0-12 V; MSEL=0, RSEL=1 on GP8600A. */
} gp8600_output_t;

/** @brief Seven-bit GP8600B I2C slave addresses, 0x58..0x5F. */
typedef enum {
    GP8600_ADDRESS_0 = 0x58U, /**< Seven-bit address 0x58. */
    GP8600_ADDRESS_1 = 0x59U, /**< Seven-bit address 0x59. */
    GP8600_ADDRESS_2 = 0x5AU, /**< Seven-bit address 0x5A. */
    GP8600_ADDRESS_3 = 0x5BU, /**< Seven-bit address 0x5B. */
    GP8600_ADDRESS_4 = 0x5CU, /**< Seven-bit address 0x5C. */
    GP8600_ADDRESS_5 = 0x5DU, /**< Seven-bit address 0x5D. */
    GP8600_ADDRESS_6 = 0x5EU, /**< Seven-bit address 0x5E. */
    GP8600_ADDRESS_7 = 0x5FU, /**< Seven-bit address 0x5F. */
} gp8600_address_t;

/*----------------------------------------------------------------------------*/
/* Platform port and operations                                               */
/*----------------------------------------------------------------------------*/

/**
 * @brief Platform callbacks for the selected engineering interface.
 *
 * GP8600A requires set_duty and set_mode_pins; write may be NULL. GP8600B
 * requires write and a valid address; the two PWM callbacks may be NULL.
 * Callback success is GP8600_OK; every other status is passed to the caller
 * unchanged. Each write callback performs one complete I2C transaction.
 */
typedef struct {
    void* ctx;                                                                             /**< Board context, passed unchanged to every supplied callback. */
    gp8600_status_t (*set_duty)(void* ctx, uint16_t permille);                             /**< A: PWM duty in thousandths, 0..1000. */
    gp8600_status_t (*set_mode_pins)(void* ctx, uint8_t msel, uint8_t rsel);               /**< A: drive MSEL/RSEL levels, 0 or 1. */
    gp8600_status_t (*write)(void* ctx, uint8_t address, const uint8_t* data, size_t len); /**< B: START, address+W, data[0..len-1], STOP. */
} gp8600_port_t;

/** @brief Opaque operations type, completed after the driver object. */
typedef struct gp8600_ops gp8600_ops_t;

/**
 * @brief Driver instance; the caller owns its storage and callback context.
 *
 * Public storage for a constructed GP8600 instance. gp8600_ctor() selects
 * ops_pwm for GP8600A or ops_i2c for GP8600B. A is used only as a PWM
 * interface, and B only as an I2C interface. The ops, port and address members
 * are managed by the driver and must not be modified directly by the caller.
 * The object caches neither the selected mode nor the output.
 */
typedef struct {
    const gp8600_ops_t* ops; /**< Private: const operations selected by the constructor. */
    gp8600_port_t port;      /**< Private: platform callbacks copied by the constructor. */
    uint8_t address;         /**< Private: stored address; used by GP8600B, 7-bit 0x58..0x5F. */
} gp8600_t;

/**
 * @brief Lightweight operations selected once by gp8600_ctor().
 *
 * The driver owns two private const tables, ops_pwm and ops_i2c, and the
 * constructor selects one by variant. The public setters validate arguments
 * and dispatch through this table without reclassifying platform errors.
 */
struct gp8600_ops {
    gp8600_status_t (*set_mode)(gp8600_t* dev, gp8600_output_t output);       /**< Set a supported output range. */
    gp8600_status_t (*set_output_permille)(gp8600_t* dev, uint16_t permille); /**< Set output in thousandths of full scale. */
};

/*----------------------------------------------------------------------------*/
/* Public operations                                                          */
/*----------------------------------------------------------------------------*/

/**
 * @brief Construct a driver object without accessing the device.
 *
 * GP8600A requires set_duty and set_mode_pins. GP8600B requires write and an
 * address in 0x58..0x5F. The caller-owned object remains unchanged if
 * validation fails.
 *
 * @param dev Caller-owned storage for the driver object.
 * @param variant GP8600_VARIANT_A for PWM or GP8600_VARIANT_B for I2C.
 * @param port Platform callbacks and optional board context to copy.
 * @param address Address to store; validated only for GP8600B and unused by
 *        GP8600A operations.
 * @return GP8600_OK, or GP8600_ERR_ARG for a NULL argument, an unsupported
 *         variant, a missing required callback or an invalid GP8600B address.
 * @note Construction copies the port and address and selects the ops table,
 *       but invokes no callback. Initialize the selected hardware in the board
 *       layer before calling gp8600_set_mode() or gp8600_set_output_permille().
 */
gp8600_status_t gp8600_ctor(gp8600_t* dev,
                            gp8600_variant_t variant,
                            const gp8600_port_t* port,
                            gp8600_address_t address);

/**
 * @brief Select an output range and force the output to zero.
 *
 * For GP8600A, set_duty(ctx, 0U) succeeds before set_mode_pins() is called.
 * For GP8600B, a zero-data frame succeeds before the mode frame is written.
 * A failed first operation stops the sequence and returns its status.
 *
 * @param dev Constructed driver object with a valid ops->set_mode entry.
 * @param output GP8600_OUTPUT_0_20MA, GP8600_OUTPUT_0_6V or
 *        GP8600_OUTPUT_0_12V; every other value is rejected.
 * @return GP8600_OK, GP8600_ERR_ARG for an invalid object or output, or the
 *         platform status unchanged.
 * @note The driver caches neither the mode nor the output. After success the
 *       output is zero; call gp8600_set_output_permille() for the target value.
 */
gp8600_status_t gp8600_set_mode(gp8600_t* dev,
                                gp8600_output_t output);

/**
 * @brief Set output in thousandths of the selected range's full scale.
 *
 * GP8600A forwards permille to set_duty(). GP8600B converts it to a rounded
 * 16-bit code and writes DATA Low before DATA High using command 0x02.
 *
 * @param dev Constructed driver object with a valid ops->set_output_permille entry.
 * @param permille Output fraction, 0..1000; 1000 is 100.0 percent full scale.
 * @return GP8600_OK, GP8600_ERR_ARG for an invalid object or permille above
 *         1000, or the platform status unchanged.
 * @note The mode is not cached. Select a supported mode with gp8600_set_mode()
 *       first; physical voltage/current conversion and 4-20 mA mapping remain
 *       in the board layer.
 */
gp8600_status_t gp8600_set_output_permille(gp8600_t* dev,
                                           uint16_t permille);

#ifdef __cplusplus
}
#endif

#endif
