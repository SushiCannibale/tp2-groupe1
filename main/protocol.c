/**
 * @file protocol.c
 * @brief UART wire format and streaming frame codec.
 *
 * Encode frames, validate incoming headers, and maintain decoder state across byte arrivals.
 */

#include "protocol.h"
#include <string.h>

/**
 * @brief Check whether a numeric frame type is supported.
 * @param type Type value to validate.
 * @return True for a defined wire type.
 * @note EXECUTION CONTEXT: Protocol caller.
 * @note SCHEDULING: Runs without a FreeRTOS scheduling operation.
 * @note CONCURRENCY: Reads no mutable shared state.
 */
static bool Si_Frame_IsValidType(frame_type_t type)
{
    return type == FRAME_DATA || type == FRAME_ACK;
}

/**
 * @brief Serialize a frame into the UART wire format.
 * @param frame Frame to encode.
 * @param wire Output byte buffer.
 * @param capacity Output capacity in bytes.
 * @return Encoded length or zero for an invalid frame or insufficient capacity.
 * @note EXECUTION CONTEXT: TX task on CPU1 in firmware.
 * @note SCHEDULING: Runs without a FreeRTOS scheduling operation.
 * @note CONCURRENCY: Uses caller-owned buffers.
 */
size_t SE_Frame_Encode(const frame_t *frame, uint8_t *wire, size_t capacity)
{
    size_t size = 0;
    if (!Si_Frame_IsValidType(frame->type) || frame->length > FRAME_MAX_PAYLOAD ||
        capacity < FRAME_HEADER_SIZE + (size_t)frame->length) {
        return 0;
    }
    wire[0] = FRAME_SOF;
    wire[1] = (uint8_t)frame->type;
    wire[2] = (uint8_t)(frame->sequence >> 8);
    wire[3] = (uint8_t)frame->sequence;
    wire[4] = frame->length;
    memcpy(wire + FRAME_HEADER_SIZE, frame->payload, frame->length);
    size = FRAME_HEADER_SIZE + (size_t)frame->length;
    return size;
}

/**
 * @brief Reset streaming decode state to wait for a start byte.
 * @param decoder Decoder to reset.
 * @note EXECUTION CONTEXT: RX task on CPU1 in firmware.
 * @note SCHEDULING: Runs without a FreeRTOS scheduling operation.
 * @note CONCURRENCY: The RX task owns the decoder.
 */
void SE_Frame_Reset(frame_decoder_t *decoder)
{
    *decoder = (frame_decoder_t){0};
}

/**
 * @brief Advance the streaming decoder by one wire byte.
 * @param decoder Current parser state.
 * @param byte Next wire byte.
 * @param out Destination when a frame is complete.
 * @return Pending, complete, or invalid header.
 * @note EXECUTION CONTEXT: RX task on CPU1 in firmware.
 * @note SCHEDULING: Runs without a FreeRTOS scheduling operation.
 * @note CONCURRENCY: The caller owns both the decoder and output storage.
 */
frame_result_t SE_Frame_DecodeByte(frame_decoder_t *decoder, uint8_t byte, frame_t *out)
{
    frame_t *frame = &decoder->frame;
    switch (decoder->position) {
    case 0:
        if (byte == FRAME_SOF) {
            decoder->position = 1;
        }
        return FRAME_PENDING;
    case 1:
        if (!Si_Frame_IsValidType((frame_type_t)byte)) {
            decoder->position = (byte == FRAME_SOF);
            return FRAME_INVALID;
        }
        *frame = (frame_t){ .type = (frame_type_t)byte };
        break;
    case 2:
        frame->sequence = (uint16_t)byte << 8;
        break;
    case 3:
        frame->sequence |= byte;
        break;
    case 4:
        if (byte > FRAME_MAX_PAYLOAD) {
            decoder->position = (byte == FRAME_SOF);
            return FRAME_INVALID;
        }
        frame->length = byte;
        break;
    default:
        frame->payload[decoder->position - FRAME_HEADER_SIZE] = byte;
        break;
    }
    if (++decoder->position == FRAME_HEADER_SIZE + (size_t)frame->length) {
        *out = *frame;
        decoder->position = 0;
        return FRAME_COMPLETE;
    }
    return FRAME_PENDING;
}
