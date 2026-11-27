#include "task/task.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <random>
#include <set>

#include "common/config.h"
#include "net/platform.h"

namespace mcast {
namespace fs = std::filesystem;
namespace {

std::string Trim(std::string text) {
    auto not_space = [](unsigned char c) { return std::isspace(c) == 0; };
    text.erase(text.begin(), std::find_if(text.begin(), text.end(), not_space));
    text.erase(std::find_if(text.rbegin(), text.rend(), not_space).base(), text.end());
    return text;
}

std::string ToLower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool IsMulticastAddress(const std::string& group) {
    size_t pos = group.find('.');
    if (pos == std::string::npos) return false;
    try {
        const int first = std::stoi(group.substr(0, pos));
        return first >= 224 && first <= 239;
    } catch (...) {
        return false;
    }
}

std::string DefaultName(const std::string& input) {
    if (IsNetworkUrl(input)) {
        const size_t slash = input.find_last_of('/');
        if (slash != std::string::npos && slash + 1 < input.size()) {
            return input.substr(slash + 1);
        }
        return input;
    }
    const std::string name = fs::path(input).filename().string();
    return name.empty() ? "task" : name;
}

bool ValidIpv4(const std::string& address) {
    in_addr addr{};
    return inet_pton(AF_INET, address.c_str(), &addr) == 1;
}

}  // namespace

std::string NewTaskId() {
    std::random_device device;
    std::uniform_int_distribution<unsigned int> dist(0, 255);
    static const char* hex = "0123456789abcdef";
    std::string id;
    id.reserve(8);
    for (int i = 0; i < 4; ++i) {
        const unsigned int value = dist(device);
        id.push_back(hex[value >> 4]);
        id.push_back(hex[value & 0x0F]);
    }
    return id;
}

bool ValidateTaskSpec(TaskSpec& spec, std::string& err) {
    spec.name = Trim(spec.name);
    spec.source_type = ToLower(Trim(spec.source_type));
    if (spec.source_type.empty()) {
        spec.source_type = IsNetworkUrl(spec.input) ? "url" : "file";
    }
    if (spec.source_type != "file" && spec.source_type != "url" &&
        spec.source_type != "screen" && spec.source_type != "capture") {
        err = "source type must be 'file', 'url', 'screen' or 'capture'";
        return false;
    }
    if (spec.source_type == "screen") {
        spec.input = "desktop";
        spec.loop = false;
        spec.realtime = true;
        spec.speed = 1.0;
    } else if (spec.source_type == "capture") {
        spec.input = "dshow";
        spec.loop = false;
        spec.realtime = true;
        spec.speed = 1.0;
    }
    if (spec.name.empty()) {
        if (spec.source_type == "screen") {
            spec.name = "屏幕捕获";
        } else if (spec.source_type == "capture") {
            spec.name = "采集卡";
        } else {
            spec.name = DefaultName(spec.input);
        }
    }
    if (spec.name.size() > 200) {
        err = "name is too long";
        return false;
    }
    if (!spec.id.empty()) {
        if (spec.id.size() > 64) {
            err = "id is too long";
            return false;
        }
        for (unsigned char c : spec.id) {
            if (!std::isalnum(c) && c != '_' && c != '-') {
                err = "id may only contain letters, digits, '_' and '-'";
                return false;
            }
        }
    }
    if (spec.source_type == "screen") {
        if (spec.screen_fps < 1 || spec.screen_fps > 120) {
            err = "screen fps must be 1-120";
            return false;
        }
        if (spec.screen_x < 0 || spec.screen_y < 0 ||
            spec.screen_width < 0 || spec.screen_height < 0 ||
            spec.screen_width > 16384 || spec.screen_height > 16384) {
            err = "invalid screen region";
            return false;
        }
        if ((spec.screen_width == 0) != (spec.screen_height == 0)) {
            err = "screen width and height must both be zero or both positive";
            return false;
        }
    } else if (spec.source_type == "capture") {
        spec.capture_video = Trim(spec.capture_video);
        spec.capture_audio = Trim(spec.capture_audio);
        if (spec.capture_video.empty() && spec.capture_audio.empty()) {
            err = "capture video or audio device is required";
            return false;
        }
        if (spec.capture_fps < 1 || spec.capture_fps > 120) {
            err = "capture fps must be 1-120";
            return false;
        }
        if (spec.capture_width < 0 || spec.capture_height < 0 ||
            spec.capture_width > 16384 || spec.capture_height > 16384 ||
            (spec.capture_width == 0) != (spec.capture_height == 0)) {
            err = "invalid capture resolution";
            return false;
        }
        if (spec.capture_rtbufsize_mb < 8 || spec.capture_rtbufsize_mb > 1024) {
            err = "capture rtbufsize must be 8-1024 MB";
            return false;
        }
    } else {
        if (spec.input.empty()) {
            err = "input is required";
            return false;
        }
        if (spec.input.size() > 4096) {
            err = "input is too long";
            return false;
        }
        if (spec.input.find("://") != std::string::npos) {
            if (!IsNetworkUrl(spec.input)) {
                err = "unsupported input URL scheme";
                return false;
            }
        } else {
            spec.input = NormalizePath(spec.input);
        }
        if (spec.source_type == "url" && !IsNetworkUrl(spec.input)) {
            err = "url source requires a network URL";
            return false;
        }
        if (spec.source_type == "file" && IsNetworkUrl(spec.input)) {
            err = "file source requires a local path";
            return false;
        }
    }
    if (spec.group.empty()) {
        err = "group is required";
        return false;
    }
    if (!ValidIpv4(spec.group)) {
        err = "group must be a valid IPv4 address";
        return false;
    }
    if (spec.port == 0) {
        err = "port must be 1-65535";
        return false;
    }
    if (spec.extra_outputs.size() > 4) {
        err = "at most 4 extra destinations are allowed";
        return false;
    }
    std::set<std::string> destinations;
    destinations.insert(spec.group + ":" + std::to_string(spec.port));
    for (const ExtraOutput& extra : spec.extra_outputs) {
        if (!ValidIpv4(extra.group)) {
            err = "extra destination must be a valid IPv4 address: " + extra.group;
            return false;
        }
        if (extra.port == 0) {
            err = "extra destination port must be 1-65535";
            return false;
        }
        const std::string key = extra.group + ":" + std::to_string(extra.port);
        if (!destinations.insert(key).second) {
            err = "duplicate destination: " + key;
            return false;
        }
    }
    if (spec.ttl < 1 || spec.ttl > 255) {
        err = "ttl must be 1-255";
        return false;
    }
    if (spec.dscp < 0 || spec.dscp > 63) {
        err = "dscp must be 0-63";
        return false;
    }
    if (spec.pkt_size < 188 || spec.pkt_size > 65507 || spec.pkt_size % 188 != 0) {
        err = "pkt_size must be a multiple of 188 within [188, 65507]";
        return false;
    }
    if (spec.muxrate < 0) {
        err = "muxrate must be >= 0";
        return false;
    }
    if (!(spec.speed > 0.0) || spec.speed > 100.0) {
        err = "speed must be in (0, 100]";
        return false;
    }
    if (spec.buffer_bytes < 64 * 1024) spec.buffer_bytes = 64 * 1024;
    if (spec.buffer_bytes > 256ull * 1024 * 1024) spec.buffer_bytes = 256ull * 1024 * 1024;
    if (spec.max_restarts < 0) spec.max_restarts = 0;
    if (spec.max_restarts > 1000) spec.max_restarts = 1000;
    if (spec.backoff_ms < 100) spec.backoff_ms = 100;
    if (spec.backoff_ms > 60000) spec.backoff_ms = 60000;

    std::transform(spec.encode_mode.begin(), spec.encode_mode.end(),
                   spec.encode_mode.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (spec.encode_mode.empty()) spec.encode_mode = "copy";
    if (spec.encode_mode != "copy" && spec.encode_mode != "transcode") {
        err = "encode mode must be 'copy' or 'transcode'";
        return false;
    }
    if (spec.source_type == "screen" || spec.source_type == "capture") {
        spec.encode_mode = "transcode";
    }
    if (spec.video_bitrate < 100000 || spec.video_bitrate > 200000000) {
        err = "video bitrate must be 100000-200000000";
        return false;
    }
    if (spec.video_width < 0 || spec.video_height < 0 ||
        spec.video_width > 8192 || spec.video_height > 8192 ||
        (spec.video_width == 0) != (spec.video_height == 0) ||
        (spec.video_width > 0 && (spec.video_width < 16 || spec.video_height < 16))) {
        err = "video width/height must both be zero or both 16-8192";
        return false;
    }
    spec.rate_control = ToLower(Trim(spec.rate_control));
    if (spec.rate_control.empty()) spec.rate_control = "cbr";
    if (spec.rate_control != "cbr" && spec.rate_control != "vbr") {
        err = "rate control must be 'cbr' or 'vbr'";
        return false;
    }
    if (spec.quality < 1 || spec.quality > 51) {
        err = "quality must be 1-51";
        return false;
    }
    if (spec.audio_bitrate < 32000 || spec.audio_bitrate > 512000) {
        err = "audio bitrate must be 32000-512000";
        return false;
    }
    std::transform(spec.preset.begin(), spec.preset.end(), spec.preset.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (spec.preset.empty()) spec.preset = "veryfast";
    static const std::set<std::string> kPresets = {
        "ultrafast", "superfast", "veryfast", "faster",
        "fast",      "medium",    "slow",     "slower",
    };
    if (kPresets.count(spec.preset) == 0) {
        err = "unsupported x264 preset: " + spec.preset;
        return false;
    }
    if (spec.gop < 0 || spec.gop > 600) {
        err = "gop must be 0-600";
        return false;
    }
    spec.video_encoder = ToLower(Trim(spec.video_encoder));
    if (spec.video_encoder.empty()) spec.video_encoder = "auto";
    static const std::set<std::string> kEncoders = {
        "auto", "cpu", "libx264", "nvidia", "nvenc", "intel", "qsv", "amd", "amf",
    };
    if (kEncoders.count(spec.video_encoder) == 0) {
        err = "unsupported video encoder: " + spec.video_encoder;
        return false;
    }
    return true;
}

std::string TaskProtocol(const std::string& group) {
    return IsMulticastAddress(group) ? "udp-multicast" : "udp-unicast";
}

nlohmann::json TaskSpecToJson(const TaskSpec& spec) {
    nlohmann::json json;
    json["id"] = spec.id;
    json["name"] = spec.name;
    std::string source_type = spec.source_type;
    if (source_type.empty()) {
        source_type = IsNetworkUrl(spec.input) ? "url" : "file";
    }
    json["source"] = {
        {"type", source_type},
        {"uri", source_type == "screen" ? "desktop"
                 : (source_type == "capture" ? "dshow" : spec.input)},
        {"loop", source_type == "screen" || source_type == "capture" ? false : spec.loop},
    };
    if (source_type == "screen") {
        json["source"]["screen"] = {
            {"fps", spec.screen_fps},
            {"x", spec.screen_x},
            {"y", spec.screen_y},
            {"width", spec.screen_width},
            {"height", spec.screen_height},
            {"draw_mouse", spec.screen_draw_mouse},
        };
    } else if (source_type == "capture") {
        json["source"]["capture"] = {
            {"video", spec.capture_video},
            {"audio", spec.capture_audio},
            {"fps", spec.capture_fps},
            {"width", spec.capture_width},
            {"height", spec.capture_height},
            {"rtbufsize_mb", spec.capture_rtbufsize_mb},
        };
    }
    json["output"] = {
        {"protocol", TaskProtocol(spec.group)},
        {"group", spec.group},
        {"port", spec.port},
        {"nic", spec.nic},
        {"ttl", spec.ttl},
        {"dscp", spec.dscp},
        {"loopback", spec.loopback},
        {"pkt_size", spec.pkt_size},
    };
    json["output"]["extra"] = nlohmann::json::array();
    for (const ExtraOutput& extra : spec.extra_outputs) {
        json["output"]["extra"].push_back({{"group", extra.group}, {"port", extra.port}});
    }
    json["record"] = spec.record;
    json["mux"] = {
        {"format", "mpegts"},
        {"muxrate", spec.muxrate},
        {"cbr", true},
    };
    json["encode"] = {
        {"mode", spec.encode_mode},
        {"video_bitrate", spec.video_bitrate},
        {"audio_bitrate", spec.audio_bitrate},
        {"width", spec.video_width},
        {"height", spec.video_height},
        {"rate_control", spec.rate_control},
        {"quality", spec.quality},
        {"preset", spec.preset},
        {"gop", spec.gop},
        {"video_encoder", spec.video_encoder},
    };
    json["restart"] = {
        {"auto", spec.auto_restart},
        {"max_retries", spec.max_restarts},
        {"backoff_ms", spec.backoff_ms},
    };
    json["realtime"] = spec.realtime;
    json["speed"] = spec.speed;
    json["buffer_kb"] = static_cast<int64_t>(spec.buffer_bytes / 1024);
    return json;
}

bool TaskSpecFromJson(const nlohmann::json& json, TaskSpec& spec, std::string& err) {
    spec = TaskSpec{};
    try {
        if (!json.is_object()) {
            err = "task must be a JSON object";
            return false;
        }

        spec.id = json.value("id", std::string{});
        spec.name = json.value("name", std::string{});

        int raw_port = 5000;
        if (json.contains("source") && json["source"].is_object()) {
            const auto& source = json["source"];
            spec.source_type = source.value("type", std::string{});
            spec.input = source.value("uri", std::string{});
            spec.loop = source.value("loop", false);
            if (source.contains("screen") && source["screen"].is_object()) {
                const auto& screen = source["screen"];
                spec.screen_fps = screen.value("fps", 30);
                spec.screen_x = screen.value("x", 0);
                spec.screen_y = screen.value("y", 0);
                spec.screen_width = screen.value("width", 0);
                spec.screen_height = screen.value("height", 0);
                spec.screen_draw_mouse = screen.value("draw_mouse", true);
            }
            if (source.contains("capture") && source["capture"].is_object()) {
                const auto& capture = source["capture"];
                spec.capture_video = capture.value("video", std::string{});
                spec.capture_audio = capture.value("audio", std::string{});
                spec.capture_fps = capture.value("fps", 30);
                spec.capture_width = capture.value("width", 0);
                spec.capture_height = capture.value("height", 0);
                spec.capture_rtbufsize_mb = capture.value("rtbufsize_mb", 32);
            }
        } else {
            spec.input = json.value("input", std::string{});
            spec.loop = json.value("loop", false);
        }

        if (json.contains("output") && json["output"].is_object()) {
            const auto& output = json["output"];
            spec.group = output.value("group", std::string{});
            raw_port = output.value("port", 5000);
            spec.nic = output.value("nic", std::string{});
            spec.ttl = output.value("ttl", 16);
            spec.dscp = output.value("dscp", 0);
            spec.loopback = output.value("loopback", false);
            spec.pkt_size = output.value("pkt_size", 1316);
            if (output.contains("extra") && output["extra"].is_array()) {
                for (const auto& value : output["extra"]) {
                    if (!value.is_object()) {
                        err = "extra destination must be an object";
                        return false;
                    }
                    ExtraOutput extra;
                    extra.group = value.value("group", std::string{});
                    const int extra_port = value.value("port", 0);
                    if (extra_port < 1 || extra_port > 65535) {
                        err = "extra destination port must be 1-65535";
                        return false;
                    }
                    extra.port = static_cast<uint16_t>(extra_port);
                    spec.extra_outputs.push_back(std::move(extra));
                }
            }
        } else {
            spec.group = json.value("group", std::string{});
            raw_port = json.value("port", 5000);
            spec.nic = json.value("nic", std::string{});
            spec.ttl = json.value("ttl", 16);
            spec.dscp = json.value("dscp", 0);
            spec.loopback = json.value("loopback", false);
            spec.pkt_size = json.value("pkt_size", 1316);
        }
        spec.record = json.value("record", false);
        if (raw_port < 1 || raw_port > 65535) {
            err = "port must be 1-65535";
            return false;
        }
        spec.port = static_cast<uint16_t>(raw_port);

        if (json.contains("mux") && json["mux"].is_object()) {
            spec.muxrate = json["mux"].value("muxrate", 0);
        } else {
            spec.muxrate = json.value("muxrate", 0);
        }

        if (json.contains("encode") && json["encode"].is_object()) {
            const auto& encode = json["encode"];
            spec.encode_mode = encode.value("mode", "copy");
            spec.video_bitrate = encode.value("video_bitrate", 4000000);
            spec.audio_bitrate = encode.value("audio_bitrate", 128000);
            spec.video_width = encode.value("width", 0);
            spec.video_height = encode.value("height", 0);
            spec.rate_control = encode.value("rate_control", "cbr");
            spec.quality = encode.value("quality", 23);
            spec.preset = encode.value("preset", "veryfast");
            spec.gop = encode.value("gop", 0);
            spec.video_encoder = encode.value("video_encoder", "auto");
        }

        if (json.contains("restart") && json["restart"].is_object()) {
            const auto& restart = json["restart"];
            spec.auto_restart = restart.value("auto", true);
            spec.max_restarts = restart.value("max_retries", 10);
            spec.backoff_ms = restart.value("backoff_ms", 1000);
        }

        spec.realtime = json.value("realtime", true);
        spec.speed = json.value("speed", 1.0);
        const int64_t buffer_kb = json.value("buffer_kb", 4096);
        if (buffer_kb > 0) {
            spec.buffer_bytes = static_cast<size_t>(buffer_kb) * 1024;
        }
    } catch (const std::exception& e) {
        err = std::string("invalid task JSON: ") + e.what();
        return false;
    }

    return ValidateTaskSpec(spec, err);
}

}  // namespace mcast
