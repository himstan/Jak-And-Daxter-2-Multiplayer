#version 410 core

out vec4 color;
in vec3 vtx_color;
in vec2 vtx_st;
in float fog;


uniform sampler2D tex_T0;

uniform vec4 fog_color;
uniform int ignore_alpha;

uniform int decal_enable;

uniform int gfx_hack_no_tex;

uniform int player_tint_enabled;
uniform vec3 player_tint_color;
uniform float player_tint_strength;


void main() {
  if (gfx_hack_no_tex == 0) {
    vec4 T0 = texture(tex_T0, vtx_st);
    if (player_tint_enabled != 0) {
      vec3 tinted = vec3(dot(T0.rgb, vec3(0.299, 0.587, 0.114))) * player_tint_color;
      T0.rgb = mix(T0.rgb, tinted, clamp(player_tint_strength, 0.0, 1.0));
    }

    color.a = T0.a;
    color.rgb = T0.rgb * vtx_color;
    color *= 2;
  } else {
    color.rgb = vtx_color;
    color.a = 1;
  }
}
