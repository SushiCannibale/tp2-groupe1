#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { FRAME_SOF = 0xA5, FRAME_HEADER_SIZE = 5, FRAME_MAX_PAYLOAD = 64,
       FRAME_MAX_WIRE_SIZE = FRAME_HEADER_SIZE + FRAME_MAX_PAYLOAD };

typedef enum {
    FRAME_DATA   = 0x02,
    FRAME_ACK    = 0x03
} frame_type_t;

typedef struct {
    frame_type_t type;
    uint16_t sequence;
    uint8_t length;
    uint8_t payload[FRAME_MAX_PAYLOAD];
} frame_t;

typedef enum { FRAME_PENDING, FRAME_COMPLETE, FRAME_INVALID } frame_result_t;

typedef struct {
    frame_t frame;
    size_t position;
} frame_decoder_t;

size_t SE_Frame_Encode(const frame_t *frame, uint8_t *wire, size_t capacity);
void SE_Frame_Reset(frame_decoder_t *decoder);
frame_result_t SE_Frame_DecodeByte(frame_decoder_t *decoder, uint8_t byte, frame_t *out);
