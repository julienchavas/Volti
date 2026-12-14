#pragma once

#include <cstdint>

namespace a2dp_dsp {

/// AVRCP passthrough commands sent to the phone (AVRC Controller role).
enum class MediaCommand : uint8_t {
    Play = 0,
    Pause,
    Toggle,
    Next,
    Previous,
    Stop,
};

/// Playback status as reported by AVRCP (values match esp_avrc_playback_stat_t).
enum class MediaPlayStatus : uint8_t {
    Stopped = 0,
    Playing = 1,
    Paused  = 2,
    FwdSeek = 3,
    RevSeek = 4,
    Unknown = 0xFF,
};

constexpr unsigned kMediaTitleMax  = 96;
constexpr unsigned kMediaArtistMax = 64;
constexpr unsigned kMediaAlbumMax  = 48;

/// Snapshot of the current track metadata (UTF-8, NUL-terminated, truncated on
/// a code-point boundary).
struct MediaInfo {
    bool avrc_connected = false;
    MediaPlayStatus status = MediaPlayStatus::Unknown;
    char title[kMediaTitleMax + 1] = {};
    char artist[kMediaArtistMax + 1] = {};
    char album[kMediaAlbumMax + 1] = {};
    uint32_t duration_ms = 0;   // 0 = unknown
    uint32_t position_ms = 0;   // last position reported by the phone
    uint8_t volume_pct = 0;     // AVRCP absolute volume (phone volume), 0..100
    bool aac = false;           // A2DP stream negotiated in AAC (else SBC)
};

} // namespace a2dp_dsp
