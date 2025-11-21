/*
MIT License

Copyright (c) 2016 Mike Estee

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#include "tmc5130_driver.h" 

static void _beginTransaction()
{

    // Select the chip
	tmc5130_chip_select(true);
    
    // Per spec, settling time is 100us
    tmc5130_delay_us(100);
}

static void _endTransaction()
{
    // Deselect the chip
	tmc5130_chip_select(false);
}

void tmc5130_init(TMC5130_Handle_t *handle, uint8_t chipSelectPin, uint32_t fclk)
{
    if (handle) {
        handle->_CS = chipSelectPin;
        handle->_fclk = fclk;
    }
}

void tmc5130_deinit(TMC5130_Handle_t *handle)
{
    (void)handle;
}

bool tmc5130_begin(TMC5130_Handle_t *handle, uint8_t ihold, uint8_t irun, uint8_t stepper_direction)
{
	// set initial currents and delay
	uint32_t iholdrun = SET_IHOLD(ihold) | SET_IRUN(irun) | SET_IHOLDDELAY(7);
	tmc5130_write_register(handle, IHOLD_IRUN, iholdrun );

	// use position mode (RAMPMODE = 0)
	tmc5130_write_register(handle, RAMPMODE, 0x0 );

	// set ramp curves
	tmc5130_write_register(handle, A_1, 1000 );
	tmc5130_write_register(handle, V_1, 50000 ); // disable A1 & D1 in position mode, amax, vmax only
	tmc5130_write_register(handle, AMAX, 500 );
	tmc5130_write_register(handle, VMAX, 200000 );
	tmc5130_write_register(handle, DMAX, 700 );

	// set chopper config
	tmc5130_write_register(handle, CHOPCONF, 0x00010085);
	tmc5130_write_register(handle, GCONF, 0x1084 | stepper_direction);

	return false;
}

void tmc5130_end(TMC5130_Handle_t *handle)
{
	(void)handle;
	// no-op
}

float tmc5130_update_frequency_scaling(TMC5130_Handle_t *handle)
{
	int32_t vmax = 10000;
	int32_t dt_ms = 100;

	tmc5130_write_register(handle, VMAX, 0);
	tmc5130_write_register(handle, RAMPMODE, 1);
	tmc5130_write_register(handle, AMAX, 60000);
	tmc5130_write_register(handle, VMAX, vmax);
	int32_t xactual1 = tmc5130_read_register(handle, XACTUAL);
    
	tmc5130_delay_ms(dt_ms); 
    
	int32_t xactual2 = tmc5130_read_register(handle, XACTUAL);
	tmc5130_write_register(handle, VMAX,0);	// halt

	// scaling factor
	return (vmax * (dt_ms/1000.0)) / (float)(xactual2 - xactual1);
}

uint32_t tmc5130_read_register(TMC5130_Handle_t *handle, uint8_t address)
{
    (void)handle; 
    
	_beginTransaction();
    
    // Step 1: Request the read for the address (dummy write)
    tmc5130_spi_transfer_byte(address);
    tmc5130_spi_transfer_byte(0x00);
    tmc5130_spi_transfer_byte(0x00);
    tmc5130_spi_transfer_byte(0x00);
    tmc5130_spi_transfer_byte(0x00);
    
	_endTransaction();

	_beginTransaction();
	
	// Step 2: Read it in the second cycle (request again to get the data)
    tmc5130_spi_transfer_byte(address);
    
	uint32_t value = 0;
    value |= (uint32_t)tmc5130_spi_transfer_byte(0x00) << 24;
    value |= (uint32_t)tmc5130_spi_transfer_byte(0x00) << 16;
    value |= (uint32_t)tmc5130_spi_transfer_byte(0x00) << 8;
    value |= (uint32_t)tmc5130_spi_transfer_byte(0x00);
    
	_endTransaction();

	return value;
}

uint8_t tmc5130_write_register(TMC5130_Handle_t *handle, uint8_t address, uint32_t data)
{
    (void)handle;
    
	_beginTransaction();
    
	// 1. Send address register byte (MSB is WRITE_ACCESS)
	uint8_t status = tmc5130_spi_transfer_byte(address | WRITE_ACCESS);

	// 2. Send new register value (4 bytes)
	tmc5130_spi_transfer_byte((data & 0xFF000000) >> 24); // Byte 3
	tmc5130_spi_transfer_byte((data & 0xFF0000) >> 16);   // Byte 2
	tmc5130_spi_transfer_byte((data & 0xFF00) >> 8);      // Byte 1
	tmc5130_spi_transfer_byte(data & 0xFF);               // Byte 0
    
	_endTransaction();

	return status;
}

uint8_t tmc5130_read_status(TMC5130_Handle_t *handle)
{
    (void)handle;
    
	_beginTransaction();
    
	// Send GCONF address (0x00). The returned byte is the GSTAT from the previous transaction.
	uint8_t status = tmc5130_spi_transfer_byte(GCONF);
    
	// Send dummy data (4 bytes)
	tmc5130_spi_transfer_byte(0x00);
	tmc5130_spi_transfer_byte(0x00);
	tmc5130_spi_transfer_byte(0x00);
	tmc5130_spi_transfer_byte(0x00);
    
	_endTransaction();

	return status;
}
