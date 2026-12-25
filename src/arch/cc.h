/*
 * Copyright (c) 2001-2003 Swedish Institute of Computer Science.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 * 3. The name of the author may not be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
 * EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
 * ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 * This file is part of the lwIP TCP/IP stack.
 *
 * Author: Adam Dunkels <adam@sics.se>
 *
 */

#ifndef __ARCH_CC_H__
#define __ARCH_CC_H__

#include <Arduino.h>
#include <stdio.h>
#include <stdlib.h>

#include "../lwipopts.h"
/** if you want to use the struct timeval provided
 * by your system, set this to 0 and include <sys/time.h> in cc.h */
#define LWIP_TIMEVAL_PRIVATE 0
//#include <sys/time.h>
#include <time.h>

/* 
 Assuming Arduino boards are little endian
 In case not, add conditional macro to change endianness for lwIP
*/
#if BYTE_ORDER != LITTLE_ENDIAN
    #define BYTE_ORDER LITTLE_ENDIAN
#endif

#define S16_F "d"
#define U16_F "d"
#define S32_F "d"
#define U32_F "x"

#define X16_F "x"
#define X32_F "x"

/**********************************************************************************************/

/** Define random number generator function of your system.
 * Uses the hardware RNG where the board has one, otherwise falls back to rand().
 */

#include <stdint.h>

#if defined __ZEPHYR__
    #include <zephyr/random/random.h>
    #define LWIP_RAND() ((uint32_t)sys_rand32_get())

#elif defined ARDUINO_ARCH_ESP32
    #include <esp_random.h>
    #define LWIP_RAND() ((uint32_t)esp_random())

#elif defined ARDUINO_ARCH_ESP8266
    /* Hardware RNG register (RANDOM_REG32 in esp8266_peri.h) */
    #define LWIP_RAND() ((uint32_t)(*(volatile uint32_t*)0x3FF20E44))

#elif (defined ARDUINO_ARCH_RP2040 || defined ARDUINO_ARCH_RP2350) && !defined ARDUINO_ARCH_MBED
    /* pico_rand: TRNG-backed on RP2350, ROSC/timer entropy mix on RP2040 */
    #include <pico/rand.h>
    #define LWIP_RAND() ((uint32_t)get_rand_32())

#elif defined NRF52 || defined NRF52_SERIES || defined ARDUINO_ARCH_NRF52 || defined ARDUINO_ARCH_NRF52840 || defined ARDUINO_ARCH_NRF52833
    #include <nrf.h>
    #if defined SOFTDEVICE_PRESENT
        #include <nrf_sdm.h>
        #include <nrf_soc.h>
    #endif
static inline uint32_t lwip_hw_rand(void)
{
    uint32_t value = 0;
    #if defined SOFTDEVICE_PRESENT
    /* The RNG peripheral is reserved while the SoftDevice is enabled */
    uint8_t enabled = 0;
    sd_softdevice_is_enabled(&enabled);
    if (enabled) {
        uint8_t available = 0;
        do {
            sd_rand_application_bytes_available_get(&available);
        } while (available < sizeof(value));
        sd_rand_application_vector_get((uint8_t*)&value, sizeof(value));
        return value;
    }
    #endif
    NRF_RNG->CONFIG = RNG_CONFIG_DERCEN_Msk; /* bias correction */
    NRF_RNG->TASKS_START = 1;
    for (uint8_t i = 0; i < sizeof(value); i++) {
        NRF_RNG->EVENTS_VALRDY = 0;
        while (!NRF_RNG->EVENTS_VALRDY) {
        }
        value = (value << 8) | (uint32_t)NRF_RNG->VALUE;
    }
    NRF_RNG->TASKS_STOP = 1;
    return value;
}
    #define LWIP_RAND() lwip_hw_rand()

#elif defined __SAMD51__
    #include <sam.h>
static inline uint32_t lwip_hw_rand(void)
{
    if (!TRNG->CTRLA.bit.ENABLE) {
        MCLK->APBCMASK.bit.TRNG_ = 1;
        TRNG->CTRLA.bit.ENABLE = 1;
    }
    while (!TRNG->INTFLAG.bit.DATARDY) {
    }
    return (uint32_t)TRNG->DATA.reg;
}
    #define LWIP_RAND() lwip_hw_rand()

#elif defined __SAM3X8E__
    #include <sam.h>
static inline uint32_t lwip_hw_rand(void)
{
    static uint8_t started = 0;
    if (!started) {
        PMC->PMC_PCER1 = 1u << (ID_TRNG - 32); /* enable TRNG clock */
        TRNG->TRNG_CR = TRNG_CR_KEY(0x524E47) | TRNG_CR_ENABLE;
        started = 1;
    }
    while (!(TRNG->TRNG_ISR & TRNG_ISR_DATRDY)) {
    }
    return (uint32_t)TRNG->TRNG_ODATA;
}
    #define LWIP_RAND() lwip_hw_rand()

#elif defined ARDUINO_NRF54L15

    #ifdef __cplusplus
        #include <nrf54l15_hal.h>
        #include <stdlib.h>
extern "C" __attribute__((weak)) uint32_t lwip_hw_rand(void)
{
    xiao_nrf54l15::CracenRng rng;
    uint32_t value;
    if (!rng.randomWord(&value)) {
        value = (uint32_t)rand(); /* CRACEN busy (e.g. BLE) or not healthy */
    }
    return value;
}
    #else
uint32_t lwip_hw_rand(void);
    #endif
    #define LWIP_RAND() lwip_hw_rand()

#else
    /* No hardware RNG support (e.g. nRF54L15 outside Zephyr, AVR, SAMD21):
     * seed with srand() before starting the stack */
    #include <stdlib.h>
    #define LWIP_RAND() ((uint32_t)rand())
#endif

/**********************************************************************************************/

/** TCP initial sequence numbers as in RFC 6528: ISN = M + F(4-tuple, secret key).
 * M is lwIP's TCP timer scaled to the RFC's 4 microsecond clock, and F is
 * HalfSipHash-2-4 keyed with 64 random bits taken from LWIP_RAND() on first use.
 * With IPv6 enabled only the first 32 bits of each address are mixed in.
 * The macro is expanded in tcp.c, where ip_addr_t, tcp_ticks and TCP_SLOW_INTERVAL exist.
 */
#define LWIP_ISN_ROTL(x, b) (uint32_t)(((x) << (b)) | ((x) >> (32 - (b))))

static inline void lwip_isn_round(uint32_t* v)
{
    v[0] += v[1];
    v[1] = LWIP_ISN_ROTL(v[1], 5);
    v[1] ^= v[0];
    v[0] = LWIP_ISN_ROTL(v[0], 16);
    v[2] += v[3];
    v[3] = LWIP_ISN_ROTL(v[3], 8);
    v[3] ^= v[2];
    v[0] += v[3];
    v[3] = LWIP_ISN_ROTL(v[3], 7);
    v[3] ^= v[0];
    v[2] += v[1];
    v[1] = LWIP_ISN_ROTL(v[1], 13);
    v[1] ^= v[2];
    v[2] = LWIP_ISN_ROTL(v[2], 16);
}

/**********************************************************************************************/

static inline uint32_t lwip_isn_hash(uint32_t local_ip, uint16_t local_port, uint32_t remote_ip, uint16_t remote_port)
{
    static uint32_t key[2];
    static uint8_t keyed = 0;
    if (!keyed) {
        key[0] = LWIP_RAND();
        key[1] = LWIP_RAND();
        keyed = 1;
    }

    const uint32_t message[4] = {local_ip, remote_ip, ((uint32_t)local_port << 16) | remote_port, 12U << 24};
    uint32_t v[4] = {key[0], key[1], 0x6c796765U ^ key[0], 0x74656462U ^ key[1]};

    for (uint8_t i = 0; i < 4; i++) {
        v[3] ^= message[i];
        lwip_isn_round(v);
        lwip_isn_round(v);
        v[0] ^= message[i];
    }
    v[2] ^= 0xff;
    for (uint8_t i = 0; i < 4; i++) {
        lwip_isn_round(v);
    }
    return v[1] ^ v[3];
}

/**********************************************************************************************/

#define LWIP_HOOK_TCP_ISN(local_ip, local_port, remote_ip, remote_port)             \
    ((uint32_t)(tcp_ticks * (TCP_SLOW_INTERVAL * 250UL)                             \
                + lwip_isn_hash(ip4_addr_get_u32(ip_2_ip4(local_ip)), (local_port), \
                                ip4_addr_get_u32(ip_2_ip4(remote_ip)), (remote_port))))

/**********************************************************************************************/

/** Define this to 1 in arch/cc.h of your port if your compiler does not provide
 * the inttypes.h header. You need to define the format strings listed in
 * lwip/arch.h yourself in this case (X8_F, U16_F...).
 */
#ifndef LWIP_NO_INTTYPES_H
#define LWIP_NO_INTTYPES_H 0
#endif


/** Platform specific diagnostic output.<br>
 * Note the default implementation pulls in printf, which may
 * in turn pull in a lot of standard library code. In resource-constrained
 * systems, this should be defined to something less resource-consuming.
 */
extern void sys_printf(const char *format, ...);
#define LWIP_PLATFORM_ASSERT(x) do	{ \
									sys_printf("Assertion \"%s\" failed at line %d in %s\n", \
                                     x, __LINE__, __FILE__); \
									while(1);\
									}while(0)
                                

#define LWIP_PLATFORM_DIAG(x) do{ \
								sys_printf x;\
								sys_printf("\n");\
								\
								}while(0)
                                

//Bare metal system protection for lwIP
#ifdef NO_SYS
#define     SYS_ARCH_DECL_PROTECT(x)
#define     SYS_ARCH_PROTECT(x)       noInterrupts()
#define     SYS_ARCH_UNPROTECT(x)     interrupts()
#else

#endif //NO_SYS

#endif /* __ARCH_CC_H__ */ 

