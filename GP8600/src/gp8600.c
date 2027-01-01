#include "gp8600.h"

/*----------------------------------------------------------------------------*/
/* Commands                                                                   */
/*----------------------------------------------------------------------------*/

/** @brief GP8600B command that selects the output range. */
#define COMMAND_MODE 0x01U
/** @brief GP8600B command that writes the 16-bit output data. */
#define COMMAND_DATA 0x02U

/*----------------------------------------------------------------------------*/
/* Frame layout                                                               */
/*----------------------------------------------------------------------------*/

/** @brief Mode command followed by one mode byte. */
#define MODE_FRAME_LEN 2U
/** @brief Data command followed by DATA Low and DATA High. */
#define DATA_FRAME_LEN 3U

/** @brief Byte position of the mode value in a mode frame. */
#define MODE_VALUE_INDEX 1U
/** @brief Byte positions of DATA Low and DATA High in a data frame. */
#define DATA_LOW_INDEX 1U
#define DATA_HIGH_INDEX 2U

/** @brief Full-scale output in thousandths and the conversion divisor. */
#define OUTPUT_FULL_SCALE 1000U
/** @brief Full-scale 16-bit GP8600B output data code. */
#define DATA_CODE_MAX 0xFFFFU
/** @brief Half the divisor, added before division for nearest-code rounding. */
#define ROUNDING_HALF 500U
/** @brief Mask used to extract DATA Low. */
#define DATA_LOW_MASK 0xFFU
/** @brief Shift used to extract DATA High from the 16-bit code. */
#define DATA_HIGH_SHIFT 8U

/*----------------------------------------------------------------------------*/
/* Output modes                                                               */
/*----------------------------------------------------------------------------*/

/** @brief Logic levels used by the GP8600A MSEL/RSEL pins. */
#define PIN_LOW 0U
#define PIN_HIGH 1U

/** @brief A supported range and its GP8600A mode-pin levels. */
typedef struct {
    gp8600_output_t output; /**< Engineering output range. */
    uint8_t msel;           /**< MSEL level for GP8600A. */
    uint8_t rsel;           /**< RSEL level for GP8600A. */
} mode_pins_t;

static const mode_pins_t mode_pin_table[] = {
    {GP8600_OUTPUT_0_20MA, PIN_HIGH, PIN_LOW},
    {GP8600_OUTPUT_0_6V,   PIN_LOW,  PIN_LOW},
    {GP8600_OUTPUT_0_12V,  PIN_LOW,  PIN_HIGH}
};

static const mode_pins_t* find_mode_pins(gp8600_output_t output)
{
    size_t index;

    for ( index = 0U; index < sizeof(mode_pin_table) / sizeof(mode_pin_table[0]); ++index ) {
        if ( mode_pin_table[index].output == output ) {
            return &mode_pin_table[index];
        }
    }
    return NULL;
}

/*----------------------------------------------------------------------------*/
/* PWM operations                                                             */
/*----------------------------------------------------------------------------*/

static gp8600_status_t pwm_set_mode(gp8600_t* dev,
                                    gp8600_output_t output)
{
    const mode_pins_t* pins;
    gp8600_status_t status;

    if ( dev->port.set_duty == NULL || dev->port.set_mode_pins == NULL ) {
        return GP8600_ERR_ARG;
    }
    pins = find_mode_pins(output);
    if ( pins == NULL ) {
        return GP8600_ERR_ARG;
    }

    /* PWM must be low before changing the output type. */
    status = dev->port.set_duty(dev->port.ctx, 0U);
    if ( status != GP8600_OK ) {
        return status;
    }
    return dev->port.set_mode_pins(dev->port.ctx, pins->msel, pins->rsel);
}

static gp8600_status_t pwm_set_output_permille(gp8600_t* dev,
                                               uint16_t permille)
{
    if ( dev->port.set_duty == NULL ) {
        return GP8600_ERR_ARG;
    }
    return dev->port.set_duty(dev->port.ctx, permille);
}

/*----------------------------------------------------------------------------*/
/* I2C operations                                                             */
/*----------------------------------------------------------------------------*/

static gp8600_status_t i2c_set_mode(gp8600_t* dev,
                                    gp8600_output_t output)
{
    const uint8_t zero_frame[DATA_FRAME_LEN] = {COMMAND_DATA, 0U, 0U};
    const uint8_t mode_frame[MODE_FRAME_LEN] = {COMMAND_MODE, (uint8_t)output};
    gp8600_status_t status;

    if ( dev->port.write == NULL ) {
        return GP8600_ERR_ARG;
    }

    status = dev->port.write(dev->port.ctx, dev->address,
                             zero_frame, sizeof(zero_frame));
    if ( status != GP8600_OK ) {
        return status;
    }
    return dev->port.write(dev->port.ctx, dev->address,
                           mode_frame, sizeof(mode_frame));
}

static gp8600_status_t i2c_set_output_permille(gp8600_t* dev,
                                               uint16_t permille)
{
    uint32_t code;
    uint8_t frame[DATA_FRAME_LEN] = {COMMAND_DATA, 0U, 0U};

    if ( dev->port.write == NULL ) {
        return GP8600_ERR_ARG;
    }

    code = ((uint32_t)permille * DATA_CODE_MAX + ROUNDING_HALF)
           / OUTPUT_FULL_SCALE;
    frame[DATA_LOW_INDEX]  = (uint8_t)(code & DATA_LOW_MASK);
    frame[DATA_HIGH_INDEX] = (uint8_t)(code >> DATA_HIGH_SHIFT);
    return dev->port.write(dev->port.ctx, dev->address, frame, sizeof(frame));
}

/*----------------------------------------------------------------------------*/
/* Operations tables                                                          */
/*----------------------------------------------------------------------------*/

static const gp8600_ops_t ops_pwm = {
    pwm_set_mode,
    pwm_set_output_permille
};

static const gp8600_ops_t ops_i2c = {
    i2c_set_mode,
    i2c_set_output_permille
};

/*----------------------------------------------------------------------------*/
/* Construction                                                               */
/*----------------------------------------------------------------------------*/

gp8600_status_t gp8600_ctor(gp8600_t* dev,
                            gp8600_variant_t variant,
                            const gp8600_port_t* port,
                            gp8600_address_t address)
{
    if ( dev == NULL || port == NULL
         || (variant != GP8600_VARIANT_A && variant != GP8600_VARIANT_B) ) {
        return GP8600_ERR_ARG;
    }

    if ( variant == GP8600_VARIANT_A ) {
        if ( port->set_duty == NULL || port->set_mode_pins == NULL ) {
            return GP8600_ERR_ARG;
        }
    } else {
        if ( port->write == NULL
             || (unsigned int)address < (unsigned int)GP8600_ADDRESS_0
             || (unsigned int)address > (unsigned int)GP8600_ADDRESS_7 ) {
            return GP8600_ERR_ARG;
        }
    }

    dev->ops     = (variant == GP8600_VARIANT_A) ? &ops_pwm : &ops_i2c;
    dev->port    = *port;
    dev->address = (uint8_t)address;
    return GP8600_OK;
}

/*----------------------------------------------------------------------------*/
/* Output control                                                             */
/*----------------------------------------------------------------------------*/

gp8600_status_t gp8600_set_mode(gp8600_t* dev,
                                gp8600_output_t output)
{
    if ( dev == NULL || dev->ops == NULL || dev->ops->set_mode == NULL
         || find_mode_pins(output) == NULL ) {
        return GP8600_ERR_ARG;
    }
    return dev->ops->set_mode(dev, output);
}

gp8600_status_t gp8600_set_output_permille(gp8600_t* dev,
                                           uint16_t permille)
{
    if ( dev == NULL || dev->ops == NULL
         || dev->ops->set_output_permille == NULL
         || permille > OUTPUT_FULL_SCALE ) {
        return GP8600_ERR_ARG;
    }
    return dev->ops->set_output_permille(dev, permille);
}
