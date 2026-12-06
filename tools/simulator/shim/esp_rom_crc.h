#pragma once
#include <stdint.h>
#include <stddef.h>
/* Same polynomial as the ROM routine (reflected CRC-32, 0xEDB88320); used for cache keys only. */
static inline uint32_t esp_rom_crc32_le(uint32_t crc,const uint8_t *p,size_t n){crc=~crc;while(n--){crc^=*p++;for(int k=0;k<8;k++)crc=(crc>>1)^(0xEDB88320u&-(crc&1));}return ~crc;}
