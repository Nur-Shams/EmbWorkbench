/*
 * emb_ctrl_proto.h — Header-only C99/C11 Firmware SDK for EmbWorkbench
 * Drop directly into STM32CubeIDE / ESP-IDF / RP2040 projects to stream
 * multi-channel telemetry, DFSDM PCM audio, and receive live FIR/IIR/DFSDM commands.
 *
 * Frame layout (Little-Endian):
 *   [0xAA][0x55][MsgType:u8][Seq:u8][Len:u16][Payload...][CRC16-CCITT:u16]
 */
#ifndef EMB_CTRL_PROTO_H
#define EMB_CTRL_PROTO_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EMB_SYNC0               0xAAu
#define EMB_SYNC1               0x55u

#define EMB_MSG_FLOAT32_SAMPLES 0x01u
#define EMB_MSG_INT16_SAMPLES   0x02u
#define EMB_MSG_INT32_SAMPLES   0x03u
#define EMB_MSG_PING            0x05u
#define EMB_MSG_FILTER_COEFFS   0x10u
#define EMB_MSG_FILTER_BYPASS   0x11u
#define EMB_MSG_DFSDM_CONFIG    0x20u
#define EMB_MSG_NOISE_CONFIG    0x21u

static inline uint16_t emb_crc16_ccitt(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (int b = 0; b < 8; ++b) {
            if (crc & 0x8000u) crc = (uint16_t)((crc << 1) ^ 0x1021u);
            else               crc = (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static inline size_t emb_encode_frame(uint8_t *out_buf, size_t out_cap,
                                      uint8_t msg_type, uint8_t seq,
                                      const void *payload, uint16_t payload_len) {
    const size_t total = 6u + (size_t)payload_len + 2u;
    if (out_cap < total) return 0u;

    out_buf[0] = EMB_SYNC0;
    out_buf[1] = EMB_SYNC1;
    out_buf[2] = msg_type;
    out_buf[3] = seq;
    out_buf[4] = (uint8_t)(payload_len & 0xFFu);
    out_buf[5] = (uint8_t)((payload_len >> 8) & 0xFFu);
    if (payload_len > 0 && payload != NULL) {
        memcpy(out_buf + 6, payload, payload_len);
    }
    const uint16_t crc = emb_crc16_ccitt(out_buf + 2, 4u + (size_t)payload_len);
    out_buf[6u + payload_len] = (uint8_t)(crc & 0xFFu);
    out_buf[7u + payload_len] = (uint8_t)((crc >> 8) & 0xFFu);
    return total;
}

static inline size_t emb_encode_float_samples(uint8_t *out_buf, size_t out_cap,
                                              uint8_t seq, const float *values, uint16_t count) {
    return emb_encode_frame(out_buf, out_cap, EMB_MSG_FLOAT32_SAMPLES, seq,
                            values, (uint16_t)(count * sizeof(float)));
}

#ifdef __cplusplus
}
#endif

#endif /* EMB_CTRL_PROTO_H */
