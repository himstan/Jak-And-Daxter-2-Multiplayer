#version 410 core

out vec4 color;
in vec4 vtx_color;
in vec3 vtx_material_color;
in vec3 vtx_light_color;
in vec2 vtx_st;
in float vtx_rim;
in float fog;

uniform sampler2D tex_T0;
uniform sampler2D tex_T1;

uniform float darkjak_interp;
uniform float eye_glow;
uniform float rim_glow;
uniform float light_recolor;

uniform vec3 player_tint_color;
uniform int player_tint_enabled;
uniform float player_tint_strength;
uniform int player_tint_policy;
uniform float player_tint_reference;

uniform vec4 fog_color;
uniform int ignore_alpha;
uniform vec4 light_dir0_fade;
uniform vec4 light_dir1_fade_en;

uniform int decal_enable;

uniform int gfx_hack_no_tex;

const vec3 PLAYER_TINT_LUMINANCE_WEIGHTS = vec3(0.2126, 0.7152, 0.0722);
const float PLAYER_TINT_BRIGHTNESS = 1.5;
const int PLAYER_TINT_UNSHADED_DETAIL = 2;
const float PLAYER_TINT_DARK_LIFT = 0.7;
const float PLAYER_TINT_BLACK_FLOOR = 0.12;
const float PLAYER_TINT_DETAIL_CONTRAST = 0.5;

vec3 player_tint_preserve_detail(
  vec3 texel,
  vec3 material,
  vec3 target_color) {
  target_color = mix(vec3(PLAYER_TINT_BLACK_FLOOR), vec3(1.0), pow(target_color, vec3(PLAYER_TINT_DARK_LIFT)));
  float texel_luminance = dot(texel, PLAYER_TINT_LUMINANCE_WEIGHTS);
  float reference = max(player_tint_reference, 0.02);
  float target_luminance = dot(target_color, PLAYER_TINT_LUMINANCE_WEIGHTS);
  vec3 scaled = target_color * pow(clamp(texel_luminance / reference, 0.0, 3.0), PLAYER_TINT_DETAIL_CONTRAST);
  vec3 shifted = max(target_color + vec3((texel_luminance - reference) * PLAYER_TINT_DETAIL_CONTRAST), vec3(0.0));
  return mix(shifted, scaled, smoothstep(0.0, 0.3, target_luminance)) *
    dot(material, PLAYER_TINT_LUMINANCE_WEIGHTS) * PLAYER_TINT_BRIGHTNESS;
}

void main() {
  if (gfx_hack_no_tex == 0) {
    vec4 T0 = texture(tex_T0, vtx_st);
  
    if (darkjak_interp >= 0.0) {
      vec4 darkT0 = texture(tex_T1, vtx_st);
      T0 = mix(T0, darkT0, clamp(darkjak_interp, 0.0, 1.0));
    }

    // all merc is tcc=rgba and modulate
    if (decal_enable == 0) {
      color = vtx_color * T0 * 2;
    } else {
      color = T0;
    }

    if (player_tint_enabled != 0) {
      vec3 material = vec3(0.5);
      vec3 scene_light = vec3(1.0);
      if (decal_enable == 0) {
        material = player_tint_policy == PLAYER_TINT_UNSHADED_DETAIL ? vec3(0.5) : vtx_material_color;
        scene_light = vtx_light_color;
      }

      vec3 tinted_lit_color = player_tint_preserve_detail(T0.rgb, material, player_tint_color) * scene_light;
      color.rgb = mix(
        color.rgb,
        tinted_lit_color,
        clamp(player_tint_strength, 0.0, 1.0));
    }

    color.rgb = mix(color.rgb, T0.rgb * 2.0, eye_glow);
    if (rim_glow > 0.0) {
      color.rgb += vec3(0.3, 0.65, 1.0) * vtx_rim * rim_glow;
    }
    color.rgb = mix(color.rgb, vec3(0.55, 0.85, 1.0) * max(color.r, max(color.g, color.b)), light_recolor);
    color.a *= 2;
  } else {
    color.rgb = vtx_color.rgb;

    if (decal_enable == 0) {
      color.a = vtx_color.a * 2;
    } else {
      color.a = 1;
    }
  }

  if (light_dir1_fade_en.w > 0) {
    color.a = light_dir0_fade.w;
  } else if (light_dir1_fade_en.w < 0) {
    color.a *= light_dir0_fade.w;
  }


  if (ignore_alpha == 0 && color.w < 0.128) {
    discard;
  }

  color.xyz = mix(color.xyz, fog_color.rgb, clamp(fog_color.a * fog, 0, 1));
}
