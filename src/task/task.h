#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace mcast {

struct ExtraOutput {
    std::string group;
    uint16_t port = 5000;
};

struct TaskSpec {
    std::string id;
    std::string name;
    std::string input;
    std::string source_type;  // file / url / screen (empty = infer)
    bool loop = false;

    // screen capture (Windows gdigrab); full desktop when width/height are 0
    int screen_fps = 30;
    int screen_x = 0;
    int screen_y = 0;
    int screen_width = 0;
    int screen_height = 0;
    bool screen_draw_mouse = true;

    // DirectShow capture card / webcam
    std::string capture_video;
    std::string capture_audio;
    int capture_fps = 30;
    int capture_width = 0;
    int capture_height = 0;
    int capture_rtbufsize_mb = 32;

    std::string group;
    uint16_t port = 5000;
    std::vector<ExtraOutput> extra_outputs;
    bool record = false;

    // encode.mode = "copy" or "transcode" (H.264 + AAC)
    std::string encode_mode = "copy";
    int video_bitrate = 4000000;
    int audio_bitrate = 128000;
    int video_width = 0;   // 0 = keep source size
    int video_height = 0;
    std::string rate_control = "cbr";  // cbr / vbr
    int quality = 23;                  // CRF/QVBR quality when vbr
    std::string preset = "veryfast";
    int gop = 0;
    std::string video_encoder = "auto";
    std::string nic;
    int ttl = 16;
    int dscp = 0;
    bool loopback = false;
    int pkt_size = 1316;

    int64_t muxrate = 0;
    bool realtime = true;
    double speed = 1.0;
    size_t buffer_bytes = 4 * 1024 * 1024;

    bool auto_restart = true;
    int max_restarts = 10;
    int backoff_ms = 1000;
};

std::string NewTaskId();

// Fills defaults (name, clamp values) and validates required fields.
bool ValidateTaskSpec(TaskSpec& spec, std::string& err);

// Design-style nested JSON:
// { id, name, source{type,uri,loop}, output{protocol,group,port,nic,ttl,
//   dscp,loopback,pkt_size}, mux{format,muxrate,cbr}, encode{mode},
//   restart{auto,max_retries,backoff_ms}, realtime, speed, buffer_kb }
nlohmann::json TaskSpecToJson(const TaskSpec& spec);
bool TaskSpecFromJson(const nlohmann::json& json, TaskSpec& spec, std::string& err);

std::string TaskProtocol(const std::string& group);

}  // namespace mcast
