#pragma once

namespace halo::mpv {

/// How far before its stated length a file may stop and still count as
/// played out: containers often state a little more than the streams hold,
/// and by more in a long file. The larger of a flat margin and a share of
/// the length: 10 s for an episode, about 2 minutes for a two-hour film.
inline constexpr double kEndToleranceSeconds = 10.0;
inline constexpr double kEndToleranceShare = 0.02;

/// Whether mpv's end of file (`eof-reached`, under `keep-open`) is the end of
/// the video. A stream whose connection dies mid-file ends the same way, at
/// whatever position it reached; that is not the end, so it must not mark
/// the video watched or start the next one. A file of unknown length can
/// only end by playing out.
[[nodiscard]] constexpr bool playedToTheEnd(double positionSeconds, double durationSeconds) {
    const double share = durationSeconds * kEndToleranceShare;
    const double tolerance = share > kEndToleranceSeconds ? share : kEndToleranceSeconds;
    return durationSeconds <= 0.0 || positionSeconds >= durationSeconds - tolerance;
}

/// How far playback must move on from a resume point before that point
/// counts as inside the file.
inline constexpr double kResumeConfirmSeconds = 2.0;

/// Whether playback has moved on from the resume point `targetSeconds`.
[[nodiscard]] constexpr bool resumeConfirmed(double positionSeconds, double targetSeconds) {
    return positionSeconds >= targetSeconds + kResumeConfirmSeconds;
}

/// What mpv's end of file means.
enum class FileEnd {
    /// The video played out.
    PlayedOut,
    /// The source stopped sending before the end.
    StoppedShort,
    /// A resume point saved from another copy of the video lies past this
    /// one's end (or its length was not known when it was sought): the video
    /// was not watched, it starts from the beginning.
    PastTheEnd,
};

/// `resumeUnconfirmed`: a resume seek was made and playback has not moved on
/// from its point (see `resumeConfirmed`).
[[nodiscard]] constexpr FileEnd fileEnd(double positionSeconds, double durationSeconds,
                                        bool resumeUnconfirmed) {
    if (!playedToTheEnd(positionSeconds, durationSeconds)) {
        return FileEnd::StoppedShort;
    }
    return resumeUnconfirmed ? FileEnd::PastTheEnd : FileEnd::PlayedOut;
}

}  // namespace halo::mpv
