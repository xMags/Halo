# All QML. No C++ lives here: types come from Halo.App.
file(GLOB _halo_icon_files RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    icons/fluent/*.svg icons/halo/*.svg icons/player/*.svg)

qt_add_library(halo_ui STATIC)
qt_add_qml_module(halo_ui
    URI Halo.Ui
    VERSION 1.0
    DEPENDENCIES Halo.App
    QML_FILES
        Main.qml
        components/ArtImage.qml
        components/Breakpoints.qml
        components/CardShadow.qml
        components/EdgeFade.qml
        components/FillGrid.qml
        components/FrostLayer.qml
        components/Glass.qml
        components/HaloMark.qml
        components/Icon.qml
        components/NearSlot.qml
        components/PosterCard.qml
        components/PosterCardSkeleton.qml
        components/SubtitlePreview.qml
        components/QualityMedal.qml
        components/Rise.qml
        components/RoundedClip.qml
        components/ScrollRow.qml
        components/SectionHeader.qml
        components/PixelGlyph.qml
        components/Shelf.qml
        components/TitleLogo.qml
        components/SmoothWheel.qml
        controls/Button.qml
        controls/ComboBox.qml
        controls/ContextMenu.qml
        controls/DialogHost.qml
        controls/FlyoutSurface.qml
        controls/FocusRing.qml
        controls/IconButton.qml
        controls/InfoBar.qml
        controls/Kicker.qml
        controls/AppText.qml
        controls/Label.qml
        controls/LinkButton.qml
        controls/Menu.qml
        controls/MenuItem.qml
        controls/MenuSeparator.qml
        controls/MonoLabel.qml
        controls/ProgressBar.qml
        controls/ProgressRing.qml
        controls/SearchBox.qml
        controls/ScrollBar.qml
        controls/Segmented.qml
        controls/SelectorBar.qml
        controls/Skeleton.qml
        controls/Slider.qml
        controls/Spinner.qml
        controls/Surface.qml
        controls/TextField.qml
        controls/Toggle.qml
        controls/ToolTip.qml
        pages/gallery/Gallery.qml
        pages/gallery/GallerySection.qml
        pages/addons/AddAddonDialog.qml
        pages/addons/AddonActions.qml
        pages/addons/AddonCard.qml
        pages/addons/AddonFacts.qml
        pages/addons/AddonKinds.qml
        pages/addons/AddonLogo.qml
        pages/addons/AddonPage.qml
        pages/addons/AddonsPage.qml
        pages/catalog/CatalogPage.qml
        pages/detail/AboutPanel.qml
        pages/detail/CastPanel.qml
        pages/detail/CompactBar.qml
        pages/detail/DetailBackdrop.qml
        pages/detail/DetailHero.qml
        pages/detail/DetailPage.qml
        pages/detail/DetailPalette.qml
        pages/detail/DetailSkeleton.qml
        pages/detail/EpisodeRow.qml
        pages/detail/EpisodesPanel.qml
        pages/detail/FadeArt.qml
        pages/detail/GlassRound.qml
        pages/detail/PlaySlab.qml
        pages/detail/SimilarPanel.qml
        pages/detail/WaysToWatch.qml
        pages/downloads/DownloadsPage.qml
        pages/downloads/DownloadsPalette.qml
        pages/history/HistoryPage.qml
        pages/library/LibraryPage.qml
        pages/home/ContinueCard.qml
        pages/home/FeaturedHero.qml
        pages/home/HeroSkeleton.qml
        pages/home/HomePage.qml
        pages/player/AudioMenu.qml
        pages/player/MenuHint.qml
        pages/player/MenuKicker.qml
        pages/player/MenuLabel.qml
        pages/player/MenuRow.qml
        pages/player/PanelCard.qml
        pages/player/PanelStepper.qml
        pages/player/PanelTray.qml
        pages/player/PlayerAlertCard.qml
        pages/player/PlayerButton.qml
        pages/player/PlayerControls.qml
        pages/player/PlayerLabelButton.qml
        pages/player/PlayerMenu.qml
        pages/player/PlayerSeekBar.qml
        pages/player/PlayerTopBar.qml
        pages/player/ShortcutsCard.qml
        pages/player/SpeedMenu.qml
        pages/player/SubtitlesMenu.qml
        pages/person/PersonPage.qml
        pages/search/SearchPage.qml
        pages/settings/SettingsPage.qml
        pages/sources/SheetIconButton.qml
        pages/sources/SourceDetailsPanel.qml
        pages/sources/SourceMetaLine.qml
        pages/sources/SourcePickCard.qml
        pages/sources/SourceRowCard.qml
        pages/sources/SourceSaveButton.qml
        pages/sources/SourceStatusLine.qml
        pages/sources/SourcesFooter.qml
        pages/sources/SourcesSheet.qml
        pages/signin/PosterFan.qml
        pages/signin/SignInBackdrop.qml
        pages/signin/SignInButton.qml
        pages/signin/SignInCard.qml
        pages/signin/SignInField.qml
        pages/signin/SignInLink.qml
        pages/signin/SignInPage.qml
        pages/signin/SignInStatus.qml
        pages/signin/SignedInNote.qml
        pages/signin/SignInSteps.qml
        shell/Glow.qml
        shell/NavRail.qml
        shell/railMotion.js
        shell/Shell.qml
        shell/TitleBar.qml
        shell/WindowButtons.qml
        shell/WindowCorners.qml
        shell/ResizeBorders.qml
    RESOURCES
        ${_halo_icon_files}
        assets/card-shadow.png
        assets/stripe-dark.png
        assets/stripe-light.png
        assets/subtitle-preview.jpg
)
target_link_libraries(halo_ui PRIVATE halo_appplugin)

# Artwork drawn straight from its pixels (ArtImage, FadeArt, TitleLogo,
# FeaturedHero, DetailBackdrop) on Windows and Linux, where Qt's shader
# compiler is a build requirement; `Artwork.exact` says so to QML, and
# elsewhere that artwork is drawn through a layer instead. Windows adds the
# HDR compositor (Main.qml), the progress strip and the glass; Linux the
# rounded corners of the window the app draws the frame of.
set(_halo_shaders)
if(WIN32 OR LINUX)
    list(APPEND _halo_shaders
        shaders/rounded_picture.frag shaders/backdrop.frag shaders/inked_picture.frag)
endif()
if(WIN32)
    list(APPEND _halo_shaders
        shaders/hdr_compositor.frag shaders/card_progress.frag shaders/glass_tint.frag
        shaders/glass_frost.frag)
elseif(LINUX)
    list(APPEND _halo_shaders shaders/window_corner.frag)
endif()
if(_halo_shaders)
    qt_add_shaders(halo_ui "halo_ui_shaders"
        PREFIX "/qt/qml/Halo/Ui"
        FILES ${_halo_shaders})
endif()
