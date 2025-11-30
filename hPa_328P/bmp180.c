#define F_CPU 1000000UL
#include "bmp180.h"
#include "twi_master.h"
#include <util/delay.h>
#include <math.h>

static int16_t AC1, AC2, AC3, B1, B2, MB, MC, MD;
static uint16_t AC4, AC5, AC6;
static int32_t b5;

// =======================================================
// Funções básicas I²C (8 bits)
// =======================================================
static uint8_t r8(uint8_t reg) {
	twi_start();
	twi_write(0xEE);        // endereço write
	twi_write(reg);
	twi_start();
	twi_write(0xEF);        // endereço read
	uint8_t v = twi_read_nack();
	twi_stop();
	return v;
}

static uint16_t r16(uint8_t reg) {
	twi_start();
	twi_write(0xEE);
	twi_write(reg);
	twi_start();
	twi_write(0xEF);
	uint16_t v = ((uint16_t)twi_read_ack() << 8) | twi_read_nack();
	twi_stop();
	return v;
}

static void w8(uint8_t reg, uint8_t val) {
	twi_start();
	twi_write(0xEE);
	twi_write(reg);
	twi_write(val);
	twi_stop();
}

// =======================================================
// Inicialização e calibração (compatível Proteus)
// =======================================================
void bmp180_init(void) {
	_delay_ms(1000); // aguarda inicialização

	// “aquecimento” para acordar barramento
	for(uint8_t i=0;i<5;i++) {
		r8(0xD0);
		_delay_ms(10);
	}

	// leitura em burst dos 22 bytes de calibração
	twi_start();
	twi_write(0xEE);
	twi_write(0xAA);
	twi_start();
	twi_write(0xEF);

	uint8_t buf[22];
	for (uint8_t i=0; i<21; i++) buf[i] = twi_read_ack();
	buf[21] = twi_read_nack();
	twi_stop();

	AC1 = (int16_t)((buf[0] << 8) | buf[1]);
	AC2 = (int16_t)((buf[2] << 8) | buf[3]);
	AC3 = (int16_t)((buf[4] << 8) | buf[5]);
	AC4 = (uint16_t)((buf[6] << 8) | buf[7]);
	AC5 = (uint16_t)((buf[8] << 8) | buf[9]);
	AC6 = (uint16_t)((buf[10] << 8) | buf[11]);
	B1  = (int16_t)((buf[12] << 8) | buf[13]);
	B2  = (int16_t)((buf[14] << 8) | buf[15]);
	MB  = (int16_t)((buf[16] << 8) | buf[17]);
	MC  = (int16_t)((buf[18] << 8) | buf[19]);
	MD  = (int16_t)((buf[20] << 8) | buf[21]);
}

// =======================================================
// Leitura de temperatura e pressão (OSS = 0)
// =======================================================
void bmp180_read(float *temperature, float *pressure) {
	if (AC1 == 0 || AC1 == 0xFFFF) {
		*temperature = 0;
		*pressure = 0;
		return;
	}

	// ===== Temperatura =====
	w8(0xF4, 0x2E);
	_delay_ms(5);
	uint16_t ut = r16(0xF6);

	int32_t x1 = ((int32_t)ut - AC6) * AC5 / 32768;
	int32_t x2 = ((int32_t)MC * 2048) / (x1 + MD);
	b5 = x1 + x2;
	*temperature = ((b5 + 8) >> 4) / 10.0f;

	// ===== Pressão =====
	w8(0xF4, 0x34);
	_delay_ms(8);
	uint32_t up = ((uint32_t)r16(0xF6) << 8) | r8(0xF8);
	up >>= 8; // OSS = 0

	int32_t b6 = b5 - 4000;
	x1 = (B2 * ((b6 * b6) >> 12)) >> 11;
	x2 = (AC2 * b6) >> 11;
	int32_t x3 = x1 + x2;
	int32_t b3 = (((((int32_t)AC1) * 4 + x3) << 0) + 2) >> 2;
	x1 = (AC3 * b6) >> 13;
	x2 = (B1 * ((b6 * b6) >> 12)) >> 16;
	x3 = ((x1 + x2) + 2) >> 2;
	uint32_t b4 = (AC4 * (uint32_t)(x3 + 32768)) >> 15;
	uint32_t b7 = ((uint32_t)up - b3) * 50000;

	int32_t p;
	if (b7 < 0x80000000) p = (b7 << 1) / b4;
	else p = (b7 / b4) << 1;

	x1 = (p >> 8) * (p >> 8);
	x1 = (x1 * 3038) >> 16;
	x2 = (-7357 * p) >> 16;
	p = p + ((x1 + x2 + 3791) >> 4);

	*pressure = p / 100.0f; // hPa
}
