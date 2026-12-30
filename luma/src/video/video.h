#ifndef LUMA_VIDEO_H
#define LUMA_VIDEO_H

#include <windows.h>
#include <stdint.h>

typedef struct {
    uint32_t width;
    uint32_t height;
    int32_t  stride;

    uint8_t *pixels;
    uint32_t size;

    uint32_t capacity;

    int64_t  timestamp;
} VideoFrame;

typedef struct VideoDecoder VideoDecoder;

typedef enum {
    VIDEO_READ_ERROR = -1,
    VIDEO_READ_END   =  0,
    VIDEO_READ_FRAME =  1
} VideoReadResult;

HRESULT video_open(VideoDecoder **decoder, const wchar_t *path);

VideoReadResult video_read_frame(VideoDecoder *decoder, VideoFrame *frame);

void video_frame_release(VideoFrame *frame);

HRESULT video_last_error(const VideoDecoder *decoder);

void video_close(VideoDecoder *decoder);

HRESULT video_seek_start(VideoDecoder *decoder);

#endif // LUMA_VIDEO_H