#pragma once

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
///   resumePlayback         whether a stream opens at its saved position
///   subtitleTrackStyling   mpv `sub-ass-override`; a rendering choice only
///                          this client makes
///   measuredLineMbps       the fastest sustained download this machine has
///                          seen, in megabits (0 = never measured)
///   discordPresence        whether this machine's Discord shows what plays
///   fillPicture            the player crops to fill the window (`panscan`)
///   navPaneOpen            the left pane is expanded
///   windowSize             the window's size after the person last resized
///                          it (empty until they do); this screen's choice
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
    [[nodiscard]] bool resumePlayback() const noexcept { return resumePlayback_; }
    [[nodiscard]] bool subtitleTrackStyling() const noexcept { return subtitleTrackStyling_; }
    [[nodiscard]] double measuredLineMbps() const noexcept { return measuredLineMbps_; }
    [[nodiscard]] bool discordPresence() const noexcept { return discordPresence_; }
    [[nodiscard]] bool fillPicture() const noexcept { return fillPicture_; }
    [[nodiscard]] bool navPaneOpen() const noexcept { return navPaneOpen_; }
    /// Empty until the person resizes the window.
    [[nodiscard]] QSize windowSize() const noexcept { return windowSize_; }

    void setTheme(ThemeChoice theme);
    void setHardwareDecoding(bool value);
    void setResumePlayback(bool value);
    void setSubtitleTrackStyling(bool value);
    /// Clamped to 0 .. `kMaxLineMbps`; anything that is not a finite
    /// positive number is "never measured".
    void setMeasuredLineMbps(double value);
    void setDiscordPresence(bool value);
    void setFillPicture(bool value);
    void setNavPaneOpen(bool value);
    /// A size outside `kMinWindowSide` .. `kMaxWindowSide` on either side is
    /// stored as empty.
    void setWindowSize(QSize value);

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
    bool resumePlayback_ = true;
    bool subtitleTrackStyling_ = true;
    double measuredLineMbps_ = 0.0;
    bool discordPresence_ = true;
    bool fillPicture_ = false;
    bool navPaneOpen_ = false;
    QSize windowSize_;
};

}  // namespace halo::core
