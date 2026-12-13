#include "media/transcoder.h"

#include <algorithm>
#include <cmath>
#include <cctype>

#include "common/log.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/time.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace mcast {
namespace {

std::string AvError(int code) {
    char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
    av_strerror(code, buffer, sizeof(buffer));
    return buffer;
}

int SampleRateOr(AVCodecContext* decoder, int fallback) {
    return decoder && decoder->sample_rate > 0 ? decoder->sample_rate : fallback;
}

AVChannelLayout ChannelLayoutOr(const AVChannelLayout& layout, int channels) {
    AVChannelLayout result{};
    if (layout.nb_channels > 0 && layout.order != AV_CHANNEL_ORDER_UNSPEC) {
        av_channel_layout_copy(&result, &layout);
        return result;
    }
    av_channel_layout_default(&result, channels > 0 ? channels : 2);
    return result;
}

std::string Lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::vector<std::string> EncoderCandidates(const std::string& preference) {
    const std::string pref = Lower(preference);
    if (pref.empty() || pref == "auto" || pref == "gpu") {
        return {"h264_nvenc", "h264_qsv", "h264_amf", "libx264"};
    }
    if (pref == "cpu" || pref == "libx264") return {"libx264"};
    if (pref == "nvidia" || pref == "nvenc") return {"h264_nvenc", "libx264"};
    if (pref == "intel" || pref == "qsv") return {"h264_qsv", "libx264"};
    if (pref == "amd" || pref == "amf") return {"h264_amf", "libx264"};
    return {preference, "libx264"};
}

const char* PickPreset(const std::string& preset, const std::string& encoder) {
    if (encoder == "h264_nvenc") {
        if (preset == "ultrafast" || preset == "superfast") return "p1";
        if (preset == "veryfast") return "p3";
        if (preset == "faster") return "p4";
        if (preset == "fast") return "p5";
        if (preset == "medium") return "p6";
        return "p7";
    }
    if (encoder == "h264_amf") {
        if (preset == "ultrafast" || preset == "superfast" || preset == "veryfast") {
            return "speed";
        }
        if (preset == "slow" || preset == "slower") return "quality";
        return "balanced";
    }
    return preset.c_str();
}

AVPixelFormat PickPixelFormat(const AVCodec* codec) {
    if (!codec) return AV_PIX_FMT_YUV420P;
    const void* configs = nullptr;
    if (avcodec_get_supported_config(nullptr, codec, AV_CODEC_CONFIG_PIX_FORMAT, 0,
                                     &configs, nullptr) < 0 ||
        !configs) {
        return AV_PIX_FMT_YUV420P;
    }
    const auto* formats = static_cast<const AVPixelFormat*>(configs);
    for (int i = 0; formats[i] != AV_PIX_FMT_NONE; ++i) {
        if (formats[i] == AV_PIX_FMT_YUV420P) return AV_PIX_FMT_YUV420P;
    }
    for (int i = 0; formats[i] != AV_PIX_FMT_NONE; ++i) {
        if (formats[i] == AV_PIX_FMT_NV12) return AV_PIX_FMT_NV12;
    }
    return formats[0] == AV_PIX_FMT_NONE ? AV_PIX_FMT_YUV420P : formats[0];
}

void ApplyEncoderOptions(AVCodecContext* enc, const std::string& encoder,
                         const TranscodeSettings& settings) {
    const bool vbr = Lower(settings.rate_control) == "vbr";
    if (encoder == "libx264") {
        av_opt_set(enc->priv_data, "preset", settings.preset.c_str(), 0);
        av_opt_set(enc->priv_data, "tune", "zerolatency", 0);
        if (vbr) {
            const std::string crf = std::to_string(settings.quality);
            av_opt_set(enc->priv_data, "crf", crf.c_str(), 0);
        } else {
            // ABR (bit_rate only) overshoots badly on busy screen content and
            // would starve the CBR sender. nal-hrd=cbr makes x264 honour the
            // VBV limits set on the codec context.
            av_opt_set(enc->priv_data, "x264-params", "nal-hrd=cbr:force-cfr=1", 0);
        }
        return;
    }
    if (encoder == "h264_nvenc") {
        av_opt_set(enc->priv_data, "preset", PickPreset(settings.preset, encoder), 0);
        av_opt_set(enc->priv_data, "tune", "ull", 0);
        av_opt_set(enc->priv_data, "rc", vbr ? "vbr" : "cbr", 0);
        if (vbr) {
            const std::string cq = std::to_string(settings.quality);
            av_opt_set(enc->priv_data, "cq", cq.c_str(), 0);
        }
        return;
    }
    if (encoder == "h264_qsv") {
        av_opt_set(enc->priv_data, "preset", PickPreset(settings.preset, encoder), 0);
        av_opt_set(enc->priv_data, "async_depth", "1", 0);
        av_opt_set(enc->priv_data, "low_delay_brc", "1", 0);
        if (vbr) {
            av_opt_set_int(enc->priv_data, "global_quality", settings.quality, 0);
        }
        return;
    }
    if (encoder == "h264_amf") {
        av_opt_set(enc->priv_data, "preset", PickPreset(settings.preset, encoder), 0);
        // "ultralowlatency"/"lowlatency" disable periodic IDRs on AMF; a
        // receiver joining later then sees only the first frame. Keep
        // low-latency high quality, which still emits normal GOP keyframes.
        av_opt_set(enc->priv_data, "usage", "lowlatency_high_quality", 0);
        av_opt_set(enc->priv_data, "rc", vbr ? "qvbr" : "cbr", 0);
        const std::string quality = std::to_string(settings.quality);
        if (vbr) {
            av_opt_set(enc->priv_data, "qvbr_quality_level", quality.c_str(), 0);
        } else {
            av_opt_set(enc->priv_data, "enforce_hrd", "1", 0);
        }
    }
}

}  // namespace

Transcoder::Transcoder() = default;

Transcoder::~Transcoder() { Close(); }

bool Transcoder::Configure(AVFormatContext* input, const std::vector<int>& input_streams,
                           AVFormatContext* output, const TranscodeSettings& settings,
                           std::string& err) {
    Close();
    output_ = output;
    settings_ = settings;

    for (int input_index : input_streams) {
        if (input_index < 0 || input_index >= static_cast<int>(input->nb_streams)) continue;
        AVStream* stream = input->streams[input_index];
        if (stream->codecpar->codec_type != AVMEDIA_TYPE_VIDEO &&
            stream->codecpar->codec_type != AVMEDIA_TYPE_AUDIO) {
            continue;
        }

        const AVCodec* decoder_codec = avcodec_find_decoder(stream->codecpar->codec_id);
        if (!decoder_codec) {
            err = "no decoder for input stream #" + std::to_string(input_index) + " (" +
                  avcodec_get_name(stream->codecpar->codec_id) + ")";
            Close();
            return false;
        }

        auto* state = new State();
        state->input_index = input_index;
        state->input_stream = stream;
        state->output_index = static_cast<int>(states_.size());
        states_.push_back(state);
        by_input_[input_index] = state;

        state->decoder = avcodec_alloc_context3(decoder_codec);
        if (!state->decoder) {
            err = "cannot allocate decoder";
            Close();
            return false;
        }
        int ret = avcodec_parameters_to_context(state->decoder, stream->codecpar);
        if (ret < 0) {
            err = "cannot configure decoder: " + AvError(ret);
            Close();
            return false;
        }
        state->decoder->pkt_timebase = stream->time_base;
        ret = avcodec_open2(state->decoder, decoder_codec, nullptr);
        if (ret < 0) {
            err = "cannot open decoder: " + AvError(ret);
            Close();
            return false;
        }
        state->decoded = av_frame_alloc();
        state->packet = av_packet_alloc();
        if (!state->decoded || !state->packet) {
            err = "cannot allocate decoder frames";
            Close();
            return false;
        }

        bool ok = stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO
                      ? InitVideo(*state, err)
                      : InitAudio(*state, err);
        if (!ok) {
            Close();
            return false;
        }
    }

    if (states_.empty()) {
        err = "no audio/video streams to transcode";
        Close();
        return false;
    }
    return true;
}

bool Transcoder::InitVideo(State& state, std::string& err) {
    AVRational fps = state.input_stream->avg_frame_rate;
    if (fps.num <= 0 || fps.den <= 0) fps = state.decoder->framerate;
    if (fps.num <= 0 || fps.den <= 0) fps = AVRational{25, 1};

    const bool cbr = Lower(settings_.rate_control) != "vbr";
    AVCodecContext* enc = nullptr;
    std::string selected;
    std::string last_error;
    for (const std::string& name : EncoderCandidates(settings_.video_encoder)) {
        const AVCodec* codec = avcodec_find_encoder_by_name(name.c_str());
        if (!codec) {
            last_error = name + ": encoder not found";
            continue;
        }
        AVCodecContext* candidate = avcodec_alloc_context3(codec);
        if (!candidate) {
            last_error = name + ": cannot allocate context";
            continue;
        }
        candidate->width = settings_.video_width > 0 ? settings_.video_width
                                                      : state.decoder->width;
        candidate->height = settings_.video_height > 0 ? settings_.video_height
                                                        : state.decoder->height;
        candidate->pix_fmt = PickPixelFormat(codec);
        candidate->time_base = AVRational{1, 90000};
        candidate->framerate = fps;
        candidate->bit_rate = settings_.video_bitrate;
        if (cbr) {
            // Enforce the target as a ceiling: without VBV limits the encoder
            // may overshoot and the CBR pacer then throttles below the real
            // production rate (ring overflow -> broken TS -> VLC artifacts).
            candidate->rc_max_rate = settings_.video_bitrate;
            candidate->rc_buffer_size = std::max(settings_.video_bitrate / 2, 100000);
            if (name != "libx264") candidate->rc_min_rate = settings_.video_bitrate;
        }
        const int fps_integer = std::max(1, static_cast<int>(av_q2d(fps) + 0.5));
        // Live sources (screen/capture) use 1 s keyframes so a late-joining
        // VLC starts sooner and a lost packet recovers faster. Files keep 2 s.
        const int gop_seconds = settings_.force_cfr ? 1 : 2;
        candidate->gop_size = settings_.gop > 0 ? settings_.gop : fps_integer * gop_seconds;
        candidate->max_b_frames = 0;
        candidate->thread_count = 0;
        candidate->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        ApplyEncoderOptions(candidate, name, settings_);

        int ret = avcodec_open2(candidate, codec, nullptr);
        if (ret < 0) {
            last_error = name + ": " + AvError(ret);
            avcodec_free_context(&candidate);
            LOG_WARN("video encoder %s unavailable: %s", name.c_str(),
                     AvError(ret).c_str());
            continue;
        }
        enc = candidate;
        selected = name;
        break;
    }
    if (!enc) {
        err = "no usable H.264 encoder";
        if (!last_error.empty()) err += " (" + last_error + ")";
        return false;
    }

    state.encoder = enc;
    selected_video_encoder_ = selected;

    AVStream* output = avformat_new_stream(output_, nullptr);
    if (!output) {
        err = "cannot create output video stream";
        return false;
    }
    output->time_base = enc->time_base;
    output->avg_frame_rate = fps;
    int ret = avcodec_parameters_from_context(output->codecpar, enc);
    if (ret < 0) {
        err = "cannot copy H.264 parameters: " + AvError(ret);
        return false;
    }
    output->codecpar->codec_tag = 0;
    state.output_stream = output;

    state.sws = sws_getContext(state.decoder->width, state.decoder->height,
                               state.decoder->pix_fmt, enc->width, enc->height,
                               enc->pix_fmt, SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!state.sws) {
        err = "cannot create video scaler";
        return false;
    }

    state.converted = av_frame_alloc();
    if (!state.converted) {
        err = "cannot allocate video frame";
        return false;
    }
    state.converted->format = enc->pix_fmt;
    state.converted->width = enc->width;
    state.converted->height = enc->height;
    ret = av_frame_get_buffer(state.converted, 32);
    if (ret < 0) {
        err = "cannot allocate video frame buffer: " + AvError(ret);
        return false;
    }
    state.audio = false;
    state.frame_duration =
        std::max<int64_t>(1, static_cast<int64_t>(90000.0 / av_q2d(fps) + 0.5));
    state.last_pts = -state.frame_duration;
    state.next_pts = 0;
    return true;
}

bool Transcoder::InitAudio(State& state, std::string& err) {
    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_AAC);
    if (!codec) {
        err = "AAC encoder is unavailable";
        return false;
    }

    const int sample_rate = SampleRateOr(state.decoder, 48000);
    const int input_rate = SampleRateOr(state.decoder, sample_rate);
    AVChannelLayout layout = ChannelLayoutOr(state.decoder->ch_layout, 2);

    state.encoder = avcodec_alloc_context3(codec);
    if (!state.encoder) {
        av_channel_layout_uninit(&layout);
        err = "cannot allocate AAC encoder";
        return false;
    }
    AVCodecContext* enc = state.encoder;
    enc->sample_rate = sample_rate;
    av_channel_layout_copy(&enc->ch_layout, &layout);
    av_channel_layout_uninit(&layout);
    enc->sample_fmt = AV_SAMPLE_FMT_FLTP;
    enc->bit_rate = settings_.audio_bitrate;
    enc->time_base = AVRational{1, sample_rate};
    enc->thread_count = 0;

    int ret = avcodec_open2(enc, codec, nullptr);
    if (ret < 0) {
        err = "cannot open AAC encoder: " + AvError(ret);
        return false;
    }

    AVStream* output = avformat_new_stream(output_, nullptr);
    if (!output) {
        err = "cannot create output audio stream";
        return false;
    }
    output->time_base = enc->time_base;
    ret = avcodec_parameters_from_context(output->codecpar, enc);
    if (ret < 0) {
        err = "cannot copy AAC parameters: " + AvError(ret);
        return false;
    }
    output->codecpar->codec_tag = 0;
    state.output_stream = output;

    AVChannelLayout input_layout = ChannelLayoutOr(state.decoder->ch_layout, 2);
    ret = swr_alloc_set_opts2(&state.swr, &enc->ch_layout, enc->sample_fmt,
                              enc->sample_rate, &input_layout,
                              state.decoder->sample_fmt, input_rate, 0, nullptr);
    av_channel_layout_uninit(&input_layout);
    if (ret < 0 || !state.swr) {
        err = "cannot create audio resampler: " + AvError(ret);
        return false;
    }
    ret = swr_init(state.swr);
    if (ret < 0) {
        err = "cannot initialize audio resampler: " + AvError(ret);
        return false;
    }
    const int fifo_size = enc->frame_size > 0 ? enc->frame_size : 1024;
    state.audio_fifo = av_audio_fifo_alloc(enc->sample_fmt, enc->ch_layout.nb_channels,
                                           fifo_size);
    if (!state.audio_fifo) {
        err = "cannot allocate audio fifo";
        return false;
    }
    state.audio = true;
    return true;
}

bool Transcoder::Process(const AVPacket* packet, const PacketSink& sink, std::string& err) {
    auto it = by_input_.find(packet->stream_index);
    if (it == by_input_.end()) return true;  // stream intentionally dropped
    State& state = *it->second;

    int ret = avcodec_send_packet(state.decoder, packet);
    if (ret == AVERROR(EAGAIN)) {
        if (!DrainDecoder(state, sink, err)) return false;
        ret = avcodec_send_packet(state.decoder, packet);
    }
    if (ret < 0 && ret != AVERROR_EOF) {
        err = "decode failed: " + AvError(ret);
        return false;
    }
    return DrainDecoder(state, sink, err);
}

bool Transcoder::DrainDecoder(State& state, const PacketSink& sink, std::string& err) {
    while (true) {
        int ret = avcodec_receive_frame(state.decoder, state.decoded);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) return true;
        if (ret < 0) {
            err = "decoder receive failed: " + AvError(ret);
            return false;
        }
        if (!EncodeFrame(state, state.decoded, sink, err)) return false;
    }
}

bool Transcoder::EncodeFrame(State& state, AVFrame* frame, const PacketSink& sink,
                             std::string& err) {
    if (!state.audio) {
        int64_t out_pts = state.next_pts;
        if (settings_.force_cfr) {
            // Frame-count CFR keeps the PTS grid uniform, but when encoding or
            // capture lags behind realtime the media clock drifts away from
            // wall time and the CBR stream runs dry (VLC stalls every few
            // seconds). Jump the PTS forward to wall time so the muxer fills
            // the gap with null packets instead of starving the receiver.
            const int64_t now_us = av_gettime_relative();
            if (state.wall_start_us == 0) state.wall_start_us = now_us;
            const int64_t wall_ticks =
                av_rescale(now_us - state.wall_start_us, 90000, 1000000);
            if (wall_ticks > out_pts + 2 * state.frame_duration) {
                out_pts = ((wall_ticks + state.frame_duration - 1) / state.frame_duration) *
                          state.frame_duration;
            }
        } else {
            const int64_t timestamp = frame->best_effort_timestamp != AV_NOPTS_VALUE
                                          ? frame->best_effort_timestamp
                                          : frame->pts;
            if (timestamp != AV_NOPTS_VALUE) {
                out_pts = av_rescale_q(timestamp, state.decoder->pkt_timebase,
                                       state.encoder->time_base);
            }
            if (out_pts <= state.last_pts) {
                out_pts = state.last_pts + state.frame_duration;
            }
        }
        state.last_pts = out_pts;
        state.next_pts = out_pts + state.frame_duration;

        if (av_frame_make_writable(state.converted) < 0) {
            err = "cannot make video frame writable";
            return false;
        }
        sws_scale(state.sws, frame->data, frame->linesize, 0, state.decoder->height,
                  state.converted->data, state.converted->linesize);
        state.converted->pts = out_pts;
        state.converted->duration = state.frame_duration;
        return SendFrame(state, state.converted, sink, err);
    }

    const int max_samples = std::max(1, swr_get_out_samples(state.swr, frame->nb_samples));
    AVFrame* converted = av_frame_alloc();
    if (!converted) {
        err = "cannot allocate audio frame";
        return false;
    }
    converted->format = state.encoder->sample_fmt;
    converted->sample_rate = state.encoder->sample_rate;
    av_channel_layout_copy(&converted->ch_layout, &state.encoder->ch_layout);
    converted->nb_samples = max_samples;
    int ret = av_frame_get_buffer(converted, 0);
    if (ret < 0) {
        av_frame_free(&converted);
        err = "cannot allocate audio frame buffer: " + AvError(ret);
        return false;
    }

    const int samples = swr_convert(state.swr, converted->data, max_samples,
                                    (const uint8_t**)frame->extended_data,
                                    frame->nb_samples);
    if (samples < 0) {
        av_frame_free(&converted);
        err = "audio resample failed: " + AvError(samples);
        return false;
    }
    converted->nb_samples = samples;
    converted->duration = samples;

    if (!state.audio_fifo ||
        av_audio_fifo_write(state.audio_fifo, (void**)converted->extended_data, samples) <
            samples) {
        av_frame_free(&converted);
        err = "cannot buffer audio samples";
        return false;
    }
    av_frame_free(&converted);

    // AAC (and most audio encoders) require exactly frame_size samples per
    // frame. Capture devices often deliver 0.5-1 s chunks, so split them via
    // the FIFO instead of passing one oversized frame to the encoder.
    const int frame_size = std::max(1, state.encoder->frame_size);
    while (av_audio_fifo_size(state.audio_fifo) >= frame_size) {
        AVFrame* output = av_frame_alloc();
        if (!output) {
            err = "cannot allocate audio output frame";
            return false;
        }
        output->format = state.encoder->sample_fmt;
        output->sample_rate = state.encoder->sample_rate;
        av_channel_layout_copy(&output->ch_layout, &state.encoder->ch_layout);
        output->nb_samples = frame_size;
        ret = av_frame_get_buffer(output, 0);
        if (ret < 0) {
            av_frame_free(&output);
            err = "cannot allocate audio output buffer: " + AvError(ret);
            return false;
        }
        const int read =
            av_audio_fifo_read(state.audio_fifo, (void**)output->extended_data, frame_size);
        if (read < frame_size) {
            av_frame_free(&output);
            err = "cannot read audio fifo";
            return false;
        }
        output->pts = state.next_pts;
        output->duration = frame_size;
        state.next_pts += frame_size;
        const bool ok = SendFrame(state, output, sink, err);
        av_frame_free(&output);
        if (!ok) return false;
    }
    return true;
}

bool Transcoder::SendFrame(State& state, AVFrame* frame, const PacketSink& sink,
                           std::string& err) {
    int ret = avcodec_send_frame(state.encoder, frame);
    if (ret == AVERROR(EAGAIN)) {
        if (!DrainEncoder(state, sink, err)) return false;
        ret = avcodec_send_frame(state.encoder, frame);
    }
    if (ret < 0 && ret != AVERROR_EOF) {
        err = "encode failed: " + AvError(ret);
        return false;
    }
    return DrainEncoder(state, sink, err);
}

bool Transcoder::DrainEncoder(State& state, const PacketSink& sink, std::string& err) {
    while (true) {
        int ret = avcodec_receive_packet(state.encoder, state.packet);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) return true;
        if (ret < 0) {
            err = "encoder receive failed: " + AvError(ret);
            return false;
        }
        state.packet->stream_index = state.output_index;
        av_packet_rescale_ts(state.packet, state.encoder->time_base,
                             state.output_stream->time_base);
        if (!sink(state.output_index, state.packet)) {
            av_packet_unref(state.packet);
            err = "muxer write failed";
            return false;
        }
        av_packet_unref(state.packet);
    }
}

bool Transcoder::Flush(const PacketSink& sink, std::string& err) {
    for (State* state : states_) {
        int ret = avcodec_send_packet(state->decoder, nullptr);
        if (ret < 0 && ret != AVERROR_EOF && ret != AVERROR(EAGAIN)) {
            err = "decoder flush failed: " + AvError(ret);
            return false;
        }
        if (!DrainDecoder(*state, sink, err)) return false;

        ret = avcodec_send_frame(state->encoder, nullptr);
        if (ret < 0 && ret != AVERROR_EOF && ret != AVERROR(EAGAIN)) {
            err = "encoder flush failed: " + AvError(ret);
            return false;
        }
        if (!DrainEncoder(*state, sink, err)) return false;
    }
    return true;
}

void Transcoder::Close() {
    for (State* state : states_) {
        if (state->decoder) avcodec_free_context(&state->decoder);
        if (state->encoder) avcodec_free_context(&state->encoder);
        if (state->sws) sws_freeContext(state->sws);
        if (state->swr) swr_free(&state->swr);
        if (state->audio_fifo) av_audio_fifo_free(state->audio_fifo);
        if (state->decoded) av_frame_free(&state->decoded);
        if (state->converted) av_frame_free(&state->converted);
        if (state->packet) av_packet_free(&state->packet);
        delete state;
    }
    states_.clear();
    by_input_.clear();
    output_ = nullptr;
    selected_video_encoder_.clear();
}

}  // namespace mcast
