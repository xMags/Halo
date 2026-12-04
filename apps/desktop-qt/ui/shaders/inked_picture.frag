#version 440
// A picture's shape in one colour: a light logo drawn in the page's ink on
// the light theme. Drawn straight from the picture's texture, which should be
// the item's own pixels (`image://art`), so its edges reach the screen as
// sharp as they were; a layer masked by it would be sampled a second time
// and blur at a fractional screen scale.

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    // The ink (premultiplied, as Qt passes colours).
    vec4 ink;
};

layout(binding = 1) uniform sampler2D source;

void main() {
    fragColor = ink * (texture(source, qt_TexCoord0).a * qt_Opacity);
}
