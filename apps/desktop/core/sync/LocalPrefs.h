#pragma once

#include <QByteArray>
#include <QObject>
#include <QSettings>
#include <QSize>

namespace halo::core {

enum class ThemeChoice { System, Light, Dark };

/// Device-local preferences: the ones that describe this machine rather than
/// the account, so they deliberately do not go through the synced settings.
///
///   theme                  which palette this install paints in
///   hardwareDecoding       mpv `hwdec`; depends on the GPU in this machine
///   decoderMemory          the codecs this machine's hardware decoders failed
///                          on, as the player keeps them (opaque here)
///   resumePlayback         whether a video opens at its saved position
///   subtitleTrackStyling   mpv `sub-ass-override`; a rendering choice only
///                          this client makes
///   measuredLineMbps       the fastest sustained download this machine has
///                          seen, in megabits (0 = never measured)
///   discordPresence        whether this machine's Discord shows what plays
///   qualityBadge           whether the player shows the picture's quality
///                          (4K DV) in its corner
///   fillPicture            the player crops to fill the window (`panscan`)
///   windowSize             the window's size after the person last resized
///                          it (empty until they do); this screen's choice
///   seekStepSeconds        how far the player's arrow keys skip; a keyboard
///                          habit of this machine
///   interfaceScale         the whole interface's size, in percent of the
///                          display's scale; applied at start-up (Linux)
///
/// One object read and written by the settings page and the player alike, so
/// they never disagree about what is selected. A value that is missing or
/// unusable in the store reads as its default. GUI thread only.
class LocalPrefs : public QObject {
    Q_OBJECT

public:
    /// Largest accepted line reading, in megabits per second.
    static constexpr double kMaxLineMbps = 100'000.0;

    /// `settings` outlives this object.
    explicit LocalPrefs(QSettings& settings, QObject* parent = nullptr);

    [[nodiscard]] ThemeChoice theme() const noexcept { return theme_; }
    [[nodiscard]] bool hardwareDecoding() const noexcept { return hardwareDecoding_; }
    [[nodiscard]] QByteArray decoderMemory() const { return decoderMemory_; }
    [[nodiscard]] bool resumePlayback() const noexcept { return resumePlayback_; }
    [[nodiscard]] bool subtitleTrackStyling() const noexcept { return subtitleTrackStyling_; }
    [[nodiscard]] double measuredLineMbps() const noexcept { return measuredLineMbps_; }
    [[nodiscard]] bool discordPresence() const noexcept { return discordPresence_; }
    [[nodiscard]] bool qualityBadge() const noexcept { return qualityBadge_; }
    [[nodiscard]] bool fillPicture() const noexcept { return fillPicture_; }
    /// Empty until the person resizes the window.
    [[nodiscard]] QSize windowSize() const noexcept { return windowSize_; }
    [[nodiscard]] int seekStepSeconds() const noexcept { return seekStepSeconds_; }
    [[nodiscard]] int interfaceScale() const noexcept { return interfaceScale_; }

    void setTheme(ThemeChoice theme);
    void setHardwareDecoding(bool value);
    /// Written to disk before it returns: the player marks a hardware decoder
    /// it is about to start, in case the decoder takes the process down.
    void setDecoderMemory(const QByteArray& value);
    void setResumePlayback(bool value);
    void setSubtitleTrackStyling(bool value);
    /// Clamped to 0 .. `kMaxLineMbps`; anything that is not a finite
    /// positive number is "never measured".
    void setMeasuredLineMbps(double value);
    void setDiscordPresence(bool value);
    void setQualityBadge(bool value);
    void setFillPicture(bool value);
    /// A size outside `kMinWindowSide` .. `kMaxWindowSide` on either side is
    /// stored as empty.
    void setWindowSize(QSize value);
    /// One of `kSeekSteps`; anything else is the default, 10.
    void setSeekStepSeconds(int value);
    /// One of `kInterfaceScales`; anything else is the default, 100.
    void setInterfaceScale(int percent);

    static constexpr int kSeekSteps[] = {5, 10, 15, 30};
    static constexpr int kDefaultSeekStep = 10;

    static constexpr int kInterfaceScales[] = {100, 110, 125, 150, 175, 200};
    static constexpr int kDefaultInterfaceScale = 100;

    static constexpr int kMinWindowSide = 320;
    static constexpr int kMaxWindowSide = 8192;

signals:
    /// Any preference changed; `key` names it as stored.
    void changed(const QString& key);

private:
    template <typename T>
    void assign(T& field, T value, const char* key);

    QSettings& settings_;
    ThemeChoice theme_ = ThemeChoice::Dark;
    bool hardwareDecoding_ = true;
    QByteArray decoderMemory_;
    bool resumePlayback_ = true;
    bool subtitleTrackStyling_ = true;
    double measuredLineMbps_ = 0.0;
    bool discordPresence_ = true;
    bool qualityBadge_ = true;
    bool fillPicture_ = false;
    QSize windowSize_;
    int seekStepSeconds_ = kDefaultSeekStep;
    int interfaceScale_ = kDefaultInterfaceScale;
};

}  // namespace halo::core
