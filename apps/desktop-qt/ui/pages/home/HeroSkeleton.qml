import QtQuick
import Halo.App
import Halo.Ui

// The carousel before its first slide is in: the same rounded frame, fading
// out toward the bottom as the carousel does, with pulsing blocks where its
// kicker, logo, rating line, synopsis, buttons and pips will be, so nothing
// moves when the carousel fades in over it.
Item {
    id: root

    required property real gutter

    Rectangle {
        id: frame

        x: root.gutter
        width: parent.width - root.gutter * 2
        height: parent.height
        radius: 8
        gradient: Gradient {
            GradientStop {
                position: 0
                color: root.HaloTheme.palette.placeholderArtStart
            }
            GradientStop {
                position: 0.5
                color: root.HaloTheme.palette.placeholderArtStart
            }
            GradientStop {
                position: 1
                color: "transparent"
            }
        }

        Column {
            x: 40
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(580, frame.width - 80)
            spacing: 10

            // FEATURED
            Skeleton {
                width: 72
                height: 10
            }

            // The logo.
            Skeleton {
                width: Math.min(300, parent.width)
                height: 56
                radius: 6
            }

            // Rating and year.
            Skeleton {
                width: 96
                height: 14
            }

            // The synopsis.
            Column {
                spacing: 9

                Skeleton {
                    width: Math.min(520, frame.width - 80)
                    height: 14
                }

                Skeleton {
                    width: Math.min(480, frame.width - 80)
                    height: 14
                }

                Skeleton {
                    width: Math.min(300, frame.width - 80)
                    height: 14
                }
            }

            // Play, Details, Add to library.
            Row {
                topPadding: 10
                spacing: 10

                Skeleton {
                    width: 96
                    height: 36
                    radius: 4
                }

                Skeleton {
                    width: 86
                    height: 36
                    radius: 4
                }

                Skeleton {
                    width: 138
                    height: 36
                    radius: 4
                }
            }
        }

        // The pips.
        Skeleton {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 14
            width: 72
            height: 6
            radius: 3
        }
    }
}
