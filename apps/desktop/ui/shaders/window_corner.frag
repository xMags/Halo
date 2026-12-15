#version 440
// One rounded corner of a window whose frame the app draws (WindowCorners).
// Drawn with blending off, so what it outputs replaces the scene beneath:
// past the arc it writes transparency, which shows the desktop, and on the
// arc's edge the outline's colour at the pixel's coverage, so the curve is
// smooth. Inside the arc it draws nothing and the scene stays. No layer and
// no second pass over the window: only these few pixels are touched.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // The arc's centre, in the item's logical pixels.
    vec2 centre;
    // The corner's radius, in logical pixels; the item is this size square.
    float radius;
    // Device pixels per logical pixel: the width of the soft edge.
    float pixelRatio;
    // The outline's colour, which the edge pixels take.
    vec4 edgeColor;
};

void main() {
    vec2 p = qt_TexCoord0 * radius;
    float outside = length(p - centre) - radius;
    float coverage = clamp(0.5 - outside * pixelRatio, 0.0, 1.0);
    if (coverage >= 1.0)
        discard;
    fragColor = vec4(edgeColor.rgb * edgeColor.a, edgeColor.a) * coverage;
}
