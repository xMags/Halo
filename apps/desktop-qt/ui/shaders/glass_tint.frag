#version 440
// A glass panel's fill, tinted by what lies behind it: the frosted copy of
// the backdrop is read at its smallest mip level, which is the average of
// all of it, and the glass takes that colour's hue, as strongly as the colour
// is saturated. A grey scene leaves the glass its own fill; a red one warms
// it. Drawn in one pass, cut by the panel's rounded frame.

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
    // The glass's own fill. Premultiplied, as Qt passes colours.
    vec4 base;
    // How far the fill moves toward the backdrop's colour, 0 to 1.
    float strength;
    // How bright the tint is, as its strongest channel, 0 to 1.
    float brightness;
};

// The frosted copy, mipmapped. Premultiplied.
layout(binding = 1) uniform sampler2D source;

void main() {
    vec2 p = qt_TexCoord0 * frame;
    vec2 q = abs(p - frame * 0.5) - (frame * 0.5 - vec2(radius));
    float outside = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
    float coverage = clamp(0.5 - outside * pixelRatio, 0.0, 1.0);

    vec3 own = base.rgb / max(base.a, 1e-4);
    // Far past the last level: the sampler stops at the 1 x 1 average.
    vec4 mean = textureLod(source, vec2(0.5), 32.0);
    vec3 colour = own;
    if (mean.a > 0.02) {
        vec3 average = mean.rgb / mean.a;
        float luma = dot(average, vec3(0.2126, 0.7152, 0.0722));
        // Saturated further, so a muted scene still gives a clear hue.
        vec3 vivid = clamp(mix(vec3(luma), average, 1.6), 0.0, 1.0);
        float peak = max(max(vivid.r, vivid.g), vivid.b);
        float low = min(min(vivid.r, vivid.g), vivid.b);
        if (peak > 0.02) {
            float saturation = (peak - low) / peak;
            vec3 tint = vivid * (brightness / peak);
            // Only as much of the backdrop as there is of it.
            colour = mix(own, tint, strength * saturation * min(1.0, mean.a));
        }
    }
    fragColor = vec4(colour * base.a, base.a) * (coverage * qt_Opacity);
}
