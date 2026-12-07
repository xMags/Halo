#version 440
// A glass panel's frost, read from a FrostLayer: the backdrop blurred once
// for every panel over it. The panel draws only its own part of that,
// cut by its rounded frame, in one pass, so moving it costs no copy or blur.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // The panel's frame, in logical pixels.
    vec2 frame;
    // Its corner radius, in logical pixels.
    float radius;
    // Device pixels per logical pixel: the width of the corners' soft edge.
    float pixelRatio;
    // The panel's top left on the backdrop, as fractions of the backdrop.
    vec2 origin;
    // The panel's size, as fractions of the backdrop.
    vec2 extent;
};

// The frosted backdrop, covering all of it. Premultiplied.
layout(binding = 1) uniform sampler2D source;

void main() {
    vec2 p = qt_TexCoord0 * frame;
    vec2 q = abs(p - frame * 0.5) - (frame * 0.5 - vec2(radius));
    float outside = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
    float coverage = clamp(0.5 - outside * pixelRatio, 0.0, 1.0);

    vec2 at = origin + qt_TexCoord0 * extent;
    // Past the backdrop's edges there is nothing to frost, as a Glass's own
    // copy stops at them.
    vec2 inside = step(vec2(0.0), at) * step(at, vec2(1.0));
    fragColor = texture(source, at) * (inside.x * inside.y * coverage * qt_Opacity);
}
