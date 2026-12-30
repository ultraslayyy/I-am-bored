#define COBJMACROS

#include "video.h"

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <Mferror.h>

// What header is this in twin :sob:
//#define MF_E_BUFFERTOOSMALL 0xC00D36B1
// Crisis averted I found it

#define HRSUCCEED SUCCEEDED(hr)
#define HRFAIL    FAILED(hr)
#define FAILCHECK if (HRFAIL) goto fail

struct VideoDecoder {
    IMFSourceReader *reader;

    uint32_t width;
    uint32_t height;
    int32_t  stride;

    HRESULT last_error;

    BOOL  mf_started;
    BOOL com_initialised;
};

HRESULT video_open(VideoDecoder **output, const wchar_t *path) {
    if (!output || !path) {
        return E_INVALIDARG;
    }

    *output = NULL;

    VideoDecoder *decoder = calloc(1, sizeof(*decoder));
    if (!decoder) {
        return E_OUTOFMEMORY;
    }

    HRESULT hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (HRSUCCEED) {
        decoder->com_initialised = TRUE;
    } else if (hr != RPC_E_CHANGED_MODE) {
        goto fail;
    }

    hr = MFStartup(MF_VERSION, MFSTARTUP_FULL);
    FAILCHECK;

    decoder->mf_started = TRUE;

    IMFAttributes *attributes = NULL;
    hr = MFCreateAttributes(&attributes, 2);
    FAILCHECK;

    hr = IMFAttributes_SetUINT32(attributes, &MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    if (HRFAIL) {
        IMFAttributes_Release(attributes);
        goto fail;
    }

    hr = IMFAttributes_SetUINT32(attributes, &MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
    if (HRFAIL) {
        IMFAttributes_Release(attributes);
        goto fail;
    }

    hr = MFCreateSourceReaderFromURL(path, attributes, &decoder->reader);

    IMFAttributes_Release(attributes);
    FAILCHECK;

    hr = IMFSourceReader_SetStreamSelection(decoder->reader, MF_SOURCE_READER_ALL_STREAMS, FALSE);
    FAILCHECK;

    hr = IMFSourceReader_SetStreamSelection(decoder->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
    FAILCHECK;

    IMFMediaType *media_type = NULL;
    hr = MFCreateMediaType(&media_type);
    FAILCHECK;

    hr = IMFAttributes_SetGUID((IMFAttributes *)media_type, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
    if (HRFAIL) {
        IMFMediaType_Release(media_type);
        goto fail;
    }

    hr = IMFAttributes_SetGUID((IMFAttributes*)media_type, &MF_MT_SUBTYPE, &MFVideoFormat_RGB32);
    if (HRFAIL) {
        IMFMediaType_Release(media_type);
        goto fail;
    }

    hr = IMFSourceReader_SetCurrentMediaType(decoder->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, media_type);
    IMFMediaType_Release(media_type);
    FAILCHECK;

    IMFMediaType *current_type = NULL;

    hr = IMFSourceReader_GetCurrentMediaType(decoder->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, &current_type);
    FAILCHECK;

    UINT32 width = 0;
    UINT32 height = 0;

    // mingw pleaseeeeeee put this in the header
    // hr = MFGetAttributeSize((IMFAttributes *)current_type, &MF_MT_FRAME_SIZE, &width, &height);
    UINT64 frame_size = 0;
    hr = IMFAttributes_GetUINT64((IMFAttributes *)current_type, &MF_MT_FRAME_SIZE, &frame_size);
    if (HRFAIL) {
        IMFMediaType_Release(current_type);
        goto fail;
    }

    width  = (UINT32)(frame_size >> 32);
    height = frame_size;
    //

    decoder->width = width;
    decoder->height = height;

    UINT32 stride = 0;

    hr = IMFAttributes_GetUINT32((IMFAttributes*)current_type, &MF_MT_DEFAULT_STRIDE, &stride);

    if (HRSUCCEED) {
        decoder->stride = (int32_t)stride;
    } else {
        if (width > INT32_MAX / 4) {
            IMFMediaType_Release(current_type);
            hr = E_INVALIDARG;
            goto fail;
        }

        decoder->stride = (int32_t)(width * 4);
    }

    IMFMediaType_Release(current_type);

    if (width == 0 || height == 0 || decoder->stride == 0 || decoder->stride == INT32_MIN) {
        hr = E_INVALIDARG;
        goto fail;
    }

    uint64_t abs_stride = decoder->stride < 0 ? -(int64_t)decoder->stride : decoder->stride;

    if (abs_stride * height > UINT32_MAX) {
        hr = E_INVALIDARG;
        goto fail;
    }

    decoder->last_error = S_OK;

    *output = decoder;
    return S_OK;

fail:
    decoder->last_error = hr;
    video_close(decoder);
    return hr;
}

VideoReadResult video_read_frame(VideoDecoder *decoder, VideoFrame *frame) {
    if (!decoder || !decoder->reader  || !frame) {
        return VIDEO_READ_ERROR;
    }

    for (;;) {
        DWORD actual_stream = 0;
        DWORD flags = 0;

        LONGLONG timestamp = 0;

        IMFSample *sample = NULL;

        HRESULT hr = IMFSourceReader_ReadSample(decoder->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &actual_stream, &flags, &timestamp, &sample);

        if (HRFAIL) {
            decoder->last_error = hr;
            return VIDEO_READ_ERROR;
        }

        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
            if (sample) {
                IMFSample_Release(sample);
            }

            return VIDEO_READ_END;
        }

        if (!sample) {
            continue;
        }

        IMFMediaBuffer *buffer = NULL;
        hr = IMFSample_ConvertToContiguousBuffer(sample, &buffer);

        IMFSample_Release(sample);

        if (HRFAIL) {
            decoder->last_error = hr;
            return VIDEO_READ_ERROR;
        }

        BYTE *source_buffer = NULL;
        DWORD max_length = 0;
        DWORD current_length = 0;

        hr = IMFMediaBuffer_Lock(buffer, &source_buffer, &max_length, &current_length);
        if (HRFAIL) {
            IMFMediaBuffer_Release(buffer);
            decoder->last_error = hr;
            return VIDEO_READ_ERROR;
        }

        uint64_t abs_stride = decoder->stride < 0 ? -(int64_t)decoder->stride : decoder->stride;
        uint64_t required   = abs_stride * decoder->height;

        if (required > UINT32_MAX || required > current_length) {
            IMFMediaBuffer_Unlock(buffer);
            IMFMediaBuffer_Release(buffer);

            decoder->last_error = MF_E_BUFFERTOOSMALL;
            return VIDEO_READ_ERROR;
        }

        uint32_t buffer_size = (uint32_t)required;

        if (frame->capacity < buffer_size) {
            uint8_t *new_pixels = realloc(frame->pixels, buffer_size);

            if (!new_pixels) {
                IMFMediaBuffer_Unlock(buffer);
                IMFMediaBuffer_Release(buffer);

                decoder->last_error = E_OUTOFMEMORY;
                return VIDEO_READ_ERROR;
            }

            frame->pixels = new_pixels;
            frame->capacity = buffer_size;
        }

        memcpy(frame->pixels, source_buffer, buffer_size);

        IMFMediaBuffer_Unlock(buffer);
        IMFMediaBuffer_Release(buffer);

        frame->size      = (uint32_t)buffer_size;
        frame->width     = decoder->width;
        frame->height    = decoder->height;
        frame->stride    = decoder->stride;
        frame->size      = (uint32_t)required;
        frame->timestamp = timestamp;

        decoder->last_error = S_OK;

        return VIDEO_READ_FRAME;
    }
}

void video_frame_release(VideoFrame *frame) {
    if (!frame)
        return;

    free(frame->pixels);
    memset(frame, 0, sizeof(*frame));
}

HRESULT video_last_error(const VideoDecoder *decoder) {
    return decoder ? decoder->last_error : E_INVALIDARG;
}

void video_close(VideoDecoder *decoder) {
    if (!decoder) {
        return;
    }

    if (decoder->reader) {
        IMFSourceReader_Release(decoder->reader);
    }

    if (decoder->mf_started) {
        MFShutdown();
    }

    if (decoder->com_initialised) {
        CoUninitialize();
    }

    free(decoder);
}

HRESULT video_seek_start(VideoDecoder *decoder) {
    if (!decoder || !decoder->reader) {
        return E_INVALIDARG;
    }

    PROPVARIANT position;
    PropVariantInit(&position);

    position.vt = VT_I8;
    position.hVal.QuadPart = 0;

    HRESULT hr = IMFSourceReader_SetCurrentPosition(decoder->reader, &GUID_NULL, &position);

    PropVariantClear(&position);

    if (HRFAIL) {
        decoder->last_error = hr;
    }

    return hr;
}