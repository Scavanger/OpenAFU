// SPDX-License-Identifier: GPL-3.0-or-later
// Allanor: a green, windless world of lumpy ground under a dust of the same colour, with craters of every size and age.
// Craters whose middles lie on the ground, one at most in a cell of 1/g: x their height, y bare rock on rims and walls, z the dust thrown out
vec3 craters(vec3 n, float g, float most, float fresh, vec3 bend) {
  float R = length(n);
  vec3 q = n * g, i = floor(q), s = vec3(0.);
  for (int k = 0; k < 27; k++) {
    vec3 j = i + vec3(k % 3 - 1, k / 3 % 3 - 1, k / 9 - 1), h = h3(j + 17. + u_seed + g);
    if (h1(j + 5. + g) > most) continue;
    vec3 c = (j + h) / g;
    if (abs(length(c) - R) * g > .5) continue;
    c = normalize(c) * R;
    vec3 d = (n - c) * g;
    float r = .10 + .34 * h.x * h.x, m = length(d + bend * r) / r, young = smoothstep(1. - fresh, 1., h.y);
    if (m > 3.2) continue;
    float deep = mix(.34, .85, young) * mix(1., .62, smoothstep(.2, .42, r)), sharp = mix(2.2, 9., young);
    // a flat floor, a steep wall, a crest that is a crease, and a skirt that falls away outside
    float bowl = m < 1. ? -deep * (1. - smoothstep(.42, 1.02, m)) : 0.;
    float crest = .20 * deep * (m < 1. ? exp(-(1. - m) * sharp) : exp(-(m - 1.) * sharp * .42));
    float peak = r > .27 ? .24 * deep * exp(-m * m * 42.) : 0.;
    s.x += r * (bowl + crest + peak) / g;
    s.y += (mix(.25, 1., young) * (exp(-pow((m - .90) * 6.5, 2.)) + .5 * smoothstep(.12, 0., m) * step(.27, r)));
    vec3 e = normalize(d + 1e-5);
    float ray = fbm(e * 5. + h * 40., 5) - .42;
    s.z += young * smoothstep(3.2, 1., m) * step(.95, m) * smoothstep(.0, .16, ray);
  }
  return s;
}
void surface(vec3 n, inout vec3 colour, inout float height, inout float cloud) {
  vec3 p = n + u_seed;
  vec3 w = vec3(fbm(p * 2.3, 5), fbm(p * 2.3 + 11., 5), fbm(p * 2.3 + 23., 5)) - .48;
  vec3 w2 = vec3(fbm(p * 26. + w * 4., 5), fbm(p * 26. + 13. + w * 4., 5), fbm(p * 26. + 29. + w * 4., 5)) - .48;
  float broad = fbm(p * 1.7 + w * .9, 6), lumps = fbm(p * 7. + w * 2.2, 9), fine = fbm(p * 34. + w * 5., 8), grit = fbm(p * 150. + w2 * 5., 6) - .48;
  float rugged = smoothstep(.40, .62, fbm(p * 2.9 + 40. + w, 5));  // where the ground is broken
  float worn = ridge(p * 9. + w * 2.5 + w2 * .5, 8), crag = ridge(p * 41. + w2 * 5., 7);
  vec3 bend = w2 * .55;                                            // no rim is a perfect circle
  vec3 k = craters(n, 4., .30, .45, bend) + craters(n, 9., .34, .40, bend) + craters(n, 21., .42, .35, bend);
  vec3 small = craters(n, 48., .46, .40, bend) + craters(n, 105., .50, .45, bend * .5) + craters(n, 230., .50, .5, vec3(0.));
  height = .0105 * lumps + .0075 * rugged * worn + .0026 * fine * (.4 + rugged) + .0018 * rugged * crag + .0010 * grit + .60 * k.x + .62 * small.x;
  vec3 green = mix(vec3(.082, .225, .080), vec3(.170, .375, .150), smoothstep(.36, .60, broad));
  vec3 dark = vec3(.044, .112, .050), dry = vec3(.215, .340, .140);
  colour = mix(green, dry, .65 * smoothstep(.52, .62, fbm(p * 3.1 + 60. + w * 1.4 + w2 * .10, 8)));
  colour = mix(colour, dark, .80 * smoothstep(.555, .645, fbm(p * 4.2 + 80. + w * 1.8 + w2 * .14, 9)));
  colour *= .72 + .56 * lumps;
  colour *= .78 + .36 * fine + .42 * grit + .16 * rugged * (crag - .5);
  float rock = clamp(k.y + .7 * small.y, 0., 1.), dust = clamp(k.z + .6 * small.z, 0., 1.);
  colour = mix(colour, vec3(.265, .420, .215), .42 * rock);
  colour = mix(colour, vec3(.250, .430, .205), .34 * dust);
  colour *= 1. + clamp(k.x * 14., -.24, .10);                      // dust lies dark on the floors
}
