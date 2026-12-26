// SPDX-License-Identifier: GPL-3.0-or-later
// A cluster of stars in blue gas, and the Milky Way far behind it on the left. The cluster stands in space: the gas
// is marched through, so near wisps slide over far ones and hide them, and the stars light it from inside.
// u_progress 0 to 1 flies at the cluster's brightest star, through the gas around it, until it fills the picture.
// Below 0 the camera is already on its way, so the picture can fade in during the flight.
// Places are from that star: x right, y up, z away; a picture's half height is half the distance.
const int N = 9;
const vec4 S[N] = vec4[](vec4(0., 0., 0., 1.0), vec4(-.113, -.018, .0, .5), vec4(-.052, -.050, -.25, .6),   // place, light
                         vec4(-.037, -.082, .05, .3), vec4(.066, -.035, -.23, 1.6), vec4(.057, -.095, .0, .3),
                         vec4(.015, -.131, -.02, .35), vec4(-.013, -.148, -.39, 1.1), vec4(.152, -.126, -.45, .9));
const int M = 9;
const vec3 GC[M] = vec3[](vec3(-.03, -.06, .02), vec3(.09, -.01, -.13), vec3(.22, .01, -.02), vec3(-.10, -.09, -.20),  // heaps of gas
                          vec3(.17, -.17, -.40), vec3(.02, -.20, -.36), vec3(-.33, .06, .10), vec3(.0, -.10, .25), vec3(.33, -.12, -.30));
const vec3 GR[M] = vec3[](vec3(.17, .10, .15), vec3(.11, .08, .10), vec3(.13, .06, .12), vec3(.12, .06, .10),
                          vec3(.17, .055, .11), vec3(.15, .05, .10), vec3(.05, .05, .07), vec3(.55, .34, .20), vec3(.14, .06, .12));
const float GW[M] = float[](1., .85, .72, .8, 1.05, .8, .55, .78, .8);
float heaps(vec3 p) {
  float e = 0.;
  for (int i = 0; i < M; i++) { vec3 v = (p - GC[i]) / GR[i]; e += GW[i] * exp(-dot(v, v) * 1.1); }
  return e;
}
float gas(vec3 p, float e, int o) {
  vec3 q = p * 9.;
  vec3 w = vec3(n3(q * .8 + 3.), n3(q * .8 + 17.), n3(q * .8 + 29.)) - .5;
  float n = fbm(q * vec3(1., 1.35, 1.) + w * 1.6, o);
  if (n + .101 < .5475 - .2 * min(e, 1.1)) return 0.;  // (the ridges below add .1 at most: no gas here)
  n += .22 * (ridge(q * 1.3 + w * 2., 3) - .42);
  float d = smoothstep(.0, 1.0, min(e, 1.1) * .62 + (n - .47) * 3.1 - .24);
  return d * d * smoothstep(.10, .55, e);
}
// star dust: small round stars, one in a cell of 1 / g, never smaller than the picture can show
float dust(vec2 u, float g, float px, float seed) {
  vec2 q = u * g, i = floor(q), f = q - i;
  vec3 h = h3(vec3(i, seed));
  float r = max(.16, px * g * .85), b = pow(h.z, 15.) * min(1., .16 / (px * g * .85) + .25);
  vec2 v = f - mix(vec2(min(r * 1.6, .5)), vec2(1. - min(r * 1.6, .5)), h.xy);
  return b * exp(-dot(v, v) / (r * r) * 1.6);
}
float way() { return 2.6 - 2.38 * u_progress * (.92 + .08 * u_progress); }  // to the star flown at
vec2 goal() {                                              // and where it stands in the picture
  float p = u_progress;
  return mix(mix(vec2(.98, .60), vec2(.42, .70), p), mix(vec2(.40, .70), vec2(.02, .06), p), p);
}
// the sky stands still however far we fly: only the camera's slow turn moves it, all of it together
vec2 sky(vec2 u) { return u - vec2(-.05, .02) * (u_progress + .35) * 2.6; }
// the Milky Way, far behind everything: dim star clouds, split along the middle by torn dark dust
vec4 soft(vec2 screen, vec3 dir) {
  vec2 u = sky(screen) - vec2(-.60, 0.);
  vec2 ad = normalize(vec2(.235, -1.));
  vec2 a = vec2(dot(u, ad), dot(u, vec2(-ad.y, ad.x)));   // along it (down), and across (to the right)
  float px = 1. / u_size.y;
  float broad = .150 + .040 * a.x;
  float w1 = 1.8 * (fbm(vec3(a * vec2(1.8, 2.6), 3.), 4) - .47), w2 = 2.2 * (fbm(vec3(a * vec2(6., 12.), 8.), 6) - .47);
  float y = a.y + .13 * w1;
  float body = exp(-pow(abs(y) / (broad * 1.35), 2.4)), halo = exp(-y * y / (broad * broad * 5.));
  if (halo < .004) return vec4(0, 0, 0, 1);
  float cl = fbm(vec3(a * vec2(4.2, 7.) + w1 * 2., 21.), 5);
  float cloud = body * (.16 + 1.5 * smoothstep(.34, .66, cl) * (.55 + .9 * smoothstep(.35, .65, fbm(vec3(a * vec2(19., 30.), 61.), 4))));
  // the rift: ragged, forked here and there, with scraps beside it
  float mid = y - .010 + .11 * w2 + .035 * sin(a.x * 3.1 + 1.);
  float wide_ = .010 + .062 * smoothstep(.36, .62, fbm(vec3(a.x * 4.6, a.y * 3., 31.), 4));
  float rift = smoothstep(wide_ * 1.7, wide_ * .5, abs(mid));
  float side = y - .055 - .10 * (n3(vec3(a.x * 2.2, 1., 40.)) - .5) + .10 * w2;
  rift = max(rift, .85 * smoothstep(.034, .004, abs(side)) * smoothstep(.42, .60, n3(vec3(a.x * 2.7, 7., 44.))));
  rift = max(rift, .9 * smoothstep(.50, .66, ridge(vec3(a * vec2(6., 13.) + 3. + w2, 52.), 5)) * smoothstep(broad * 1.2, .0, abs(y)));
  vec3 cold = vec3(.0130, .0120, .0350), warm = vec3(.0360, .0200, .0290);
  vec3 hue = mix(cold, warm, smoothstep(.1, 1.0, a.x + .25 * w1));
  float grain = 0.;
  vec2 g = a + vec2(3.7, 1.3);
  grain += dust(g, 52., px, 1.) + dust(g + 5.1, 81., px, 2.) + dust(g + 9.7, 121., px, 3.) + dust(g + 2.3, 163., px, 4.);
  float keep = 1. - .93 * rift;
  vec3 c = (hue * cloud * 1.15 + cold * halo * .16) * keep + mix(hue * 3., vec3(.12, .11, .14), .45) * grain * (body * 3.6 + halo * .3) * (.12 + .88 * keep);
  return vec4(c, 1.);
}
// the blue gas, front to back, in the same way
vec4 wide(vec2 screen, vec3 dir) {
  float D = way();
  vec3 ro = vec3(0., 0., -D), rd = vec3((screen - goal()) * .5, 1.);
  vec3 col = vec3(0);
  float T = 1.;
  const int K = 44;
  float t0 = .03, t1 = D + .52, dt = (t1 - max(t0, D - .62)) / float(K);
  t0 = max(t0, D - .62);
  for (int i = 0; i < K && T > .03; i++) {
    float t = t0 + (float(i) + .5) * dt;
    vec3 at = ro + rd * t;
    float e = heaps(at);
    if (e < .10) continue;
    float d = gas(at, e, 5) * smoothstep(.02, .22, t);
    if (d < .004) continue;
    // light from the stars inside, and from one side: a heap is dark where more gas stands before the light
    vec3 li = vec3(.007, .015, .15), near = vec3(0);
    float s = 0.;
    for (int k = 0; k < N; k++) {
      vec3 v = S[k].xyz - at;
      float g = S[k].w * .0012 / (dot(v, v) + .0022);
      near += v * g; s += g;
    }
    vec3 to = normalize(near + vec3(.010, .030, -.020));
    float shade = exp(-5.5 * max(gas(at + to * .042, e, 4) - .15 * d, 0.));
    li = li * (.10 + 2.1 * shade) + (vec3(.022, .036, .26) * min(s, 1.6) + vec3(.34, .27, .42) * s * s * .20) * (.18 + 1.15 * shade);
    float a = 1. - exp(-d * dt * 17.);
    col += T * li * a * .95;
    T *= 1. - a * .80;
  }
  return vec4(col, T);
}
vec3 backdrop(vec2 screen, vec3 dir) {
  float p = u_progress, D = way();
  vec2 goal = goal();
  vec3 c = stars(normalize(vec3(sky(screen) + vec2(.4, .2), 3.)), .62 / min(u_size.y, 1080.)) * 1.7;
  vec4 arm = soft_layer(), blue = wide_layer();
  c = (c * arm.w + arm.rgb) * blue.w + blue.rgb;

  // the stars of the cluster: soft and warm, growing more slowly than the way to them shrinks
  for (int i = 0; i < N; i++) {
    float t = S[i].z + D;
    if (t < .04) continue;
    vec2 v = screen - goal - S[i].xy * 2. / t;
    float grow = .62 * pow(t, -.75), a = float(i) * 1.3;
    v = mat2(cos(a), sin(a), -sin(a), cos(a)) * v * vec2(1., 1.2) / grow;
    float l = dot(v, v), w = .5 + .6 * S[i].w;
    c += (.35 + .45 * S[i].w) * smoothstep(.04, .16, t) *
         (vec3(1., .84, .80) * 1.7 * exp(-l * 7600. / w) + vec3(.72, .55, .70) * .30 * exp(-l * 1000. / w) +
          vec3(.30, .28, .72) * .07 * exp(-l * 110. / w));
  }
  float l = dot(screen - goal, screen - goal);
  c += vec3(.34, .46, 1.) * 3. * pow(max(p, 0.), 16.) * (exp(-l * 7.) + .05);
  return c;
}
