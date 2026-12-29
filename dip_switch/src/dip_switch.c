#include "dip_switch.h"

/*----------------------------------------------------------------------------*/
/* Construction                                                               */
/*----------------------------------------------------------------------------*/

dip_switch_status_t dip_switch_ctor(dip_switch_t* dev,
                                    const dip_switch_port_t* port,
                                    uint8_t pin_count)
{
    if ( dev == NULL || port == NULL || port->read_pin == NULL
         || pin_count == 0U
         || pin_count > DIP_SWITCH_MAX_PINS ) {
        return DIP_SWITCH_ERR_ARG;
    }

    dev->port      = *port;
    dev->pin_count = pin_count;
    return DIP_SWITCH_OK;
}

/*----------------------------------------------------------------------------*/
/* Reading                                                                    */
/*----------------------------------------------------------------------------*/

dip_switch_status_t dip_switch_read(const dip_switch_t* dev,
                                    uint16_t* code)
{
    uint16_t value;
    uint8_t index;

    if ( dev == NULL || code == NULL
         || dev->port.read_pin == NULL
         || dev->pin_count == 0U
         || dev->pin_count > DIP_SWITCH_MAX_PINS ) {
        return DIP_SWITCH_ERR_ARG;
    }

    value = 0U;
    for ( index = 0U; index < dev->pin_count; ++index ) {
        if ( dev->port.read_pin(dev->port.ctx, index) != 0U ) {
            value |= (uint16_t)(1U << index);
        }
    }

    *code = value;
    return DIP_SWITCH_OK;
}
