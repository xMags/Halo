#include "sync/LocalPrefs.h"

#include <QDebug>
#include <QString>
#include <QStringList>

#include <cmath>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr auto kGroup = "prefs";

QString themeName(ThemeChoice theme) {
    switch (theme) {
    case ThemeChoice::System:
        return u"system"_s;
    case ThemeChoice::Light:
        return u"light"_s;
    case ThemeChoice::Dark:
        break;
    }
    return u"dark"_s;
}

ThemeChoice themeFrom(const QString& name) {
    if (name == u"system"_s) {
        return ThemeChoice::System;
    }
    if (name == u"light"_s) {
        return ThemeChoice::Light;
    }
    return ThemeChoice::Dark;
}

double finiteLine(double value) {
    if (!std::isfinite(value) || value <= 0.0) {
        return 0.0;
    }
    return std::min(value, LocalPrefs::kMaxLineMbps);
}

/// `size` when both sides are in range, else empty.
QSize usableWindowSize(QSize size) {
    const auto inRange = [](int side) {
        return side >= LocalPrefs::kMinWindowSide && side <= LocalPrefs::kMaxWindowSide;
    };
    return inRange(size.width()) && inRange(size.height()) ? size : QSize();
}

/// `seconds` when it is one of the steps offered, else the default.
int usableSeekStep(int seconds) {
    for (const int step : LocalPrefs::kSeekSteps) {
        if (step == seconds) {
            return seconds;
        }
    }
    return LocalPrefs::kDefaultSeekStep;
}

/// `percent` when it is one of the sizes offered, else the default.
int usableInterfaceScale(int percent) {
    for (const int scale : LocalPrefs::kInterfaceScales) {
        if (scale == percent) {
            return percent;
        }
    }
    return LocalPrefs::kDefaultInterfaceScale;
}

/// "WxH", as the store keeps it.
QSize windowSizeFrom(const QString& text) {
    const QStringList parts = text.split(u'x');
    if (parts.size() != 2) {
        return {};
    }
    bool widthOk = false;
    bool heightOk = false;
    const int width = parts[0].toInt(&widthOk);
    const int height = parts[1].toInt(&heightOk);
    return widthOk && heightOk ? usableWindowSize({width, height}) : QSize();
}

}  // namespace

LocalPrefs::LocalPrefs(QSettings& settings, QObject* parent)
    : QObject(parent), settings_(settings) {
    settings_.beginGroup(QString::fromLatin1(kGroup));
    const auto flag = [this](const QString& key, bool fallback) {
        // A store written as text (an .ini file) holds "true" or "false".
        const QVariant value = settings_.value(key);
        if (value.typeId() == QMetaType::Bool) {
            return value.toBool();
        }
        const QString text = value.toString();
        if (text == u"true"_s) {
            return true;
        }
        return text == u"false"_s ? false : fallback;
    };
    theme_ = themeFrom(settings_.value(u"theme"_s).toString());
    hardwareDecoding_ = flag(u"hardwareDecoding"_s, true);
    // Kept as text, which an .ini store holds as it is.
    decoderMemory_ = settings_.value(u"decoderMemory"_s).toString().toUtf8();
    resumePlayback_ = flag(u"resumePlayback"_s, true);
    subtitleTrackStyling_ = flag(u"subtitleTrackStyling"_s, true);
    bool ok = false;
    const double line = settings_.value(u"measuredLineMbps"_s).toDouble(&ok);
    measuredLineMbps_ = ok ? finiteLine(line) : 0.0;
    discordPresence_ = flag(u"discordPresence"_s, true);
    qualityBadge_ = flag(u"qualityBadge"_s, true);
    fillPicture_ = flag(u"fillPicture"_s, false);
    windowSize_ = windowSizeFrom(settings_.value(u"windowSize"_s).toString());
    seekStepSeconds_ = usableSeekStep(settings_.value(u"seekStepSeconds"_s).toInt());
    interfaceScale_ = usableInterfaceScale(settings_.value(u"interfaceScale"_s).toInt());
    settings_.endGroup();
}

template <typename T>
void LocalPrefs::assign(T& field, T value, const char* key) {
    if (field == value) {
        return;
    }
    field = value;
    const QString name = QString::fromLatin1(key);
    settings_.beginGroup(QString::fromLatin1(kGroup));
    if constexpr (std::is_same_v<T, ThemeChoice>) {
        settings_.setValue(name, themeName(value));
    } else if constexpr (std::is_same_v<T, QSize>) {
        if (value.isEmpty()) {
            settings_.remove(name);
        } else {
            settings_.setValue(name, u"%1x%2"_s.arg(value.width()).arg(value.height()));
        }
    } else {
        settings_.setValue(name, value);
    }
    settings_.endGroup();
    emit changed(name);
}

void LocalPrefs::setTheme(ThemeChoice theme) {
    assign(theme_, theme, "theme");
}
void LocalPrefs::setHardwareDecoding(bool value) {
    assign(hardwareDecoding_, value, "hardwareDecoding");
}
void LocalPrefs::setDecoderMemory(const QByteArray& value) {
    if (decoderMemory_ == value) {
        return;
    }
    decoderMemory_ = value;
    settings_.beginGroup(QString::fromLatin1(kGroup));
    settings_.setValue(u"decoderMemory"_s, QString::fromUtf8(value));
    settings_.endGroup();
    // On disk now, not at the store's next idle moment: this is read after a
    // crash. Not announced through `changed`: the player writes it on every
    // file, and its owner says when what it means changes.
    settings_.sync();
    if (settings_.status() != QSettings::NoError) {
        qWarning() << "Could not save the hardware decoding record:" << settings_.status();
    }
}
void LocalPrefs::setResumePlayback(bool value) {
    assign(resumePlayback_, value, "resumePlayback");
}
void LocalPrefs::setSubtitleTrackStyling(bool value) {
    assign(subtitleTrackStyling_, value, "subtitleTrackStyling");
}
void LocalPrefs::setMeasuredLineMbps(double value) {
    assign(measuredLineMbps_, finiteLine(value), "measuredLineMbps");
}
void LocalPrefs::setDiscordPresence(bool value) {
    assign(discordPresence_, value, "discordPresence");
}
void LocalPrefs::setQualityBadge(bool value) {
    assign(qualityBadge_, value, "qualityBadge");
}
void LocalPrefs::setFillPicture(bool value) {
    assign(fillPicture_, value, "fillPicture");
}
void LocalPrefs::setSeekStepSeconds(int value) {
    assign(seekStepSeconds_, usableSeekStep(value), "seekStepSeconds");
}
void LocalPrefs::setInterfaceScale(int percent) {
    assign(interfaceScale_, usableInterfaceScale(percent), "interfaceScale");
}
void LocalPrefs::setWindowSize(QSize value) {
    assign(windowSize_, usableWindowSize(value), "windowSize");
}

}  // namespace halo::core
