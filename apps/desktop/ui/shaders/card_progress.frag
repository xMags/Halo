#version 440
// A card's progress as a strip along its foot, inside the card's rounded
// frame: the watched share in the fill colour, the rest in the track colour,
// both cut by the same corners as the picture above them. Drawn in one pass,
// with no layer: a layer is sampled again where Qt places it and blurs at a
// fractional screen scale (see rounded_picture.frag).

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // The card's frame, in logical pixels.
    vec2 frame;
    // Its corner radius, in logical pixels.
    float radius;
    // Device pixels per logical pixel: the width of the corners' soft edge.
    float pixelRatio;
    // The strip's height, in logical pixels.
    float strip;
    // The watched share, 0 to 1.
    float progress;
    // Premultiplied, as Qt passes colours.
    vec4 fill;
    vec4 track;
};

void main() {
    vec2 p = qt_TexCoord0 * frame;
    if (p.y < frame.y - strip) {
        fragColor = vec4(0.0);
        return;
    }
    vec2 q = abs(p - frame * 0.5) - (frame * 0.5 - vec2(radius));
    float outside = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
    float coverage = clamp(0.5 - outside * pixelRatio, 0.0, 1.0);
    vec4 colour = p.x < progress * frame.x ? fill : track;
    fragColor = colour * (coverage * qt_Opacity);
}
